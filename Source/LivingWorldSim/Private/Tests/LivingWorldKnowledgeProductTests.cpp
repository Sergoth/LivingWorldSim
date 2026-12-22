#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"

// The controlled runs and the size limits of the specification that no other test covers.
// Times and sizes are reported, not asserted: they depend on the machine and the build.

namespace LivingWorldKnowledgeProductTests
{
	constexpr EAutomationTestFlags ProductTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeTestWorld;

	const TCHAR* const StrengthFact = TEXT("Metric.Strength");

	FName Numbered(const TCHAR* Prefix, int32 Index)
	{
		return FName(*FString::Printf(TEXT("%s%04d"), Prefix, Index));
	}

	/** Memory a book really takes, containers and all. */
	SIZE_T MeasureBook(const FKnowledgeBook& Book)
	{
		SIZE_T Bytes = 0;
		for (const TMap<FFactKey, FKnowledgeReport>* Collection : { &Book.Claims, &Book.Announcements })
		{
			Bytes += Collection->GetAllocatedSize();
			for (const TPair<FFactKey, FKnowledgeReport>& Entry : *Collection)
			{
				Bytes += Entry.Value.Value.Routes.GetAllocatedSize() +
					Entry.Value.Value.Tags.GetGameplayTagArray().GetAllocatedSize();
			}
		}
		return Bytes;
	}

	struct FTimes
	{
		TArray<double> Milliseconds;

		void Add(double Began)
		{
			Milliseconds.Add((FPlatformTime::Seconds() - Began) * 1000.0);
		}

		FString Describe()
		{
			Milliseconds.Sort();
			return FString::Printf(TEXT("%.1f ms median, %.1f ms worst"),
				Milliseconds[Milliseconds.Num() / 2], Milliseconds.Last());
		}
	};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeShortageTest,
	"LivingWorldSim.Knowledge.Product.ExploringNeverProlongsAShortage", ProductTestFlags)

bool FLivingWorldKnowledgeShortageTest::RunTest(const FString& Parameters)
{
	// Ten sites in a line, one crew, and nothing to eat on the first day.
	TArray<FName> Sites;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Sites.Add(Numbered(TEXT("Site"), Index));
	}
	for (const int32 DecisionDays : { 1, 3 })
	{
		FExploringWorld Exploring(Sites);
		FExploringWorld Control(Sites);
		Control.bSurveys = false;
		for (FExploringWorld* World : { &Exploring, &Control })
		{
			for (int32 Index = 1; Index < Sites.Num(); ++Index)
			{
				World->Connect(Sites[Index - 1], Sites[Index], 1.f, false);
			}
			World->AddFaction(Explorer, Sites[0], true, World->Crew.Get());
			World->FoodNeed->DeficitExposureWeight = 0.25f;
			World->DecisionDays = DecisionDays;
			World->AddFood(0.f);
		}
		if (!TestTrue(TEXT("Both load"), Exploring.Load() && Control.Load()))
		{
			return false;
		}
		int32 FedOn = 0;
		int32 KnownOn = 0;
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			Exploring.Tick();
			Control.Tick();
			const FFactionNeedState* Hunger = Exploring.Live().Needs.FindByPredicate(
				[](const FFactionNeedState& Need) { return Need.NeedId == TEXT("Supply"); });
			const FFactionNeedState* Without = Control.Live().Needs.FindByPredicate(
				[](const FFactionNeedState& Need) { return Need.NeedId == TEXT("Supply"); });
			TestEqual(*FString::Printf(TEXT("%d decision days, day %d: as hungry as without exploring"), DecisionDays, Day),
				Hunger->Value, Without->Value);
			TestEqual(TEXT("And for as long"), Hunger->DeficitExposure, Without->DeficitExposure);
			FedOn = FedOn == 0 && Hunger->Value <= 0.f ? Day : FedOn;
			KnownOn = KnownOn == 0 && Exploring.CountSurveyed() == 10 ? Day : KnownOn;
		}
		TestTrue(TEXT("The shortage ends"), FedOn > 0);
		TestTrue(TEXT("And then everything is explored"), KnownOn > FedOn);
		if (DecisionDays == 1)
		{
			TestEqual(TEXT("Two days late, because of the food"), KnownOn, 12);
		}
		AddInfo(FString::Printf(TEXT("%d decision days: fed on day %d, all ten sites known on day %d."), DecisionDays, FedOn, KnownOn));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeNetworkTest,
	"LivingWorldSim.Knowledge.Product.OneReportStaysOneReportForThirtyDays", ProductTestFlags)

bool FLivingWorldKnowledgeNetworkTest::RunTest(const FString& Parameters)
{
	// A knows how strong D is. B is next to A, and C next to B, unless that way is broken.
	for (const bool bBroken : { false, true })
	{
		FWorld World({ TEXT("West"), TEXT("Middle"), TEXT("East"), TEXT("Beyond") });
		World.bAcquainted = true;
		World.Scenario->Knowledge.ContactCost = 1.f;
		World.Connect(TEXT("West"), TEXT("Middle"));
		// Every site needs a connection. A broken way is one too long to meet over.
		World.Connect(TEXT("Middle"), TEXT("East"), bBroken ? 5.f : 1.f);
		World.Connect(TEXT("East"), TEXT("Beyond"), 5.f);
		FFactDefinition Fact;
		Fact.FactId = StrengthFact;
		Fact.SubjectKind = FKnowledgeModel::FactionSubjectKind;
		Fact.HalfLifeDays = 4.f;
		Fact.bOverrideInformationControl = true;
		Fact.InformationControl = EInformationControl::Public;
		World.Scenario->Knowledge.Facts.Add(Fact);
		const FFactKey Key = FactionKey(TEXT("D"), StrengthFact);
		FKnowledgeSeed Seed;
		Seed.Key = Key;
		Seed.Value.Number = 100.f;
		World.AddFaction(TEXT("A"), TEXT("West"), true, World.Crew.Get()).StartingReports = { Seed };
		World.AddFaction(TEXT("B"), TEXT("Middle"), true, World.Crew.Get());
		World.AddFaction(TEXT("C"), TEXT("East"), true, World.Crew.Get());
		World.AddFaction(TEXT("D"), TEXT("Beyond"), true, World.Crew.Get());
		if (!TestTrue(TEXT("The chain stages"), World.Start()))
		{
			return false;
		}
		TMap<FName, int32> Arrived;
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			World.NextDay();
			for (const FName& Observer : { FName(TEXT("A")), FName(TEXT("B")), FName(TEXT("C")) })
			{
				if (const FKnowledgeReport* Report = World.Find(Observer, Key))
				{
					Arrived.FindOrAdd(Observer, Day);
					TestEqual(TEXT("Nobody makes it look newer"), Report->ObservedDay, 0);
					TestEqual(TEXT("Nobody claims to be the source"), Report->OriginId, FName(TEXT("A")));
					TestEqual(TEXT("It is received once"), Report->ReceivedDay, Observer == TEXT("A") ? 0 : Arrived[Observer]);
				}
			}
		}
		TestEqual(TEXT("B hears on day 1"), Arrived.FindRef(TEXT("B")), 1);
		TestEqual(TEXT("C hears on day 2, or never"), Arrived.FindRef(TEXT("C")), bBroken ? 0 : 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeSizeTest,
	"LivingWorldSim.Knowledge.Product.SizeStaysWithinTheBound", ProductTestFlags)

bool FLivingWorldKnowledgeSizeTest::RunTest(const FString& Parameters)
{
	// Fifty factions, a thousand sites with four ways out each, three amounts per faction,
	// and everybody knows everything. The largest world the specification asks about.
	constexpr int32 FactionCount = 50;
	constexpr int32 SiteCount = 1000;
	TArray<FName> SiteIds;
	for (int32 Index = 0; Index < SiteCount; ++Index)
	{
		SiteIds.Add(Numbered(TEXT("Site"), Index));
	}
	FWorld World(SiteIds);
	World.bAcquainted = true;
	World.SetScoutSight(static_cast<float>(SiteCount));
	TArray<FName> Metrics = { StrengthFact };
	TArray<TStrongObjectPtr<UResourceDefinition>> More;
	for (const TCHAR* ResourceId : { TEXT("Wealth"), TEXT("Trade") })
	{
		More.Emplace(NewDefinition<UResourceDefinition>());
		More.Last()->ResourceId = ResourceId;
		World.Resources.Add(More.Last().Get());
		Metrics.Add(FKnowledgeModel::MakeMetricFactId(ResourceId));
	}
	for (int32 Index = 0; Index < SiteCount; ++Index)
	{
		// Both ways round, so two connections give four exits.
		World.Connect(SiteIds[Index], SiteIds[(Index + 1) % SiteCount]);
		World.Connect(SiteIds[Index], SiteIds[(Index + 37) % SiteCount]);
	}
	for (int32 Index = 0; Index < FactionCount; ++Index)
	{
		World.AddFaction(Numbered(TEXT("Faction"), Index), SiteIds[Index * 20], true, World.Scout.Get());
	}
	double Began = FPlatformTime::Seconds();
	if (!TestTrue(TEXT("The large world stages"), World.Start()))
	{
		return false;
	}
	const double Staging = (FPlatformTime::Seconds() - Began) * 1000.0;

	for (FFactionInstanceState& Self : World.State.Factions)
	{
		TArray<FKnowledgeReport> Reports;
		for (const FFactionInstanceState& Other : World.State.Factions)
		{
			if (Other.FactionId == Self.FactionId)
			{
				continue;
			}
			auto Tell = [&](FName FactId, const FFactValue& Value, EObservationMethod Method)
			{
				FKnowledgeReport& Report = Reports.AddDefaulted_GetRef();
				Report.Key = FactionKey(Other.FactionId, FactId);
				Report.Value = Value;
				Report.OriginId = Method == EObservationMethod::Broadcast ? Other.FactionId : Self.FactionId;
				Report.Method = Method;
			};
			FFactValue Value;
			for (const FName& Metric : Metrics)
			{
				Tell(Metric, Value, EObservationMethod::Investigation);
				Tell(Metric, Value, EObservationMethod::Broadcast);
			}
			Value.Kind = EFactValue::Bool;
			Value.bValue = true;
			Tell(FKnowledgeModel::FactionExistsFactId, Value, EObservationMethod::Local);
			Value.Kind = EFactValue::Tags;
			Tell(FKnowledgeModel::FactionTagsFactId, Value, EObservationMethod::Local);
			Value.Kind = EFactValue::Entity;
			Value.Entity.Kind = FKnowledgeModel::SiteSubjectKind;
			Value.Entity.Id = SiteIds[0];
			Tell(FKnowledgeModel::FactionSightingFactId, Value, EObservationMethod::Local);
		}
		FKnowledgeModel::MergeReports(Self.Knowledge, World.State.Knowledge.Settings, Reports);
	}

	int64 Bytes = 0;
	int64 SiteReports = 0;
	int64 FactionReports = 0;
	int64 Routes = 0;
	SIZE_T Largest = 0;
	for (const FFactionInstanceState& Faction : World.State.Factions)
	{
		const SIZE_T Book = MeasureBook(Faction.Knowledge);
		Bytes += Book;
		Largest = FMath::Max(Largest, Book);
		FactionReports += Faction.Knowledge.Announcements.Num();
		int32 Presences = 0;
		for (const TPair<FFactKey, FKnowledgeReport>& Entry : Faction.Knowledge.Claims)
		{
			(Entry.Key.Subject.Kind == FKnowledgeModel::SiteSubjectKind ? SiteReports : FactionReports) += 1;
			Routes += Entry.Value.Value.Routes.Num();
			Presences += Entry.Key.FactId == FKnowledgeModel::SitePresenceFactId ? 1 : 0;
		}
		// Existence, ways out, owner and, more than the specification counted, presence.
		TestTrue(TEXT("No faction holds more than there is to know"),
			Faction.Knowledge.Claims.Num() + Faction.Knowledge.Announcements.Num() <=
			4 * SiteCount + (3 + 2 * Metrics.Num()) * (FactionCount - 1));
		TestTrue(TEXT("Presence is known at most once per site"), Presences <= SiteCount);
	}
	TestEqual(TEXT("Everybody knows every way"), Routes, static_cast<int64>(FactionCount) * SiteCount * 4);
	TestEqual(TEXT("Everybody knows everybody"), FactionReports,
		static_cast<int64>(FactionCount) * (FactionCount - 1) * (3 + 2 * Metrics.Num()));

	FTimes Days;
	for (int32 Day = 0; Day < 5; ++Day)
	{
		Began = FPlatformTime::Seconds();
		World.NextDay();
		Days.Add(Began);
	}
	AddInfo(FString::Printf(
		TEXT("50 factions, 1000 sites, everything known: %lld site reports, %lld faction reports and %lld ways take %.1f MiB, at most %.2f MiB for one faction. One report is %d bytes, its key %d and one way %d. Loading takes %.0f ms, the knowledge pass of a day %s, with everybody seeing the whole map."),
		SiteReports, FactionReports, Routes, Bytes / 1048576.0, Largest / 1048576.0,
		static_cast<int32>(sizeof(FKnowledgeReport)), static_cast<int32>(sizeof(FFactKey)), static_cast<int32>(sizeof(FKnownRoute)),
		Staging, *Days.Describe()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeCrowdTest,
	"LivingWorldSim.Knowledge.Product.TwoHundredFactions", ProductTestFlags)

bool FLivingWorldKnowledgeCrowdTest::RunTest(const FString& Parameters)
{
	// Everybody within reach of everybody, or each only of its two neighbours.
	constexpr int32 Count = 200;
	for (const bool bDense : { false, true })
	{
		FString Text;
		for (const bool bSharing : { false, true })
		{
			TArray<FName> SiteIds;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				SiteIds.Add(Numbered(TEXT("Home"), Index));
			}
			if (bDense)
			{
				SiteIds.Add(TEXT("Hub"));
			}
			FWorld World(SiteIds);
			World.Scenario->Knowledge.ContactCost = 1.f;
			World.Scenario->Knowledge.RelayReliability = bSharing ? 0.8f : 0.f;
			World.Strength->MaxValue = 1000.f;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				World.Connect(bDense ? FName(TEXT("Hub")) : SiteIds[Index], bDense ? SiteIds[Index] : SiteIds[(Index + 1) % Count], bDense ? 0.5f : 1.f);
				FScenarioFactionStart& Start = World.AddFaction(Numbered(TEXT("Faction"), Index), SiteIds[Index], true, World.Scout.Get());
				FMetricDisclosure Announce;
				Announce.FactId = StrengthFact;
				Announce.Mode = EDisclosure::Broadcast;
				Start.Disclosure = { Announce };

				// Only factions that know each other talk.
				TArray<FName> Friends = { Numbered(TEXT("Faction"), (Index + 1) % Count), Numbered(TEXT("Faction"), (Index + Count - 1) % Count) };
				for (int32 Other = 0; bDense && Other < Count; ++Other)
				{
					Friends.AddUnique(Numbered(TEXT("Faction"), Other));
				}
				FWorld::Introduce(Start, Friends);
			}
			if (!TestTrue(TEXT("The crowd stages"), World.Start()))
			{
				return false;
			}
			FTimes Days;
			for (int32 Day = 0; Day < 5; ++Day)
			{
				const double Began = FPlatformTime::Seconds();
				World.NextDay();
				Days.Add(Began);
			}
			const int32 Heard = World.State.Factions[0].Knowledge.Announcements.Num();
			TestTrue(TEXT("Announcements arrive exactly when sharing is on"), bSharing ? Heard > 0 : Heard == 0);
			Text += FString::Printf(TEXT(" Sharing %s: %s."), bSharing ? TEXT("on") : TEXT("off"), *Days.Describe());
		}
		AddInfo(FString::Printf(TEXT("200 factions, %s. The knowledge pass of a day.%s"),
			bDense ? TEXT("everybody meets everybody, 39,800 directions") : TEXT("each meets its two neighbours"), *Text));
	}
	return true;
}

} // namespace LivingWorldKnowledgeProductTests

#endif
