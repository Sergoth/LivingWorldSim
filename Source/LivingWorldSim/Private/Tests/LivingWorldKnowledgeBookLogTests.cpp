#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeLock.h"
#include "Simulation/KnowledgeBookLog.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldKnowledgeTestWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

// The readable log of what a faction believes, and that it gives nothing away.

namespace LivingWorldKnowledgeBookLogTests
{
	using namespace LivingWorldKnowledgeTestWorld;

	constexpr EAutomationTestFlags BookLogTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Collects the book lines that reach the log while it exists. */
	class FBookLines : public FOutputDevice
	{
	public:
		FBookLines()
		{
			GLog->AddOutputDevice(this);
		}

		virtual ~FBookLines() override
		{
			GLog->RemoveOutputDevice(this);
		}

		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type, const FName& Category) override
		{
			const FString Line(Text);
			if (Category == TEXT("LogTemp") && (Line.StartsWith(TEXT("Knowledge Book")) || Line.StartsWith(TEXT("  "))))
			{
				FScopeLock Lock(&Guard);
				Lines.Add(Line);
			}
		}

		TArray<FString> Take()
		{
			FScopeLock Lock(&Guard);
			return MoveTemp(Lines);
		}

	private:
		FCriticalSection Guard;
		TArray<FString> Lines;
	};

	/** A rule about strength with 40 as both prior and minimum. */
	struct FRule
	{
		TStrongObjectPtr<UResourceDefinition> Strength{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Threat{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UEvaluationRuleDefinition> Rule{ NewDefinition<UEvaluationRuleDefinition>() };

		explicit FRule(FName RuleId = TEXT("LargestThreat"))
		{
			Strength->ResourceId = TEXT("Strength");
			Threat->ResourceId = TEXT("PerceivedThreat");
			Rule->RuleId = RuleId;
			Rule->MetricDefinition = Strength.Get();
			Rule->OutputResource = Threat.Get();
			Rule->UnknownMetricPrior = 40.f;
			Rule->MinimumOutputValue = 40.f;
		}
	};

	FKnowledgeReport MakeReport(const FFactKey& Key, EFactValue Kind, FName OriginId, int32 Day, EObservationMethod Method)
	{
		FKnowledgeReport Report;
		Report.Key = Key;
		Report.Value.Kind = Kind;
		Report.OriginId = OriginId;
		Report.ObservedDay = Day;
		Report.ReceivedDay = Day;
		Report.Method = Method;
		return Report;
	}

	FKnowledgeReport MakeAmount(FName SubjectId, float Amount, int32 Day = 4)
	{
		FKnowledgeReport Report = MakeReport(
			FactionKey(SubjectId, TEXT("Metric.Strength")), EFactValue::Number, TEXT("Observer"), Day, EObservationMethod::Seed);
		Report.Value.Number = Amount;
		return Report;
	}

	void Retell(FKnowledgeReport& Report, FName ViaId, int32 Hops, float PathReliability)
	{
		Report.ViaId = ViaId;
		Report.Hops = Hops;
		Report.PathReliability = PathReliability;
	}

	TArray<FString> Describe(
		const TArray<FKnowledgeReport>& Reports,
		const TArray<TObjectPtr<UEvaluationRuleDefinition>>& Rules,
		int32 Day = 4)
	{
		FKnowledgeBook Book;
		FKnowledgeModel::MergeReports(Book, FKnowledgeSettings(), Reports);
		return FKnowledgeBookLog::Describe(TEXT("Observer"), Book, FKnowledgeSettings(), Rules, Day);
	}
}

// Test bodies live inside the helper namespace so unity builds cannot mix up
// same-named helpers from other test files.
namespace LivingWorldKnowledgeBookLogTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldBookLogLinesTest,
	"LivingWorldSim.Knowledge.BookLog.EveryReportIsOneReadableLine", BookLogTestFlags)

bool FLivingWorldBookLogLinesTest::RunTest(const FString& Parameters)
{
	const FName Observer(TEXT("Observer"));
	TArray<FKnowledgeReport> Reports;

	// Measured four days ago, so half trusted today, and announced this morning.
	Reports.Add(MakeAmount(TEXT("Rival"), 80.f, 0));
	FKnowledgeReport Announced = MakeReport(
		FactionKey(TEXT("Rival"), TEXT("Metric.Strength")), EFactValue::Number, TEXT("Rival"), 4, EObservationMethod::Broadcast);
	Announced.Value.Number = 120.f;
	Announced.SourceReliability = 0.75f;
	Announced.InformationControl = EInformationControl::Public;
	Retell(Announced, TEXT("Rival"), 1, 0.8f);
	Reports.Add(Announced);

	FKnowledgeReport Exits = MakeReport(
		SiteKey(TEXT("Woods"), FKnowledgeModel::SiteExitsFactId), EFactValue::Routes, TEXT("Clan"), 2, EObservationMethod::Local);
	Exits.InformationControl = EInformationControl::Public;
	Exits.Value.Routes.SetNum(2);
	Exits.Value.Routes[0].ToSiteId = TEXT("Cave");
	Exits.Value.Routes[0].Cost = 2.5f;
	Exits.Value.Routes[1].ToSiteId = TEXT("Home");
	Retell(Exits, TEXT("Trader"), 2, 0.64f);
	Reports.Add(Exits);

	FKnowledgeReport Owner = MakeReport(
		SiteKey(TEXT("Home"), FKnowledgeModel::SiteOwnerFactId), EFactValue::Entity, Observer, 4, EObservationMethod::Local);
	Owner.InformationControl = EInformationControl::Secret;
	Reports.Add(Owner);
	FKnowledgeReport Exists = MakeReport(
		FactionKey(TEXT("Rival"), FKnowledgeModel::FactionExistsFactId), EFactValue::Bool, Observer, 3, EObservationMethod::Local);
	Exists.Value.bValue = true;
	Reports.Add(Exists);
	Reports.Add(MakeReport(
		FactionKey(TEXT("Rival"), FKnowledgeModel::FactionTagsFactId), EFactValue::Tags, Observer, 3, EObservationMethod::Local));
	FKnowledgeReport Sighting = MakeReport(
		FactionKey(TEXT("Rival"), FKnowledgeModel::FactionSightingFactId), EFactValue::Entity, Observer, 4, EObservationMethod::Local);
	Sighting.Value.Entity.Kind = FKnowledgeModel::SiteSubjectKind;
	Sighting.Value.Entity.Id = TEXT("Woods");
	Reports.Add(Sighting);

	const FRule Threat;
	const TArray<FString> Expected = {
		TEXT("Knowledge Book | Day: 4 | Faction: Observer | Independent reports: 6 | Announcements: 1"),
		TEXT("  Faction Rival | Faction.Exists: yes | confidence 1.000 | observed day 3, age 1 | source itself | not retold | method Local | guard Restricted | independent"),
		TEXT("  Faction Rival | Faction.Sighting: Site Woods | confidence 1.000 | observed day 4, age 0 | source itself | not retold | method Local | guard Restricted | independent"),
		TEXT("  Faction Rival | Faction.Tags: no tags | confidence 1.000 | observed day 3, age 1 | source itself | not retold | method Local | guard Restricted | independent"),
		TEXT("  Faction Rival | Metric.Strength: 80 | confidence 0.500 | observed day 0, age 4 | source itself | not retold | method Seed | guard Restricted | independent"),
		TEXT("  Faction Rival | Metric.Strength: 120 | confidence 0.600 | observed day 4, age 0 | source Rival | told by Rival, 1 retelling | method Broadcast | guard Public | announcement"),
		TEXT("  Site Home | Site.Owner: nobody | confidence 1.000 | observed day 4, age 0 | source itself | not retold | method Local | guard Secret | independent"),
		TEXT("  Site Woods | Site.Exits: to Cave (cost 2.5), Home (cost 1) | confidence 0.640 | observed day 2, age 2 | source Clan | told by Trader, 2 retellings | method Local | guard Public | independent"),
		TEXT("  Belief PerceivedThreat = 88 | rule LargestThreat, Max of 1 reading | decided by Faction Rival Metric.Strength 120 from Rival (announcement) at confidence 0.600, counted as 88") };

	const TArray<FString> Lines = Describe(Reports, { Threat.Rule.Get() });
	TestEqual(TEXT("One line each"), Lines.Num(), Expected.Num());
	for (int32 Index = 0; Index < FMath::Min(Lines.Num(), Expected.Num()); ++Index)
	{
		TestTrue(*FString::Printf(TEXT("Line %d\n  expected: %s\n  actual:   %s"), Index, *Expected[Index], *Lines[Index]),
			Lines[Index].Equals(Expected[Index], ESearchCase::CaseSensitive));
	}

	Algo::Reverse(Reports);
	TestTrue(TEXT("The order reports arrived in does not show"), Describe(Reports, { Threat.Rule.Get() }) == Lines);
	TestEqual(TEXT("An empty book is only a header"), Describe({}, {}).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldBookLogBeliefTest,
	"LivingWorldSim.Knowledge.BookLog.BeliefsNameTheReportsBehindThem", BookLogTestFlags)

bool FLivingWorldBookLogBeliefTest::RunTest(const FString& Parameters)
{
	const FRule Threat;
	UEvaluationRuleDefinition& Rule = *Threat.Rule;
	auto Belief = [&Rule](const TArray<FKnowledgeReport>& Reports)
	{
		return Describe(Reports, { &Rule }).Last();
	};
	auto Check = [this, &Belief](const TCHAR* Label, const TArray<FKnowledgeReport>& Reports, const FString& Expected)
	{
		const FString Line = Belief(Reports);
		TestTrue(*FString::Printf(TEXT("%s\n  expected: %s\n  actual:   %s"), Label, *Expected, *Line),
			Line.Equals(Expected, ESearchCase::CaseSensitive));
	};
	const FString Clan = TEXT("Faction Clan Metric.Strength 60 from itself at confidence 1.000, counted as 60");
	const FString Rival = TEXT("Faction Rival Metric.Strength 100 from itself at confidence 1.000, counted as 100");
	const TArray<FKnowledgeReport> Two = { MakeAmount(TEXT("Rival"), 100.f), MakeAmount(TEXT("Clan"), 60.f) };

	Check(TEXT("Max names the largest"), Two,
		TEXT("  Belief PerceivedThreat = 100 | rule LargestThreat, Max of 2 readings | decided by ") + Rival);
	Check(TEXT("A tie names both"), { MakeAmount(TEXT("Rival"), 60.f), MakeAmount(TEXT("Clan"), 60.f) },
		TEXT("  Belief PerceivedThreat = 60 | rule LargestThreat, Max of 2 readings | decided by ") + Clan +
		TEXT("; ") + Clan.Replace(TEXT("Clan"), TEXT("Rival")));
	Rule.AggregationMode = EEvaluationAggregationMode::Min;
	Check(TEXT("Min names the smallest"), Two,
		TEXT("  Belief PerceivedThreat = 60 | rule LargestThreat, Min of 2 readings | decided by ") + Clan);
	Rule.AggregationMode = EEvaluationAggregationMode::Sum;
	Rule.EvaluationScalar = 0.5f;
	Check(TEXT("Sum names everybody"), Two,
		TEXT("  Belief PerceivedThreat = 80 | rule LargestThreat, Sum of 2 readings | from ") + Clan + TEXT("; ") + Rival +
		TEXT(" | multiplied by 0.5"));
	Rule.AggregationMode = EEvaluationAggregationMode::Average;
	Rule.EvaluationScalar = 1.f;
	Check(TEXT("Average names everybody"), Two,
		TEXT("  Belief PerceivedThreat = 80 | rule LargestThreat, Average of 2 readings | from ") + Clan + TEXT("; ") + Rival);

	Rule.AggregationMode = EEvaluationAggregationMode::Max;
	Check(TEXT("The floor is mentioned"), { MakeAmount(TEXT("Rival"), 15.f) },
		TEXT("  Belief PerceivedThreat = 40 | rule LargestThreat, Max of 1 reading | decided by Faction Rival Metric.Strength 15 from itself at confidence 1.000, counted as 15 | floor 40 applied instead of 15"));
	Check(TEXT("Without a report the minimum is the fallback"), {},
		TEXT("  Belief PerceivedThreat = 40 | rule LargestThreat, Max of 0 readings | fallback: no report counts, so the minimum 40"));
	Rule.bUsePriorWhenEmpty = true;
	Rule.UnknownMetricPrior = 25.f;
	Check(TEXT("...or the prior, held up by the floor"), {},
		TEXT("  Belief PerceivedThreat = 40 | rule LargestThreat, Max of 0 readings | fallback: no report counts, so the prior 25 | floor 40 applied instead of 25"));
	Rule.bOnlyKnownEntities = true;
	TestTrue(TEXT("A report the rule ignores is not named"),
		Belief(Two).EndsWith(TEXT("Max of 0 readings | fallback: no report counts, so the prior 25 | floor 40 applied instead of 25")));

	const FRule First(TEXT("Alarm"));
	const TArray<FString> Forward = Describe(Two, { &Rule, First.Rule.Get(), nullptr });
	TestTrue(TEXT("Rules are listed by name, in any order"),
		Forward == Describe(Two, { nullptr, First.Rule.Get(), &Rule }) && Forward.Last(1).Contains(TEXT("rule Alarm")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldBookLogHiddenTest,
	"LivingWorldSim.Knowledge.BookLog.HiddenUnitsDoNotShow", BookLogTestFlags)

bool FLivingWorldBookLogHiddenTest::RunTest(const FString& Parameters)
{
	const FName Watchers(TEXT("Watchers"));
	const FName Raiders(TEXT("Raiders"));

	// Raiders hide next to the watchers, or are far away.
	auto Make = [&](bool bNear)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Pass"), TEXT("Remote") });
		World->Connect(TEXT("Camp"), TEXT("Pass"));
		World->Connect(TEXT("Pass"), TEXT("Remote"));
		World->AddFaction(Watchers, TEXT("Camp"), true, World->Crew.Get());
		FWorld::Hide(World->AddFaction(Raiders, bNear ? TEXT("Camp") : TEXT("Remote"), false, World->Crew.Get()), EInformationControl::Secret);
		return World;
	};
	auto Log = [&](FWorld& World)
	{
		return FKnowledgeBookLog::Describe(
			Watchers, World.Faction(Watchers).Knowledge, World.State.Knowledge.Settings, World.Rules, World.State.SimulatedDayCount);
	};
	const FRule Threat;
	const TUniquePtr<FWorld> Near = Make(true);
	const TUniquePtr<FWorld> Far = Make(false);
	Near->Rules = { Threat.Rule.Get() };
	Far->Rules = { Threat.Rule.Get() };
	if (!TestTrue(TEXT("Worlds stage"), Near->Start() && Far->Start()))
	{
		return false;
	}

	// Secret takes four looks, day 0 to day 3.
	for (int32 Day = 0; Day < 3; ++Day)
	{
		TestTrue(TEXT("The watchers are already working on it"), Near->State.Knowledge.EffortByObserver.FindChecked(Watchers).Entries.Num() >
			Far->State.Knowledge.EffortByObserver.FindChecked(Watchers).Entries.Num());
		TestEqual(*FString::Printf(TEXT("Day %d reads as if nobody were there"), Day),
			FString::Join(Log(*Near), TEXT("\n")), FString::Join(Log(*Far), TEXT("\n")));
		Near->NextDay();
		Far->NextDay();
	}
	TestTrue(TEXT("Once found they do show"), FString::Join(Log(*Near), TEXT("\n")).Contains(TEXT("Site.Presence: yes")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldBookLogSwitchTest,
	"LivingWorldSim.Knowledge.BookLog.LoggingChangesNothing", BookLogTestFlags)

bool FLivingWorldBookLogSwitchTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldPhase3BContent;

	FLegacyArrays Content;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Content.Load()))
	{
		return false;
	}

	// The real scenario with knowledge on: everybody can meet, holds an old report
	// about everybody else, and announces its own strength.
	const TStrongObjectPtr<UScenarioDefinition> Scenario(
		DuplicateObject<UScenarioDefinition>(Content.Scenario, GetTransientPackage()));
	Scenario->SetFlags(RF_Transient);
	Scenario->bEnableKnowledge = true;
	Scenario->Knowledge.ContactCost = 6.f;
	const FName MetricId = FKnowledgeModel::MakeMetricFactId(Content.EvaluationRules[0]->MetricDefinition->ResourceId);
	for (FScenarioFactionStart& Start : Scenario->FactionStarts)
	{
		FMetricDisclosure Announce;
		Announce.FactId = MetricId;
		Announce.Mode = EDisclosure::Broadcast;
		Start.Disclosure = { Announce };
		for (const FScenarioFactionStart& Subject : Content.Scenario->FactionStarts)
		{
			if (Subject.FactionId != Start.FactionId)
			{
				FKnowledgeSeed& Seed = Start.StartingReports.AddDefaulted_GetRef();
				Seed.Key = FactionKey(Subject.FactionId, MetricId);
				Seed.Value.Number = 50.f;
				Seed.AgeDays = 2;
			}
		}
	}

	auto Start = [&Content](const UScenarioDefinition* Source)
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Content.Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		Subsystem->LoadScenarioDefinition(Source);
		return Subsystem;
	};
	auto CountHeaders = [](const TArray<FString>& Lines)
	{
		return Lines.FilterByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("Knowledge Book | Day")); }).Num();
	};

	constexpr int32 Days = 5;
	FBookLines Printed;
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Quiet = Start(Scenario.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Logged = Start(Scenario.Get());
	const int32 FactionCount = Logged->GetSimulationState().Factions.Num();
	if (!TestTrue(TEXT("Knowledge is on"), Logged->GetSimulationState().Knowledge.bEnabled && FactionCount > 1))
	{
		return false;
	}
	Logged->SetKnowledgeBookLogging(true);
	// Loading a scenario prints indented lines of its own.
	Printed.Take();
	TArray<FString> Daily;
	for (int32 Day = 1; Day <= Days; ++Day)
	{
		Quiet->RunDailySimulationTick();
		TestEqual(TEXT("Nothing is printed unless asked for"), Printed.Take().Num(), 0);
		Logged->RunDailySimulationTick();
		Daily = Printed.Take();
		TestEqual(*FString::Printf(TEXT("One header per faction on day %d"), Day), CountHeaders(Daily), FactionCount);
		TestEqual(*FString::Printf(TEXT("Logging changes nothing, day %d"), Day),
			OrderInsensitiveFingerprint(Logged->GetSimulationState()),
			OrderInsensitiveFingerprint(Quiet->GetSimulationState()));
	}

	// What the log says a belief is must be what the faction acted on.
	const FFactionInstanceState& Faction = Logged->GetSimulationState().Factions[0];
	const FName OutputId = Content.EvaluationRules[0]->OutputResource->ResourceId;
	const FResourceState* Output = Faction.Resources.FindByPredicate(
		[OutputId](const FResourceState& Resource) { return Resource.ResourceId == OutputId; });
	TArray<FString> OnDemand;
	Quiet->LogKnowledgeBook(Faction.FactionId);
	OnDemand = Printed.Take();
	TestEqual(TEXT("One faction can be asked for, with the daily log off"), CountHeaders(OnDemand), 1);
	TestTrue(TEXT("...and reads as in the daily log"), OnDemand.Num() > 1 && OnDemand.Num() < Daily.Num() &&
		TArray<FString>(Daily.GetData(), OnDemand.Num()) == OnDemand);
	const FString Prefix = FString::Printf(TEXT("  Belief %s = "), *OutputId.ToString());
	const FString* Belief = OnDemand.FindByPredicate([&Prefix](const FString& Line) { return Line.StartsWith(Prefix); });
	TestTrue(TEXT("The belief shown is the stored amount"), Belief && Output &&
		FMath::IsNearlyEqual(FCString::Atof(**Belief + Prefix.Len()), Output->CurrentAmount, 0.001f));
	Quiet->LogKnowledgeBook(NAME_None);
	TestTrue(TEXT("None means everybody"), Printed.Take() == Daily);
	Quiet->LogKnowledgeBook(TEXT("Nobody"));
	TestTrue(TEXT("An unknown faction is one line"),
		Printed.Take() == TArray<FString>{ TEXT("Knowledge Book | There is no faction 'Nobody'.") });

	const TStrongObjectPtr<ULivingWorldSimSubsystem> Off = Start(Content.Scenario);
	Off->SetKnowledgeBookLogging(true);
	Printed.Take();
	Off->RunDailySimulationTick();
	TestEqual(TEXT("With knowledge off the daily log is silent"), Printed.Take().Num(), 0);
	Off->LogKnowledgeBook(NAME_None);
	TestTrue(TEXT("...and says so in one line when asked"),
		Printed.Take() == TArray<FString>{ TEXT("Knowledge Book | Knowledge is off, so no faction keeps a book.") });
	return true;
}

} // namespace LivingWorldKnowledgeBookLogTests

#endif
