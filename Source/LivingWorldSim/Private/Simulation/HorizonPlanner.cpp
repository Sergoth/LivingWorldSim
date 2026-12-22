#include "Simulation/HorizonPlanner.h"

namespace LivingWorldHorizonPlanner
{
	using FConversionKey = TPair<FName, FName>;

	struct FPlannedConversion
	{
		FConversionKey Key;

		/** Value credited to the deciding action. */
		float Value = 0.f;

		/** Plan day it was decided on; negative for days before planning. */
		int32 Day = 0;

		/** Value is filled in once the node that adds it has been scored. */
		bool bPendingValue = false;

		/** Already undone by a later conversion in this schedule. */
		bool bUndone = false;
	};

	/** One action of a node's greedy continuation. */
	struct FRolloutStep
	{
		FName ActionId = NAME_None;
		int32 DayIndex = 0;
		float Score = 0.f;
		float ReversalCost = 0.f;
		FKnowledgeJob Job;
	};

	/** An action that could be started, with what it would find out. */
	struct FCandidateAction
	{
		const UActionDefinition* ActionDef = nullptr;
		FKnowledgeJob Job;
	};

	static FString DescribeAction(const FName ActionId, const FKnowledgeJob& Job)
	{
		if (!Job.IsSet())
		{
			return ActionId.ToString();
		}

		return Job.SeeksSomebody()
			? FString::Printf(TEXT("%s (%s at %s)"), *ActionId.ToString(),
				Job.SubjectId.IsNone() ? TEXT("whoever is") : *Job.SubjectId.ToString(), *Job.SiteId.ToString())
			: FString::Printf(TEXT("%s (%s)"), *ActionId.ToString(), *Job.SiteId.ToString());
	}

	/**
	 * One partial schedule in the search. Every node is also a complete
	 * candidate plan: its schedule followed by its greedy continuation (or by
	 * nothing, when the continuation is disabled).
	 */
	struct FSearchNode
	{
		/** Planning state at the current point of DayIndex (actions so far applied). */
		FFactionPlanningState State;

		/** Day the next action would be started on (0 = today). */
		int32 DayIndex = 0;

		/** Actions already started on DayIndex. */
		int32 ActionsOnDay = 0;

		/** Total actions in the schedule. */
		int32 TotalActions = 0;

		/** Utility recorded at the start of each day already advanced past. */
		TArray<float> CompletedDayUtilities;

		/** Deficit exposure of each day already advanced past, parallel to CompletedDayUtilities. */
		TArray<float> CompletedDayExposures;

		/**
		 * Unit conversions the faction has decided: remembered ones from earlier
		 * days (negative Day) and those in this schedule.
		 */
		TArray<FPlannedConversion> Conversions;

		/** Total cost of the conversion reversals in this schedule. */
		float ReversalPenalty = 0.f;

		/** Action scores in the projected end-of-window state, used to keep later-needed actions alive. */
		TMap<FName, float> ProjectedActionScores;

		int32 ParentIndex = INDEX_NONE;

		/** Action started to reach this node, or NAME_None when the node advanced a day. */
		FName ActionId = NAME_None;

		/** Day the ActionId was started on. */
		int32 ActionDayIndex = INDEX_NONE;

		/** What the ActionId is to find out. */
		FKnowledgeJob Job;

		float Score = -FLT_MAX;

		/** Score of the schedule followed by nothing else. */
		float IdleScore = -FLT_MAX;

		/** Greedy continuation the score assumes (see bContinueWithGreedyRollout). */
		TArray<FRolloutStep> Rollout;
	};

	static FString DescribeResources(const FFactionPlanningState& State)
	{
		TArray<FString> Parts;

		for (const FResourceState& Resource : State.Resources)
		{
			Parts.Add(FString::Printf(
				TEXT("%s: %.1f"),
				*Resource.ResourceId.ToString(),
				Resource.CurrentAmount
			));
		}

		Parts.Sort();
		return Parts.IsEmpty() ? FString(TEXT("none")) : FString::Join(Parts, TEXT(", "));
	}

	static FString DescribeNeeds(const FFactionPlanningState& State)
	{
		TArray<FString> Parts;

		for (const FFactionNeedState& Need : State.Needs)
		{
			Parts.Add(FString::Printf(
				TEXT("%s=%.1f (exposure %.1f)"),
				*Need.NeedId.ToString(),
				Need.Value,
				Need.DeficitExposure
			));
		}

		return Parts.IsEmpty() ? FString(TEXT("none")) : FString::Join(Parts, TEXT(", "));
	}

	static FString DescribeUnits(const FFactionPlanningState& State)
	{
		TMap<FName, float> UnitCountsByType;

		for (const FWorldUnitGroupState& Group : State.UnitGroups)
		{
			UnitCountsByType.FindOrAdd(Group.UnitTypeId) += Group.Count;
		}

		TArray<FString> Parts;

		for (const TPair<FName, float>& Entry : UnitCountsByType)
		{
			if (Entry.Value > KINDA_SMALL_NUMBER)
			{
				Parts.Add(FString::Printf(
					TEXT("%s: %.1f"),
					*Entry.Key.ToString(),
					Entry.Value
				));
			}
		}

		Parts.Sort();
		return Parts.IsEmpty() ? FString(TEXT("none")) : FString::Join(Parts, TEXT(", "));
	}

	/**
	 * Identity of a search node. Two schedules that reach the same state on the
	 * same day (for example the same actions started in a different order)
	 * have the same future, so only the first one found is expanded.
	 */
	static FString MakeSignature(const FSearchNode& Node, const FPlanningData& Data)
	{
		TArray<FString> Parts;

		for (const FResourceState& Resource : Node.State.Resources)
		{
			Parts.Add(FString::Printf(
				TEXT("R|%s|%.3f"),
				*Resource.ResourceId.ToString(),
				Resource.CurrentAmount
			));
		}

		for (const FResourceState& Reserved : Node.State.ReservedResources)
		{
			Parts.Add(FString::Printf(
				TEXT("X|%s|%.3f"),
				*Reserved.ResourceId.ToString(),
				Reserved.CurrentAmount
			));
		}

		for (const FWorldUnitGroupState& Group : Node.State.UnitGroups)
		{
			if (Group.Count > KINDA_SMALL_NUMBER)
			{
				Parts.Add(FString::Printf(
					TEXT("U|%s|%s|%.3f"),
					*Group.UnitTypeId.ToString(),
					*Group.CurrentSiteId.ToString(),
					Group.Count
				));
			}
		}

		for (const FActiveFactionAction& Active : Node.State.ActiveActions)
		{
			FString ActivePart = FString::Printf(
				TEXT("A|%s|%d"),
				*Active.ActionId.ToString(),
				Active.RemainingDays
			);

			for (const FAssignedUnitAmount& Assigned : Active.AssignedUnits)
			{
				ActivePart += FString::Printf(
					TEXT("|%s>%s:%.3f"),
					*Assigned.UnitTypeId.ToString(),
					*Assigned.ConversionTargetUnitTypeId.ToString(),
					Assigned.Count
				);
			}

			// Finding out something else is another future, even at the same total.
			if (Active.KnowledgeJob.IsSet())
			{
				ActivePart += TEXT("|@") + Active.KnowledgeJob.SiteId.ToString() +
					TEXT("|") + Active.KnowledgeJob.SubjectId.ToString();
			}

			Parts.Add(ActivePart);
		}

		for (const FProjectedSurvey& Survey : Node.State.KnowledgeProgress.Surveys)
		{
			Parts.Add(FString::Printf(TEXT("S|%d|%d"), Survey.FrontierIndex, Survey.AddedEffort));
		}

		for (const FProjectedReading& Reading : Node.State.KnowledgeProgress.Readings)
		{
			Parts.Add(FString::Printf(TEXT("I|%d|%d|%d|%.6f"),
				Reading.TargetIndex, Reading.AddedEffort, Reading.ReportDay, Reading.Reliability));
		}

		// Equal stores can have come about differently, and whether income counts as
		// stable tomorrow depends on how. Only needs that ask for it are listed, so
		// that nothing else keeps equal futures apart.
		for (const FFactionNeedState& Need : Node.State.Needs)
		{
			const TObjectPtr<UNeedDefinition>* Definition = Data.NeedDefinitions.FindByPredicate(
				[&Need](const UNeedDefinition* Candidate) { return Candidate && Candidate->NeedId == Need.NeedId; });

			if (!Definition || !(*Definition)->bDiminishSurplusWhenIncomeStable)
			{
				continue;
			}

			FString NeedPart = FString::Printf(
				TEXT("H|%s|%d"), *Need.NeedId.ToString(), Need.bTrackedIncomeStable ? 1 : 0);

			for (const float Amount : Need.TrackedAmountHistory)
			{
				NeedPart += FString::Printf(TEXT("|%.3f"), Amount);
			}

			Parts.Add(NeedPart);
		}

		for (const FPlannedConversion& Conversion : Node.Conversions)
		{
			Parts.Add(FString::Printf(
				TEXT("C|%s>%s|%d|%d"),
				*Conversion.Key.Key.ToString(),
				*Conversion.Key.Value.ToString(),
				Conversion.Day,
				Conversion.bUndone ? 1 : 0
			));
		}

		Parts.Sort();

		return FString::Printf(
			TEXT("D%d|N%d|%s"),
			Node.DayIndex,
			Node.ActionsOnDay,
			*FString::Join(Parts, TEXT(";"))
		);
	}

	/**
	 * Relative drift of the actual need values from the values a plan forecast:
	 * sum(|actual - expected|) / sum(|expected|), with the denominator floored
	 * at 1 so near-zero forecasts do not divide by zero.
	 */
	static float MeasureNeedChange(
		const TArray<FFactionNeedState>& Actual,
		const TArray<FFactionNeedState>& Expected
	)
	{
		TMap<FName, float> ExpectedById;
		float ExpectedMagnitude = 0.f;

		for (const FFactionNeedState& Need : Expected)
		{
			ExpectedById.FindOrAdd(Need.NeedId) += Need.Value;
			ExpectedMagnitude += FMath::Abs(Need.Value);
		}

		float Difference = 0.f;
		TSet<FName> SeenIds;

		for (const FFactionNeedState& Need : Actual)
		{
			SeenIds.Add(Need.NeedId);
			Difference += FMath::Abs(Need.Value - ExpectedById.FindRef(Need.NeedId));
		}

		for (const TPair<FName, float>& Entry : ExpectedById)
		{
			if (!SeenIds.Contains(Entry.Key))
			{
				Difference += FMath::Abs(Entry.Value);
			}
		}

		return Difference / FMath::Max(ExpectedMagnitude, 1.f);
	}

	/** The first knowledge need, by name, that now counts for more or less than when the plan was made. */
	static FString FindScoreScaleChange(
		const TArray<FFactionNeedState>& Actual,
		const TArray<FFactionNeedState>& Expected,
		const FPlanningData& Data,
		const float Threshold
	)
	{
		FString Change;
		FString ChangedId;

		for (const FExplorationNeed& Known : Data.Exploration.Needs)
		{
			auto IsKnown = [&Known](const FFactionNeedState& Candidate) { return Candidate.NeedId == Known.NeedId; };
			const FFactionNeedState* Now = Actual.FindByPredicate(IsKnown);
			const FFactionNeedState* Then = Expected.FindByPredicate(IsKnown);

			// Exactly the threshold is not above it, whatever the rounding.
			if (!Now || !Then || FMath::Abs(Now->ScoreScaleMultiplier - Then->ScoreScaleMultiplier) <=
				Threshold * FMath::Abs(Then->ScoreScaleMultiplier) + 1.e-5f)
			{
				continue;
			}

			const FString NeedId = Known.NeedId.ToString();
			if (Change.IsEmpty() || NeedId < ChangedId)
			{
				ChangedId = NeedId;
				Change = FString::Printf(
					TEXT("need %s now counts x%.2f instead of x%.2f, because the faction's curiosity changed"),
					*NeedId, Now->ScoreScaleMultiplier, Then->ScoreScaleMultiplier);
			}
		}

		return Change;
	}

	/**
	 * The one need that what the faction found out has changed most, against the plan's
	 * forecast, or empty when none changed by more than Threshold of its own scale.
	 *
	 * Measured alone, because in the total one important surprise can disappear behind
	 * large needs it has nothing to do with. Only needs that read a conclusion or a
	 * coverage are checked: others change by the faction's own doing. What was expected
	 * already includes the aging of reports and the work under way, so neither counts.
	 */
	static FString FindSurprise(
		const TArray<FFactionNeedState>& Actual,
		const TArray<FFactionNeedState>& Expected,
		const FPlanningData& Data,
		const float Threshold
	)
	{
		TSet<FName> Informed;

		if (!Data.BeliefForecast.IsEmpty())
		{
			Data.BeliefForecast[0].AmountByResource.GetKeys(Informed);
		}

		for (const FExplorationNeed& Need : Data.Exploration.Needs)
		{
			Informed.Add(Need.KnownResourceId);
			Informed.Add(Need.ReachableResourceId);
		}

		if (Informed.IsEmpty())
		{
			return FString();
		}

		auto Reads = [&Informed](const UResourceDefinition* Resource)
		{
			return Resource && Informed.Contains(Resource->ResourceId);
		};

		FString Surprise;
		FString SurpriseId;
		float Largest = 0.f;

		for (const FFactionNeedState& Need : Actual)
		{
			const TObjectPtr<UNeedDefinition>* Definition = Data.NeedDefinitions.FindByPredicate(
				[&Need](const UNeedDefinition* Candidate) { return Candidate && Candidate->NeedId == Need.NeedId; });
			const FFactionNeedState* Forecast = Expected.FindByPredicate(
				[&Need](const FFactionNeedState& Candidate) { return Candidate.NeedId == Need.NeedId; });

			if (!Definition || !Forecast ||
				(!Reads((*Definition)->TrackedResource) && !Reads((*Definition)->BaselineResource)))
			{
				continue;
			}

			const float Scale = FMath::Max(1.f, (*Definition)->NeedScoreScale * Need.ScoreScaleMultiplier);
			const float Change = FMath::Abs(Need.Value - Forecast->Value) / Scale;
			const FString NeedId = Need.NeedId.ToString();

			// Exactly the threshold is not above it, whatever the rounding.
			if (
				Change <= Threshold + 1.e-5f || Change < Largest ||
				(Change == Largest && SurpriseId < NeedId)
			)
			{
				continue;
			}

			Largest = Change;
			SurpriseId = NeedId;
			Surprise = FString::Printf(
				TEXT("need %s is %.2f instead of the expected %.2f, a change of %.0f%% of its scale (threshold %.0f%%)"),
				*NeedId, Need.Value, Forecast->Value, Change * 100.f, Threshold * 100.f);
		}

		return Surprise;
	}
}

int32 FHorizonPlanner::CalculateEvaluationDays(
	const FHorizonPlannerSettings& Settings,
	TConstArrayView<TObjectPtr<UActionDefinition>> ActionDefinitions
)
{
	const int32 DecisionDays = FMath::Max(1, Settings.HorizonTicks);

	if (!Settings.bExtendEvaluationToActionCompletion)
	{
		return DecisionDays;
	}

	int32 LongestDuration = 0;

	for (const UActionDefinition* ActionDef : ActionDefinitions)
	{
		if (ActionDef)
		{
			LongestDuration = FMath::Max(LongestDuration, ActionDef->DurationDays);
		}
	}

	return FMath::Max(DecisionDays, DecisionDays - 1 + LongestDuration);
}

void FHorizonPlanner::GetActionConversions(
	const UActionDefinition* ActionDef,
	TArray<TPair<FName, FName>>& OutConversions
)
{
	if (!ActionDef)
	{
		return;
	}

	for (const FUnitConversionAmount& Conversion : ActionDef->UnitConversions)
	{
		if (!Conversion.FromUnit || !Conversion.ToUnit || Conversion.Count <= 0.f)
		{
			continue;
		}

		const TPair<FName, FName> Key(
			Conversion.FromUnit->UnitTypeId,
			Conversion.ToUnit->UnitTypeId
		);

		if (Key.Key != Key.Value)
		{
			OutConversions.AddUnique(Key);
		}
	}
}

FFactionActionPlan FHorizonPlanner::GeneratePlan(
	const FHorizonPlannerInput& Input,
	FHorizonPlanCommitment* Commitment
) const
{
	using namespace LivingWorldHorizonPlanner;

	if (!Input.Faction)
	{
		return FFactionActionPlan();
	}

	const FFactionInstanceState& Faction = *Input.Faction;
	const FPlanningModel Model(Input.PlanningData);
	const bool bLogDetails = Input.PlanningData.bLogPlanningDetails;

	const int32 DecisionDays = FMath::Max(1, Input.Settings.HorizonTicks);
	const int32 MaxCandidatePlans =
		FMath::Max(1, Input.Settings.MaxCandidatePlans);
	const int32 MaxBranchingActions =
		FMath::Max(1, Input.Settings.MaxBranchingActions);
	const int32 MaxActionsPerDay =
		FMath::Max(1, Input.Settings.MaxActionsPerPlan);
	const float DayDiscountFactor =
		FMath::Clamp(Input.Settings.DayDiscountFactor, KINDA_SMALL_NUMBER, 1.f);
	const bool bUseCommitment =
		Commitment != nullptr && Input.Settings.bEnablePlanCommitment;

	// Every candidate plan is scored over the same window. The window covers the
	// decision days and, optionally, long enough for an action started on the
	// last decision day to complete, so a multi-day action is judged by what it
	// delivers rather than by the day the horizon happens to end on.
	const int32 EvaluationTicks = CalculateEvaluationDays(
		Input.Settings,
		Input.PlanningData.ActionDefinitions
	);

	TArray<FSearchNode> Nodes;
	Nodes.Reserve(MaxCandidatePlans);

	{
		FSearchNode Root;
		Root.State = Model.CreateState(Faction);
		Model.EvaluateInputs(Root.State);

		if (Input.Settings.bPenalizeConversionReversal)
		{
			// The faction remembers the conversions it decided on earlier days,
			// and what it judged each one to be worth at the time.
			for (const FHorizonConversionMemory& Memory : Input.ConversionMemory)
			{
				FPlannedConversion Conversion;
				Conversion.Key = FConversionKey(Memory.FromUnitTypeId, Memory.ToUnitTypeId);
				Conversion.Value = Memory.Value;
				Conversion.Day = -FMath::Max(0, Memory.DaysAgo);
				Root.Conversions.Add(Conversion);
			}
		}

		Nodes.Add(MoveTemp(Root));
	}

	// Plan commitment. If the faction already holds a plan, keep following it
	// unless it has run out, today's committed actions can no longer be
	// started, or the world has drifted meaningfully from what the plan
	// expected. Following a plan skips the search entirely.
	if (bUseCommitment)
	{
		Commitment->bLastCallFollowedCommitment = false;
		Commitment->LastNeedChange = 0.f;
		FString ReplanReason;

		if (!Commitment->HasRemainingDays())
		{
			ReplanReason = Commitment->Days.IsEmpty()
				? TEXT("no committed plan")
				: TEXT("committed plan completed");
		}
		else
		{
			const FHorizonPlanCommitmentDay& Day =
				Commitment->Days[Commitment->NextDayIndex];
			const float NeedChange =
				MeasureNeedChange(Nodes[0].State.Needs, Day.ExpectedNeeds);
			Commitment->LastNeedChange = NeedChange;

			// First, because it is the cause. A drift of the need's value would follow from it.
			if (const FString ScaleChange = FindScoreScaleChange(Nodes[0].State.Needs, Day.ExpectedNeeds,
				Input.PlanningData, Input.Settings.ReplanScoreScaleChangeThreshold);
				!ScaleChange.IsEmpty())
			{
				ReplanReason = ScaleChange;
			}
			else if (NeedChange > Input.Settings.ReplanNeedChangeThreshold)
			{
				ReplanReason = FString::Printf(
					TEXT("needs drifted %.0f%% from the plan's forecast (threshold %.0f%%)"),
					NeedChange * 100.f,
					Input.Settings.ReplanNeedChangeThreshold * 100.f
				);
			}
			else if (const FString Surprise = FindSurprise(
				Nodes[0].State.Needs, Day.ExpectedNeeds, Input.PlanningData, Input.Settings.ReplanNeedChangeThreshold);
				!Surprise.IsEmpty())
			{
				ReplanReason = Surprise;
			}
			else
			{
				FFactionPlanningState FeasibilityState = Nodes[0].State;

				for (int32 ActionIndex = 0; ActionIndex < Day.ActionIds.Num(); ++ActionIndex)
				{
					const FName ActionId = Day.ActionIds[ActionIndex];
					const FKnowledgeJob Job = Day.KnowledgeJobs.IsValidIndex(ActionIndex)
						? Day.KnowledgeJobs[ActionIndex]
						: FKnowledgeJob();
					const UActionDefinition* ActionDef =
						Model.FindActionDefinition(ActionId);
					FFactionPlanningState AssignmentTestState = FeasibilityState;
					TArray<FAssignedUnitAmount> AssignedUnits;

					if (
						!ActionDef ||
						!Model.MeetsUnitRequirements(FeasibilityState, ActionDef) ||
						!Model.CanApplyUnitConversions(FeasibilityState, ActionDef) ||
						!Model.AssignUnits(AssignmentTestState, ActionDef, AssignedUnits) ||
						!Model.CanAffordAction(ActionDef, FeasibilityState.Resources)
					)
					{
						ReplanReason = FString::Printf(
							TEXT("committed action %s is no longer feasible"),
							*ActionId.ToString()
						);
						break;
					}

					FString JobProblem;

					if (!Model.IsKnowledgeJobUseful(FeasibilityState, ActionDef, Job, JobProblem))
					{
						ReplanReason = FString::Printf(
							TEXT("committed action %s: %s"), *ActionId.ToString(), *JobProblem);
						break;
					}

					Model.ApplyAction(FeasibilityState, ActionDef, Job);
					Model.EvaluateInputs(FeasibilityState);
				}
			}
		}

		if (ReplanReason.IsEmpty())
		{
			const FHorizonPlanCommitmentDay& Day =
				Commitment->Days[Commitment->NextDayIndex];
			FFactionActionPlan CommittedPlan;
			CommittedPlan.PlanScore = Commitment->PlanScore;

			for (int32 ActionIndex = 0; ActionIndex < Day.ActionIds.Num(); ++ActionIndex)
			{
				FPlannedFactionAction PlannedAction;
				PlannedAction.ActionId = Day.ActionIds[ActionIndex];
				PlannedAction.Score = Day.ActionScores.IsValidIndex(ActionIndex)
					? Day.ActionScores[ActionIndex]
					: 0.f;
				PlannedAction.ReversalCost =
					Day.ActionReversalCosts.IsValidIndex(ActionIndex)
						? Day.ActionReversalCosts[ActionIndex]
						: 0.f;

				if (Day.KnowledgeJobs.IsValidIndex(ActionIndex))
				{
					PlannedAction.KnowledgeJob = Day.KnowledgeJobs[ActionIndex];
				}

				CommittedPlan.Actions.Add(PlannedAction);
			}

			if (Input.Settings.bLogPlanningSummary)
			{
				TArray<FString> ActionNames;

				for (const FPlannedFactionAction& Planned : CommittedPlan.Actions)
				{
					ActionNames.Add(DescribeAction(Planned.ActionId, Planned.KnowledgeJob));
				}

				UE_LOG(
					LogTemp,
					Warning,
					TEXT("%s follows committed plan (day %d of %d, need drift %.0f%%): %s"),
					*Faction.FactionName,
					Commitment->NextDayIndex + 1,
					Commitment->Days.Num(),
					Commitment->LastNeedChange * 100.f,
					ActionNames.IsEmpty()
						? TEXT("no actions")
						: *FString::Join(ActionNames, TEXT(", "))
				);
			}

			++Commitment->NextDayIndex;
			Commitment->bLastCallFollowedCommitment = true;
			Commitment->LastReplanReason.Reset();
			return CommittedPlan;
		}

		Commitment->LastReplanReason = ReplanReason;

		if (Input.Settings.bLogPlanningSummary)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s replans: %s"),
				*Faction.FactionName,
				*ReplanReason
			);
		}
	}

	const float InitialUtility = Model.EvaluateUtility(Nodes[0].State);

	// Scores a node as the plan "this schedule, then nothing else". Because that
	// plan is always executable, the score is an achievable value for the node.
	//
	// Days are time-discounted: the Nth evaluated day is weighted
	// DayDiscountFactor^(N-1) in the average, and the end-of-window utility is
	// weighted by the last day's discount. Near-term outcomes therefore count
	// more than distant, less certain ones, which keeps long horizons sensible.
	//
	// Each evaluated day also costs the plan its deficit exposure (the price of
	// spending that day short on a need), discounted the same way and added up
	// rather than averaged, so a shortfall costs more the longer it lasts.
	auto ScoreIdle =
		[&Model, InitialUtility, EvaluationTicks, DayDiscountFactor](FSearchNode& Node)
		{
			TArray<float> Utilities = Node.CompletedDayUtilities;
			TArray<float> Exposures = Node.CompletedDayExposures;
			FFactionPlanningState ForecastState = Node.State;

			while (Utilities.Num() < EvaluationTicks)
			{
				Model.AdvanceForecastOneTick(ForecastState);
				Utilities.Add(Model.EvaluateUtility(ForecastState));
				Exposures.Add(Model.EvaluateDeficitExposure(ForecastState));
			}

			float WeightedUtilityTotal = 0.f;
			float WeightTotal = 0.f;
			float DayWeight = 1.f;
			float FinalWeight = 1.f;
			float DiscountedExposure = 0.f;

			for (int32 Day = 0; Day < Utilities.Num(); ++Day)
			{
				const float Utility = Utilities[Day];
				DiscountedExposure +=
					(Exposures.IsValidIndex(Day) ? Exposures[Day] : 0.f) * DayWeight;
				WeightedUtilityTotal += Utility * DayWeight;
				WeightTotal += DayWeight;
				FinalWeight = DayWeight;
				DayWeight *= DayDiscountFactor;
			}

			const float FinalUtility = Utilities.Num() > 0
				? Utilities.Last()
				: Model.EvaluateUtility(Node.State);
			const float AverageUtility = WeightTotal > 0.f
				? WeightedUtilityTotal / WeightTotal
				: FinalUtility;

			Node.ProjectedActionScores.Reset();

			for (const FFactionActionState& ActionState : ForecastState.Actions)
			{
				Node.ProjectedActionScores.Add(ActionState.ActionId, ActionState.Score);
			}

			Node.Score = ((FinalUtility - InitialUtility) * FinalWeight) +
				((AverageUtility - InitialUtility) * 0.25f) -
				DiscountedExposure -
				Node.ReversalPenalty;
		};

	// Rejections are logged for the search itself, not for its continuations.
	bool bSuppressRejectionLog = false;

	auto LogRejection =
		[bLogDetails, &bSuppressRejectionLog](const FName& ActionId, const FString& Reason)
		{
			if (bLogDetails && !bSuppressRejectionLog)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Rejected horizon candidate | %s | Reason: %s"),
					*ActionId.ToString(),
					*Reason
				);
			}
		};

	// Motivation at planning time. An action the faction wanted when planning
	// started stays a candidate on every day of the horizon; otherwise doing it
	// today would make it ineligible tomorrow and the search would prefer
	// smaller actions today just to keep the larger one available later.
	TMap<FName, float> PlanningStartActionScores;

	for (const FFactionActionState& ActionState : Nodes[0].State.Actions)
	{
		PlanningStartActionScores.Add(ActionState.ActionId, ActionState.Score);
	}

	auto CollectCandidateActions =
		[&Model, &Input, &LogRejection, &PlanningStartActionScores, MaxBranchingActions](
			const FSearchNode& Node
		)
		{
			const FFactionPlanningState& PlanningState = Node.State;
			TArray<FCandidateAction> CandidateActions;
			TMap<FName, float> CandidateScores;

			for (const FFactionActionState& ActionState : PlanningState.Actions)
			{
				// Score candidates against both the present and the end of the
				// evaluation window. Otherwise an action that only matters later
				// (replenishing something about to run out) is pruned because the
				// need it serves looks satisfied today.
				const float CandidateScore = FMath::Max3(
					ActionState.Score,
					Node.ProjectedActionScores.FindRef(ActionState.ActionId),
					PlanningStartActionScores.FindRef(ActionState.ActionId)
				);

				if (CandidateScore <= 0.f)
				{
					LogRejection(
						ActionState.ActionId,
						FString::Printf(TEXT("non-positive action score %.1f"), CandidateScore)
					);
					continue;
				}

				const UActionDefinition* ActionDef =
					Model.FindActionDefinition(ActionState.ActionId);

				if (!ActionDef)
				{
					LogRejection(ActionState.ActionId, TEXT("missing action definition"));
					continue;
				}

				if (CandidateScore < ActionDef->MinimumPlanScore)
				{
					LogRejection(
						ActionDef->ActionId,
						FString::Printf(
							TEXT("action score %.1f below minimum %.1f"),
							CandidateScore,
							ActionDef->MinimumPlanScore
						)
					);
					continue;
				}

				if (!Model.MeetsUnitRequirements(PlanningState, ActionDef))
				{
					LogRejection(ActionDef->ActionId, TEXT("missing required unit tags"));
					continue;
				}

				if (!Model.CanApplyUnitConversions(PlanningState, ActionDef))
				{
					LogRejection(ActionDef->ActionId, TEXT("insufficient source units for conversion"));
					continue;
				}

				FFactionPlanningState AssignmentTestState = PlanningState;
				TArray<FAssignedUnitAmount> AssignedUnits;

				if (!Model.AssignUnits(AssignmentTestState, ActionDef, AssignedUnits))
				{
					LogRejection(ActionDef->ActionId, TEXT("insufficient assignable unit stat contribution"));
					continue;
				}

				if (!Model.CanAffordAction(ActionDef, PlanningState.Resources))
				{
					LogRejection(ActionDef->ActionId, TEXT("unaffordable resource cost or reservation"));
					continue;
				}

				FKnowledgeJob Job;

				// Before the list is cut to size, so that an action with nothing
				// to find does not take the place of something useful.
				if (!Model.ChooseKnowledgeJob(PlanningState, ActionDef, Job))
				{
					LogRejection(ActionDef->ActionId, TEXT("nothing known that is worth looking at"));
					continue;
				}

				CandidateScores.Add(ActionDef->ActionId, CandidateScore);
				CandidateActions.Add({ ActionDef, MoveTemp(Job) });
			}

			CandidateActions.Sort(
				[&CandidateScores](
					const FCandidateAction& Left,
					const FCandidateAction& Right
				)
				{
					const float LeftScore = CandidateScores.FindRef(Left.ActionDef->ActionId);
					const float RightScore = CandidateScores.FindRef(Right.ActionDef->ActionId);

					if (!FMath::IsNearlyEqual(LeftScore, RightScore))
					{
						return LeftScore > RightScore;
					}

					return Left.ActionDef->ActionId.ToString() < Right.ActionDef->ActionId.ToString();
				}
			);

			if (CandidateActions.Num() > MaxBranchingActions)
			{
				CandidateActions.SetNum(MaxBranchingActions);
			}

			return CandidateActions;
		};

	// A node with one more action started on its day.
	auto MakeChild =
		[&Model, &Input, DayDiscountFactor](
			const FSearchNode& Parent,
			const FCandidateAction& Candidate
		)
		{
			const UActionDefinition* ActionDef = Candidate.ActionDef;
			FSearchNode Child;
			Child.State = Parent.State;
			Child.DayIndex = Parent.DayIndex;
			Child.ActionsOnDay = Parent.ActionsOnDay + 1;
			Child.TotalActions = Parent.TotalActions + 1;
			Child.CompletedDayUtilities = Parent.CompletedDayUtilities;
			Child.CompletedDayExposures = Parent.CompletedDayExposures;
			Child.Conversions = Parent.Conversions;
			Child.ReversalPenalty = Parent.ReversalPenalty;
			Child.ProjectedActionScores = Parent.ProjectedActionScores;
			Child.ActionId = ActionDef->ActionId;
			Child.ActionDayIndex = Parent.DayIndex;
			Child.Job = Candidate.Job;

			Model.ApplyAction(Child.State, ActionDef, Candidate.Job);
			Model.EvaluateInputs(Child.State);

			if (Input.Settings.bPenalizeConversionReversal)
			{
				TArray<FConversionKey> ActionConversions;
				GetActionConversions(ActionDef, ActionConversions);
				const int32 ExistingCount = Child.Conversions.Num();

				for (const FConversionKey& Conversion : ActionConversions)
				{
					// Undoing a decision forfeits what it was judged to be
					// worth, discounted by how long ago it was made. Each
					// conversion undoes one earlier decision (the one that
					// weighs most now), and an undone decision is spent.
					const FConversionKey Reverse(Conversion.Value, Conversion.Key);
					int32 UndoneIndex = INDEX_NONE;
					float UndoneWeight = 0.f;

					for (int32 Index = 0; Index < ExistingCount; ++Index)
					{
						const FPlannedConversion& Earlier = Child.Conversions[Index];

						if (Earlier.bUndone || Earlier.Key != Reverse)
						{
							continue;
						}

						// Undoing a decision that was worth nothing forfeits nothing.
						const float Weight =
							FMath::Max(0.f, Earlier.Value) *
							FMath::Pow(
								DayDiscountFactor,
								static_cast<float>(Child.DayIndex - Earlier.Day)
							);

						if (UndoneIndex == INDEX_NONE || Weight > UndoneWeight)
						{
							UndoneIndex = Index;
							UndoneWeight = Weight;
						}
					}

					if (UndoneIndex != INDEX_NONE)
					{
						Child.Conversions[UndoneIndex].bUndone = true;
						Child.ReversalPenalty += UndoneWeight;
					}

					FPlannedConversion Planned;
					Planned.Key = Conversion;
					Planned.Day = Child.DayIndex;
					Planned.bPendingValue = true;
					Child.Conversions.Add(Planned);
				}
			}

			return Child;
		};

	// A conversion is remembered with the value the plan credits the action
	// that performs it, before the cost of any reversal it causes itself:
	// undoing a reversal restores the decision it undid, so it must cost what
	// the reversal gained, not what it netted.
	auto AssignPendingConversionValues =
		[](FSearchNode& Node, const float StepValue, const bool bFinal)
		{
			for (FPlannedConversion& Conversion : Node.Conversions)
			{
				if (Conversion.bPendingValue)
				{
					Conversion.Value = StepValue;
					Conversion.bPendingValue = !bFinal;
				}
			}
		};

	auto ResolvePendingConversionValues =
		[&AssignPendingConversionValues](FSearchNode& Node, const FSearchNode& Parent)
		{
			AssignPendingConversionValues(
				Node,
				(Node.Score + Node.ReversalPenalty) - (Parent.Score + Parent.ReversalPenalty),
				true
			);
		};

	// A node with its day closed and the forecast advanced to the next day.
	auto MakeNextDay =
		[&Model](const FSearchNode& Parent)
		{
			FSearchNode Child;
			Child.State = Parent.State;
			Child.DayIndex = Parent.DayIndex + 1;
			Child.ActionsOnDay = 0;
			Child.TotalActions = Parent.TotalActions;
			Child.CompletedDayUtilities = Parent.CompletedDayUtilities;
			Child.CompletedDayExposures = Parent.CompletedDayExposures;
			Child.Conversions = Parent.Conversions;
			Child.ReversalPenalty = Parent.ReversalPenalty;
			Child.ProjectedActionScores = Parent.ProjectedActionScores;

			Model.AdvanceForecastOneTick(Child.State);
			Child.CompletedDayUtilities.Add(Model.EvaluateUtility(Child.State));
			Child.CompletedDayExposures.Add(Model.EvaluateDeficitExposure(Child.State));
			return Child;
		};

	// Greedy continuation of a schedule: on each remaining decision day, keep
	// starting the single feasible action that most improves the idle score
	// until nothing helps or the day is full. Returns the continued node,
	// scored, with the steps it took.
	auto RunRollout =
		[&](const FSearchNode& Start, TArray<FRolloutStep>& OutSteps)
		{
			FSearchNode Current = Start;
			Current.Rollout.Reset();
			ScoreIdle(Current);
			OutSteps.Reset();


			TGuardValue<bool> SuppressLog(bSuppressRejectionLog, true);

			while (Current.DayIndex < DecisionDays)
			{
				while (Current.ActionsOnDay < MaxActionsPerDay)
				{
					const TArray<FCandidateAction> Candidates =
						CollectCandidateActions(Current);
					int32 BestCandidate = INDEX_NONE;
					FSearchNode BestChild;

					for (int32 Index = 0; Index < Candidates.Num(); ++Index)
					{
						FSearchNode Child = MakeChild(Current, Candidates[Index]);
						ScoreIdle(Child);
						const float BarScore = BestCandidate == INDEX_NONE
							? Current.Score
							: BestChild.Score;

						if (Child.Score > BarScore + 1.e-4f)
						{
							BestCandidate = Index;
							BestChild = MoveTemp(Child);
						}
					}

					if (BestCandidate == INDEX_NONE)
					{
						break;
					}

					ResolvePendingConversionValues(BestChild, Current);

					FRolloutStep Step;
					Step.ActionId = BestChild.ActionId;
					Step.DayIndex = BestChild.ActionDayIndex;
					Step.Score = BestChild.Score - Current.Score;
					Step.ReversalCost = BestChild.ReversalPenalty - Current.ReversalPenalty;
					Step.Job = BestChild.Job;
					OutSteps.Add(Step);

					Current = MoveTemp(BestChild);
				}

				// The last decision day is never closed explicitly: the
				// scoring forecast already covers everything after it.
				if (Current.DayIndex + 1 >= DecisionDays)
				{
					break;
				}

				Current = MakeNextDay(Current);
				ScoreIdle(Current);
			}

			return Current;
		};

	// Scores a node as its schedule followed by the greedy continuation (or by
	// nothing, when the continuation is disabled).
	//
	// A conversion the node has just decided is valued by what it adds to the
	// schedule before it when nothing else follows (its idle score delta, before
	// any reversal cost it pays itself). Measured against the continuation
	// instead, an action the continuation would take anyway would be worth
	// nothing, and undoing it would be free.
	auto ScoreNode =
		[&](FSearchNode& Node, const FSearchNode* Parent)
		{
			ScoreIdle(Node);
			Node.IdleScore = Node.Score;

			if (Parent)
			{
				AssignPendingConversionValues(
					Node,
					(Node.IdleScore + Node.ReversalPenalty) -
						(Parent->IdleScore + Parent->ReversalPenalty),
					true
				);
			}

			if (!Input.Settings.bContinueWithGreedyRollout)
			{
				return;
			}

			TArray<FRolloutStep> Steps;
			const FSearchNode Continued = RunRollout(Node, Steps);
			Node.Score = Continued.Score;
			Node.ProjectedActionScores = Continued.ProjectedActionScores;
			Node.Rollout = MoveTemp(Steps);
		};

	// Best-first search over day-by-day schedules. A node is expanded by either
	// starting one more action on its day or closing the day and advancing the
	// forecast to the next one. Higher scores are expanded first; equal scores
	// are expanded in discovery order so the search stays deterministic.
	TMap<FString, float> BestScoreBySignature;
	TArray<int32> OpenSet;

	auto OpenPredicate =
		[&Nodes](const int32 Left, const int32 Right)
		{
			if (!FMath::IsNearlyEqual(Nodes[Left].Score, Nodes[Right].Score, 1.e-4f))
			{
				return Nodes[Left].Score > Nodes[Right].Score;
			}

			return Left < Right;
		};

	int32 CandidatePlansEvaluated = 0;
	int32 BestNodeIndex = 0;

	auto AddNode =
		[&](FSearchNode&& Node)
		{
			ScoreNode(
				Node,
				Node.ParentIndex != INDEX_NONE ? &Nodes[Node.ParentIndex] : nullptr
			);
			++CandidatePlansEvaluated;

			// Two schedules that reach the same state on the same day share a
			// future, so only the better of them needs expanding. Their pasts
			// can differ (the same actions in a different order pay off at
			// different times), so a later, better one replaces the earlier.
			const FString Signature = MakeSignature(Node, Input.PlanningData);

			if (const float* SeenScore = BestScoreBySignature.Find(Signature))
			{
				if (Node.Score <= *SeenScore + 1.e-4f)
				{
					return;
				}
			}

			BestScoreBySignature.Add(Signature, Node.Score);

			const int32 NodeIndex = Nodes.Add(MoveTemp(Node));
			const FSearchNode& Added = Nodes[NodeIndex];
			const FSearchNode& Best = Nodes[BestNodeIndex];

			// Prefer strictly better plans; among equal plans keep the one found
			// first, which is the one with fewer and earlier actions.
			if (Added.Score > Best.Score + 1.e-4f)
			{
				BestNodeIndex = NodeIndex;
			}

			OpenSet.HeapPush(NodeIndex, OpenPredicate);
		};

	ScoreNode(Nodes[0], nullptr);
	BestScoreBySignature.Add(MakeSignature(Nodes[0], Input.PlanningData), Nodes[0].Score);
	++CandidatePlansEvaluated;
	OpenSet.HeapPush(0, OpenPredicate);

	while (OpenSet.Num() > 0 && CandidatePlansEvaluated < MaxCandidatePlans)
	{
		int32 NodeIndex = INDEX_NONE;
		OpenSet.HeapPop(NodeIndex, OpenPredicate);

		if (Nodes[NodeIndex].DayIndex >= DecisionDays)
		{
			continue;
		}

		if (Nodes[NodeIndex].ActionsOnDay < MaxActionsPerDay)
		{
			const TArray<FCandidateAction> CandidateActions =
				CollectCandidateActions(Nodes[NodeIndex]);

			for (const FCandidateAction& Candidate : CandidateActions)
			{
				if (CandidatePlansEvaluated >= MaxCandidatePlans)
				{
					break;
				}

				FSearchNode Child = MakeChild(Nodes[NodeIndex], Candidate);
				Child.ParentIndex = NodeIndex;
				AddNode(MoveTemp(Child));
			}
		}

		// Close the day. The last decision day is never closed explicitly: the
		// scoring forecast already covers everything after it.
		if (
			Nodes[NodeIndex].DayIndex + 1 < DecisionDays &&
			CandidatePlansEvaluated < MaxCandidatePlans
		)
		{
			FSearchNode Child = MakeNextDay(Nodes[NodeIndex]);
			Child.ParentIndex = NodeIndex;

			AddNode(MoveTemp(Child));
		}
	}

	// Reconstruct the best schedule. Only today's actions are returned; later
	// days are the planner's current intent and are re-decided tomorrow.
	TArray<int32> Path;

	for (int32 Index = BestNodeIndex; Index != INDEX_NONE; Index = Nodes[Index].ParentIndex)
	{
		Path.Insert(Index, 0);
	}

	FFactionActionPlan BestPlan;
	BestPlan.PlanScore = Nodes[BestNodeIndex].Score;
	TArray<TArray<FName>> ScheduledByDay;
	TArray<TArray<float>> ScheduledScoresByDay;
	TArray<TArray<float>> ScheduledReversalCostsByDay;
	TArray<TArray<FKnowledgeJob>> ScheduledJobsByDay;
	ScheduledByDay.SetNum(DecisionDays);
	ScheduledScoresByDay.SetNum(DecisionDays);
	ScheduledReversalCostsByDay.SetNum(DecisionDays);
	ScheduledJobsByDay.SetNum(DecisionDays);

	for (int32 PathIndex = 1; PathIndex < Path.Num(); ++PathIndex)
	{
		const FSearchNode& Node = Nodes[Path[PathIndex]];
		const FSearchNode& Parent = Nodes[Path[PathIndex - 1]];

		if (Node.ActionId == NAME_None)
		{
			continue;
		}

		ScheduledByDay[Node.ActionDayIndex].Add(Node.ActionId);
		const float StepReversalCost = Node.ReversalPenalty - Parent.ReversalPenalty;
		ScheduledScoresByDay[Node.ActionDayIndex].Add(Node.Score - Parent.Score);
		ScheduledReversalCostsByDay[Node.ActionDayIndex].Add(StepReversalCost);
		ScheduledJobsByDay[Node.ActionDayIndex].Add(Node.Job);

		if (bLogDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Horizon schedule step | Day +%d | %s | PlanDelta: %.3f | ReversalCost: %.1f | Resources: [%s] -> [%s] | Units: [%s] -> [%s]"),
				Node.ActionDayIndex,
				*DescribeAction(Node.ActionId, Node.Job),
				Node.Score - Parent.Score,
				StepReversalCost,
				*DescribeResources(Parent.State),
				*DescribeResources(Node.State),
				*DescribeUnits(Parent.State),
				*DescribeUnits(Node.State)
			);
		}

		if (Node.ActionDayIndex == 0)
		{
			FPlannedFactionAction PlannedAction;
			PlannedAction.ActionId = Node.ActionId;
			PlannedAction.Score = Node.Score - Parent.Score;
			PlannedAction.ReversalCost = StepReversalCost;
			PlannedAction.KnowledgeJob = Node.Job;
			BestPlan.Actions.Add(PlannedAction);
		}
	}

	// The greedy continuation the best schedule was scored with is part of the
	// plan: without it the score would not be achievable.
	for (const FRolloutStep& Step : Nodes[BestNodeIndex].Rollout)
	{
		ScheduledByDay[Step.DayIndex].Add(Step.ActionId);
		ScheduledScoresByDay[Step.DayIndex].Add(Step.Score);
		ScheduledReversalCostsByDay[Step.DayIndex].Add(Step.ReversalCost);
		ScheduledJobsByDay[Step.DayIndex].Add(Step.Job);

		if (bLogDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Horizon continuation step | Day +%d | %s | Delta: %.3f | ReversalCost: %.1f"),
				Step.DayIndex,
				*DescribeAction(Step.ActionId, Step.Job),
				Step.Score,
				Step.ReversalCost
			);
		}

		if (Step.DayIndex == 0)
		{
			FPlannedFactionAction PlannedAction;
			PlannedAction.ActionId = Step.ActionId;
			PlannedAction.Score = Step.Score;
			PlannedAction.ReversalCost = Step.ReversalCost;
			PlannedAction.KnowledgeJob = Step.Job;
			BestPlan.Actions.Add(PlannedAction);
		}
	}

	if (bLogDetails)
	{
		// The forecast the chosen plan was scored on, day by day after its last
		// decision, so the reasons behind a plan can be read from the log.
		FSearchNode Final = Nodes[BestNodeIndex];

		if (Input.Settings.bContinueWithGreedyRollout)
		{
			TArray<FRolloutStep> IgnoredSteps;
			Final = RunRollout(Nodes[BestNodeIndex], IgnoredSteps);
		}

		FFactionPlanningState ForecastState = Final.State;
		const int32 ForecastStart = Final.CompletedDayUtilities.Num();
		TArray<FString> CompletedParts;

		for (const float Utility : Final.CompletedDayUtilities)
		{
			CompletedParts.Add(FString::Printf(TEXT("%.1f"), Utility));
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Horizon forecast | Initial utility: %.1f | Needs: [%s] | Scheduled day utilities: [%s] | Reversal penalty: %.1f"),
			InitialUtility,
			*DescribeNeeds(Nodes[0].State),
			*FString::Join(CompletedParts, TEXT(", ")),
			Final.ReversalPenalty
		);

		for (int32 Tick = ForecastStart; Tick < EvaluationTicks; ++Tick)
		{
			Model.AdvanceForecastOneTick(ForecastState);
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Horizon forecast | Evaluated day %d | Utility: %.1f | Needs: [%s] | Resources: [%s]"),
				Tick + 1,
				Model.EvaluateUtility(ForecastState),
				*DescribeNeeds(ForecastState),
				*DescribeResources(ForecastState)
			);
		}
	}

	// Store the chosen schedule as the faction's commitment, with the need
	// values it forecasts for the start of each day, so later calls can tell
	// whether the world is still unfolding as planned.
	if (bUseCommitment)
	{
		const float PreviousNeedChange = Commitment->LastNeedChange;
		const FString PreviousReplanReason = Commitment->LastReplanReason;
		Commitment->Reset();
		Commitment->PlanScore = BestPlan.PlanScore;
		Commitment->LastNeedChange = PreviousNeedChange;
		Commitment->LastReplanReason = PreviousReplanReason;
		Commitment->Days.SetNum(DecisionDays);

		FFactionPlanningState ForecastState = Nodes[0].State;

		for (int32 DayIndex = 0; DayIndex < DecisionDays; ++DayIndex)
		{
			FHorizonPlanCommitmentDay& Day = Commitment->Days[DayIndex];
			Day.ActionIds = ScheduledByDay[DayIndex];
			Day.ActionScores = ScheduledScoresByDay[DayIndex];
			Day.ActionReversalCosts = ScheduledReversalCostsByDay[DayIndex];
			Day.KnowledgeJobs = ScheduledJobsByDay[DayIndex];
			Day.ExpectedNeeds = ForecastState.Needs;

			for (int32 ActionIndex = 0; ActionIndex < Day.ActionIds.Num(); ++ActionIndex)
			{
				Model.ApplyAction(
					ForecastState,
					Model.FindActionDefinition(Day.ActionIds[ActionIndex]),
					Day.KnowledgeJobs[ActionIndex]
				);
				Model.EvaluateInputs(ForecastState);
			}

			Model.AdvanceForecastOneTick(ForecastState);
		}

		// Today's actions are returned below, so the next call starts on day 1.
		Commitment->NextDayIndex = 1;
	}

	if (Input.Settings.bLogPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s generated horizon plan with %d current-day actions. Plan Score: %.1f | Candidates Evaluated: %d | Decision Days: %d | Evaluation Days: %d"),
			*Faction.FactionName,
			BestPlan.Actions.Num(),
			BestPlan.PlanScore,
			CandidatePlansEvaluated,
			DecisionDays,
			EvaluationTicks
		);

		for (const FPlannedFactionAction& PlannedAction : BestPlan.Actions)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Horizon Planned Action: %s | Plan Delta: %.1f"),
				*DescribeAction(PlannedAction.ActionId, PlannedAction.KnowledgeJob),
				PlannedAction.Score
			);
		}

		for (int32 DayIndex = 1; DayIndex < ScheduledByDay.Num(); ++DayIndex)
		{
			if (ScheduledByDay[DayIndex].IsEmpty())
			{
				continue;
			}

			TArray<FString> ActionNames;

			for (int32 ActionIndex = 0; ActionIndex < ScheduledByDay[DayIndex].Num(); ++ActionIndex)
			{
				ActionNames.Add(DescribeAction(
					ScheduledByDay[DayIndex][ActionIndex], ScheduledJobsByDay[DayIndex][ActionIndex]));
			}

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Horizon Intent Day +%d: %s"),
				DayIndex,
				*FString::Join(ActionNames, TEXT(", "))
			);
		}
	}

	return BestPlan;
}
