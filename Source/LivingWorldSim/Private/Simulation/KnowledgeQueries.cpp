#include "Simulation/KnowledgeQueries.h"

#include "Data/EvaluationRuleDefinition.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/KnowledgeIdentity.h"
#include "Simulation/KnowledgeModel.h"

namespace LivingWorldKnowledgeQueries
{
	static FKnowledgeBelief MakeBelief(
		const FKnowledgeReport& Report,
		const FKnowledgeSettings& Settings,
		const int32 Day
	)
	{
		FKnowledgeFactPolicy Policy;
		FKnowledgeModel::FindFactPolicy(Settings, Report.Key.FactId, Policy);

		FKnowledgeBelief Belief;
		Belief.Report = Report;
		Belief.Confidence = FKnowledgeModel::CalculateConfidence(Report, Policy.HalfLifeDays, Day);
		Belief.bAnnouncement = Report.Method == EObservationMethod::Broadcast;
		return Belief;
	}

	/** Looks before it asks, so that a misspelt fact is not taken for one nobody knows. */
	static bool IsFactOfSubject(
		const FFactionInstanceState& Self,
		const FKnowledgeSettings& Settings,
		const FFactKey& Key,
		FKnowledgeFactPolicy& OutPolicy
	)
	{
		if (!FKnowledgeModel::FindFactPolicy(Settings, Key.FactId, OutPolicy) ||
			OutPolicy.SubjectKind != Key.Subject.Kind)
		{
			return false;
		}

		// Every amount has a policy, even one of a resource nobody has heard of. Factions
		// carry an entry for each resource there is, so their own list settles it.
		return !FKnowledgeModel::IsMetricFact(Key.FactId) || Self.Resources.ContainsByPredicate(
			[&Key](const FResourceState& Entry)
			{
				return FKnowledgeModel::MakeMetricFactId(Entry.ResourceId) == Key.FactId;
			});
	}

	static bool HasHeardOf(const FKnowledgeBook& Book, const FSubjectRef& Subject)
	{
		FFactKey Existence;
		Existence.Subject = Subject;
		Existence.FactId = Subject.Kind == FKnowledgeModel::SiteSubjectKind
			? FKnowledgeModel::SiteExistsFactId
			: FKnowledgeModel::FactionExistsFactId;
		return Book.Claims.Contains(Existence);
	}
}

EKnowledgeAnswer FKnowledgeQueries::FindBelief(
	const FFactionInstanceState& Self,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const FFactKey& Key,
	FKnowledgeBelief& OutBelief
)
{
	using namespace LivingWorldKnowledgeQueries;

	OutBelief = FKnowledgeBelief();
	FKnowledgeFactPolicy Policy;

	if (!IsFactOfSubject(Self, Settings, Key, Policy))
	{
		return EKnowledgeAnswer::UnknownDefinition;
	}

	const FKnowledgeReport* Report = FKnowledgeModel::FindBestReport(Self.Knowledge, Key, Policy.HalfLifeDays);

	if (!Report)
	{
		return EKnowledgeAnswer::NoEvidence;
	}

	OutBelief = MakeBelief(*Report, Settings, Day);
	return EKnowledgeAnswer::Found;
}

FMetricEvidence FKnowledgeQueries::GetMetricEvidence(
	const FFactionInstanceState& Self,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const FFactKey& Key
)
{
	using namespace LivingWorldKnowledgeQueries;

	FMetricEvidence Evidence;
	FKnowledgeFactPolicy Policy;

	if (!FKnowledgeModel::IsMetricFact(Key.FactId) || !IsFactOfSubject(Self, Settings, Key, Policy))
	{
		Evidence.Answer = EKnowledgeAnswer::UnknownDefinition;
		return Evidence;
	}

	if (const FKnowledgeReport* Claim = Self.Knowledge.Claims.Find(Key))
	{
		Evidence.bHasIndependent = true;
		Evidence.Independent = MakeBelief(*Claim, Settings, Day);
	}

	if (const FKnowledgeReport* Announced = Self.Knowledge.Announcements.Find(Key))
	{
		Evidence.bHasAnnouncement = true;
		Evidence.Announcement = MakeBelief(*Announced, Settings, Day);
	}

	Evidence.Answer = Evidence.bHasIndependent || Evidence.bHasAnnouncement
		? EKnowledgeAnswer::Found
		: EKnowledgeAnswer::NoEvidence;
	return Evidence;
}

TArray<FKnowledgeBelief> FKnowledgeQueries::GetBeliefs(
	const FFactionInstanceState& Self,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const FSubjectRef& About
)
{
	struct FEntry
	{
		FString Name;
		FKnowledgeBelief Belief;
	};

	TArray<FEntry> Entries;

	for (const TMap<FFactKey, FKnowledgeReport>* Collection : { &Self.Knowledge.Claims, &Self.Knowledge.Announcements })
	{
		for (const TPair<FFactKey, FKnowledgeReport>& Held : *Collection)
		{
			if (About.Id.IsNone() || Held.Key.Subject == About)
			{
				Entries.Add({
					FKnowledgeModel::DescribeKey(Held.Key),
					LivingWorldKnowledgeQueries::MakeBelief(Held.Value, Settings, Day) });
			}
		}
	}

	Entries.Sort([](const FEntry& Left, const FEntry& Right)
	{
		return Left.Name != Right.Name
			? Left.Name < Right.Name
			: !Left.Belief.bAnnouncement && Right.Belief.bAnnouncement;
	});

	TArray<FKnowledgeBelief> Beliefs;
	Beliefs.Reserve(Entries.Num());

	for (FEntry& Entry : Entries)
	{
		Beliefs.Add(MoveTemp(Entry.Belief));
	}

	return Beliefs;
}

FKnowledgeEvaluation FKnowledgeQueries::Evaluate(
	const FFactionInstanceState& Self,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const UEvaluationRuleDefinition& Rule
)
{
	TArray<FEvaluationReading> Readings;
	FKnowledgeEvaluation Result;
	Result.Answer = EKnowledgeAnswer::Found;
	Result.Evidence = FKnowledgeModel::EvaluateRule(
		Rule, Self.FactionId, Self.Knowledge, Settings, Day, &Readings);

	for (const FEvaluationReading& Reading : Readings)
	{
		FCountedReading& Counted = Result.Readings.AddDefaulted_GetRef();
		Counted.Belief = LivingWorldKnowledgeQueries::MakeBelief(*Reading.Report, Settings, Day);
		Counted.CountedAs = Reading.Estimate;
	}

	return Result;
}

FKnowledgeCoverage FKnowledgeQueries::GetCoverage(const FExplorationView& View, const FName NeedId)
{
	FKnowledgeCoverage Coverage;
	const FExplorationNeed* Need = View.Needs.FindByPredicate(
		[NeedId](const FExplorationNeed& Candidate) { return Candidate.NeedId == NeedId; });

	if (!Need)
	{
		Coverage.Answer = EKnowledgeAnswer::UnknownDefinition;
		return Coverage;
	}

	double Known = 0.0;
	double Reachable = 0.0;
	FKnowledgeExploration::GetCoverage(View, *Need, {}, 0, Known, Reachable);
	Coverage.Answer = EKnowledgeAnswer::Found;
	Coverage.Known = static_cast<float>(Known);
	Coverage.Reachable = static_cast<float>(Reachable);
	Coverage.Share = Reachable > 0.0 ? static_cast<float>(Known / Reachable) : 0.f;
	Coverage.DesiredShare = static_cast<float>(Need->DesiredCoverage);
	return Coverage;
}

FKnownFrontier FKnowledgeQueries::GetFrontier(const FExplorationView& View)
{
	FKnownFrontier Frontier;

	for (int32 Index = 0; Index < View.Sites.Num(); ++Index)
	{
		const FFrontierSite& Source = View.Sites[Index];
		FKnownFrontierSite& Site = Frontier.Sites.AddDefaulted_GetRef();
		Site.SiteId = Source.SiteId;
		Site.bExitsKnown = Source.bExitsKnown;
		Site.bOwnerKnown = Source.bOwnerKnown;
		Site.bSurveyed = Source.bExitsKnown && Source.bOwnerKnown;
		Site.bReachable = Source.bReachable;

		if (Source.bReachable)
		{
			Site.RouteCost = static_cast<float>(Source.RouteCost);
			Site.Route = View.MakeRoute(Index);
		}
	}

	Frontier.Answer = Frontier.Sites.IsEmpty() ? EKnowledgeAnswer::NoEvidence : EKnowledgeAnswer::Found;
	return Frontier;
}

FInvestigationTargets FKnowledgeQueries::GetTargets(const FExplorationView& View)
{
	FInvestigationTargets Result;

	for (const FReadingTarget& Source : View.Targets)
	{
		FInvestigationTarget& Target = Result.Targets.AddDefaulted_GetRef();
		Target.SubjectId = Source.SubjectId;
		Target.bIdentified = !Source.SubjectId.IsNone() && !FKnowledgeIdentity::IsStandIn(Source.SubjectId);
		Target.FactId = Source.FactId;
		Target.bHasReading = Source.bHasReading;
		Target.Confidence = Source.bHasReading ? static_cast<float>(Source.GetConfidence(0)) : 0.f;
		Target.AgeDays = Source.AgeDays;
		Target.EffortSpent = Source.Spent;
		Target.EffortExpected = Source.Required;

		for (const FBelievedArea& Area : Source.Areas)
		{
			FKnownWhereabouts& Place = Target.Whereabouts.AddDefaulted_GetRef();
			Place.SiteId = Area.SiteId;
			Place.bHasRoute = Area.bHasRoute;
			Place.RouteCost = static_cast<float>(Area.RouteCost);
			Place.Route = Area.Route;
		}
	}

	Result.Answer = Result.Targets.IsEmpty() ? EKnowledgeAnswer::NoEvidence : EKnowledgeAnswer::Found;
	return Result;
}

FDiscoveryProgress FKnowledgeQueries::GetProgress(
	const FFactionInstanceState& Self,
	const FDiscoveryLedger* Effort,
	const FKnowledgeSettings& Settings,
	const FFactKey& Key
)
{
	using namespace LivingWorldKnowledgeQueries;

	FDiscoveryProgress Progress;
	FKnowledgeFactPolicy Policy;

	// Nobody holds a report about a name, but one can be on the way to it.
	const bool bName = Key.FactId == FKnowledgeModel::FactionIdentityFactId &&
		Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind;

	if (!bName && !IsFactOfSubject(Self, Settings, Key, Policy))
	{
		Progress.Answer = EKnowledgeAnswer::UnknownDefinition;
		return Progress;
	}

	// Decided by the fact alone, before anything is looked up. An answer that differed
	// between an empty site and one where somebody hides would give them away.
	const bool bMayBeTold = bName ||
		Key.FactId == FKnowledgeModel::SiteExitsFactId ||
		Key.FactId == FKnowledgeModel::SiteOwnerFactId ||
		Key.FactId == FKnowledgeModel::FactionTagsFactId ||
		FKnowledgeModel::IsMetricFact(Key.FactId);

	if (!bMayBeTold)
	{
		Progress.Answer = EKnowledgeAnswer::NotTold;
		return Progress;
	}

	if (!HasHeardOf(Self.Knowledge, Key.Subject))
	{
		return Progress;
	}

	const FEffortEstimate Estimate = FKnowledgeExploration::EstimateEffort(Self, Effort, Settings, Key);
	Progress.Answer = EKnowledgeAnswer::Found;
	Progress.EffortSpent = Estimate.Spent;
	Progress.EffortExpected = Estimate.Required;
	return Progress;
}
