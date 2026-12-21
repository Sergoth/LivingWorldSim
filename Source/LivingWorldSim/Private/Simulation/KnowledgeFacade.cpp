#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"

void ULivingWorldSimSubsystem::ObserveWorldForAllFactions()
{
	FKnowledgeObservation::ObserveDay(UnitDefinitions, StatDefinitions, SimulationState);

	if (!bLogEvaluationDetails)
	{
		return;
	}

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		TMap<FName, int32> CountByFact;

		for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
		{
			++CountByFact.FindOrAdd(Claim.Key.FactId);
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Observation | Day: %d | Faction: %s | Sites known: %d | Exits known: %d | Owners known: %d | Presences: %d | Factions identified: %d | Sighted: %d | Classified: %d"),
			SimulationState.SimulatedDayCount,
			*Faction.FactionName,
			CountByFact.FindRef(FKnowledgeModel::SiteExistsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteExitsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteOwnerFactId),
			CountByFact.FindRef(FKnowledgeModel::SitePresenceFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionExistsFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionSightingFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionTagsFactId)
		);
	}
}

void ULivingWorldSimSubsystem::EvaluateBeliefsForFaction(FFactionInstanceState& Faction) const
{
	for (const UEvaluationRuleDefinition* Rule : EvaluationRuleDefinitions)
	{
		if (!Rule || !Rule->OutputResource || !Rule->MetricDefinition)
		{
			continue;
		}

		const FEvaluationEvidence Evidence = FKnowledgeModel::EvaluateRule(
			*Rule,
			Faction.FactionId,
			Faction.Knowledge,
			SimulationState.Knowledge.Settings,
			SimulationState.SimulatedDayCount
		);

		FResourceState* Output = FindResourceState(Faction, Rule->OutputResource);

		if (!Output)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Evaluation Rule '%s' could not write output resource '%s' for faction '%s'."),
				*Rule->RuleId.ToString(),
				*Rule->OutputResource->ResourceId.ToString(),
				*Faction.FactionName
			);
			continue;
		}

		const float OldAmount = Output->CurrentAmount;
		Output->CurrentAmount = Evidence.Output;

		if (bLogEvaluationDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Belief Evaluation | Day: %d | Faction: %s | Rule: %s | Resource: %s | %.1f -> %.1f | Raw: %.1f | Readings: %d of %d eligible | Fallback: %s | Floor raised: %s"),
				SimulationState.SimulatedDayCount,
				*Faction.FactionName,
				*Rule->RuleId.ToString(),
				*Rule->OutputResource->ResourceId.ToString(),
				OldAmount,
				Evidence.Output,
				Evidence.Raw,
				Evidence.ReadingCount,
				Evidence.EligibleCount,
				Evidence.bUsedFallback ? TEXT("yes") : TEXT("no"),
				Evidence.bFloorRaisedResult ? TEXT("yes") : TEXT("no")
			);
		}
	}
}

TArray<FBeliefForecastDay> ULivingWorldSimSubsystem::MakeBeliefForecast(
	const FFactionInstanceState& Faction,
	const int32 DaysAhead
) const
{
	if (!SimulationState.Knowledge.bEnabled)
	{
		return {};
	}

	return FKnowledgeModel::BuildForecast(
		EvaluationRuleDefinitions,
		Faction.FactionId,
		Faction.Knowledge,
		SimulationState.Knowledge.Settings,
		SimulationState.SimulatedDayCount,
		DaysAhead
	);
}
