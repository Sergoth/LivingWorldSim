#include "Simulation/KnowledgeModel.h"

#include "Data/EvaluationRuleDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"

#include <cmath>

const FName FKnowledgeModel::FactionSubjectKind(TEXT("Faction"));
const FName FKnowledgeModel::FactionExistsFactId(TEXT("Faction.Exists"));
const FName FKnowledgeModel::FactionTagsFactId(TEXT("Faction.Tags"));

namespace LivingWorldKnowledge
{
	static const TCHAR* const MetricPrefix = TEXT("Metric.");
	constexpr float DefaultMetricHalfLifeDays = 4.f;

	/** Prefixes the simulation owns. A designer fact may not start with one. */
	static const TCHAR* const ReservedPrefixes[] = {
		TEXT("Metric."), TEXT("Faction."), TEXT("Site.") };

	static bool FindBuiltInPolicy(const FName FactId, FKnowledgeFactPolicy& OutPolicy)
	{
		OutPolicy = FKnowledgeFactPolicy();
		OutPolicy.SubjectKind = FKnowledgeModel::FactionSubjectKind;

		if (FactId == FKnowledgeModel::FactionExistsFactId)
		{
			OutPolicy.ValueKind = EFactValue::Bool;
			return true;
		}

		if (FactId == FKnowledgeModel::FactionTagsFactId)
		{
			OutPolicy.ValueKind = EFactValue::Tags;
			return true;
		}

		if (FactId.ToString().StartsWith(MetricPrefix))
		{
			OutPolicy.ValueKind = EFactValue::Number;
			OutPolicy.HalfLifeDays = DefaultMetricHalfLifeDays;
			return true;
		}

		return false;
	}

	/** Canonical text of the active payload, for order-independent tie-breaks. */
	static FString DescribeValue(const FFactValue& Value)
	{
		switch (Value.Kind)
		{
		case EFactValue::Bool:
			return Value.bValue ? TEXT("true") : TEXT("false");

		case EFactValue::Tags:
		{
			TArray<FString> Names;

			for (const FGameplayTag& Tag : Value.Tags)
			{
				Names.Add(Tag.ToString());
			}

			Names.Sort();
			return FString::Join(Names, TEXT(","));
		}

		default:
			return FString::Printf(TEXT("%.9g"), Value.Number);
		}
	}

	/**
	 * Confidence on a logarithmic scale without the shared "today" term. Two
	 * reports of the same fact age at the same rate, so whichever is stronger
	 * now stays stronger, and old reports never underflow to a false tie.
	 */
	static double GetStrength(const FKnowledgeReport& Report, const float HalfLifeDays)
	{
		double Strength =
			std::log2(static_cast<double>(Report.SourceReliability)) +
			std::log2(static_cast<double>(Report.PathReliability));

		if (HalfLifeDays > 0.f)
		{
			Strength += static_cast<double>(Report.ObservedDay) / HalfLifeDays;
		}

		return Strength;
	}

	static bool IsPreferred(
		const FKnowledgeReport& Left,
		const FKnowledgeReport& Right,
		const float HalfLifeDays
	)
	{
		// Compared exactly: an epsilon would make the order intransitive.
		const double LeftStrength = GetStrength(Left, HalfLifeDays);
		const double RightStrength = GetStrength(Right, HalfLifeDays);

		if (LeftStrength != RightStrength)
		{
			return LeftStrength > RightStrength;
		}

		if (Left.ObservedDay != Right.ObservedDay)
		{
			return Left.ObservedDay > Right.ObservedDay;
		}

		if (Left.Hops != Right.Hops)
		{
			return Left.Hops < Right.Hops;
		}

		if (Left.OriginId != Right.OriginId)
		{
			return Left.OriginId.ToString() < Right.OriginId.ToString();
		}

		if (Left.Method != Right.Method)
		{
			return static_cast<uint8>(Left.Method) < static_cast<uint8>(Right.Method);
		}

		if (Left.ViaId != Right.ViaId)
		{
			return Left.ViaId.ToString() < Right.ViaId.ToString();
		}

		const FString LeftValue = DescribeValue(Left.Value);
		const FString RightValue = DescribeValue(Right.Value);

		if (LeftValue != RightValue)
		{
			return LeftValue < RightValue;
		}

		if (Left.SourceReliability != Right.SourceReliability)
		{
			return Left.SourceReliability > Right.SourceReliability;
		}

		return Left.ReceivedDay < Right.ReceivedDay;
	}

	/** Seen by the holder itself: relays and authored reports do not count. */
	static bool IsOwnObservation(const FKnowledgeReport& Report)
	{
		return Report.Hops == 0 && (
			Report.Method == EObservationMethod::Local ||
			Report.Method == EObservationMethod::Survey ||
			Report.Method == EObservationMethod::Investigation);
	}

	static FKnowledgeReport SelectWinner(
		const TArray<FKnowledgeReport>& Candidates,
		const float HalfLifeDays
	)
	{
		// Aging already favours newer reports of anything that changes. For
		// facts that never age, the newest own observation sets a cutoff.
		int32 OldestAcceptedDay = MIN_int32;

		if (HalfLifeDays <= 0.f)
		{
			for (const FKnowledgeReport& Candidate : Candidates)
			{
				if (IsOwnObservation(Candidate))
				{
					OldestAcceptedDay = FMath::Max(OldestAcceptedDay, Candidate.ObservedDay);
				}
			}
		}

		const FKnowledgeReport* Winner = nullptr;

		for (const FKnowledgeReport& Candidate : Candidates)
		{
			if (
				Candidate.ObservedDay >= OldestAcceptedDay &&
				(!Winner || IsPreferred(Candidate, *Winner, HalfLifeDays))
			)
			{
				Winner = &Candidate;
			}
		}

		check(Winner);
		return *Winner;
	}

	static const FKnowledgeReport* FindFactionClaim(
		const FKnowledgeBook& Book,
		const FName SubjectId,
		const FName FactId
	)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = SubjectId;
		Key.FactId = FactId;
		return Book.Claims.Find(Key);
	}

	static bool PassesTagFilters(
		const UEvaluationRuleDefinition& Rule,
		const FKnowledgeBook& Book,
		const FName SubjectId
	)
	{
		if (Rule.RequiredEntityTags.IsEmpty() && Rule.ExcludedEntityTags.IsEmpty())
		{
			return true;
		}

		// An unknown classification proves neither presence nor absence.
		const FKnowledgeReport* Claim =
			FindFactionClaim(Book, SubjectId, FKnowledgeModel::FactionTagsFactId);

		return Claim &&
			Claim->Value.Tags.HasAll(Rule.RequiredEntityTags) &&
			!Claim->Value.Tags.HasAny(Rule.ExcludedEntityTags);
	}

	static bool ValidateFactRow(const FFactDefinition& Row, FString& OutError)
	{
		if (Row.FactId.IsNone() || Row.SubjectKind.IsNone())
		{
			OutError = TEXT("Knowledge.Facts contains a row without a FactId or SubjectKind.");
			return false;
		}

		const FString FactName = Row.FactId.ToString();

		if (!FMath::IsFinite(Row.HalfLifeDays) || Row.HalfLifeDays < 0.f)
		{
			OutError = FString::Printf(TEXT("Knowledge fact '%s' has an invalid HalfLifeDays."), *FactName);
			return false;
		}

		FKnowledgeFactPolicy BuiltIn;

		if (FindBuiltInPolicy(Row.FactId, BuiltIn))
		{
			if (Row.SubjectKind != BuiltIn.SubjectKind || Row.ValueKind != BuiltIn.ValueKind)
			{
				OutError = FString::Printf(
					TEXT("Knowledge fact '%s' is built in, so its SubjectKind and ValueKind cannot be changed."),
					*FactName);
				return false;
			}

			if (Row.FactId == FKnowledgeModel::FactionExistsFactId && Row.HalfLifeDays > 0.f)
			{
				OutError = TEXT("Knowledge fact 'Faction.Exists' cannot age.");
				return false;
			}

			return true;
		}

		for (const TCHAR* Prefix : ReservedPrefixes)
		{
			if (FactName.StartsWith(Prefix))
			{
				OutError = FString::Printf(
					TEXT("Knowledge fact '%s' uses the reserved prefix '%s' but is not a built-in fact."),
					*FactName, Prefix);
				return false;
			}
		}

		return true;
	}

	static bool ValidateSeed(
		const FKnowledgeSeed& Seed,
		const FKnowledgeSettings& Settings,
		const TSet<FName>& FactionIds,
		const TSet<FName>& MetricFactIds,
		FString& OutError
	)
	{
		const FString FactName = Seed.Key.FactId.ToString();
		FKnowledgeFactPolicy Policy;

		if (!FKnowledgeModel::FindFactPolicy(Settings, Seed.Key.FactId, Policy))
		{
			OutError = FString::Printf(TEXT("uses unknown fact '%s'."), *FactName);
			return false;
		}

		if (FactName.StartsWith(MetricPrefix) && !MetricFactIds.Contains(Seed.Key.FactId))
		{
			OutError = FString::Printf(TEXT("uses fact '%s', but no active Resource has that ID."), *FactName);
			return false;
		}

		if (Seed.Key.Subject.Id.IsNone() || Seed.Key.Subject.Kind != Policy.SubjectKind)
		{
			OutError = FString::Printf(
				TEXT("about '%s' needs a subject of kind '%s'."),
				*FactName, *Policy.SubjectKind.ToString());
			return false;
		}

		if (
			Policy.SubjectKind == FKnowledgeModel::FactionSubjectKind &&
			!FactionIds.Contains(Seed.Key.Subject.Id)
		)
		{
			OutError = FString::Printf(
				TEXT("about '%s' names faction '%s', which the scenario does not start."),
				*FactName, *Seed.Key.Subject.Id.ToString());
			return false;
		}

		if (Seed.Value.Kind != Policy.ValueKind)
		{
			OutError = FString::Printf(TEXT("about '%s' has the wrong value kind."), *FactName);
			return false;
		}

		if (Seed.Value.Kind == EFactValue::Number && !FMath::IsFinite(Seed.Value.Number))
		{
			OutError = FString::Printf(TEXT("about '%s' has a value that is not finite."), *FactName);
			return false;
		}

		if (Seed.Key.FactId == FKnowledgeModel::FactionExistsFactId && !Seed.Value.bValue)
		{
			OutError = TEXT("about 'Faction.Exists' must be true. Leave the report out if the faction is unknown.");
			return false;
		}

		if (Seed.AgeDays < 0)
		{
			OutError = FString::Printf(TEXT("about '%s' has a negative AgeDays."), *FactName);
			return false;
		}

		if (!FMath::IsFinite(Seed.Reliability) || Seed.Reliability <= 0.f || Seed.Reliability > 1.f)
		{
			OutError = FString::Printf(TEXT("about '%s' needs a Reliability above 0 and at most 1."), *FactName);
			return false;
		}

		return true;
	}

	static bool ValidateRules(
		TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
		FString& OutError
	)
	{
		TSet<FName> OutputIds;

		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (Rule && Rule->OutputResource)
			{
				OutputIds.Add(Rule->OutputResource->ResourceId);
			}
		}

		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (!Rule)
			{
				continue;
			}

			const FString RuleName = Rule->RuleId.ToString();

			if (!Rule->RequiredRelationshipTags.IsEmpty() || !Rule->ExcludedRelationshipTags.IsEmpty())
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' filters by relationship, which knowledge does not support yet."),
					*RuleName);
				return false;
			}

			if (!FMath::IsFinite(Rule->UnknownMetricPrior))
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' has an UnknownMetricPrior that is not finite."), *RuleName);
				return false;
			}

			// A belief about somebody else's belief would feed back on itself.
			if (Rule->MetricDefinition && OutputIds.Contains(Rule->MetricDefinition->ResourceId))
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' reads '%s', which is itself the output of an evaluation rule."),
					*RuleName, *Rule->MetricDefinition->ResourceId.ToString());
				return false;
			}
		}

		return true;
	}
}

FName FKnowledgeModel::MakeMetricFactId(const FName ResourceId)
{
	return FName(*(FString(LivingWorldKnowledge::MetricPrefix) + ResourceId.ToString()));
}

bool FKnowledgeModel::FindFactPolicy(
	const FKnowledgeSettings& Settings,
	const FName FactId,
	FKnowledgeFactPolicy& OutPolicy
)
{
	for (const FFactDefinition& Row : Settings.Facts)
	{
		if (Row.FactId == FactId)
		{
			OutPolicy.SubjectKind = Row.SubjectKind;
			OutPolicy.ValueKind = Row.ValueKind;
			OutPolicy.HalfLifeDays = Row.HalfLifeDays;
			return true;
		}
	}

	return LivingWorldKnowledge::FindBuiltInPolicy(FactId, OutPolicy);
}

float FKnowledgeModel::CalculateConfidence(
	const FKnowledgeReport& Report,
	const float HalfLifeDays,
	const int32 Day
)
{
	const int32 Age = FMath::Max(0, Day - Report.ObservedDay);
	const double Retention = HalfLifeDays > 0.f
		? FMath::Pow(2.0, -static_cast<double>(Age) / HalfLifeDays)
		: 1.0;

	return static_cast<float>(FMath::Clamp(
		static_cast<double>(Report.SourceReliability) * Report.PathReliability * Retention,
		0.0,
		1.0
	));
}

void FKnowledgeModel::MergeReports(
	FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	TConstArrayView<FKnowledgeReport> Reports
)
{
	using namespace LivingWorldKnowledge;

	TMap<FFactKey, TArray<FKnowledgeReport>> CandidatesByKey;

	for (const FKnowledgeReport& Report : Reports)
	{
		// A report nobody trusts at all carries no information.
		if (Report.SourceReliability > 0.f && Report.PathReliability > 0.f)
		{
			CandidatesByKey.FindOrAdd(Report.Key).Add(Report);
		}
	}

	for (TPair<FFactKey, TArray<FKnowledgeReport>>& Entry : CandidatesByKey)
	{
		FKnowledgeFactPolicy Policy;

		if (!FindFactPolicy(Settings, Entry.Key.FactId, Policy))
		{
			continue;
		}

		if (const FKnowledgeReport* Incumbent = Book.Claims.Find(Entry.Key))
		{
			Entry.Value.Add(*Incumbent);
		}

		Book.Claims.Add(Entry.Key, SelectWinner(Entry.Value, Policy.HalfLifeDays));
	}
}

FEvaluationEvidence FKnowledgeModel::EvaluateRule(
	const UEvaluationRuleDefinition& Rule,
	const FName ObserverId,
	const FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	const int32 Day
)
{
	using namespace LivingWorldKnowledge;

	FEvaluationEvidence Evidence;
	const FName MetricFactId = Rule.MetricDefinition
		? MakeMetricFactId(Rule.MetricDefinition->ResourceId)
		: NAME_None;
	FKnowledgeFactPolicy MetricPolicy;
	FindFactPolicy(Settings, MetricFactId, MetricPolicy);

	// Only subjects the observer has heard of are considered. A strict rule
	// also needs the subject to be positively identified, so a report about
	// somebody never met does not count.
	TArray<FName> Subjects;

	for (const TPair<FFactKey, FKnowledgeReport>& Claim : Book.Claims)
	{
		const FFactKey& Key = Claim.Key;

		if (Key.Subject.Kind != FactionSubjectKind || Key.Subject.Id == ObserverId)
		{
			continue;
		}

		const bool bIdentified = Key.FactId == FactionExistsFactId && Claim.Value.Value.bValue;
		const bool bReported = !Rule.bOnlyKnownEntities && Key.FactId == MetricFactId;

		if (bIdentified || bReported)
		{
			Subjects.AddUnique(Key.Subject.Id);
		}
	}

	// Sums of floats depend on their order, so the order is a fixed one.
	Subjects.Sort([](const FName& Left, const FName& Right)
	{
		return Left.ToString() < Right.ToString();
	});

	// Relationships are rejected at scenario start. Matching nobody is the safe
	// answer if a rule with such a filter ever gets here anyway.
	const bool bSupportedFilters =
		Rule.RequiredRelationshipTags.IsEmpty() && Rule.ExcludedRelationshipTags.IsEmpty();
	float Aggregate = 0.f;

	for (const FName& SubjectId : Subjects)
	{
		if (!bSupportedFilters || !PassesTagFilters(Rule, Book, SubjectId))
		{
			continue;
		}

		++Evidence.EligibleCount;
		const FKnowledgeReport* Reading = FindFactionClaim(Book, SubjectId, MetricFactId);

		if (!Reading)
		{
			continue;
		}

		// The less a report is trusted, the closer the estimate moves to what
		// the rule assumes about somebody it knows nothing about.
		const float Confidence = CalculateConfidence(*Reading, MetricPolicy.HalfLifeDays, Day);
		const float Estimate =
			Confidence * Reading->Value.Number +
			(1.f - Confidence) * Rule.UnknownMetricPrior;
		const bool bFirst = Evidence.ReadingCount == 0;
		++Evidence.ReadingCount;

		switch (Rule.AggregationMode)
		{
		case EEvaluationAggregationMode::Max:
			Aggregate = bFirst ? Estimate : FMath::Max(Aggregate, Estimate);
			break;

		case EEvaluationAggregationMode::Min:
			Aggregate = bFirst ? Estimate : FMath::Min(Aggregate, Estimate);
			break;

		default:
			Aggregate += Estimate;
			break;
		}
	}

	if (Evidence.ReadingCount == 0)
	{
		Evidence.bUsedFallback = true;
		Evidence.Raw = Rule.bUsePriorWhenEmpty
			? Rule.UnknownMetricPrior
			: Rule.MinimumOutputValue;
	}
	else
	{
		Evidence.Raw = Rule.AggregationMode == EEvaluationAggregationMode::Average
			? Aggregate / static_cast<float>(Evidence.ReadingCount)
			: Aggregate;
	}

	Evidence.bFloorRaisedResult = Rule.MinimumOutputValue > Evidence.Raw;
	Evidence.Output =
		FMath::Max(Rule.MinimumOutputValue, Evidence.Raw) * Rule.EvaluationScalar;
	return Evidence;
}

TArray<FBeliefForecastDay> FKnowledgeModel::BuildForecast(
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
	const FName ObserverId,
	const FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const int32 DaysAhead
)
{
	TArray<FBeliefForecastDay> Forecast;
	Forecast.SetNum(FMath::Max(0, DaysAhead) + 1);

	for (int32 Offset = 0; Offset < Forecast.Num(); ++Offset)
	{
		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (Rule && Rule->OutputResource && Rule->MetricDefinition)
			{
				Forecast[Offset].AmountByResource.Add(
					Rule->OutputResource->ResourceId,
					EvaluateRule(*Rule, ObserverId, Book, Settings, Day + Offset).Output
				);
			}
		}
	}

	return Forecast;
}

bool FKnowledgeModel::InitializeWorld(
	const UScenarioDefinition& Scenario,
	TConstArrayView<TObjectPtr<UResourceDefinition>> Resources,
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules,
	FLivingWorldSimulationState& State,
	FString& OutError
)
{
	using namespace LivingWorldKnowledge;

	OutError.Reset();
	State.Knowledge = FKnowledgeWorldState();

	if (!Scenario.bEnableKnowledge)
	{
		return true;
	}

	TSet<FName> MetricFactIds;

	for (const UResourceDefinition* Resource : Resources)
	{
		if (Resource)
		{
			MetricFactIds.Add(MakeMetricFactId(Resource->ResourceId));
		}
	}

	TSet<FName> SeenFactIds;

	for (const FFactDefinition& Row : Scenario.Knowledge.Facts)
	{
		if (!ValidateFactRow(Row, OutError))
		{
			return false;
		}

		if (SeenFactIds.Contains(Row.FactId))
		{
			OutError = FString::Printf(
				TEXT("Knowledge.Facts contains '%s' twice."), *Row.FactId.ToString());
			return false;
		}

		if (Row.FactId.ToString().StartsWith(MetricPrefix) && !MetricFactIds.Contains(Row.FactId))
		{
			OutError = FString::Printf(
				TEXT("Knowledge fact '%s' does not match any active Resource."), *Row.FactId.ToString());
			return false;
		}

		SeenFactIds.Add(Row.FactId);
	}

	if (!ValidateRules(EvaluationRules, OutError))
	{
		return false;
	}

	TSet<FName> FactionIds;

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		FactionIds.Add(Start.FactionId);
	}

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		FFactionInstanceState* Faction = State.Factions.FindByPredicate(
			[&Start](const FFactionInstanceState& Candidate)
			{
				return Candidate.FactionId == Start.FactionId;
			}
		);

		if (!Faction)
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' has no faction to give starting reports to."),
				*Start.FactionId.ToString());
			return false;
		}

		TArray<FKnowledgeReport> Reports;

		for (int32 Index = 0; Index < Start.StartingReports.Num(); ++Index)
		{
			const FKnowledgeSeed& Seed = Start.StartingReports[Index];
			FString SeedError;

			if (!ValidateSeed(Seed, Scenario.Knowledge, FactionIds, MetricFactIds, SeedError))
			{
				OutError = FString::Printf(
					TEXT("FactionStart '%s' StartingReports[%d] %s"),
					*Start.FactionId.ToString(), Index, *SeedError);
				return false;
			}

			FKnowledgeReport Report;
			Report.Key = Seed.Key;
			Report.Value = Seed.Value;
			Report.OriginId = Seed.SourceId.IsNone() ? Start.FactionId : Seed.SourceId;
			Report.ObservedDay = -Seed.AgeDays;
			Report.SourceReliability = Seed.Reliability;
			Report.Method = EObservationMethod::Seed;
			Reports.Add(MoveTemp(Report));
		}

		Faction->Knowledge = FKnowledgeBook();
		MergeReports(Faction->Knowledge, Scenario.Knowledge, Reports);
	}

	State.Knowledge.bEnabled = true;
	State.Knowledge.Settings = Scenario.Knowledge;
	return true;
}
