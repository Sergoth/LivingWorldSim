#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ActorTraits.h"
#include "Simulation/KnowledgeBookLog.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"
#include "Simulation/KnowledgeQueries.h"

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
		case FSurveyOutcome::EResult::SubjectNotFound: return TEXT("arrived, but did not find whom it was looking for");
		case FSurveyOutcome::EResult::NotIdentifiedYet: return TEXT("arrived, but could not find out yet who they are");
		}

		return TEXT("unknown");
	}
}

void ULivingWorldSimSubsystem::ObserveWorldForAllFactions()
{
	TArray<FSurveyOutcome> Surveys;
	TArray<FIdentification> Identified;
	FKnowledgeObservation::ObserveDay(UnitDefinitions, StatDefinitions, SimulationState, &Surveys, &Identified);

	// Learning a name changes nothing about the plan to go there, only what it is called.
	for (const FIdentification& Known : Identified)
	{
		if (FHorizonPlanCommitment* Plan = PlanCommitments.Find(Known.ObserverId))
		{
			for (FHorizonPlanCommitmentDay& Day : Plan->Days)
			{
				for (FKnowledgeJob& Job : Day.KnowledgeJobs)
				{
					Job.SubjectId = Job.SubjectId == Known.StandInId ? Known.FactionId : Job.SubjectId;
				}
			}
		}
	}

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

	for (const FIdentification& Known : Identified)
	{
		UE_LOG(LogTemp, Warning, TEXT("Identified | Day: %d | Faction: %s | %s is %s"),
			SimulationState.SimulatedDayCount,
			*Known.ObserverId.ToString(), *Known.StandInId.ToString(), *Known.FactionId.ToString());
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
			TEXT("%s | Day: %d | Faction: %s | Action: %s | Site: %s | Looking for: %s | Way: %s | Result: %s | Got to: %s"),
			Outcome.Survey.Effect.Mode == EKnowledgeMode::Contact ? TEXT("Contact")
				: Outcome.Survey.Effect.Mode == EKnowledgeMode::Investigate ? TEXT("Investigation") : TEXT("Survey"),
			SimulationState.SimulatedDayCount,
			*Outcome.Survey.ObserverId.ToString(),
			*Outcome.Survey.ActionId.ToString(),
			*Outcome.Survey.Job.SiteId.ToString(),
			!Outcome.Survey.Job.SeeksSomebody() ? TEXT("the site itself")
				: Outcome.Survey.Job.SubjectId.IsNone() ? TEXT("whoever is there")
				: *Outcome.Survey.Job.SubjectId.ToString(),
			*FString::Join(Route, TEXT(" > ")),
			LivingWorldKnowledgeFacade::DescribeResult(Outcome.Result),
			*Outcome.LastSiteId.ToString()
		);
	}

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		TMap<FName, int32> CountByFact;
		int32 ReceivedToday = 0;
		int32 Unknown = 0;

		for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
		{
			// A report that nobody is there, or no longer where they were, is not one more of them.
			const bool bNobody =
				(Claim.Key.FactId == FKnowledgeModel::SitePresenceFactId && !Claim.Value.Value.bValue) ||
				(Claim.Key.FactId == FKnowledgeModel::FactionSightingFactId && Claim.Value.Value.Entity.Id.IsNone());
			CountByFact.FindOrAdd(Claim.Key.FactId) += bNobody ? 0 : 1;
			Unknown += Claim.Key.FactId == FKnowledgeModel::FactionExistsFactId &&
				FKnowledgeIdentity::IsStandIn(Claim.Key.Subject.Id) ? 1 : 0;
			ReceivedToday += Claim.Value.Hops > 0 && Claim.Value.ReceivedDay == SimulationState.SimulatedDayCount ? 1 : 0;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Observation | Day: %d | Faction: %s | Sites known: %d | Exits known: %d | Owners known: %d | Presences: %d | Factions identified: %d | Unknown groups: %d | Sighted: %d | Classified: %d | Learned from others today: %d | Announcements held: %d"),
			SimulationState.SimulatedDayCount,
			*Faction.FactionName,
			CountByFact.FindRef(FKnowledgeModel::SiteExistsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteExitsFactId),
			CountByFact.FindRef(FKnowledgeModel::SiteOwnerFactId),
			CountByFact.FindRef(FKnowledgeModel::SitePresenceFactId),
			CountByFact.FindRef(FKnowledgeModel::FactionExistsFactId) - Unknown,
			Unknown,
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

const FFactionInstanceState* ULivingWorldSimSubsystem::FindObserver(
	const FName ObserverId,
	EKnowledgeAnswer& OutAnswer
) const
{
	if (!SimulationState.Knowledge.bEnabled)
	{
		OutAnswer = EKnowledgeAnswer::KnowledgeOff;
		return nullptr;
	}

	const FFactionInstanceState* Observer = SimulationState.Factions.FindByPredicate(
		[ObserverId](const FFactionInstanceState& Faction) { return Faction.FactionId == ObserverId; });
	OutAnswer = Observer ? EKnowledgeAnswer::Found : EKnowledgeAnswer::UnknownFaction;
	return Observer;
}

EKnowledgeAnswer ULivingWorldSimSubsystem::TryGetBelief(
	const FName ObserverId,
	const FFactKey& Key,
	FKnowledgeReport& OutReport,
	float& OutConfidence
) const
{
	FKnowledgeBelief Belief;
	EKnowledgeAnswer Answer;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Answer))
	{
		Answer = FKnowledgeQueries::FindBelief(
			*Self, SimulationState.Knowledge.Settings, SimulationState.SimulatedDayCount, Key, Belief);
	}

	OutReport = Belief.Report;
	OutConfidence = Belief.Confidence;
	return Answer;
}

TArray<FKnowledgeBelief> ULivingWorldSimSubsystem::GetBeliefs(
	const FName ObserverId,
	const FSubjectRef& About
) const
{
	EKnowledgeAnswer Answer;
	const FFactionInstanceState* Self = FindObserver(ObserverId, Answer);
	return Self
		? FKnowledgeQueries::GetBeliefs(
			*Self, SimulationState.Knowledge.Settings, SimulationState.SimulatedDayCount, About)
		: TArray<FKnowledgeBelief>();
}

FMetricEvidence ULivingWorldSimSubsystem::GetMetricEvidence(const FName ObserverId, const FFactKey& Key) const
{
	FMetricEvidence Evidence;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Evidence.Answer))
	{
		Evidence = FKnowledgeQueries::GetMetricEvidence(
			*Self, SimulationState.Knowledge.Settings, SimulationState.SimulatedDayCount, Key);
	}

	return Evidence;
}

FKnowledgeEvaluation ULivingWorldSimSubsystem::GetEvaluationEvidence(
	const FName ObserverId,
	const FName RuleId
) const
{
	FKnowledgeEvaluation Result;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Result.Answer))
	{
		const TObjectPtr<UEvaluationRuleDefinition>* Rule = EvaluationRuleDefinitions.FindByPredicate(
			[RuleId](const UEvaluationRuleDefinition* Candidate) { return Candidate && Candidate->RuleId == RuleId; });

		if (Rule)
		{
			Result = FKnowledgeQueries::Evaluate(
				*Self, SimulationState.Knowledge.Settings, SimulationState.SimulatedDayCount, **Rule);
		}
		else
		{
			Result.Answer = EKnowledgeAnswer::UnknownDefinition;
		}
	}

	return Result;
}

FKnowledgeCoverage ULivingWorldSimSubsystem::GetKnowledgeCoverage(const FName ObserverId, const FName NeedId) const
{
	FKnowledgeCoverage Coverage;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Coverage.Answer))
	{
		Coverage = FKnowledgeQueries::GetCoverage(MakeExplorationView(*Self), NeedId);
	}

	return Coverage;
}

FKnownFrontier ULivingWorldSimSubsystem::GetKnownFrontier(const FName ObserverId) const
{
	FKnownFrontier Frontier;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Frontier.Answer))
	{
		Frontier = FKnowledgeQueries::GetFrontier(MakeExplorationView(*Self));
	}

	return Frontier;
}

FInvestigationTargets ULivingWorldSimSubsystem::GetInvestigationTargets(const FName ObserverId) const
{
	FInvestigationTargets Targets;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Targets.Answer))
	{
		Targets = FKnowledgeQueries::GetTargets(MakeExplorationView(*Self));
	}

	return Targets;
}

FDiscoveryProgress ULivingWorldSimSubsystem::GetDiscoveryProgress(const FName ObserverId, const FFactKey& Key) const
{
	FDiscoveryProgress Progress;

	if (const FFactionInstanceState* Self = FindObserver(ObserverId, Progress.Answer))
	{
		Progress = FKnowledgeQueries::GetProgress(
			*Self,
			SimulationState.Knowledge.EffortByObserver.Find(ObserverId),
			SimulationState.Knowledge.Settings,
			Key);
	}

	return Progress;
}

bool ULivingWorldSimSubsystem::SubmitObservation(
	const FName ObserverId,
	const FKnowledgeSeed& Seed,
	FString& OutError
)
{
	FSubmittedReport Submitted;
	Submitted.ObserverId = ObserverId;
	Submitted.DueDay = SimulationState.SimulatedDayCount + 1;

	if (!FKnowledgeModel::MakeSubmittedReport(SimulationState, ObserverId, Seed, Submitted.Report, OutError))
	{
		UE_LOG(LogTemp, Warning, TEXT("SubmitObservation refused: %s"), *OutError);
		return false;
	}

	SimulationState.Knowledge.SubmittedReports.Add(MoveTemp(Submitted));
	return true;
}

bool ULivingWorldSimSubsystem::ReportContact(
	const FName ObserverId,
	const FName TargetId,
	const bool bNoticed,
	const float Reliability,
	FString& OutError
)
{
	FReportedContact Contact;

	if (!FKnowledgeIdentity::MakeReportedContact(
		SimulationState, ObserverId, TargetId, bNoticed, Reliability, Contact, OutError))
	{
		UE_LOG(LogTemp, Warning, TEXT("ReportContact refused: %s"), *OutError);
		return false;
	}

	SimulationState.Knowledge.ReportedContacts.Add(Contact);
	return true;
}

bool ULivingWorldSimSubsystem::IsUnknownGroup(const FName SubjectId)
{
	return FKnowledgeIdentity::IsStandIn(SubjectId);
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

int32 ULivingWorldSimSubsystem::GetPlannedDaysAhead() const
{
	int32 LongestDuration = 1;
	for (const UActionDefinition* Action : ActionDefinitions)
	{
		LongestDuration = FMath::Max(LongestDuration, Action ? Action->DurationDays : 0);
	}
	return FMath::Max(1, PlanningHorizonTicks) + LongestDuration;
}

FExplorationView ULivingWorldSimSubsystem::MakeExplorationView(
	const FFactionInstanceState& Faction, const int32 DaysAhead) const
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
		// The only place that resolves it. Needs, planning and queries all read this view.
		FActorTraits::Forecast(SimulationState, TraitDefinitions, TraitRules, FActorTraits::MakeFaction(Faction.FactionId),
			FKnowledgeExploration::GetCuriosityTarget(), DaysAhead),
		FKnowledgeExploration::FindPresences(SimulationState, Faction),
		SimulationState.Knowledge.EffortByObserver.Find(Faction.FactionId),
		SimulationState.Knowledge.Settings,
		SimulationState.SimulatedDayCount,
		NeedDefinitions,
		ActionDefinitions,
		FPlanningModel(Means).FindUsableKnowledgeActions(Faction)
	);
}

void ULivingWorldSimSubsystem::UpdateExplorationNeeds(FFactionInstanceState& Faction) const
{
	const FExplorationView View = MakeExplorationView(Faction);
	FKnowledgeExploration::WriteCoverage(View, {}, 0, Faction.Resources);

	if (bLogEvaluationDetails)
	{
		for (const FReadingTarget& Target : View.Targets)
		{
			TArray<FString> Areas;

			for (const FBelievedArea& Area : Target.Areas)
			{
				Areas.Add(Area.SiteId.ToString());
			}

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Investigation target | Day: %d | Faction: %s | Subject: %s | To find out: %s | Look at: %s | Reading: %s | Effort: %d of %d expected"),
				SimulationState.SimulatedDayCount,
				*Faction.FactionName,
				Target.SubjectId.IsNone() ? TEXT("whoever is there") : *Target.SubjectId.ToString(),
				*Target.FactId.ToString(),
				Areas.IsEmpty() ? TEXT("no trace left") : *FString::Join(Areas, TEXT(", ")),
				Target.bHasReading
					? *FString::Printf(TEXT("%d days old, confidence %.3f"), Target.AgeDays, Target.GetConfidence(0))
					: TEXT("none"),
				Target.Spent,
				Target.Required
			);
		}
	}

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
			FKnowledgeExploration::GetScoreScaleMultiplier(Definition, View.Curiosity);

		const FExplorationNeed* Counted = View.Needs.FindByPredicate(
			[Definition](const FExplorationNeed& Candidate) { return Candidate.NeedId == Definition->NeedId; });

		if (bLogEvaluationDetails && Counted)
		{
			ETraitBaseSource BaseSource;
			double Known = 0.0;
			double Reachable = 0.0;
			FKnowledgeExploration::GetCoverage(View, *Counted, {}, 0, Known, Reachable);
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Exploration | Day: %d | Faction: %s | Need: %s | Known: %.2f of %.2f | Sites within reach: %d, open: %d | Groups to look into: %d | Curiosity: %.2f (base %.2f), score scale x%.2f%s"),
				SimulationState.SimulatedDayCount,
				*Faction.FactionName,
				*Need->NeedId.ToString(),
				Known,
				Reachable,
				View.Sites.Num(),
				View.OpenSites.Num(),
				View.Targets.Num(),
				View.Curiosity,
				FActorTraits::GetBase(SimulationState, FActorTraits::MakeFaction(Faction.FactionId),
					FKnowledgeExploration::GetCuriosityTarget(), BaseSource),
				Need->ScoreScaleMultiplier,
				Reachable <= 0.0 ? TEXT(" | nothing it has the means to find out") : TEXT("")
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
