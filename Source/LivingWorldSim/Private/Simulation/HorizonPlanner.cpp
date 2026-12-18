#include "Simulation/HorizonPlanner.h"

FFactionActionPlan FHorizonPlanner::GeneratePlan(
	const FHorizonPlannerInput& Input
) const
{
	if (!Input.Faction)
	{
		return FFactionActionPlan();
	}

	const FFactionInstanceState& Faction = *Input.Faction;
	const FPlanningModel Model(Input.PlanningData);
	FFactionPlanningState InitialPlanningState = Model.CreateState(Faction);
	Model.EvaluateInputs(InitialPlanningState);

	const float InitialUtility = Model.EvaluateUtility(InitialPlanningState);
	const int32 SafeHorizonTicks =
		FMath::Max(1, Input.Settings.HorizonTicks);
	const int32 MaxCandidatePlans =
		FMath::Max(1, Input.Settings.MaxCandidatePlans);
	const int32 MaxBranchingActions =
		FMath::Max(1, Input.Settings.MaxBranchingActions);
	const int32 MaxActionsPerPlan =
		FMath::Max(1, Input.Settings.MaxActionsPerPlan);

	FFactionActionPlan BestPlan;
	float BestPlanScore = -FLT_MAX;
	int32 CandidatePlansEvaluated = 0;

	auto GetActionScore =
		[](const FFactionPlanningState& PlanningState, const FName& ActionId)
		{
			for (const FFactionActionState& ActionState : PlanningState.Actions)
			{
				if (ActionState.ActionId == ActionId)
				{
					return ActionState.Score;
				}
			}

			return 0.f;
		};

	auto GetResourceAmount =
		[](const FFactionPlanningState& PlanningState, const FName& ResourceId)
		{
			for (const FResourceState& Resource : PlanningState.Resources)
			{
				if (Resource.ResourceId == ResourceId)
				{
					return Resource.CurrentAmount;
				}
			}

			return 0.f;
		};

	auto GetUnitSummary =
		[](const FFactionPlanningState& PlanningState)
		{
			TMap<FName, float> UnitCountsByType;

			for (const FWorldUnitGroupState& Group : PlanningState.UnitGroups)
			{
				UnitCountsByType.FindOrAdd(Group.UnitTypeId) += Group.Count;
			}

			TArray<FName> UnitTypes;
			UnitCountsByType.GetKeys(UnitTypes);
			UnitTypes.Sort(
				[](const FName& Left, const FName& Right)
				{
					return Left.ToString() < Right.ToString();
				}
			);

			FString UnitSummary;

			for (const FName& UnitType : UnitTypes)
			{
				const float* Count = UnitCountsByType.Find(UnitType);

				if (!Count)
				{
					continue;
				}

				if (!UnitSummary.IsEmpty())
				{
					UnitSummary += TEXT(", ");
				}

				UnitSummary += FString::Printf(
					TEXT("%s: %.1f"),
					*UnitType.ToString(),
					*Count
				);
			}

			return UnitSummary.IsEmpty()
				? FString(TEXT("none"))
				: UnitSummary;
		};

	auto CollectCandidateActions =
		[
			&Model,
			&GetActionScore,
			&Input,
			MaxBranchingActions,
			SafeHorizonTicks
		](const FFactionPlanningState& PlanningState)
		{
			TArray<const UActionDefinition*> CandidateActions;

			// Score candidates against both the present and the state the faction reaches by
			// the end of the horizon if it does nothing more. Otherwise an action that only
			// matters later (gathering food that is about to run out) is pruned because the
			// need it serves looks satisfied today.
			FFactionPlanningState ProjectedState = PlanningState;

			for (int32 TickIndex = 0; TickIndex < SafeHorizonTicks; ++TickIndex)
			{
				Model.AdvanceForecastOneTick(ProjectedState);
			}

			TMap<FName, float> CandidateScores;

			for (const FFactionActionState& ActionState : PlanningState.Actions)
			{
				CandidateScores.Add(
					ActionState.ActionId,
					FMath::Max(
						ActionState.Score,
						GetActionScore(ProjectedState, ActionState.ActionId)
					)
				);
			}

			for (const FFactionActionState& ActionState : PlanningState.Actions)
			{
				const float CandidateScore = CandidateScores.FindRef(ActionState.ActionId);

				if (CandidateScore <= 0.f)
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: non-positive action score %.1f"),
							*ActionState.ActionId.ToString(),
							CandidateScore
						);
					}

					continue;
				}

				const UActionDefinition* ActionDef =
					Model.FindActionDefinition(ActionState.ActionId);

				if (!ActionDef)
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: missing action definition"),
							*ActionState.ActionId.ToString()
						);
					}

					continue;
				}

				if (!Model.MeetsUnitRequirements(PlanningState, ActionDef))
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: missing required unit tags"),
							*ActionDef->ActionId.ToString()
						);
					}

					continue;
				}

				if (!Model.CanApplyUnitConversions(PlanningState, ActionDef))
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: insufficient source units for conversion"),
							*ActionDef->ActionId.ToString()
						);
					}

					continue;
				}

				FFactionPlanningState AssignmentTestState = PlanningState;
				TArray<FAssignedUnitAmount> AssignedUnits;

				if (!Model.AssignUnits(
					AssignmentTestState,
					ActionDef,
					AssignedUnits
				))
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: insufficient assignable unit stat contribution"),
							*ActionDef->ActionId.ToString()
						);
					}

					continue;
				}

				if (CandidateScore < ActionDef->MinimumPlanScore)
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: action score %.1f below minimum %.1f"),
							*ActionDef->ActionId.ToString(),
							CandidateScore,
							ActionDef->MinimumPlanScore
						);
					}

					continue;
				}

				if (!Model.CanAffordAction(ActionDef, PlanningState.Resources))
				{
					if (Input.PlanningData.bLogPlanningDetails)
					{
						UE_LOG(
							LogTemp,
							Warning,
							TEXT("Rejected horizon candidate | %s | Reason: unaffordable resource cost or reservation"),
							*ActionDef->ActionId.ToString()
						);
					}

					continue;
				}

				CandidateActions.Add(ActionDef);
			}

			CandidateActions.Sort(
				[&CandidateScores](
					const UActionDefinition& Left,
					const UActionDefinition& Right
				)
				{
					const float LeftScore = CandidateScores.FindRef(Left.ActionId);
					const float RightScore = CandidateScores.FindRef(Right.ActionId);

					if (!FMath::IsNearlyEqual(LeftScore, RightScore))
					{
						return LeftScore > RightScore;
					}

					return Left.ActionId.ToString() < Right.ActionId.ToString();
				}
			);

			if (CandidateActions.Num() > MaxBranchingActions)
			{
				CandidateActions.SetNum(MaxBranchingActions);
			}

			return CandidateActions;
		};

	auto ScorePlan =
		[&Model, InitialUtility, SafeHorizonTicks](
			FFactionPlanningState PlanningState
		)
		{
			float UtilityTotal = 0.f;

			for (int32 TickIndex = 0; TickIndex < SafeHorizonTicks; ++TickIndex)
			{
				Model.AdvanceForecastOneTick(PlanningState);
				UtilityTotal += Model.EvaluateUtility(PlanningState);
			}

			const float FinalUtility = Model.EvaluateUtility(PlanningState);
			const float AverageUtility = UtilityTotal / SafeHorizonTicks;

			return (FinalUtility - InitialUtility) +
				((AverageUtility - InitialUtility) * 0.25f);
		};

	TFunction<void(
		const FFactionPlanningState&,
		const FFactionActionPlan&,
		int32
	)> ExplorePlan;

	ExplorePlan =
		[&](
			const FFactionPlanningState& PlanningState,
			const FFactionActionPlan& CurrentPlan,
			int32 Depth
		)
		{
			if (CandidatePlansEvaluated >= MaxCandidatePlans)
			{
				return;
			}

			++CandidatePlansEvaluated;
			const float CandidatePlanScore = ScorePlan(PlanningState);

			if (CandidatePlanScore > BestPlanScore)
			{
				BestPlanScore = CandidatePlanScore;
				BestPlan = CurrentPlan;
				BestPlan.PlanScore = CandidatePlanScore;
			}

			if (Depth >= MaxActionsPerPlan)
			{
				return;
			}

			FFactionPlanningState EvaluatedPlanningState = PlanningState;
			Model.EvaluateInputs(EvaluatedPlanningState);

			const TArray<const UActionDefinition*> CandidateActions =
				CollectCandidateActions(EvaluatedPlanningState);

			for (const UActionDefinition* ActionDef : CandidateActions)
			{
				if (CandidatePlansEvaluated >= MaxCandidatePlans)
				{
					break;
				}

				FFactionPlanningState NextPlanningState =
					EvaluatedPlanningState;
				Model.ApplyAction(NextPlanningState, ActionDef);
				Model.EvaluateInputs(NextPlanningState);

				const float NextPlanScore = ScorePlan(NextPlanningState);

				if (Input.PlanningData.bLogPlanningDetails)
				{
					UE_LOG(
						LogTemp,
						Warning,
						TEXT("Horizon branch action | %s | Depth: %d | PlanDelta: %.3f | Score: %.1f -> %.1f | Food: %.1f -> %.1f | LaborCapacity: %.1f -> %.1f | MilitaryStrength: %.1f -> %.1f | Units: [%s] -> [%s]"),
						*ActionDef->ActionId.ToString(),
						Depth + 1,
						NextPlanScore - CandidatePlanScore,
						CandidatePlanScore,
						NextPlanScore,
						GetResourceAmount(
							EvaluatedPlanningState,
							TEXT("Food")
						),
						GetResourceAmount(NextPlanningState, TEXT("Food")),
						GetResourceAmount(
							EvaluatedPlanningState,
							TEXT("LaborCapacity")
						),
						GetResourceAmount(
							NextPlanningState,
							TEXT("LaborCapacity")
						),
						GetResourceAmount(
							EvaluatedPlanningState,
							TEXT("MilitaryStrength")
						),
						GetResourceAmount(
							NextPlanningState,
							TEXT("MilitaryStrength")
						),
						*GetUnitSummary(EvaluatedPlanningState),
						*GetUnitSummary(NextPlanningState)
					);
				}

				FFactionActionPlan NextPlan = CurrentPlan;
				FPlannedFactionAction PlannedAction;
				PlannedAction.ActionId = ActionDef->ActionId;
				PlannedAction.Score =
					NextPlanScore - CandidatePlanScore;
				NextPlan.Actions.Add(PlannedAction);
				NextPlan.PlanScore = NextPlanScore;

				ExplorePlan(NextPlanningState, NextPlan, Depth + 1);
			}
		};

	FFactionActionPlan EmptyPlan;
	ExplorePlan(InitialPlanningState, EmptyPlan, 0);

	if (Input.Settings.bLogPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s generated horizon plan with %d current-day actions. Plan Score: %.1f | Candidates Evaluated: %d"),
			*Faction.FactionName,
			BestPlan.Actions.Num(),
			BestPlan.PlanScore,
			CandidatePlansEvaluated
		);

		for (const FPlannedFactionAction& PlannedAction : BestPlan.Actions)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Horizon Planned Action: %s | Plan Delta: %.1f"),
				*PlannedAction.ActionId.ToString(),
				PlannedAction.Score
			);
		}
	}

	return BestPlan;
}
