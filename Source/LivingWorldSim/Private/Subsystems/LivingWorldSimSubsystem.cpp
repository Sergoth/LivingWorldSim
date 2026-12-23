#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ActorTraits.h"
#include "Simulation/DailySimulationRunner.h"

const FLivingWorldSimulationState&
ULivingWorldSimSubsystem::GetSimulationState() const
{
	return SimulationState;
}

//Gets and sets data asset definitions
void ULivingWorldSimSubsystem::SetSimulationDefinitions(
	const TArray<UResourceDefinition*>& InResources,
	const TArray<UNeedDefinition*>& InNeeds,
	const TArray<UGoalDefinition*>& InGoals,
	const TArray<UActionDefinition*>& InActions,
	const TArray<UUnitDefinition*>& InUnits,
	const TArray<UStatDefinition*>& InStats,
	const TArray<USimulationRuleDefinition*>& InRules,
	UTerritoryControlRulesDefinition* InTerritoryControlRules,
	const TArray<UEvaluationRuleDefinition*>& InEvaluationRules,
	int32 InPlanningHorizonTicks,
	const TArray<UTraitDefinition*>& InTraits,
	const TArray<UTraitPackageDefinition*>& InTraitPackages,
	const TArray<UTraitRuleDefinition*>& InTraitRules
)
{
	PlanningHorizonTicks = FMath::Max(1, InPlanningHorizonTicks);

	// Stage 5: the arrays are validated into a registry, which then becomes
	// the simulation's active definitions. See RegisterManualDefinitions.
	RegisterManualDefinitions(
		InResources,
		InNeeds,
		InGoals,
		InActions,
		InUnits,
		InStats,
		InRules,
		InTerritoryControlRules,
		InEvaluationRules,
		InTraits,
		InTraitPackages,
		InTraitRules
	);
}

void ULivingWorldSimSubsystem::SetHorizonPlannerSettings(
	int32 InPlanningHorizonTicks,
	int32 InMaxCandidatePlans,
	int32 InMaxBranchingActions,
	int32 InMaxActionsPerPlan
)
{
	PlanningHorizonTicks = FMath::Max(1, InPlanningHorizonTicks);
	HorizonPlannerMaxCandidatePlans = FMath::Max(1, InMaxCandidatePlans);
	HorizonPlannerMaxBranchingActions = FMath::Max(1, InMaxBranchingActions);
	HorizonPlannerMaxActionsPerPlan = FMath::Max(1, InMaxActionsPerPlan);
	ClearPlanCommitments();

	if (bLogPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("LivingWorldSim: Horizon Planner Settings | PlanningHorizonTicks: %d | MaxCandidatePlans: %d | MaxBranchingActions: %d | MaxActionsPerPlan: %d"),
			PlanningHorizonTicks,
			HorizonPlannerMaxCandidatePlans,
			HorizonPlannerMaxBranchingActions,
			HorizonPlannerMaxActionsPerPlan
		);
	}
}

void ULivingWorldSimSubsystem::SetSimulationLoggingSettings(
	bool bInLogSimulationSummary,
	bool bInLogPlanningSummary,
	bool bInLogPlanningDetails,
	bool bInLogEvaluationDetails,
	bool bInLogResourceDetails,
	bool bInLogWorldStateSummaries
)
{
	bLogSimulationSummary = bInLogSimulationSummary;
	bLogPlanningSummary = bInLogPlanningSummary;
	bLogPlanningDetails = bInLogPlanningDetails;
	bLogEvaluationDetails = bInLogEvaluationDetails;
	bLogResourceDetails = bInLogResourceDetails;
	bLogWorldStateSummaries = bInLogWorldStateSummaries;
}

//Asset Validation, which checks for common issues with the loaded definitions and logs warnings if any are found. This includes detecting duplicates, missing dependencies, aand missing id fields.
void ULivingWorldSimSubsystem::ValidateDefinitions()
{
	UE_LOG(LogTemp, Warning, TEXT("----- Validating Simulation Definitions -----"));

	// Track IDs to detect duplicates
	TSet<FName> ResourceIds;
	TSet<FName> NeedIds;
	TSet<FName> GoalIds;
	TSet<FName> ActionIds;

	// -------------------------
	// RESOURCES
	// -------------------------

	for (UResourceDefinition* ResourceDef : ResourceDefinitions)
	{
		if (!ResourceDef)
		{
			UE_LOG(LogTemp, Error, TEXT("Null ResourceDefinition detected."));
			continue;
		}

		if (ResourceDef->ResourceId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("ResourceDefinition '%s' has an empty ResourceId."),
				*ResourceDef->GetName()
			);
		}

		if (ResourceIds.Contains(ResourceDef->ResourceId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Duplicate ResourceId detected: %s"),
				*ResourceDef->ResourceId.ToString()
			);
		}

		ResourceIds.Add(ResourceDef->ResourceId);
	}

	// -------------------------
	// NEEDS
	// -------------------------

	for (const UNeedDefinition* NeedDef : NeedDefinitions)
	{
		if (!NeedDef)
		{
			continue;
		}

		if (NeedDef->NeedId == NAME_None)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need definition has no NeedId.")
			);
		}

		if (!NeedDef->TrackedResource)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need '%s' has no TrackedResource."),
				*NeedDef->NeedId.ToString()
			);
		}

		if (!NeedDef->BaselineResource)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need '%s' has no BaselineResource."),
				*NeedDef->NeedId.ToString()
			);
		}

		if (NeedDef->DesiredCoverageRatio <= 0.f)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need '%s' has DesiredCoverageRatio <= 0."),
				*NeedDef->NeedId.ToString()
			);
		}

		if (NeedDef->NeedScoreScale <= 0.f)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need '%s' has NeedScoreScale <= 0."),
				*NeedDef->NeedId.ToString()
			);
		}
	}

	// -------------------------
	// GOALS
	// -------------------------

	for (UGoalDefinition* GoalDef : GoalDefinitions)
	{
		if (!GoalDef)
		{
			UE_LOG(LogTemp, Error, TEXT("Null GoalDefinition detected."));
			continue;
		}

		if (GoalDef->GoalId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("GoalDefinition '%s' has an empty GoalId."),
				*GoalDef->GetName()
			);
		}

		if (GoalIds.Contains(GoalDef->GoalId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Duplicate GoalId detected: %s"),
				*GoalDef->GoalId.ToString()
			);
		}

		GoalIds.Add(GoalDef->GoalId);

		if (GoalDef->RelevantNeeds.Num() == 0)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Goal '%s' has no RelevantNeeds."),
				*GoalDef->GoalId.ToString()
			);
		}
	}

	// -------------------------
	// ACTIONS
	// -------------------------

	for (UActionDefinition* ActionDef : ActionDefinitions)
	{
		if (!ActionDef)
		{
			UE_LOG(LogTemp, Error, TEXT("Null ActionDefinition detected."));
			continue;
		}

		if (ActionDef->ActionId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("ActionDefinition '%s' has an empty ActionId."),
				*ActionDef->GetName()
			);
		}

		if (ActionIds.Contains(ActionDef->ActionId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Duplicate ActionId detected: %s"),
				*ActionDef->ActionId.ToString()
			);
		}

		ActionIds.Add(ActionDef->ActionId);

		bool bHasGoalInfluence = false;

		for (const FActionGoalInfluence& GoalInfluence : ActionDef->GoalInfluences)
		{
			if (GoalInfluence.Goal)
			{
				bHasGoalInfluence = true;
				break;
			}
		}

		if (!bHasGoalInfluence && ActionDef->LinkedGoal)
		{
			bHasGoalInfluence = true;
		}

		if (!bHasGoalInfluence)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Action '%s' has no goal influence."),
				*ActionDef->ActionId.ToString()
			);
		}

		if (ActionDef->ResourceOutputs.Num() == 0 && !FKnowledgeExploration::IsKnowledgeAction(ActionDef))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Action '%s' has no ResourceOutputs."),
				*ActionDef->ActionId.ToString()
			);
		}
	}

	// -------------------------
	// Rules
	// -------------------------

	for (const UEvaluationRuleDefinition* Rule : EvaluationRuleDefinitions)
	{
		if (!Rule)
		{
			continue;
		}

		if (Rule->RuleId == NAME_None)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule has no RuleId.")
			);
		}

		if (!Rule->OutputResource)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule '%s' missing OutputResource."),
				*Rule->RuleId.ToString()
			);
		}

		if (!Rule->MetricDefinition)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule '%s' missing MetricDefinition."),
				*Rule->RuleId.ToString()
			);
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("----- Validation Complete -----"));
}
// ***End Asset Validation section***

//AutoGens some test data for quick iteration on the system. In a real implementation, this would be replaced by data loaded from assets or generated through more complex logic.
void ULivingWorldSimSubsystem::InitializeTestFactions()
{
	SimulationState.Factions.Empty();
	SimulationState.Traits = FTraitWorldState();
	SimulationState.FactionTypeCounters.Empty();

	auto MakeFaction = [this](
		const FName& FactionType,
		const FString& Name,
		float FoodAmount,
		float MilitaryAmount
		)
		{
			FFactionInstanceState Faction;

			// Faction identity
			Faction.FactionType = FactionType;
			Faction.FactionId = GenerateFactionId(Faction.FactionType);
			Faction.FactionName = Name;

			// Faction Resources
			for (UResourceDefinition* ResourceDef : ResourceDefinitions)
			{
				if (!ResourceDef)
				{
					continue;
				}

				FResourceState ResourceState;
				ResourceState.Resource = ResourceDef;
				ResourceState.ResourceId = ResourceDef->ResourceId;
				ResourceState.CurrentAmount = 0.f;

				Faction.Resources.Add(ResourceState);
			}

			// Temporary test starting resource values
			for (FResourceState& Resource : Faction.Resources)
			{
				if (Resource.ResourceId == "Food")
				{
					Resource.CurrentAmount = FoodAmount;
				}
				else if (Resource.ResourceId == "MilitaryStrength")
				{
					Resource.CurrentAmount = MilitaryAmount;
				}
			}

			for (FResourceState& Resource : Faction.Resources)
			{
				Resource.DesiredAmount = Resource.CurrentAmount;
			}

			// Faction Needs
			for (UNeedDefinition* NeedDef : NeedDefinitions)
			{
				// These factions keep no books, so they have no use for exploring.
				if (!NeedDef || FKnowledgeExploration::IsKnowledgeNeed(NeedDef))
				{
					continue;
				}

				FFactionNeedState NeedState;
				NeedState.NeedId = NeedDef->NeedId;
				NeedState.Value = 0.f;

				Faction.Needs.Add(NeedState);
			}

			// Faction Goals
			for (UGoalDefinition* GoalDef : GoalDefinitions)
			{
				if (!GoalDef)
				{
					continue;
				}

				FFactionGoalState GoalState;
				GoalState.GoalId = GoalDef->GoalId;
				GoalState.UtilityScore = 0.f;

				Faction.Goals.Add(GoalState);
			}

			// Faction Actions
			for (UActionDefinition* ActionDef : ActionDefinitions)
			{
				if (!ActionDef || FKnowledgeExploration::IsKnowledgeAction(ActionDef))
				{
					continue;
				}

				FFactionActionState ActionState;
				ActionState.ActionId = ActionDef->ActionId;
				ActionState.LinkedGoalId = ActionDef->LinkedGoal ? ActionDef->LinkedGoal->GoalId : NAME_None;

				for (const FActionGoalInfluence& GoalInfluence : ActionDef->GoalInfluences)
				{
					if (!GoalInfluence.Goal)
					{
						continue;
					}

					FFactionActionGoalInfluenceState InfluenceState;
					InfluenceState.GoalId = GoalInfluence.Goal->GoalId;
					InfluenceState.Weight = GoalInfluence.Weight;

					ActionState.GoalInfluences.Add(InfluenceState);
				}

				if (ActionState.GoalInfluences.IsEmpty() && ActionDef->LinkedGoal)
				{
					FFactionActionGoalInfluenceState InfluenceState;
					InfluenceState.GoalId = ActionDef->LinkedGoal->GoalId;
					InfluenceState.Weight = 1.f;

					ActionState.GoalInfluences.Add(InfluenceState);
				}

				ActionState.Score = 0.f;

				Faction.Actions.Add(ActionState);
			}

			return Faction;
		};

	SimulationState.Factions.Add(MakeFaction("Orc", "Red-Tusk Orcs", 15.f, 70.f));
	SimulationState.Factions.Add(MakeFaction("Orc", "Ash-Banner Orcs", 65.f, 20.f));
	SimulationState.Factions.Add(MakeFaction("Human", "Human Survivors", 38.f, 40.f));
	SimulationState.Factions.Add(MakeFaction("Threat", "Smaug", 0.f, 0.f));

	UE_LOG(LogTemp, Warning, TEXT("LivingWorldSim: Initialized %d test factions."), SimulationState.Factions.Num());

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s initialized with ID %s and Type %s"),
			*Faction.FactionName,
			*Faction.FactionId.ToString(),
			*Faction.FactionType.ToString()
		);
	}
}

//Function to run a single daily simulation tick for all factions. 
//This includes evaluating needs, goals, and actions, generating and executing an action plan, applying passive simulation rules, and refreshing renewable resources.
void ULivingWorldSimSubsystem::RunDailySimulationTick()
{
	FDailySimulationOperations Operations;
	Operations.RegenerateSiteResources =
		[this]() { RegenerateSiteResources(); };
	Operations.SyncDerivedStats =
		[this](FFactionInstanceState& Faction)
		{
			SyncDerivedStatsToFactionResources(Faction);
		};
	Operations.AdvanceTraits =
		[this]() { FActorTraits::BeginDay(SimulationState, TraitDefinitions); };
	Operations.RefreshBaseValues =
		[this]() { RunBaseFormulas(FTraitActor()); };
	Operations.RunTraitRules =
		[this]() { FActorTraits::RunRules(SimulationState, TraitDefinitions, TraitRules); };
	Operations.ObserveWorld =
		[this]() { ObserveWorldForAllFactions(); };
	Operations.LogFactionUnitSummary =
		[this](const FFactionInstanceState& Faction)
		{
			LogFactionUnitSummary(Faction);
		};
	Operations.ApplyRules =
		[this](
			FFactionInstanceState& Faction,
			ESimulationRuleTiming Timing
		)
		{
			ApplySimulationRulesForFaction(Faction, Timing);
		};
	Operations.RefreshDailyCapacity =
		[this](FFactionInstanceState& Faction)
		{
			RefreshDailyCapacityResources(Faction);
		};
	Operations.EvaluateWorldRules =
		[this](FFactionInstanceState& Faction)
		{
			EvaluateFactionEvaluationRules(Faction);
		};
	Operations.EvaluatePlanningInputs =
		[this](FFactionInstanceState& Faction)
		{
			UpdateNeedIncomeHistory(Faction);
			EvaluateNeedsForResources(Faction.Needs, Faction.Resources);
			EvaluateGoalsForNeeds(Faction.Goals, Faction.Needs);
			EvaluateActionsForGoals(Faction.Actions, Faction.Goals);
		};
	Operations.LogPrePlanningDiagnostic =
		[this](const FFactionInstanceState& Faction)
		{
			LogPrePlanningThreatDiagnostic(Faction);
		};
	Operations.GeneratePlan =
		[this](const FFactionInstanceState& Faction)
		{
			return GenerateCommittedHorizonActionPlan(Faction);
		};
	Operations.ExecutePlan =
		[this](
			FFactionInstanceState& Faction,
			const FFactionActionPlan& Plan
		)
		{
			ExecuteActionPlan(Faction, Plan);
			RecordConversionDecisions(Faction, Plan);
		};
	Operations.ProgressActions =
		[this](FFactionInstanceState& Faction)
		{
			ProgressActiveActionsForFaction(Faction);
		};
	Operations.LogSiteResourceSummary =
		[this]() { LogSiteResourceSummary(); };
	Operations.LogUnitGroupSummary =
		[this]() { LogUnitGroupSummary(); };

	FDailySimulationLogging Logging;
	Logging.bSimulationSummary = bLogSimulationSummary;
	Logging.bPlanningSummary = bLogPlanningSummary;
	Logging.bWorldStateSummaries = bLogWorldStateSummaries;

	FDailySimulationRunner(SimulationState, Operations, Logging).RunDay();
}

//Function to simulate multiple days in a row, which can be useful for testing and iteration on the system. 
// In a real implementation, you would likely want to have more control over the simulation (e.g. being able to trigger specific events or conditions, having more complex interactions between factions, etc.)
void ULivingWorldSimSubsystem::RunMultipleDailySimulationTicks(int32 NumberOfDays)
{
	for (int32 DayIndex = 0; DayIndex < NumberOfDays; ++DayIndex)
	{
		if (bLogSimulationSummary)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("========== SIMULATING DAY %d =========="),
				DayIndex + 1
			);
		}

		RunDailySimulationTick();
	}
}

//Helper function to refresh renewable capacity resources at the start of each day. This version accounts for reserved resources in active actions to 
// prevent over-refreshing and ensure that the faction cannot exceed its true available capacity when planning and executing actions.
void ULivingWorldSimSubsystem::RefreshDailyCapacityResources(FFactionInstanceState& Faction)
{
	for (FResourceState& ResourceState : Faction.Resources)
	{
		if (DoesResourceHaveDerivedStat(ResourceState.ResourceId))
		{
			continue;
		}

		for (UResourceDefinition* ResourceDef : ResourceDefinitions)
		{
			if (!ResourceDef || ResourceDef->ResourceId != ResourceState.ResourceId)
			{
				continue;
			}

			if (ResourceDef->BehaviorType == EResourceBehaviorType::RenewableCapacity
				&& ResourceDef->bRefreshesEachDay)
			{
				float ReservedAmount = 0.f;

				for (const FActiveFactionAction& ActiveAction : Faction.ActiveActions)
				{
					for (const FResourceState& ReservedResource : ActiveAction.ReservedResources)
					{
						if (ReservedResource.ResourceId == ResourceDef->ResourceId)
						{
							ReservedAmount += ReservedResource.CurrentAmount;
						}
					}
				}

				const float OldAmount = ResourceState.CurrentAmount;

				const float AvailableAmount = FMath::Clamp(
					ResourceDef->DailyRefreshAmount - ReservedAmount,
					ResourceDef->MinValue,
					ResourceDef->MaxValue
				);

				ResourceState.CurrentAmount = AvailableAmount;

				if (bLogResourceDetails)
				{
					UE_LOG(
						LogTemp,
						Warning,
						TEXT("%s refreshed %s: %.1f -> %.1f | Reserved: %.1f"),
						*Faction.FactionName,
						*ResourceDef->ResourceId.ToString(),
						OldAmount,
						ResourceState.CurrentAmount,
						ReservedAmount
					);
				}
			}

		}
	}
}

//Function to evaluate faction evaluation rules, which are a type of rule that calculates derived metrics based on the current state of the world and other factions.
void ULivingWorldSimSubsystem::EvaluateFactionEvaluationRules(
	FFactionInstanceState& Faction
)
{
	if (SimulationState.Knowledge.bEnabled)
	{
		EvaluateBeliefsForFaction(Faction);
		return;
	}

	for (const UEvaluationRuleDefinition* Rule : EvaluationRuleDefinitions)
	{
		if (!Rule)
		{
			continue;
		}

		if (!Rule->OutputResource || !Rule->MetricDefinition)
		{
			continue;
		}

		const FName OutputResourceId = Rule->OutputResource->ResourceId;
		const FName MetricResourceId = Rule->MetricDefinition->ResourceId;

		bool bFoundAnyCandidate = false;
		float AggregatedValue = 0.f;
		int32 CandidateCount = 0;

		if (Rule->AggregationMode == EEvaluationAggregationMode::Min)
		{
			AggregatedValue = TNumericLimits<float>::Max();
		}
		else if (Rule->AggregationMode == EEvaluationAggregationMode::Max)
		{
			AggregatedValue = -TNumericLimits<float>::Max();
		}

		for (const FFactionInstanceState& OtherFaction : SimulationState.Factions)
		{
			if (OtherFaction.FactionId == Faction.FactionId)
			{
				continue;
			}

			const FResourceState* MetricResource =
				FindFactionResource(
					OtherFaction.FactionId,
					MetricResourceId
				);

			if (!MetricResource)
			{
				continue;
			}

			const float CandidateValue = MetricResource->CurrentAmount;

			bFoundAnyCandidate = true;
			++CandidateCount;

			switch (Rule->AggregationMode)
			{
			case EEvaluationAggregationMode::Max:
				AggregatedValue = FMath::Max(
					AggregatedValue,
					CandidateValue
				);
				break;

			case EEvaluationAggregationMode::Min:
				AggregatedValue = FMath::Min(
					AggregatedValue,
					CandidateValue
				);
				break;

			case EEvaluationAggregationMode::Sum:
			case EEvaluationAggregationMode::Average:
				AggregatedValue += CandidateValue;
				break;

			default:
				break;
			}
		}

		if (!bFoundAnyCandidate)
		{
			AggregatedValue = Rule->MinimumOutputValue;
		}
		else if (
			Rule->AggregationMode == EEvaluationAggregationMode::Average &&
			CandidateCount > 0
			)
		{
			AggregatedValue /= static_cast<float>(CandidateCount);
		}

		AggregatedValue = FMath::Max(
			AggregatedValue,
			Rule->MinimumOutputValue
		);

		AggregatedValue *= Rule->EvaluationScalar;

		FResourceState* OutputResource =
			FindFactionResource(
				Faction.FactionId,
				OutputResourceId
			);

		if (!OutputResource)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule '%s' could not write output resource '%s' for faction '%s'."),
				*Rule->RuleId.ToString(),
				*OutputResourceId.ToString(),
				*Faction.FactionName
			);

			continue;
		}

		const float OldAmount = OutputResource->CurrentAmount;
		OutputResource->CurrentAmount = AggregatedValue;

		if (bLogEvaluationDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule | Faction: %s | Rule: %s | Resource: %s | %.1f -> %.1f"),
				*Faction.FactionName,
				*Rule->RuleId.ToString(),
				*OutputResourceId.ToString(),
				OldAmount,
				OutputResource->CurrentAmount
			);
		}
	}
}

//Helper Function to apply simulation rules for a given faction at a given timing. 
void ULivingWorldSimSubsystem::ApplySimulationRulesForFaction(
	FFactionInstanceState& Faction,
	ESimulationRuleTiming Timing
)
{
	for (USimulationRuleDefinition* RuleDef : SimulationRuleDefinitions)
	{
		if (!RuleDef || RuleDef->Timing != Timing)
		{
			continue;
		}

		if (RuleDef->RuleType != ESimulationRuleType::ResourceUpkeep)
		{
			continue;
		}

		if (!RuleDef->DriverResource || !RuleDef->AffectedResource)
		{
			continue;
		}

		float DriverValue = 0.f;

		for (const FResourceState& Resource : Faction.Resources)
		{
			if (Resource.ResourceId == RuleDef->DriverResource->ResourceId)
			{
				DriverValue = Resource.CurrentAmount;
				break;
			}
		}

		float DriverUnits = 0.f;

		if (RuleDef->DriverAmount > 0.f)
		{
			DriverUnits = DriverValue / RuleDef->DriverAmount;
		}

		if (RuleDef->bUseFloor)
		{
			DriverUnits = FMath::FloorToFloat(DriverUnits);
		}

		const float Delta = DriverUnits * RuleDef->AffectedAmountPerDriverUnit;

		if (FMath::IsNearlyZero(Delta))
		{
			continue;
		}

		for (FResourceState& Resource : Faction.Resources)
		{
			if (Resource.ResourceId == RuleDef->AffectedResource->ResourceId)
			{
				const float OldAmount = Resource.CurrentAmount;

				Resource.CurrentAmount = FMath::Clamp(
					Resource.CurrentAmount + Delta,
					RuleDef->AffectedResource->MinValue,
					RuleDef->AffectedResource->MaxValue
				);

				if (bLogResourceDetails)
				{
					UE_LOG(
						LogTemp,
						Warning,
						TEXT("%s applied rule %s: %s %.1f -> %.1f"),
						*Faction.FactionName,
						*RuleDef->RuleId.ToString(),
						*RuleDef->AffectedResource->ResourceId.ToString(),
						OldAmount,
						Resource.CurrentAmount
					);
				}

				break;
			}
		}
	}
}
