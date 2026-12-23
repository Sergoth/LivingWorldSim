#include "Simulation/PlanningModel.h"
#include "Simulation/UnitModel.h"

void FPlanningModel::UpdateIncomeHistory(
	TArray<FFactionNeedState>& Needs,
	const TArray<FResourceState>& Resources,
	TConstArrayView<TObjectPtr<UNeedDefinition>> Definitions
)
{
	for (FFactionNeedState& Need : Needs)
	{
		const TObjectPtr<UNeedDefinition>* Found = Definitions.FindByPredicate(
			[&Need](const UNeedDefinition* Candidate) { return Candidate && Candidate->NeedId == Need.NeedId; });
		const UNeedDefinition* NeedDef = Found ? Found->Get() : nullptr;

		// What is known is no income, so knowledge needs keep no history.
		if (!NeedDef || !NeedDef->TrackedResource || !NeedDef->KnowledgeTerms.IsEmpty())
		{
			Need.TrackedAmountHistory.Reset();
			Need.bTrackedIncomeStable = false;
			continue;
		}

		const FResourceState* Tracked = Resources.FindByPredicate(
			[NeedDef](const FResourceState& Candidate) { return Candidate.ResourceId == NeedDef->TrackedResource->ResourceId; });
		const float TrackedAmount = Tracked ? Tracked->CurrentAmount : 0.f;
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

void FPlanningModel::EvaluateNeeds(
	TArray<FFactionNeedState>& Needs,
	TArray<FResourceState>& Resources,
	TConstArrayView<TObjectPtr<UNeedDefinition>> Definitions,
	bool bLogDetails
)
{
	for (FFactionNeedState& Need : Needs)
	{
		Need.Value = 0.f;
		Need.DeficitExposure = 0.f;

		const UNeedDefinition* NeedDef = nullptr;

		for (const UNeedDefinition* CandidateNeedDef : Definitions)
		{
			if (CandidateNeedDef && CandidateNeedDef->NeedId == Need.NeedId)
			{
				NeedDef = CandidateNeedDef;
				break;
			}
		}

		if (!NeedDef)
		{
			continue;
		}

		float TrackedAmount = 0.f;
		float BaselineAmount = 0.f;

		if (NeedDef->TrackedResource)
		{
			for (const FResourceState& Resource : Resources)
			{
				if (Resource.ResourceId == NeedDef->TrackedResource->ResourceId)
				{
					TrackedAmount = Resource.CurrentAmount;
					break;
				}
			}
		}

		if (NeedDef->BaselineResource)
		{
			for (const FResourceState& Resource : Resources)
			{
				if (Resource.ResourceId == NeedDef->BaselineResource->ResourceId)
				{
					BaselineAmount = Resource.CurrentAmount;
					break;
				}
			}
		}

		const bool bKnowledgeNeed = !NeedDef->KnowledgeTerms.IsEmpty();

		if (BaselineAmount <= 0.f && bKnowledgeNeed)
		{
			// Nothing this faction could find out: neither a lack nor a surplus.
			Need.Shortfall = 0.f;
			for (FResourceState& Resource : Resources)
			{
				if (NeedDef->TrackedResource && Resource.ResourceId == NeedDef->TrackedResource->ResourceId)
				{
					Resource.DesiredAmount = 0.f;
				}
			}

			continue;
		}

		if (BaselineAmount <= 0.f)
		{
			BaselineAmount = 1.f;
		}

		FResourceState* TrackedResourceState = nullptr;

		if (NeedDef->TrackedResource)
		{
			for (FResourceState& Resource : Resources)
			{
				if (Resource.ResourceId == NeedDef->TrackedResource->ResourceId)
				{
					TrackedResourceState = &Resource;
					break;
				}
			}
		}

		const float ScoreScale = NeedDef->NeedScoreScale * Need.ScoreScaleMultiplier;
		const float DesiredCoverage =
			FMath::Max(NeedDef->DesiredCoverageRatio, KINDA_SMALL_NUMBER);
		const float DesiredAmount = BaselineAmount * DesiredCoverage;
		const float CoverageRatio = TrackedAmount / BaselineAmount;

		// Coverage past the diminishing point counts for less while income is stable:
		// extra coverage X is worth H * X / (X + H), so it never exceeds H.
		float EffectiveCoverage = CoverageRatio;

		if (
			NeedDef->bDiminishSurplusWhenIncomeStable &&
			Need.bTrackedIncomeStable &&
			CoverageRatio > NeedDef->SurplusDiminishingCoverageRatio
		)
		{
			const float ExcessCoverage =
				CoverageRatio - NeedDef->SurplusDiminishingCoverageRatio;
			const float HalfValueCoverage =
				FMath::Max(NeedDef->SurplusHalfValueCoverage, KINDA_SMALL_NUMBER);

			EffectiveCoverage =
				NeedDef->SurplusDiminishingCoverageRatio +
				HalfValueCoverage * ExcessCoverage / (ExcessCoverage + HalfValueCoverage);
		}

		// 1 when nothing is covered, 0 at the desired coverage, negative for a surplus.
		// The surplus reward is capped so a stockpile can never outweigh other needs.
		const float ResourcePressure = FMath::Clamp(
			(DesiredCoverage - EffectiveCoverage) / DesiredCoverage,
			// Knowing more than was wanted is no stockpile.
			bKnowledgeNeed ? 0.f : -FMath::Max(0.f, NeedDef->MaxSurplusValue),
			1.f
		);

		if (TrackedResourceState)
		{
			TrackedResourceState->DesiredAmount = DesiredAmount;
		}

		// Urgency: escalate the score as coverage falls below desired (reaching MaxUrgencyMultiplier
		// when empty) and damp it as a surplus grows.
		const float CoverageFraction = FMath::Max(0.f, EffectiveCoverage / DesiredCoverage);
		float UrgencyMultiplier = 1.f;

		if (CoverageFraction < 1.f)
		{
			UrgencyMultiplier =
				1.f +
				(FMath::Max(1.f, NeedDef->MaxUrgencyMultiplier) - 1.f) *
				FMath::Pow(
					1.f - CoverageFraction,
					FMath::Max(0.01f, NeedDef->UrgencyCurveExponent)
				);
		}
		else if (NeedDef->SurplusWeightExponent > 0.f)
		{
			UrgencyMultiplier = FMath::Pow(
				1.f / CoverageFraction,
				NeedDef->SurplusWeightExponent
			);
		}

		Need.Value =
			ResourcePressure * ScoreScale * UrgencyMultiplier;

		// Deficit exposure: the cost of a day spent in the current shortfall.
		const float Shortfall = FMath::Clamp(ResourcePressure, 0.f, 1.f);
		Need.Shortfall = Shortfall;

		if (Shortfall > 0.f && NeedDef->DeficitExposureWeight > 0.f)
		{
			float RiskMultiplier = 1.f;

			if (NeedDef->DeficitExposureRiskResource)
			{
				float RiskAmount = 0.f;

				for (const FResourceState& Resource : Resources)
				{
					if (Resource.ResourceId == NeedDef->DeficitExposureRiskResource->ResourceId)
					{
						RiskAmount = Resource.CurrentAmount;
						break;
					}
				}

				RiskMultiplier = FMath::Max(
					0.f,
					1.f + NeedDef->DeficitExposureRiskScale * RiskAmount
				);
			}

			Need.DeficitExposure =
				NeedDef->DeficitExposureWeight *
				ScoreScale *
				FMath::Pow(Shortfall, FMath::Max(1.f, NeedDef->DeficitExposureExponent)) *
				RiskMultiplier;
		}

		if (bLogDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Need Eval | %s | Tracked=%.1f Desired=%.1f Pressure=%.2f Baseline=%.1f Coverage=%.2f EffectiveCoverage=%.2f IncomeStable=%s Urgency=x%.2f Need=%.1f Exposure=%.1f"),
				*Need.NeedId.ToString(),
				TrackedAmount,
				DesiredAmount,
				ResourcePressure,
				BaselineAmount,
				CoverageRatio,
				EffectiveCoverage,
				Need.bTrackedIncomeStable ? TEXT("true") : TEXT("false"),
				UrgencyMultiplier,
				Need.Value,
				Need.DeficitExposure
			);
		}
	}
}

void FPlanningModel::EvaluateGoals(
	TArray<FFactionGoalState>& Goals,
	const TArray<FFactionNeedState>& Needs,
	TConstArrayView<TObjectPtr<UGoalDefinition>> Definitions
)
{
	for (FFactionGoalState& Goal : Goals)
	{
		const UGoalDefinition* MatchingGoalDef = nullptr;

		for (const UGoalDefinition* GoalDef : Definitions)
		{
			if (GoalDef && GoalDef->GoalId == Goal.GoalId)
			{
				MatchingGoalDef = GoalDef;
				break;
			}
		}

		if (!MatchingGoalDef)
		{
			continue;
		}

		float TotalUtility = 0.f;

		for (const UNeedDefinition* RelevantNeedDef : MatchingGoalDef->RelevantNeeds)
		{
			if (!RelevantNeedDef)
			{
				continue;
			}

			for (const FFactionNeedState& Need : Needs)
			{
				if (Need.NeedId == RelevantNeedDef->NeedId)
				{
					TotalUtility += Need.Value;
					break;
				}
			}
		}

		Goal.UtilityScore = TotalUtility * MatchingGoalDef->UtilityWeight;
	}
}

void FPlanningModel::EvaluateActions(
	TArray<FFactionActionState>& Actions,
	const TArray<FFactionGoalState>& Goals
)
{
	for (FFactionActionState& Action : Actions)
	{
		Action.Score = 0.f;

		if (!Action.GoalInfluences.IsEmpty())
		{
			for (
				const FFactionActionGoalInfluenceState& Influence :
				Action.GoalInfluences
			)
			{
				if (
					Influence.GoalId == NAME_None ||
					FMath::IsNearlyZero(Influence.Weight)
				)
				{
					continue;
				}

				for (const FFactionGoalState& Goal : Goals)
				{
					if (Influence.GoalId == Goal.GoalId)
					{
						Action.Score += Goal.UtilityScore * Influence.Weight;
						break;
					}
				}
			}

			continue;
		}

		for (const FFactionGoalState& Goal : Goals)
		{
			if (Action.LinkedGoalId == Goal.GoalId)
			{
				Action.Score = Goal.UtilityScore;
				break;
			}
		}
	}
}

float FPlanningModel::EvaluateDerivedStatFromUnits(
	const FFactionPlanningState& PlanningState,
	const FDerivedStatRule& Rule
) const
{
	if (
		Rule.SourceScope != EDerivedStatSourceScope::Units ||
		!Rule.SourceStat
	)
	{
		return 0.f;
	}

	float TotalValue = 0.f;

	for (const FWorldUnitGroupState& Group : PlanningState.UnitGroups)
	{
		if (Group.Count <= 0.f)
		{
			continue;
		}

		const UUnitDefinition* UnitDef =
			FUnitModel::FindUnitDefinition(Data.UnitDefinitions, Group.UnitTypeId);

		if (!UnitDef)
		{
			continue;
		}

		if (
			!Rule.RequiredUnitTags.IsEmpty() &&
			!UnitDef->UnitTags.HasAll(Rule.RequiredUnitTags)
		)
		{
			continue;
		}

		TotalValue +=
			Group.Count *
			FUnitModel::GetUnitStatValue(UnitDef, Rule.SourceStat) *
			Rule.Weight;
	}

	return TotalValue;
}

float FPlanningModel::EvaluateDerivedStat(
	const FFactionPlanningState& PlanningState,
	const UStatDefinition* StatDef
) const
{
	if (!StatDef || StatDef->DerivedRules.IsEmpty())
	{
		return 0.f;
	}

	float TotalValue = 0.f;

	for (const FDerivedStatRule& Rule : StatDef->DerivedRules)
	{
		TotalValue += EvaluateDerivedStatFromUnits(PlanningState, Rule);
	}

	return TotalValue;
}

float FPlanningModel::GetReservedResourceAmount(
	const FFactionPlanningState& PlanningState,
	const FName& ResourceId
) const
{
	float ReservedAmount = 0.f;

	for (const FResourceState& ReservedResource : PlanningState.ReservedResources)
	{
		if (ReservedResource.ResourceId == ResourceId)
		{
			ReservedAmount += ReservedResource.CurrentAmount;
		}
	}

	return ReservedAmount;
}

void FPlanningModel::SyncDerivedStats(
	FFactionPlanningState& PlanningState
) const
{
	for (FResourceState& Resource : PlanningState.Resources)
	{
		const UStatDefinition* MatchingStat =
			FUnitModel::FindStatDefinition(Data.StatDefinitions, Resource.ResourceId);

		if (!MatchingStat || MatchingStat->DerivedRules.IsEmpty())
		{
			continue;
		}

		Resource.CurrentAmount = FMath::Max(
			0.f,
			EvaluateDerivedStat(PlanningState, MatchingStat) -
				GetReservedResourceAmount(PlanningState, Resource.ResourceId)
		);
	}
}