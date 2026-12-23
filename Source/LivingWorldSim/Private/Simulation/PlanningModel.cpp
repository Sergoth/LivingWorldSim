#include "Simulation/PlanningModel.h"

#include "Simulation/ActionEffects.h"

FPlanningModel::FPlanningModel(const FPlanningData& InData)
	: Data(InData)
{
}

FFactionPlanningState FPlanningModel::CreateState(
	const FFactionInstanceState& Faction
) const
{
	FFactionPlanningState PlanningState;
	PlanningState.FactionId = Faction.FactionId;
	PlanningState.Resources = Faction.Resources;
	PlanningState.Needs = Faction.Needs;
	PlanningState.Goals = Faction.Goals;
	PlanningState.Actions = Faction.Actions;

	// The view was made for this decision. The faction's own needs were last updated this
	// morning, and its curiosity may have changed since.
	ApplyScoreScales(PlanningState);

	PlanningState.ActiveActions = Faction.ActiveActions;

	for (const FWorldUnitGroupState& Group : Data.UnitGroups)
	{
		if (Group.OwningFactionId == Faction.FactionId)
		{
			PlanningState.UnitGroups.Add(Group);
		}
	}

	for (const FActiveFactionAction& ActiveAction : Faction.ActiveActions)
	{
		for (const FResourceState& ReservedResource : ActiveAction.ReservedResources)
		{
			PlanningState.ReservedResources.Add(ReservedResource);
		}
	}

	SyncDerivedStats(PlanningState);
	FKnowledgeExploration::WriteCoverage(Data.Exploration, {}, 0, PlanningState.Resources);
	return PlanningState;
}

void FPlanningModel::EvaluateInputs(
	FFactionPlanningState& PlanningState
) const
{
	SyncDerivedStats(PlanningState);
	EvaluateNeeds(
		PlanningState.Needs,
		PlanningState.Resources,
		Data.NeedDefinitions,
		Data.bLogEvaluationDetails
	);
	EvaluateGoals(
		PlanningState.Goals,
		PlanningState.Needs,
		Data.GoalDefinitions
	);
	EvaluateActions(PlanningState.Actions, PlanningState.Goals);
}

float FPlanningModel::EvaluateUtility(
	const FFactionPlanningState& PlanningState
) const
{
	float TotalNeedPressure = 0.f;

	for (const FFactionNeedState& NeedState : PlanningState.Needs)
	{
		TotalNeedPressure += NeedState.Value;
	}

	return -TotalNeedPressure;
}

float FPlanningModel::EvaluateDeficitExposure(
	const FFactionPlanningState& PlanningState
) const
{
	float TotalExposure = 0.f;

	for (const FFactionNeedState& NeedState : PlanningState.Needs)
	{
		TotalExposure += NeedState.DeficitExposure;
	}

	return TotalExposure;
}

const UActionDefinition* FPlanningModel::FindActionDefinition(
	const FName& ActionId
) const
{
	for (const UActionDefinition* ActionDef : Data.ActionDefinitions)
	{
		if (ActionDef && ActionDef->ActionId == ActionId)
		{
			return ActionDef;
		}
	}

	return nullptr;
}

bool FPlanningModel::CanAffordAction(
	const UActionDefinition* ActionDef,
	const TArray<FResourceState>& Resources
) const
{
	return FActionEffects::CanAfford(ActionDef, Resources);
}

bool FPlanningModel::ChooseKnowledgeJob(
	const FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef,
	FKnowledgeJob& OutJob
) const
{
	OutJob = FKnowledgeJob();
	return !FKnowledgeExploration::IsKnowledgeAction(ActionDef) || FKnowledgeExploration::ChooseJob(
		Data.Exploration,
		PlanningState.KnowledgeProgress,
		PlanningState.ForecastDay,
		PlanningState.ActiveActions,
		Data.ActionDefinitions,
		*ActionDef,
		OutJob
	);
}

bool FPlanningModel::IsKnowledgeJobUseful(
	const FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef,
	const FKnowledgeJob& Job,
	FString& OutReason
) const
{
	return !FKnowledgeExploration::IsKnowledgeAction(ActionDef) || FKnowledgeExploration::IsJobUseful(
		Data.Exploration,
		PlanningState.KnowledgeProgress,
		PlanningState.ForecastDay,
		PlanningState.ActiveActions,
		Data.ActionDefinitions,
		*ActionDef,
		Job,
		OutReason
	);
}

TArray<const UActionDefinition*> FPlanningModel::FindUsableKnowledgeActions(
	const FFactionInstanceState& Faction
) const
{
	TArray<const UActionDefinition*> Usable;

	for (const FFactionActionState& Action : Faction.Actions)
	{
		const UActionDefinition* ActionDef = FindActionDefinition(Action.ActionId);

		if (FKnowledgeExploration::IsKnowledgeAction(ActionDef))
		{
			Usable.Add(ActionDef);
		}
	}

	if (Usable.IsEmpty())
	{
		return Usable;
	}

	// The faction with everybody back from work. What the work will produce is
	// left out: it has not been earned yet.
	FFactionPlanningState Free = CreateState(Faction);

	for (const FActiveFactionAction& Active : Free.ActiveActions)
	{
		ApplyAssignedUnitConversions(Free, Active.AssignedUnits);
		ReleaseAssignedUnits(Free, Active.AssignedUnits);

		for (const FResourceState& Reserved : Active.ReservedResources)
		{
			FResourceState* Resource = Free.Resources.FindByPredicate(
				[&Reserved](const FResourceState& Candidate) { return Candidate.ResourceId == Reserved.ResourceId; });

			// Only capacity comes back. Derived amounts are worked out again below.
			if (
				Resource && Resource->Resource &&
				Resource->Resource->BehaviorType == EResourceBehaviorType::RenewableCapacity &&
				Resource->Resource->bRefreshesEachDay
			)
			{
				Resource->CurrentAmount += Reserved.CurrentAmount;
			}
		}
	}

	Free.ActiveActions.Reset();
	Free.ReservedResources.Reset();
	SyncDerivedStats(Free);

	Usable.RemoveAll([this, &Free](const UActionDefinition* ActionDef)
	{
		FFactionPlanningState Attempt = Free;
		TArray<FAssignedUnitAmount> AssignedUnits;
		return !MeetsUnitRequirements(Free, ActionDef) ||
			!CanApplyUnitConversions(Free, ActionDef) ||
			!AssignUnits(Attempt, ActionDef, AssignedUnits) ||
			!CanAffordAction(ActionDef, Free.Resources);
	});
	return Usable;
}

void FPlanningModel::ApplyAction(
	FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef,
	const FKnowledgeJob& Job
) const
{
	if (!ActionDef)
	{
		return;
	}

	TArray<FAssignedUnitAmount> AssignedUnits;

	if (!AssignUnits(PlanningState, ActionDef, AssignedUnits))
	{
		return;
	}

	if (ActionDef->DurationDays > 0)
	{
		FActiveFactionAction ActiveAction;
		ActiveAction.ActionId = ActionDef->ActionId;
		ActiveAction.RemainingDays = ActionDef->DurationDays;
		ActiveAction.AssignedUnits = AssignedUnits;
		ActiveAction.KnowledgeJob = Job;

		for (const FResourceAmount& Reservation : ActionDef->ResourceReservations)
		{
			if (!Reservation.Resource)
			{
				continue;
			}

			FResourceState ReservedResource;
			ReservedResource.Resource = Reservation.Resource;
			ReservedResource.ResourceId = Reservation.Resource->ResourceId;
			ReservedResource.CurrentAmount = Reservation.Amount;
			ReservedResource.DesiredAmount = Reservation.Amount;

			ActiveAction.ReservedResources.Add(ReservedResource);
			PlanningState.ReservedResources.Add(ReservedResource);
		}

		FActionEffects::ApplyCosts(
			ActionDef,
			PlanningState.Resources,
			false,
			false
		);
		FActionEffects::ApplyReservations(
			ActionDef,
			PlanningState.Resources,
			false,
			false
		);
		PlanningState.ActiveActions.Add(ActiveAction);
		SyncDerivedStats(PlanningState);
		return;
	}

	FActionEffects::ApplyCosts(
		ActionDef,
		PlanningState.Resources,
		false,
		false
	);
	FActionEffects::ApplyReservations(
		ActionDef,
		PlanningState.Resources,
		false,
		false
	);
	FActionEffects::ApplyOutputs(
		ActionDef,
		PlanningState.Resources,
		false,
		false
	);
	ApplyAssignedUnitConversions(PlanningState, AssignedUnits);
	ApplyUnitOutputs(PlanningState, ActionDef, AssignedUnits);
	ReleaseAssignedUnits(PlanningState, AssignedUnits);
	SyncDerivedStats(PlanningState);
}

void FPlanningModel::ProgressOneTick(
	FFactionPlanningState& PlanningState
) const
{
	for (int32 Index = PlanningState.ActiveActions.Num() - 1; Index >= 0; --Index)
	{
		FActiveFactionAction& ActiveAction = PlanningState.ActiveActions[Index];
		ActiveAction.RemainingDays--;

		if (ActiveAction.RemainingDays > 0)
		{
			continue;
		}

		const UActionDefinition* ActionDef =
			FindActionDefinition(ActiveAction.ActionId);

		if (ActionDef)
		{
			// Counts from the next morning on, when the real report would arrive.
			if (ActiveAction.KnowledgeJob.IsSet())
			{
				FKnowledgeExploration::AddProgress(
					Data.Exploration,
					*ActionDef,
					ActiveAction.KnowledgeJob,
					PlanningState.ForecastDay + 1,
					PlanningState.KnowledgeProgress
				);
			}

			FActionEffects::ApplyOutputs(
				ActionDef,
				PlanningState.Resources,
				false,
				false
			);
			ApplyAssignedUnitConversions(
				PlanningState,
				ActiveAction.AssignedUnits
			);
			ApplyUnitOutputs(
				PlanningState,
				ActionDef,
				ActiveAction.AssignedUnits
			);
			ReleaseAssignedUnits(
				PlanningState,
				ActiveAction.AssignedUnits
			);
		}

		for (const FResourceState& ReservedResource : ActiveAction.ReservedResources)
		{
			for (
				int32 ReservedIndex = PlanningState.ReservedResources.Num() - 1;
				ReservedIndex >= 0;
				--ReservedIndex
			)
			{
				FResourceState& ExistingReservation =
					PlanningState.ReservedResources[ReservedIndex];

				if (ExistingReservation.ResourceId != ReservedResource.ResourceId)
				{
					continue;
				}

				ExistingReservation.CurrentAmount -= ReservedResource.CurrentAmount;

				if (ExistingReservation.CurrentAmount <= KINDA_SMALL_NUMBER)
				{
					PlanningState.ReservedResources.RemoveAt(ReservedIndex);
				}

				break;
			}
		}

		PlanningState.ActiveActions.RemoveAt(Index);
	}

	SyncDerivedStats(PlanningState);
}

void FPlanningModel::AdvanceForecastOneTick(
	FFactionPlanningState& PlanningState
) const
{
	ProgressOneTick(PlanningState);
	++PlanningState.ForecastDay;
	ApplySimulationRules(PlanningState);
	// After the start-of-day rules, as in the real day.
	ApplyBeliefForecast(PlanningState);
	FKnowledgeExploration::WriteCoverage(
		Data.Exploration, PlanningState.KnowledgeProgress, PlanningState.ForecastDay, PlanningState.Resources);
	UpdateIncomeHistory(PlanningState.Needs, PlanningState.Resources, Data.NeedDefinitions);
	ApplyScoreScales(PlanningState);
	EvaluateInputs(PlanningState);
}

void FPlanningModel::ApplyScoreScales(FFactionPlanningState& PlanningState) const
{
	for (const FExplorationNeed& Known : Data.Exploration.Needs)
	{
		for (FFactionNeedState& Need : PlanningState.Needs)
		{
			if (Need.NeedId == Known.NeedId)
			{
				Need.ScoreScaleMultiplier = Known.GetScoreScaleMultiplier(PlanningState.ForecastDay);
			}
		}
	}
}

void FPlanningModel::ApplyBeliefForecast(
	FFactionPlanningState& PlanningState
) const
{
	if (Data.BeliefForecast.IsEmpty())
	{
		return;
	}

	// Callers size the forecast to their evaluation window. Past its end the
	// last known day is the best available guess.
	const int32 DayIndex = FMath::Clamp(
		PlanningState.ForecastDay,
		0,
		Data.BeliefForecast.Num() - 1
	);
	const FBeliefForecastDay& Day = Data.BeliefForecast[DayIndex];

	for (FResourceState& Resource : PlanningState.Resources)
	{
		if (const float* Amount = Day.AmountByResource.Find(Resource.ResourceId))
		{
			Resource.CurrentAmount = *Amount;
		}
	}
}

float FPlanningModel::EvaluateHorizonUtility(
	FFactionPlanningState PlanningState,
	int32 HorizonTicks
) const
{
	const int32 SafeHorizonTicks = FMath::Max(1, HorizonTicks);

	for (int32 TickIndex = 0; TickIndex < SafeHorizonTicks; ++TickIndex)
	{
		AdvanceForecastOneTick(PlanningState);
	}

	return EvaluateUtility(PlanningState);
}
