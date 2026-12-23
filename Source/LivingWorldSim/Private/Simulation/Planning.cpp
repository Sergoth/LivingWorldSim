#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/HorizonPlanner.h"

namespace LivingWorldPlanning
{
	FPlanningData MakePlanningData(
		const TArray<TObjectPtr<UNeedDefinition>>& NeedDefinitions,
		const TArray<TObjectPtr<UGoalDefinition>>& GoalDefinitions,
		const TArray<TObjectPtr<UActionDefinition>>& ActionDefinitions,
		const TArray<TObjectPtr<UUnitDefinition>>& UnitDefinitions,
		const TArray<TObjectPtr<UStatDefinition>>& StatDefinitions,
		const TArray<TObjectPtr<USimulationRuleDefinition>>& RuleDefinitions,
		const TArray<FWorldUnitGroupState>& UnitGroups,
		bool bLogPlanningDetails,
		bool bLogEvaluationDetails,
		bool bLogResourceDetails
	)
	{
		FPlanningData Data;
		Data.NeedDefinitions = NeedDefinitions;
		Data.GoalDefinitions = GoalDefinitions;
		Data.ActionDefinitions = ActionDefinitions;
		Data.UnitDefinitions = UnitDefinitions;
		Data.StatDefinitions = StatDefinitions;
		Data.SimulationRuleDefinitions = RuleDefinitions;
		Data.UnitGroups = UnitGroups;
		Data.bLogPlanningDetails = bLogPlanningDetails;
		Data.bLogEvaluationDetails = bLogEvaluationDetails;
		Data.bLogResourceDetails = bLogResourceDetails;
		return Data;
	}
}

FHorizonPlannerInput ULivingWorldSimSubsystem::MakeHorizonPlannerInput(
	const FFactionInstanceState& Faction
) const
{
	FHorizonPlannerInput Input;
	Input.Faction = &Faction;
	Input.PlanningData = LivingWorldPlanning::MakePlanningData(
		NeedDefinitions,
		GoalDefinitions,
		ActionDefinitions,
		UnitDefinitions,
		StatDefinitions,
		SimulationRuleDefinitions,
		SimulationState.UnitGroups,
		bLogPlanningDetails,
		bLogEvaluationDetails,
		bLogResourceDetails
	);
	Input.Settings.HorizonTicks = PlanningHorizonTicks;
	Input.Settings.MaxCandidatePlans = HorizonPlannerMaxCandidatePlans;
	Input.Settings.MaxBranchingActions = HorizonPlannerMaxBranchingActions;
	Input.Settings.MaxActionsPerPlan = HorizonPlannerMaxActionsPerPlan;
	Input.Settings.DayDiscountFactor = HorizonPlannerDayDiscountFactor;
	Input.Settings.bEnablePlanCommitment = bEnablePlanCommitment;
	Input.Settings.ReplanNeedChangeThreshold = ReplanNeedChangeThreshold;
	Input.Settings.ReplanScoreScaleChangeThreshold = ReplanScoreScaleChangeThreshold;
	Input.Settings.bLogPlanningSummary = bLogPlanningSummary;

	// With knowledge off finding things out is not even an action, so its duration must not
	// stretch the days plans are compared over.
	if (!SimulationState.Knowledge.bEnabled)
	{
		Input.PlanningData.ActionDefinitions.RemoveAll(
			[](const UActionDefinition* Action) { return FKnowledgeExploration::IsKnowledgeAction(Action); });
	}

	Input.PlanningData.BeliefForecast = MakeBeliefForecast(
		Faction,
		FHorizonPlanner::CalculateEvaluationDays(Input.Settings, Input.PlanningData.ActionDefinitions)
	);
	Input.PlanningData.Exploration = MakeExplorationView(Faction, GetPlannedDaysAhead());

	if (const TArray<FLivingWorldRecordedConversion>* Recorded = ConversionMemory.Find(Faction.FactionId))
	{
		for (const FLivingWorldRecordedConversion& Entry : *Recorded)
		{
			FHorizonConversionMemory Memory;
			Memory.FromUnitTypeId = Entry.FromUnitTypeId;
			Memory.ToUnitTypeId = Entry.ToUnitTypeId;
			Memory.Value = Entry.Value;
			Memory.DaysAgo = FMath::Max(0, SimulationState.SimulatedDayCount - Entry.DecidedOnDay);
			Input.ConversionMemory.Add(Memory);
		}
	}

	return Input;
}

void ULivingWorldSimSubsystem::RecordConversionDecisions(
	const FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan
)
{
	TArray<FLivingWorldRecordedConversion>& Recorded = ConversionMemory.FindOrAdd(Faction.FactionId);

	for (const FPlannedFactionAction& PlannedAction : Plan.Actions)
	{
		const UActionDefinition* ActionDef = nullptr;

		for (const UActionDefinition* Candidate : ActionDefinitions)
		{
			if (Candidate && Candidate->ActionId == PlannedAction.ActionId)
			{
				ActionDef = Candidate;
				break;
			}
		}

		TArray<TPair<FName, FName>> Conversions;
		FHorizonPlanner::GetActionConversions(ActionDef, Conversions);

		for (const TPair<FName, FName>& Conversion : Conversions)
		{
			// Converting back undoes the most recent opposite decision, which
			// is then forgotten; the new decision is remembered in its place.
			for (int32 Index = Recorded.Num() - 1; Index >= 0; --Index)
			{
				if (
					Recorded[Index].FromUnitTypeId == Conversion.Value &&
					Recorded[Index].ToUnitTypeId == Conversion.Key
				)
				{
					Recorded.RemoveAt(Index);
					break;
				}
			}

			FLivingWorldRecordedConversion Entry;
			Entry.FromUnitTypeId = Conversion.Key;
			Entry.ToUnitTypeId = Conversion.Value;
			Entry.Value = PlannedAction.Score + PlannedAction.ReversalCost;
			Entry.DecidedOnDay = SimulationState.SimulatedDayCount;
			Recorded.Add(Entry);
		}
	}

	// Forget decisions once their discounted weight is negligible.
	const float Discount = FMath::Clamp(HorizonPlannerDayDiscountFactor, 0.01f, 1.f);
	const int32 MaxMemoryDays = Discount < 1.f
		? FMath::CeilToInt(FMath::Loge(0.01f) / FMath::Loge(Discount))
		: 60;

	Recorded.RemoveAll(
		[this, MaxMemoryDays](const FLivingWorldRecordedConversion& Entry)
		{
			return SimulationState.SimulatedDayCount - Entry.DecidedOnDay > MaxMemoryDays;
		}
	);
}

FFactionActionPlan ULivingWorldSimSubsystem::GenerateHorizonActionPlan(
	const FFactionInstanceState& Faction
)
{
	return FHorizonPlanner().GeneratePlan(MakeHorizonPlannerInput(Faction));
}

FFactionActionPlan ULivingWorldSimSubsystem::GenerateCommittedHorizonActionPlan(
	const FFactionInstanceState& Faction
)
{
	return FHorizonPlanner().GeneratePlan(
		MakeHorizonPlannerInput(Faction),
		&PlanCommitments.FindOrAdd(Faction.FactionId)
	);
}

void ULivingWorldSimSubsystem::ClearPlanCommitments()
{
	PlanCommitments.Reset();
	ConversionMemory.Reset();
}

const FHorizonPlanCommitment* ULivingWorldSimSubsystem::FindPlanCommitment(
	FName FactionId
) const
{
	return PlanCommitments.Find(FactionId);
}

void ULivingWorldSimSubsystem::SetHorizonPlanCommitmentSettings(
	float InDayDiscountFactor,
	bool bInEnablePlanCommitment,
	float InReplanNeedChangeThreshold,
	float InReplanScoreScaleChangeThreshold
)
{
	HorizonPlannerDayDiscountFactor = FMath::Clamp(InDayDiscountFactor, 0.01f, 1.f);
	bEnablePlanCommitment = bInEnablePlanCommitment;
	ReplanNeedChangeThreshold = FMath::Max(0.f, InReplanNeedChangeThreshold);
	ReplanScoreScaleChangeThreshold = FMath::Max(0.f, InReplanScoreScaleChangeThreshold);
	ClearPlanCommitments();

	if (bLogPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("LivingWorldSim: Horizon Commitment Settings | DayDiscountFactor: %.2f | PlanCommitment: %s | ReplanNeedChangeThreshold: %.2f | ReplanScoreScaleChangeThreshold: %.2f"),
			HorizonPlannerDayDiscountFactor,
			bEnablePlanCommitment ? TEXT("on") : TEXT("off"),
			ReplanNeedChangeThreshold,
			ReplanScoreScaleChangeThreshold
		);
	}
}

//The core planning function which generates a greedy action plan for a faction based on the current state of the faction and the defined actions, needs, and resources.
FFactionActionPlan ULivingWorldSimSubsystem::GenerateGreedyActionPlan(
	const FFactionInstanceState& Faction
)
{
	FFactionActionPlan Plan;

	FPlanningData PlanningData = LivingWorldPlanning::MakePlanningData(
		NeedDefinitions,
		GoalDefinitions,
		ActionDefinitions,
		UnitDefinitions,
		StatDefinitions,
		SimulationRuleDefinitions,
		SimulationState.UnitGroups,
		bLogPlanningDetails,
		bLogEvaluationDetails,
		bLogResourceDetails
	);
	PlanningData.BeliefForecast = MakeBeliefForecast(Faction, PlanningHorizonTicks);
	PlanningData.Exploration = MakeExplorationView(Faction, GetPlannedDaysAhead());
	const FPlanningModel Model(PlanningData);
	FFactionPlanningState PlanningState =
		Model.CreateState(Faction);

	int32 PlannerSafetyCounter = 0;
	const int32 MaxPlannerSafetyIterations = 100;

	while (PlannerSafetyCounter < MaxPlannerSafetyIterations)
	{
		++PlannerSafetyCounter;
		Model.EvaluateInputs(PlanningState);

		const float CurrentStateUtility =
			Model.EvaluateUtility(PlanningState);

		const float BaselineHorizonUtility =
			Model.EvaluateHorizonUtility(
				PlanningState,
				PlanningHorizonTicks
			);

		const UActionDefinition* BestActionDef = nullptr;
		FKnowledgeJob BestJob;
		float BestFinalScore = -FLT_MAX;
		float BestImmediateActionScore = 0.f;
		float BestOutcomeDelta = 0.f;
		float BestHorizonUtility = 0.f;
		float BestHorizonDelta = 0.f;

		for (const FFactionActionState& ActionState : PlanningState.Actions)
		{
			if (ActionState.Score <= 0.f)
			{
				continue;
			}

			const UActionDefinition* ActionDef =
				Model.FindActionDefinition(ActionState.ActionId);

			if (!ActionDef)
			{
				continue;
			}

			if (!Model.MeetsUnitRequirements(PlanningState, ActionDef))
			{
				continue;
			}

			if (ActionState.Score < ActionDef->MinimumPlanScore)
			{
				continue;
			}

			if (!Model.CanAffordAction(ActionDef, PlanningState.Resources))
			{
				continue;
			}

			FKnowledgeJob Job;

			if (!Model.ChooseKnowledgeJob(PlanningState, ActionDef, Job))
			{
				continue;
			}

			FFactionPlanningState CandidatePlanningState = PlanningState;

			Model.ApplyAction(
				CandidatePlanningState,
				ActionDef,
				Job
			);

			Model.EvaluateInputs(CandidatePlanningState);

			const float CandidateStateUtility =
				Model.EvaluateUtility(CandidatePlanningState);

			const float OutcomeDelta =
				CandidateStateUtility - CurrentStateUtility;

			// The immediate action score still represents "why this action matters",
			// while OutcomeDelta applies opportunity cost from the resulting state.
			FFactionPlanningState HorizonState = PlanningState;

			Model.ApplyAction(
				HorizonState,
				ActionDef,
				Job
			);

			const float CandidateHorizonUtility =
				Model.EvaluateHorizonUtility(
					HorizonState,
					PlanningHorizonTicks
				);

			const float HorizonDelta =
				CandidateHorizonUtility - BaselineHorizonUtility;

			const float FinalCandidateScore =
				ActionState.Score + HorizonDelta;
			

			// For better multi-tick planning, we could also simulate a few ticks of horizon after applying the action to see how it sets up future states.
			const float HorizonUtility =
				Model.EvaluateHorizonUtility(
					HorizonState,
					PlanningHorizonTicks
				);
			

			//Debug logging comparing greedy score to outcome delta and horizon utility to help understand planner decisions.
			if (bLogPlanningDetails)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Candidate | %s | Immediate: %.1f | OutcomeDelta: %.1f | HorizonUtility: %.1f | HorizonDelta: %.1f | Final: %.1f"),
					*ActionDef->ActionId.ToString(),
					ActionState.Score,
					OutcomeDelta,
					CandidateHorizonUtility,
					HorizonDelta,
					FinalCandidateScore
				);
			}

			if (FinalCandidateScore > BestFinalScore)
			{
				BestFinalScore = FinalCandidateScore;
				BestImmediateActionScore = ActionState.Score;
				BestOutcomeDelta = OutcomeDelta;
				BestActionDef = ActionDef;
				BestJob = Job;
				BestHorizonUtility = CandidateHorizonUtility;
				BestHorizonDelta = HorizonDelta;
			}
		}

		if (!BestActionDef)
		{
			break;
		}

		if (BestFinalScore <= 0.f)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s planner stopped: no beneficial actions remain. Best score %.1f"),
				*Faction.FactionName,
				BestFinalScore
			);

			break;
		}

		FPlannedFactionAction PlannedAction;
		PlannedAction.ActionId = BestActionDef->ActionId;
		PlannedAction.Score = BestFinalScore;
		PlannedAction.KnowledgeJob = BestJob;

		Plan.Actions.Add(PlannedAction);
		Plan.PlanScore += BestFinalScore;

		if (bLogPlanningDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Planning outcome score | Faction: %s | Action: %s | Immediate: %.1f | OutcomeDelta: %.1f | HorizonUtility: %.1f | HorizonDelta: %.1f | Final: %.1f"),
				*Faction.FactionName,
				*BestActionDef->ActionId.ToString(),
				BestImmediateActionScore,
				BestOutcomeDelta,
				BestHorizonUtility,
				BestHorizonDelta,
				BestFinalScore
			);
		}

		Model.ApplyAction(
			PlanningState,
			BestActionDef,
			BestJob
		);
	}

	if (bLogPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s generated plan with %d actions. Plan Score: %.1f"),
			*Faction.FactionName,
			Plan.Actions.Num(),
			Plan.PlanScore
		);

		for (const FPlannedFactionAction& PlannedAction : Plan.Actions)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Planned Action: %s | Score: %.1f"),
				*PlannedAction.ActionId.ToString(),
				PlannedAction.Score
			);
		}
	}

	return Plan;
}
