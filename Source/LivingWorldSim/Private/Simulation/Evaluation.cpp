#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/PlanningModel.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"

void ULivingWorldSimSubsystem::EvaluateNeedsForResources(
	TArray<FFactionNeedState>& Needs,
	TArray<FResourceState>& Resources
) const
{
	FPlanningModel::EvaluateNeeds(
		Needs,
		Resources,
		NeedDefinitions,
		bLogEvaluationDetails
	);
}

void ULivingWorldSimSubsystem::UpdateNeedIncomeHistory(
	FFactionInstanceState& Faction
) const
{
	for (FFactionNeedState& Need : Faction.Needs)
	{
		const UNeedDefinition* NeedDef = nullptr;

		for (const UNeedDefinition* CandidateNeedDef : NeedDefinitions)
		{
			if (CandidateNeedDef && CandidateNeedDef->NeedId == Need.NeedId)
			{
				NeedDef = CandidateNeedDef;
				break;
			}
		}

		// What is known is no income, so knowledge needs keep no history.
		if (!NeedDef || !NeedDef->TrackedResource || !NeedDef->KnowledgeTerms.IsEmpty())
		{
			Need.TrackedAmountHistory.Reset();
			Need.bTrackedIncomeStable = false;
			continue;
		}

		float TrackedAmount = 0.f;

		for (const FResourceState& Resource : Faction.Resources)
		{
			if (Resource.ResourceId == NeedDef->TrackedResource->ResourceId)
			{
				TrackedAmount = Resource.CurrentAmount;
				break;
			}
		}

		const int32 WindowDays = FMath::Max(1, NeedDef->IncomeStabilityWindowDays);
		Need.TrackedAmountHistory.Add(TrackedAmount);

		while (Need.TrackedAmountHistory.Num() > WindowDays + 1)
		{
			Need.TrackedAmountHistory.RemoveAt(0);
		}

		// Stable once a full window has been seen and the amount has not fallen across it.
		Need.bTrackedIncomeStable =
			Need.TrackedAmountHistory.Num() == WindowDays + 1 &&
			TrackedAmount >=
				Need.TrackedAmountHistory[0] -
				FMath::Max(0.f, NeedDef->IncomeStabilityTolerance);
	}
}

void ULivingWorldSimSubsystem::EvaluateGoalsForNeeds(
	TArray<FFactionGoalState>& Goals,
	const TArray<FFactionNeedState>& Needs
) const
{
	FPlanningModel::EvaluateGoals(Goals, Needs, GoalDefinitions);
}

void ULivingWorldSimSubsystem::EvaluateActionsForGoals(
	TArray<FFactionActionState>& Actions,
	const TArray<FFactionGoalState>& Goals
) const
{
	FPlanningModel::EvaluateActions(Actions, Goals);
}

void ULivingWorldSimSubsystem::LogPrePlanningThreatDiagnostic(
	const FFactionInstanceState& Faction
) const
{
	float LargestPerceivedThreatLevel = 0.f;
	float MilitaryStrength = 0.f;
	float SecurityNeedValue = 0.f;
	FName TopActionId = NAME_None;
	float TopActionScore = -FLT_MAX;

	for (const FResourceState& Resource : Faction.Resources)
	{
		if (Resource.ResourceId == FName(TEXT("LargestPerceivedThreatLevel")))
		{
			LargestPerceivedThreatLevel = Resource.CurrentAmount;
		}
		else if (Resource.ResourceId == FName(TEXT("MilitaryStrength")))
		{
			MilitaryStrength = Resource.CurrentAmount;
		}
	}

	FString NeedSummary;

	for (const FFactionNeedState& Need : Faction.Needs)
	{
		if (Need.NeedId == FName(TEXT("Security")))
		{
			SecurityNeedValue = Need.Value;
		}

		if (!NeedSummary.IsEmpty())
		{
			NeedSummary += TEXT(", ");
		}

		NeedSummary += FString::Printf(
			TEXT("%s=%.1f%s"),
			*Need.NeedId.ToString(),
			Need.Value,
			Need.bTrackedIncomeStable ? TEXT(" (stable income)") : TEXT("")
		);
	}

	for (const FFactionActionState& Action : Faction.Actions)
	{
		if (Action.Score > TopActionScore)
		{
			TopActionScore = Action.Score;
			TopActionId = Action.ActionId;
		}
	}

	if (TopActionId == NAME_None)
	{
		TopActionScore = 0.f;
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Pre-Planning Threat Diagnostic | %s | LargestPerceivedThreatLevel: %.1f | MilitaryStrength: %.1f | Security Need: %.1f | Needs: [%s] | Top Action: %s (Score: %.1f)"),
		*Faction.FactionName,
		LargestPerceivedThreatLevel,
		MilitaryStrength,
		SecurityNeedValue,
		*NeedSummary,
		*TopActionId.ToString(),
		TopActionScore
	);
}
