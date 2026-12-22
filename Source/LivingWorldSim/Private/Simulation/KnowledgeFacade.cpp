#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/KnowledgeBookLog.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"

namespace LivingWorldKnowledgeFacade
{
	static const TCHAR* DescribeResult(const FSurveyOutcome::EResult Result)
	{
		switch (Result)
		{
		case FSurveyOutcome::EResult::Arrived: return TEXT("arrived");
		case FSurveyOutcome::EResult::OriginLost: return TEXT("lost, nobody is left where it set out");
		case FSurveyOutcome::EResult::RouteBroken: return TEXT("stopped, the way on is not there");
		case FSurveyOutcome::EResult::TooFar: return TEXT("stopped, the way on costs more than its limit");
		}

		return TEXT("unknown");
	}
}

void ULivingWorldSimSubsystem::ObserveWorldForAllFactions()
{
	TArray<FSurveyOutcome> Surveys;
	FKnowledgeObservation::ObserveDay(UnitDefinitions, StatDefinitions, SimulationState, &Surveys);

	// Nothing changes a book for the rest of the day, so this is also what every
	// faction decides from.
	if (bLogKnowledgeBooks && SimulationState.Knowledge.bEnabled)
	{
		LogKnowledgeBook(NAME_None);
	}

	if (!bLogEvaluationDetails)
	{
		return;
	}

	for (const FSurveyOutcome& Outcome : Surveys)
	{
		TArray<FString> Route;

		for (const FName& SiteId : Outcome.Survey.Job.Route)
		{
			Route.Add(SiteId.ToString());
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Survey | Day: %d | Faction: %s | Action: %s | Site: %s | Way: %s | Result: %s | Got to: %s"),
			SimulationState.SimulatedDayCount,
			*Outcome.Survey.ObserverId.ToString(),
			*Outcome.Survey.ActionId.ToString(),
			*Outcome.Survey.Job.SiteId.ToString(),
			*FString::Join(Route, TEXT(" > ")),
			LivingWorldKnowledgeFacade::DescribeResult(Outcome.Result),
			*Outcome.LastSiteId.ToString()
		);
	}

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		TMap<FName, int32> CountByFact;
		int32 ReceivedToday = 0;

		for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
		{
			++CountByFact.FindOrAdd(Claim.Key.FactId);
			ReceivedToday += Claim.Value.Hops > 0 && Claim.Value.ReceivedDay == SimulationState.SimulatedDayCount ? 1 : 0;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Observation | Day: %d | Faction: %s | Sites known: %d | Exits known: %d | Owners known: %d | Presences: %d | Factions identified: %d | Sighted: %d | Classified: %d | Learned from others today: %d | Announcements held: %d"),
			SimulationState.SimulatedDayCount,
			*Faction.FactionName,
			CountByFact.FindRef(FKnowledgeModel::SiteExistsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteExitsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteOwnerFactId),
			CountByFact.FindRef(FKnowledgeModel::SitePresenceFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionExistsFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionSightingFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionTagsFactId),
			ReceivedToday,
			Faction.Knowledge.Announcements.Num()
		);
	}
}

void ULivingWorldSimSubsystem::SetKnowledgeBookLogging(const bool bInLogKnowledgeBooks)
{
	bLogKnowledgeBooks = bInLogKnowledgeBooks;
}

void ULivingWorldSimSubsystem::LogKnowledgeBook(const FName FactionId) const
{
	if (!SimulationState.Knowledge.bEnabled)
	{
		UE_LOG(LogTemp, Log, TEXT("Knowledge Book | Knowledge is off, so no faction keeps a book."));
		return;
	}

	bool bFound = false;

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		if (!FactionId.IsNone() && Faction.FactionId != FactionId)
		{
			continue;
		}

		bFound = true;

		for (const FString& Line : FKnowledgeBookLog::Describe(
			Faction.FactionId,
			Faction.Knowledge,
			SimulationState.Knowledge.Settings,
			EvaluationRuleDefinitions,
			SimulationState.SimulatedDayCount))
		{
			UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
		}
	}

	if (!bFound)
	{
		UE_LOG(LogTemp, Log, TEXT("Knowledge Book | There is no faction '%s'."), *FactionId.ToString());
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

	UpdateExplorationNeeds(Faction);
}

FExplorationView ULivingWorldSimSubsystem::MakeExplorationView(const FFactionInstanceState& Faction) const
{
	const bool bExplores = SimulationState.Knowledge.bEnabled && NeedDefinitions.ContainsByPredicate(
		[](const UNeedDefinition* Need) { return FKnowledgeExploration::IsKnowledgeNeed(Need); });

	if (!bExplores)
	{
		return FExplorationView();
	}

	FPlanningData Means;
	Means.ActionDefinitions = ActionDefinitions;
	Means.UnitDefinitions = UnitDefinitions;
	Means.StatDefinitions = StatDefinitions;
	Means.UnitGroups = SimulationState.UnitGroups;

	return FKnowledgeExploration::BuildView(
		Faction,
		FKnowledgeExploration::FindPresences(SimulationState, Faction),
		SimulationState.Knowledge.EffortByObserver.Find(Faction.FactionId),
		SimulationState.Knowledge.Settings,
		NeedDefinitions,
		ActionDefinitions,
		FPlanningModel(Means).FindUsableSurveys(Faction)
	);
}

void ULivingWorldSimSubsystem::UpdateExplorationNeeds(FFactionInstanceState& Faction) const
{
	const FExplorationView View = MakeExplorationView(Faction);
	FKnowledgeExploration::WriteCoverage(View, {}, Faction.Resources);

	for (const UNeedDefinition* Definition : NeedDefinitions)
	{
		FFactionNeedState* Need = FKnowledgeExploration::IsKnowledgeNeed(Definition)
			? Faction.Needs.FindByPredicate([Definition](const FFactionNeedState& Candidate)
				{
					return Candidate.NeedId == Definition->NeedId;
				})
			: nullptr;

		if (!Need)
		{
			continue;
		}

		Need->ScoreScaleMultiplier =
			FKnowledgeExploration::GetScoreScaleMultiplier(Definition, Faction.Curiosity);

		if (bLogEvaluationDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Exploration | Day: %d | Faction: %s | Need: %s | Known: %.2f of %d sites within reach | Open: %d | Curiosity: %.2f, score scale x%.2f%s"),
				SimulationState.SimulatedDayCount,
				*Faction.FactionName,
				*Need->NeedId.ToString(),
				View.KnownCredit,
				View.Sites.Num(),
				View.OpenSites.Num(),
				Faction.Curiosity,
				Need->ScoreScaleMultiplier,
				View.Sites.IsEmpty() ? TEXT(" | no survey it has the means for") : TEXT("")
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
