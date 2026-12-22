#include "Simulation/KnowledgeBookLog.h"

#include "Data/EvaluationRuleDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Simulation/KnowledgeModel.h"

namespace LivingWorldBookLog
{
	/** At most three decimals, and none that say nothing: 120, 0.5, 107.269. */
	static FString DescribeNumber(const float Number)
	{
		FString Text = FString::Printf(TEXT("%.3f"), Number);

		if (Text.Contains(TEXT(".")))
		{
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}

			Text.RemoveFromEnd(TEXT("."));
		}

		return Text == TEXT("-0") ? TEXT("0") : Text;
	}

	static FString DescribeSubject(const FSubjectRef& Subject)
	{
		return Subject.Kind.ToString() + TEXT(" ") + Subject.Id.ToString();
	}

	static FString DescribeValue(const FFactValue& Value)
	{
		switch (Value.Kind)
		{
		case EFactValue::Number:
			return DescribeNumber(Value.Number);

		case EFactValue::Bool:
			return Value.bValue ? TEXT("yes") : TEXT("no");

		case EFactValue::Tags:
		{
			TArray<FString> Names;

			for (const FGameplayTag& Tag : Value.Tags)
			{
				Names.Add(Tag.ToString());
			}

			Names.Sort();
			return Names.IsEmpty() ? TEXT("no tags") : FString::Join(Names, TEXT(", "));
		}

		case EFactValue::Entity:
			return Value.Entity.Id.IsNone() ? TEXT("nobody") : DescribeSubject(Value.Entity);

		case EFactValue::Routes:
		{
			TArray<FString> Routes;

			for (const FKnownRoute& Route : Value.Routes)
			{
				Routes.Add(FString::Printf(
					TEXT("%s (cost %s)"), *Route.ToSiteId.ToString(), *DescribeNumber(Route.Cost)));
			}

			Routes.Sort();
			return Routes.IsEmpty() ? TEXT("no way out") : TEXT("to ") + FString::Join(Routes, TEXT(", "));
		}
		}

		return TEXT("unknown kind of value");
	}

	static const TCHAR* DescribeMethod(const EObservationMethod Method)
	{
		switch (Method)
		{
		case EObservationMethod::Seed: return TEXT("Seed");
		case EObservationMethod::Local: return TEXT("Local");
		case EObservationMethod::Survey: return TEXT("Survey");
		case EObservationMethod::Investigation: return TEXT("Investigation");
		case EObservationMethod::Broadcast: return TEXT("Broadcast");
		case EObservationMethod::External: return TEXT("External");
		case EObservationMethod::Contact: return TEXT("Contact");
		}

		return TEXT("unknown");
	}

	static const TCHAR* DescribeControl(const EInformationControl Control)
	{
		switch (Control)
		{
		case EInformationControl::Public: return TEXT("Public");
		case EInformationControl::Restricted: return TEXT("Restricted");
		case EInformationControl::Confidential: return TEXT("Confidential");
		case EInformationControl::Secret: return TEXT("Secret");
		case EInformationControl::TopSecret: return TEXT("TopSecret");
		}

		return TEXT("unknown");
	}

	static const TCHAR* DescribeMode(const EEvaluationAggregationMode Mode)
	{
		switch (Mode)
		{
		case EEvaluationAggregationMode::Max: return TEXT("Max");
		case EEvaluationAggregationMode::Min: return TEXT("Min");
		case EEvaluationAggregationMode::Sum: return TEXT("Sum");
		case EEvaluationAggregationMode::Average: return TEXT("Average");
		}

		return TEXT("unknown");
	}

	static FString DescribeSource(const FKnowledgeReport& Report, const FName ObserverId)
	{
		return Report.OriginId == ObserverId ? TEXT("itself") : Report.OriginId.ToString();
	}

	static bool IsAnnouncement(const FKnowledgeReport& Report)
	{
		return Report.Method == EObservationMethod::Broadcast;
	}

	static FString DescribeReport(
		const FKnowledgeReport& Report,
		const FName ObserverId,
		const FKnowledgeSettings& Settings,
		const int32 Day
	)
	{
		FKnowledgeFactPolicy Policy;
		FKnowledgeModel::FindFactPolicy(Settings, Report.Key.FactId, Policy);

		const FString Told = Report.Hops > 0
			? FString::Printf(TEXT("told by %s, %d %s"),
				*Report.ViaId.ToString(), Report.Hops, Report.Hops == 1 ? TEXT("retelling") : TEXT("retellings"))
			: TEXT("not retold");

		return FString::Printf(
			TEXT("  %s | %s: %s | confidence %.3f | observed day %d, age %d | source %s | %s | method %s | guard %s | %s"),
			*DescribeSubject(Report.Key.Subject),
			*Report.Key.FactId.ToString(),
			Report.Key.FactId == FKnowledgeModel::FactionSightingFactId && Report.Value.Entity.Id.IsNone()
				? TEXT("no longer where it was last seen") : *DescribeValue(Report.Value),
			FKnowledgeModel::CalculateConfidence(Report, Policy.HalfLifeDays, Day),
			Report.ObservedDay,
			FMath::Max(0, Day - Report.ObservedDay),
			*DescribeSource(Report, ObserverId),
			*Told,
			DescribeMethod(Report.Method),
			DescribeControl(Report.InformationControl),
			IsAnnouncement(Report) ? TEXT("announcement") : TEXT("independent"));
	}

	static FString DescribeReading(const FEvaluationReading& Reading, const FName ObserverId)
	{
		const FKnowledgeReport& Report = *Reading.Report;
		return FString::Printf(TEXT("%s %s %s from %s%s at confidence %.3f, counted as %s"),
			*DescribeSubject(Report.Key.Subject),
			*Report.Key.FactId.ToString(),
			*DescribeValue(Report.Value),
			*DescribeSource(Report, ObserverId),
			IsAnnouncement(Report) ? TEXT(" (announcement)") : TEXT(""),
			Reading.Confidence,
			*DescribeNumber(Reading.Estimate));
	}

	static FString DescribeRule(
		const UEvaluationRuleDefinition& Rule,
		const FName ObserverId,
		const FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		const int32 Day
	)
	{
		TArray<FEvaluationReading> Readings;
		const FEvaluationEvidence Evidence =
			FKnowledgeModel::EvaluateRule(Rule, ObserverId, Book, Settings, Day, &Readings);

		FString Line = FString::Printf(TEXT("  Belief %s = %s | rule %s, %s of %d %s"),
			*Rule.OutputResource->ResourceId.ToString(),
			*DescribeNumber(Evidence.Output),
			*Rule.RuleId.ToString(),
			DescribeMode(Rule.AggregationMode),
			Evidence.ReadingCount,
			Evidence.ReadingCount == 1 ? TEXT("reading") : TEXT("readings"));

		if (Evidence.bUsedFallback)
		{
			Line += FString::Printf(TEXT(" | fallback: no report counts, so the %s %s"),
				Rule.bUsePriorWhenEmpty ? TEXT("prior") : TEXT("minimum"), *DescribeNumber(Evidence.Raw));
		}
		else
		{
			const bool bOneDecides =
				Rule.AggregationMode == EEvaluationAggregationMode::Max ||
				Rule.AggregationMode == EEvaluationAggregationMode::Min;
			TArray<FString> Reasons;

			for (const FEvaluationReading& Reading : Readings)
			{
				// Compared exactly: the aggregate is one of these very numbers.
				if (!bOneDecides || Reading.Estimate == Evidence.Raw)
				{
					Reasons.Add(DescribeReading(Reading, ObserverId));
				}
			}

			Line += (bOneDecides ? TEXT(" | decided by ") : TEXT(" | from ")) + FString::Join(Reasons, TEXT("; "));
		}

		if (Evidence.bFloorRaisedResult)
		{
			Line += FString::Printf(TEXT(" | floor %s applied instead of %s"),
				*DescribeNumber(Rule.MinimumOutputValue), *DescribeNumber(Evidence.Raw));
		}

		if (Rule.EvaluationScalar != 1.f)
		{
			Line += FString::Printf(TEXT(" | multiplied by %s"), *DescribeNumber(Rule.EvaluationScalar));
		}

		return Line;
	}
}

TArray<FString> FKnowledgeBookLog::Describe(
	const FName ObserverId,
	const FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
	const int32 Day
)
{
	using namespace LivingWorldBookLog;

	struct FEntry
	{
		FString Name;
		const FKnowledgeReport* Report = nullptr;
	};

	TArray<FEntry> Entries;

	for (const TMap<FFactKey, FKnowledgeReport>* Collection : { &Book.Claims, &Book.Announcements })
	{
		for (const TPair<FFactKey, FKnowledgeReport>& Held : *Collection)
		{
			Entries.Add({ FKnowledgeModel::DescribeKey(Held.Key), &Held.Value });
		}
	}

	Entries.Sort([](const FEntry& Left, const FEntry& Right)
	{
		return Left.Name != Right.Name
			? Left.Name < Right.Name
			: !IsAnnouncement(*Left.Report) && IsAnnouncement(*Right.Report);
	});

	TArray<const UEvaluationRuleDefinition*> SortedRules;

	for (const UEvaluationRuleDefinition* Rule : Rules)
	{
		if (Rule && Rule->OutputResource && Rule->MetricDefinition)
		{
			SortedRules.Add(Rule);
		}
	}

	SortedRules.Sort([](const UEvaluationRuleDefinition& Left, const UEvaluationRuleDefinition& Right)
	{
		return Left.RuleId.ToString() < Right.RuleId.ToString();
	});

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("Knowledge Book | Day: %d | Faction: %s | Independent reports: %d | Announcements: %d"),
		Day, *ObserverId.ToString(), Book.Claims.Num(), Book.Announcements.Num()));

	for (const FEntry& Entry : Entries)
	{
		Lines.Add(DescribeReport(*Entry.Report, ObserverId, Settings, Day));
	}

	for (const UEvaluationRuleDefinition* Rule : SortedRules)
	{
		Lines.Add(DescribeRule(*Rule, ObserverId, Book, Settings, Day));
	}

	return Lines;
}
