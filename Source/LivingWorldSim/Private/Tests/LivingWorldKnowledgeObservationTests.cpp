#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Simulation/DailySimulationRunner.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"
#include "Simulation/ScenarioModel.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldPhase3BContent.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include <limits>

// What factions learn just by being somewhere, and what they must not learn.

namespace LivingWorldKnowledgeObservationTests
{
	constexpr EAutomationTestFlags ObservationTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	template <typename TDefinition>
	TDefinition* NewDefinition()
	{
		return NewObject<TDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	}

	FFactKey SiteKey(FName SiteId, FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::SiteSubjectKind;
		Key.Subject.Id = SiteId;
		Key.FactId = FactId;
		return Key;
	}

	FFactKey FactionKey(FName FactionId, FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = FactionId;
		Key.FactId = FactId;
		return Key;
	}

	/** A small authored world staged through the real scenario code. */
	struct FWorld
	{
		TStrongObjectPtr<UStatDefinition> Sight{ NewDefinition<UStatDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Strength{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UUnitDefinition> Crew{ NewDefinition<UUnitDefinition>() };
		TStrongObjectPtr<UUnitDefinition> Scout{ NewDefinition<UUnitDefinition>() };
		TStrongObjectPtr<UWorldGeographyDefinition> Geography{ NewDefinition<UWorldGeographyDefinition>() };
		TStrongObjectPtr<UScenarioDefinition> Scenario{ NewDefinition<UScenarioDefinition>() };
		TArray<TObjectPtr<UResourceDefinition>> Resources;
		TArray<TObjectPtr<UUnitDefinition>> Units;
		TArray<TObjectPtr<UStatDefinition>> Stats;
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		FLivingWorldSimulationState State;

		explicit FWorld(const TArray<FName>& SiteIds)
		{
			Sight->StatId = TEXT("Sight");
			Strength->ResourceId = TEXT("Strength");
			Crew->UnitTypeId = TEXT("Crew");
			Scout->UnitTypeId = TEXT("Scout");
			SetScoutSight(1.f);
			Resources = { Strength.Get() };
			Units = { Crew.Get(), Scout.Get() };
			Stats = { Sight.Get() };

			FDistrictDefinition District;
			District.DistrictId = TEXT("District.Observation");
			District.DisplayName = FText::FromString(TEXT("Observation District"));
			for (const FName& SiteId : SiteIds)
			{
				FSiteDefinition Site;
				Site.SiteId = SiteId;
				Site.DisplayName = FText::FromName(SiteId);
				District.Sites.Add(Site);
			}
			FRegionDefinition Region;
			Region.RegionId = TEXT("Region.Observation");
			Region.DisplayName = FText::FromString(TEXT("Observation Region"));
			Region.Districts.Add(District);
			Geography->Geography.WorldId = TEXT("World.Observation");
			Geography->Geography.DisplayName = FText::FromString(TEXT("Observation World"));
			Geography->Geography.Regions.Add(Region);

			Scenario->AuthoredGeography = Geography.Get();
			Scenario->bEnableKnowledge = true;
			Scenario->Knowledge.SightStat = Sight.Get();
			// Meeting is tested on its own. Elsewhere only a shared site is a contact.
			Scenario->Knowledge.ContactCost = 0.f;
		}

		void SetScoutSight(float Value) const
		{
			FStatValue Stat;
			Stat.Stat = Sight.Get();
			Stat.Value = Value;
			Scout->UnitStats = { Stat };
		}

		void Connect(FName From, FName To, float Cost = 1.f, bool bBidirectional = true) const
		{
			FSiteConnectionDefinition Connection;
			Connection.FromSiteId = From;
			Connection.ToSiteId = To;
			Connection.TravelCost = Cost;
			Connection.bBidirectional = bBidirectional;
			Geography->Geography.SiteConnections.Add(Connection);
		}

		FScenarioFactionStart& AddFaction(FName FactionId, FName SiteId, bool bClaims, UUnitDefinition* Unit = nullptr) const
		{
			FScenarioFactionStart& Start = Scenario->FactionStarts.AddDefaulted_GetRef();
			Start.FactionId = FactionId;
			Start.FactionType = TEXT("Test");
			Start.FactionName = FactionId.ToString();
			Start.StartingSiteId = SiteId;
			Start.bClaimsStartingSite = bClaims;
			if (Unit)
			{
				FScenarioUnitStart UnitStart;
				UnitStart.UnitDefinition = Unit;
				UnitStart.StartingCount = 3.f;
				Start.StartingUnits.Add(UnitStart);
			}
			return Start;
		}

		static void Guard(FScenarioFactionStart& Start, FName FactId, EInformationControl Control)
		{
			FInformationControlOverride Override;
			Override.FactId = FactId;
			Override.InformationControl = Control;
			Start.InformationControls.Add(Override);
		}

		static void Hide(FScenarioFactionStart& Start, EInformationControl Control)
		{
			Guard(Start, FKnowledgeModel::SitePresenceFactId, Control);
		}

		/** Stages day zero. */
		bool Start()
		{
			FScenarioStagingDefinitions Definitions;
			Definitions.Resources = Resources;
			Definitions.Units = Units;
			Definitions.Stats = Stats;
			State = FLivingWorldSimulationState();
			Diagnostics.Reset();
			int32 Claims = 0;
			return FScenarioModel::StageScenarioState(*Scenario, Definitions, State, Claims, Diagnostics);
		}

		void NextDay()
		{
			++State.SimulatedDayCount;
			FKnowledgeObservation::ObserveDay(Units, Stats, State);
		}

		FFactionInstanceState& Faction(FName FactionId)
		{
			return *State.Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
		}

		const FKnowledgeReport* Find(FName ObserverId, const FFactKey& Key)
		{
			return Faction(ObserverId).Knowledge.Claims.Find(Key);
		}

		bool KnowsSite(FName ObserverId, FName SiteId, FName FactId)
		{
			return Find(ObserverId, SiteKey(SiteId, FactId)) != nullptr;
		}

		bool KnowsFaction(FName ObserverId, FName SubjectId, FName FactId = FKnowledgeModel::FactionExistsFactId)
		{
			return Find(ObserverId, FactionKey(SubjectId, FactId)) != nullptr;
		}

		/** Comma-separated destinations, or "?" when the exits are unknown. */
		FString Exits(FName ObserverId, FName SiteId)
		{
			const FKnowledgeReport* Report = Find(ObserverId, SiteKey(SiteId, FKnowledgeModel::SiteExitsFactId));
			if (!Report)
			{
				return TEXT("?");
			}
			TArray<FString> Names;
			for (const FKnownRoute& Route : Report->Value.Routes)
			{
				Names.Add(Route.ToSiteId.ToString());
			}
			return FString::Join(Names, TEXT(","));
		}

		/** Site at which the subject was recognised, or None. */
		FName SightedAt(FName ObserverId, FName SubjectId)
		{
			const FKnowledgeReport* Report = Find(ObserverId, FactionKey(SubjectId, FKnowledgeModel::FactionSightingFactId));
			return Report ? Report->Value.Entity.Id : NAME_None;
		}

		/** Everything a faction can read about others, in a fixed order. */
		FString ReadBook(FName ObserverId)
		{
			FFactionInstanceState BookOnly;
			BookOnly.Knowledge = Faction(ObserverId).Knowledge;
			return FLivingWorldPlannerTestFixture::FingerprintFaction(BookOnly);
		}
	};
}

// Test bodies live inside the helper namespace so unity builds cannot mix up
// same-named helpers from other test files.
namespace LivingWorldKnowledgeObservationTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgePassiveObservationTest,
	"LivingWorldSim.Knowledge.Observation.PresenceSeesItsSurroundings", ObservationTestFlags)

bool FLivingWorldKnowledgePassiveObservationTest::RunTest(const FString& Parameters)
{
	// Upstream -> Camp <-> Near <-> Far, and Camp <-> Closed whose link is shut later.
	FWorld World({ TEXT("Upstream"), TEXT("Camp"), TEXT("Near"), TEXT("Far"), TEXT("Closed") });
	World.Connect(TEXT("Upstream"), TEXT("Camp"), 1.f, false);
	World.Connect(TEXT("Camp"), TEXT("Near"), 2.f);
	World.Connect(TEXT("Near"), TEXT("Far"));
	World.Connect(TEXT("Camp"), TEXT("Closed"));
	World.AddFaction(TEXT("Nomads"), TEXT("Camp"), false, World.Scout.Get());
	World.AddFaction(TEXT("Settlers"), TEXT("Near"), true);
	World.AddFaction(TEXT("Lookout"), TEXT("Closed"), false);
	if (!TestTrue(TEXT("Scenario stages"), World.Start()))
	{
		return false;
	}

	const FName Nomads(TEXT("Nomads"));
	const FKnowledgeReport* CampOwner = World.Find(Nomads, SiteKey(TEXT("Camp"), FKnowledgeModel::SiteOwnerFactId));
	TestTrue(TEXT("The unclaimed start is known to be unclaimed"), CampOwner && CampOwner->Value.Entity.Id.IsNone());
	TestEqual(TEXT("Exits of the start exclude the incoming-only link"), World.Exits(Nomads, TEXT("Camp")), FString(TEXT("Closed,Near")));
	TestEqual(TEXT("One step away is seen completely"), World.Exits(Nomads, TEXT("Near")), FString(TEXT("Camp,Far")));
	const FKnowledgeReport* Exits = World.Find(Nomads, SiteKey(TEXT("Camp"), FKnowledgeModel::SiteExitsFactId));
	TestTrue(TEXT("Routes carry their cost"), Exits && Exits->Value.Routes.Num() == 2 && Exits->Value.Routes[1].Cost == 2.f);
	const FKnowledgeReport* NearOwner = World.Find(Nomads, SiteKey(TEXT("Near"), FKnowledgeModel::SiteOwnerFactId));
	TestTrue(TEXT("An owner in view is identified"), NearOwner && NearOwner->Value.Entity.Id == TEXT("Settlers"));
	TestTrue(TEXT("...and so known to exist"), World.KnowsFaction(Nomads, TEXT("Settlers")));

	TestTrue(TEXT("Two steps away exists, because a route leads there"), World.KnowsSite(Nomads, TEXT("Far"), FKnowledgeModel::SiteExistsFactId));
	TestEqual(TEXT("...but it was not looked at"), World.Exits(Nomads, TEXT("Far")), FString(TEXT("?")));
	TestFalse(TEXT("...so its owner is unknown"), World.KnowsSite(Nomads, TEXT("Far"), FKnowledgeModel::SiteOwnerFactId));
	TestFalse(TEXT("The far side of an incoming link is unknown"), World.KnowsSite(Nomads, TEXT("Upstream"), FKnowledgeModel::SiteExistsFactId));

	// The settlers own Near but have nobody there with eyes for anything else.
	TestEqual(TEXT("An owned site is a presence"), World.Exits(TEXT("Settlers"), TEXT("Near")), FString(TEXT("Camp,Far")));
	TestEqual(TEXT("...that sees only itself"), World.Exits(TEXT("Settlers"), TEXT("Camp")), FString(TEXT("?")));

	// Lookout has neither a claim nor units: it remembers its start, no more.
	TestEqual(TEXT("A start without presence is still known"), World.Exits(TEXT("Lookout"), TEXT("Closed")), FString(TEXT("Camp")));

	// Seeing from Near must not start a second look from there: with sight 1 the
	// view never grows, however many days pass.
	World.NextDay();
	TestEqual(TEXT("Seeing further does not chain"), World.Exits(Nomads, TEXT("Far")), FString(TEXT("?")));
	TestEqual(TEXT("The view is refreshed daily"),
		World.Find(Nomads, SiteKey(TEXT("Near"), FKnowledgeModel::SiteExitsFactId))->ObservedDay, 1);
	TestEqual(TEXT("A remembered start does not keep observing"),
		World.Find(TEXT("Lookout"), SiteKey(TEXT("Closed"), FKnowledgeModel::SiteExitsFactId))->ObservedDay, 0);

	// Sending every unit to work empties the group but not the site.
	FActiveFactionAction Work;
	FAssignedUnitAmount Assigned;
	Assigned.UnitTypeId = World.Scout->UnitTypeId;
	Assigned.SiteId = TEXT("Camp");
	Assigned.Count = 3.f;
	Work.AssignedUnits.Add(Assigned);
	World.Faction(Nomads).ActiveActions.Add(Work);
	World.State.UnitGroups.Reset();
	for (FSiteConnectionState& Connection : World.State.SiteConnections)
	{
		if (Connection.ToSiteId == TEXT("Closed"))
		{
			Connection.bEnabled = false;
		}
	}
	World.NextDay();
	TestEqual(TEXT("Assigned units still see, and a closed link is no exit"), World.Exits(Nomads, TEXT("Camp")), FString(TEXT("Near")));
	TestEqual(TEXT("...at full range"),
		World.Find(Nomads, SiteKey(TEXT("Near"), FKnowledgeModel::SiteExitsFactId))->ObservedDay, 2);
	TestEqual(TEXT("Nothing is seen through a closed link"),
		World.Find(Nomads, SiteKey(TEXT("Closed"), FKnowledgeModel::SiteExitsFactId))->ObservedDay, 1);

	World.Faction(Nomads).ActiveActions.Reset();
	World.NextDay();
	TestEqual(TEXT("Without presence nothing new is seen"),
		World.Find(Nomads, SiteKey(TEXT("Camp"), FKnowledgeModel::SiteExitsFactId))->ObservedDay, 2);

	// Fractions are dropped, and without a stat nobody sees past their own site.
	World.SetScoutSight(2.9f);
	World.Start();
	TestEqual(TEXT("Sight 2.9 reaches two steps"), World.Exits(Nomads, TEXT("Far")), FString(TEXT("Near")));
	World.Scenario->Knowledge.SightStat = nullptr;
	World.Start();
	TestEqual(TEXT("Without a sight stat only the own site is seen"), World.Exits(Nomads, TEXT("Near")), FString(TEXT("?")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeContactTest,
	"LivingWorldSim.Knowledge.Observation.ContactIdentifiesAnUnknownGroup", ObservationTestFlags)

bool FLivingWorldKnowledgeContactTest::RunTest(const FString& Parameters)
{
	const FName Watchers(TEXT("Watchers"));
	const FName Strangers(TEXT("Strangers"));
	{
		FWorld World({ TEXT("Tower"), TEXT("Ford") });
		World.Connect(TEXT("Tower"), TEXT("Ford"), 2.f);
		World.AddFaction(Watchers, TEXT("Tower"), true, World.Scout.Get());
		World.AddFaction(Strangers, TEXT("Ford"), false, World.Crew.Get());
		World.Scenario->Knowledge.ContactCost = 1.f;
		if (!TestTrue(TEXT("Scenario stages"), World.Start()))
		{
			return false;
		}
		TestTrue(TEXT("Units in view are noticed without owning the site"),
			World.KnowsSite(Watchers, TEXT("Ford"), FKnowledgeModel::SitePresenceFactId));
		TestFalse(TEXT("...but not who they are"), World.KnowsFaction(Watchers, Strangers));
		TestTrue(TEXT("...or where that faction is"), World.SightedAt(Watchers, Strangers).IsNone());
		TestFalse(TEXT("Own units are not reported as somebody"),
			World.KnowsSite(Watchers, TEXT("Tower"), FKnowledgeModel::SitePresenceFactId));
		TestFalse(TEXT("The strangers cannot see the tower"),
			World.KnowsSite(Strangers, TEXT("Tower"), FKnowledgeModel::SiteOwnerFactId));

		// The road improves, so the two now meet.
		World.State.SiteConnections[0].TravelCost = 1.f;
		World.NextDay();
		TestTrue(TEXT("Contact identifies the group"), World.KnowsFaction(Watchers, Strangers));
		TestEqual(TEXT("...and turns the sighting into a known location"), World.SightedAt(Watchers, Strangers), FName(TEXT("Ford")));
		TestTrue(TEXT("The other side learns who it met"), World.KnowsFaction(Strangers, Watchers));
		TestTrue(TEXT("...but not where from, because it cannot see there"), World.SightedAt(Strangers, Watchers).IsNone());
		TestFalse(TEXT("Contact at a distance shows no classification"),
			World.KnowsFaction(Watchers, Strangers, FKnowledgeModel::FactionTagsFactId));
	}
	{
		// Three cheap steps that add up to exactly the limit, one of them one-way.
		FWorld World({ TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E") });
		World.Connect(TEXT("A"), TEXT("B"), 0.1f);
		World.Connect(TEXT("B"), TEXT("C"), 0.1f);
		World.Connect(TEXT("C"), TEXT("D"), 0.1f, false);
		World.Connect(TEXT("D"), TEXT("E"), 0.1f, false);
		World.AddFaction(TEXT("First"), TEXT("A"), true);
		World.AddFaction(TEXT("Second"), TEXT("D"), true);
		World.AddFaction(TEXT("Third"), TEXT("E"), true);
		World.Scenario->Knowledge.ContactCost = 0.3f;
		if (!TestTrue(TEXT("Chain stages"), World.Start()))
		{
			return false;
		}
		TestTrue(TEXT("Contact exactly at the limit counts"), World.KnowsFaction(TEXT("First"), TEXT("Second")));
		TestTrue(TEXT("A one-way meeting has two sides"), World.KnowsFaction(TEXT("Second"), TEXT("First")));
		TestFalse(TEXT("Beyond the limit is no contact"), World.KnowsFaction(TEXT("First"), TEXT("Third")));
		TestFalse(TEXT("Contact is not passed on"), World.KnowsFaction(TEXT("Third"), TEXT("First")));
		TestFalse(TEXT("Contact gives no map"), World.KnowsSite(TEXT("First"), TEXT("D"), FKnowledgeModel::SiteExistsFactId));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeHiddenPresenceTest,
	"LivingWorldSim.Knowledge.Observation.HiddenUnitsTakeLongerAndLeaveNoHint", ObservationTestFlags)

bool FLivingWorldKnowledgeHiddenPresenceTest::RunTest(const FString& Parameters)
{
	const FName Watchers(TEXT("Watchers"));
	const FName Raiders(TEXT("Raiders"));
	enum class ERaiders { Absent, Open, Hidden };

	// Watchers stand at Camp and see Woods. The raiders are at one or the other,
	// or start far away where nobody looks.
	auto Make = [&](ERaiders Mode, FName SiteId, EInformationControl Control = EInformationControl::Secret)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Woods"), TEXT("Pass"), TEXT("Remote") });
		World->Connect(TEXT("Camp"), TEXT("Woods"));
		World->Connect(TEXT("Woods"), TEXT("Pass"));
		World->Connect(TEXT("Pass"), TEXT("Remote"));
		World->AddFaction(Watchers, TEXT("Camp"), true, World->Scout.Get());
		FScenarioFactionStart& Start = World->AddFaction(
			Raiders, Mode == ERaiders::Absent ? FName(TEXT("Remote")) : SiteId, false, World->Crew.Get());
		if (Mode == ERaiders::Hidden)
		{
			FWorld::Hide(Start, Control);
		}
		return World;
	};

	for (const TCHAR* SiteId : { TEXT("Camp"), TEXT("Woods") })
	{
		const bool bSameSite = FName(SiteId) == TEXT("Camp");
		const TUniquePtr<FWorld> Absent = Make(ERaiders::Absent, SiteId);
		const TUniquePtr<FWorld> Open = Make(ERaiders::Open, SiteId);
		const TUniquePtr<FWorld> Hidden = Make(ERaiders::Hidden, SiteId);
		if (!TestTrue(TEXT("Worlds stage"), Absent->Start() && Open->Start() && Hidden->Start()))
		{
			return false;
		}
		TestTrue(*FString::Printf(TEXT("%s: units in the open are noticed at once"), SiteId),
			Open->KnowsSite(Watchers, SiteId, FKnowledgeModel::SitePresenceFactId));
		TestTrue(*FString::Printf(TEXT("%s: and are identified only on contact"), SiteId),
			Open->KnowsFaction(Watchers, Raiders) == bSameSite);

		// Secret takes 4 days of effort: day zero to day 3. Until the last one
		// the watchers' book must equal the book of a world without raiders.
		for (int32 Day = 0; Day < 3; ++Day)
		{
			TestEqual(*FString::Printf(TEXT("%s: nothing hints at hidden units on day %d"), SiteId, Day),
				Hidden->ReadBook(Watchers), Absent->ReadBook(Watchers));
			Hidden->NextDay();
			Absent->NextDay();
		}
		TestTrue(*FString::Printf(TEXT("%s: patience finds hidden units"), SiteId),
			Hidden->KnowsSite(Watchers, SiteId, FKnowledgeModel::SitePresenceFactId));
		TestTrue(*FString::Printf(TEXT("%s: finding them is not yet knowing them"), SiteId),
			Hidden->KnowsFaction(Watchers, Raiders) == bSameSite);
		TestTrue(*FString::Printf(TEXT("%s: the hiding side always knew its neighbour if they shared a site"), SiteId),
			Hidden->KnowsFaction(Raiders, Watchers) == bSameSite);

		// Staying hidden, they have to be found again: the report ages meanwhile.
		Hidden->NextDay();
		TestEqual(*FString::Printf(TEXT("%s: the next look starts over"), SiteId),
			Hidden->Find(Watchers, SiteKey(SiteId, FKnowledgeModel::SitePresenceFactId))->ObservedDay, 3);
	}

	// Even the highest level only takes longer.
	const TUniquePtr<FWorld> Ghosts = Make(ERaiders::Hidden, TEXT("Woods"), EInformationControl::TopSecret);
	Ghosts->Start();
	for (int32 Day = 1; Day <= 3; ++Day)
	{
		Ghosts->NextDay();
	}
	TestFalse(TEXT("Top secret holds on day 3"), Ghosts->KnowsSite(Watchers, TEXT("Woods"), FKnowledgeModel::SitePresenceFactId));
	Ghosts->NextDay();
	TestTrue(TEXT("...and is found on day 4"), Ghosts->KnowsSite(Watchers, TEXT("Woods"), FKnowledgeModel::SitePresenceFactId));

	// Meeting distance must not give a hidden group away either, and a second
	// group in the open must not lend its visibility to the hidden one.
	{
		auto MakeMixed = [&](bool bWithRaiders)
		{
			TUniquePtr<FWorld> World = Make(bWithRaiders ? ERaiders::Hidden : ERaiders::Absent, TEXT("Woods"));
			World->AddFaction(TEXT("Traders"), TEXT("Woods"), false, World->Crew.Get());
			World->Scenario->Knowledge.ContactCost = 1.f;
			return World;
		};
		const TUniquePtr<FWorld> With = MakeMixed(true);
		const TUniquePtr<FWorld> Without = MakeMixed(false);
		TestTrue(TEXT("Mixed worlds stage"), With->Start() && Without->Start());
		TestEqual(TEXT("The open group is recognised"), With->SightedAt(Watchers, TEXT("Traders")), FName(TEXT("Woods")));
		for (int32 Day = 0; Day < 3; ++Day)
		{
			TestEqual(*FString::Printf(TEXT("Only the open group shows on day %d"), Day),
				With->ReadBook(Watchers), Without->ReadBook(Watchers));
			With->NextDay();
			Without->NextDay();
		}
		TestEqual(TEXT("Then contact identifies the hidden group too"), With->SightedAt(Watchers, Raiders), FName(TEXT("Woods")));
	}

	// Holding a site is public: hiding covers the units, not the flag.
	{
		FWorld World({ TEXT("Camp"), TEXT("Keep") });
		World.Connect(TEXT("Camp"), TEXT("Keep"));
		World.AddFaction(Watchers, TEXT("Camp"), true, World.Scout.Get());
		FWorld::Hide(World.AddFaction(Raiders, TEXT("Keep"), true, World.Crew.Get()), EInformationControl::Secret);
		TestTrue(TEXT("Keep stages"), World.Start());
		TestTrue(TEXT("The owner is identified"), World.KnowsFaction(Watchers, Raiders));
		TestFalse(TEXT("Its hidden garrison is not reported"), World.KnowsSite(Watchers, TEXT("Keep"), FKnowledgeModel::SitePresenceFactId));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeDiscoveryEffortTest,
	"LivingWorldSim.Knowledge.Observation.GuardedFactsTakeMoreEffort", ObservationTestFlags)

bool FLivingWorldKnowledgeDiscoveryEffortTest::RunTest(const FString& Parameters)
{
	const FKnowledgeSettings Settings;
	const FName MetricId = FKnowledgeModel::MakeMetricFactId(TEXT("Strength"));
	FInformationControlOverride Guarded;
	Guarded.FactId = MetricId;
	Guarded.InformationControl = EInformationControl::Secret;

	TestTrue(TEXT("A metric is restricted by default"),
		FKnowledgeModel::ResolveControl(Settings, MetricId, {}) == EInformationControl::Restricted);
	TestTrue(TEXT("The faction it is about may guard it better"),
		FKnowledgeModel::ResolveControl(Settings, MetricId, { Guarded }) == EInformationControl::Secret);
	TestTrue(TEXT("...without affecting other facts"),
		FKnowledgeModel::ResolveControl(Settings, FKnowledgeModel::SitePresenceFactId, { Guarded }) == EInformationControl::Public);
	const int32 Normal = FKnowledgeModel::GetRequiredEffort(Settings, EInformationControl::Restricted);
	const int32 Hidden = FKnowledgeModel::GetRequiredEffort(Settings, EInformationControl::Secret);
	TestTrue(TEXT("Default efforts"), Normal == 2 && Hidden == 4);

	// The acceptance case: two dispatches of 2 effort against each level.
	FDiscoveryEffortKey Key;
	Key.Fact = FactionKey(TEXT("Rival"), MetricId);
	Key.ControllerId = TEXT("Rival");
	FDiscoveryLedger Open;
	FDiscoveryLedger Secret;
	TestTrue(TEXT("Two effort read a restricted amount"), FKnowledgeObservation::AddDiscoveryEffort(Open, Key, 2, Normal, 5));
	TestFalse(TEXT("...but not a secret one"), FKnowledgeObservation::AddDiscoveryEffort(Secret, Key, 2, Hidden, 5));
	TestTrue(TEXT("The unfinished work and its first day are kept"),
		Secret.Entries.FindRef(Key).Effort == 2 && Secret.Entries.FindRef(Key).StartDay == 5);
	TestTrue(TEXT("Returning completes it"), FKnowledgeObservation::AddDiscoveryEffort(Secret, Key, 3, Hidden, 9));
	TestTrue(TEXT("Excess effort does not carry over"), Secret.Entries.IsEmpty() && Open.Entries.IsEmpty());
	TestFalse(TEXT("No effort is no work"), FKnowledgeObservation::AddDiscoveryEffort(Open, Key, 0, Normal, 5));
	TestTrue(TEXT("...and leaves no entry"), Open.Entries.IsEmpty());

	// A scenario can guard map facts too. Owners know their own site regardless.
	FWorld World({ TEXT("Home"), TEXT("Away") });
	World.Connect(TEXT("Home"), TEXT("Away"));
	World.AddFaction(TEXT("Host"), TEXT("Home"), true, World.Scout.Get());
	FFactDefinition Row;
	Row.FactId = FKnowledgeModel::SiteOwnerFactId;
	Row.SubjectKind = FKnowledgeModel::SiteSubjectKind;
	Row.ValueKind = EFactValue::Entity;
	Row.HalfLifeDays = 5.f;
	World.Scenario->Knowledge.Facts = { Row };
	TestTrue(TEXT("A half-life row stages"), World.Start());
	TestTrue(TEXT("...and leaves owners public"), World.KnowsSite(TEXT("Host"), TEXT("Away"), FKnowledgeModel::SiteOwnerFactId));

	World.Scenario->Knowledge.Facts[0].bOverrideInformationControl = true;
	World.Scenario->Knowledge.Facts[0].InformationControl = EInformationControl::Restricted;
	TestTrue(TEXT("A control row stages"), World.Start());
	TestTrue(TEXT("The own site is known at once"), World.KnowsSite(TEXT("Host"), TEXT("Home"), FKnowledgeModel::SiteOwnerFactId));
	TestFalse(TEXT("Another site's owner takes a second day"), World.KnowsSite(TEXT("Host"), TEXT("Away"), FKnowledgeModel::SiteOwnerFactId));
	World.NextDay();
	TestTrue(TEXT("...and is then known"), World.KnowsSite(TEXT("Host"), TEXT("Away"), FKnowledgeModel::SiteOwnerFactId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeTagEvidenceTest,
	"LivingWorldSim.Knowledge.Observation.SharingASiteShowsWhatKindOfFactionItIs", ObservationTestFlags)

bool FLivingWorldKnowledgeTagEvidenceTest::RunTest(const FString& Parameters)
{
	const FGameplayTag Military = FGameplayTag::RequestGameplayTag(TEXT("Unit.Military"), false);
	if (!TestTrue(TEXT("Test tag is registered"), Military.IsValid()))
	{
		return false;
	}
	const FName Visitors(TEXT("Visitors"));
	const FName Hosts(TEXT("Hosts"));
	const FName Neighbours(TEXT("Neighbours"));

	FWorld World({ TEXT("Hall"), TEXT("Next") });
	World.Connect(TEXT("Hall"), TEXT("Next"));
	World.AddFaction(Hosts, TEXT("Hall"), true).EntityTags.AddTag(Military);
	World.AddFaction(Visitors, TEXT("Hall"), false, World.Scout.Get());
	World.AddFaction(Neighbours, TEXT("Next"), true, World.Crew.Get()).EntityTags.AddTag(Military);
	World.Scenario->Knowledge.ContactCost = 1.f;
	if (!TestTrue(TEXT("Scenario stages"), World.Start()))
	{
		return false;
	}

	TestTrue(TEXT("Identity comes first"), World.KnowsFaction(Visitors, Hosts));
	TestFalse(TEXT("One day is not enough to classify"), World.KnowsFaction(Visitors, Hosts, FKnowledgeModel::FactionTagsFactId));
	World.NextDay();
	const FKnowledgeReport* Tags = World.Find(Visitors, FactionKey(Hosts, FKnowledgeModel::FactionTagsFactId));
	TestTrue(TEXT("The second day shows the authored tags"), Tags && Tags->Value.Tags.HasTagExact(Military) && Tags->Value.Tags.Num() == 1);
	const FKnowledgeReport* None = World.Find(Hosts, FactionKey(Visitors, FKnowledgeModel::FactionTagsFactId));
	TestTrue(TEXT("Having no tags is a known answer"), None && None->Value.Tags.IsEmpty());
	TestTrue(TEXT("A neighbour in contact and in view is identified"), World.KnowsFaction(Visitors, Neighbours));
	TestFalse(TEXT("...but not classified from a distance"), World.KnowsFaction(Visitors, Neighbours, FKnowledgeModel::FactionTagsFactId));

	// The evidence is what evaluation rules filter by.
	TStrongObjectPtr<UEvaluationRuleDefinition> Rule(NewDefinition<UEvaluationRuleDefinition>());
	Rule->MetricDefinition = World.Strength.Get();
	Rule->bOnlyKnownEntities = true;
	Rule->RequiredEntityTags.AddTag(Military);
	TestEqual(TEXT("Only the classified faction passes a tag filter"),
		FKnowledgeModel::EvaluateRule(*Rule, Visitors, World.Faction(Visitors).Knowledge,
			World.State.Knowledge.Settings, World.State.SimulatedDayCount).EligibleCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeStartingReportCorrectionTest,
	"LivingWorldSim.Knowledge.Observation.LookingCorrectsStartingReports", ObservationTestFlags)

bool FLivingWorldKnowledgeStartingReportCorrectionTest::RunTest(const FString& Parameters)
{
	const FName Host(TEXT("Host"));
	const FName Rival(TEXT("Rival"));
	FWorld World({ TEXT("Home"), TEXT("Away"), TEXT("Beyond"), TEXT("Edge") });
	World.Connect(TEXT("Home"), TEXT("Away"));
	World.Connect(TEXT("Away"), TEXT("Beyond"));
	World.Connect(TEXT("Beyond"), TEXT("Edge"));

	// An old atlas: wrong about Away, which is in view, and about Beyond, which is not.
	auto Atlas = [](FName SiteId, FName To)
	{
		FKnowledgeSeed Seed;
		Seed.Key = SiteKey(SiteId, FKnowledgeModel::SiteExitsFactId);
		Seed.Value.Kind = EFactValue::Routes;
		Seed.Value.Routes.AddDefaulted_GetRef().ToSiteId = To;
		Seed.AgeDays = 30;
		return Seed;
	};
	FKnowledgeSeed Owner;
	Owner.Key = SiteKey(TEXT("Beyond"), FKnowledgeModel::SiteOwnerFactId);
	Owner.Value.Kind = EFactValue::Entity;
	Owner.Value.Entity.Kind = FKnowledgeModel::FactionSubjectKind;
	Owner.Value.Entity.Id = Rival;
	Owner.AgeDays = 10;
	FScenarioFactionStart& Start = World.AddFaction(Host, TEXT("Home"), true, World.Scout.Get());
	Start.StartingReports = { Atlas(TEXT("Away"), TEXT("Edge")), Atlas(TEXT("Beyond"), TEXT("Home")), Owner };
	World.AddFaction(Rival, TEXT("Edge"), true);
	if (!TestTrue(TEXT("Scenario stages"), World.Start()))
	{
		return false;
	}

	TestEqual(TEXT("What is in view replaces the atlas"), World.Exits(Host, TEXT("Away")), FString(TEXT("Beyond,Home")));
	TestEqual(TEXT("What is out of view stays as claimed"), World.Exits(Host, TEXT("Beyond")), FString(TEXT("Home")));
	TestTrue(TEXT("A named owner is known to exist, right or wrong"), World.KnowsFaction(Host, Rival));
	const FKnowledgeReport* Report = World.Find(Host, SiteKey(TEXT("Beyond"), FKnowledgeModel::SiteOwnerFactId));
	TestTrue(TEXT("Ownership ages with a half-life of 10 days"), Report && FMath::IsNearlyEqual(
		FKnowledgeModel::CalculateConfidence(*Report, 10.f, 0), 0.5f, 0.0001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeObservationValidationTest,
	"LivingWorldSim.Knowledge.Observation.InvalidSetupIsRejected", ObservationTestFlags)

bool FLivingWorldKnowledgeObservationValidationTest::RunTest(const FString& Parameters)
{
	auto Seed = [](const FFactKey& Key, EFactValue Kind)
	{
		FKnowledgeSeed Result;
		Result.Key = Key;
		Result.Value.Kind = Kind;
		return Result;
	};
	auto Routes = [Seed](std::initializer_list<FKnownRoute> List)
	{
		FKnowledgeSeed Result = Seed(SiteKey(TEXT("Home"), FKnowledgeModel::SiteExitsFactId), EFactValue::Routes);
		Result.Value.Routes = List;
		return Result;
	};
	auto Route = [](FName To, float Cost = 1.f)
	{
		FKnownRoute Result;
		Result.ToSiteId = To;
		Result.Cost = Cost;
		return Result;
	};
	auto EntitySeed = [Seed](const FFactKey& Key, FName Kind, FName Id)
	{
		FKnowledgeSeed Result = Seed(Key, EFactValue::Entity);
		Result.Value.Entity.Kind = Kind;
		Result.Value.Entity.Id = Id;
		return Result;
	};
	auto Row = [](FName FactId, FName SubjectKind, EFactValue Kind)
	{
		FFactDefinition Result;
		Result.FactId = FactId;
		Result.SubjectKind = SubjectKind;
		Result.ValueKind = Kind;
		return Result;
	};
	using EControl = EInformationControl;
	const FFactKey OwnerKey = SiteKey(TEXT("Home"), FKnowledgeModel::SiteOwnerFactId);
	const FFactKey SightingKey = FactionKey(TEXT("Host"), FKnowledgeModel::FactionSightingFactId);

	struct FCase
	{
		const TCHAR* Label;
		TFunction<void(FWorld&, FScenarioFactionStart&)> Break;
	};
	const FCase Cases[] = {
		{ TEXT("missing control level"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ControlRules.Pop(); } },
		{ TEXT("repeated control level"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ControlRules[1].Class = EControl::Public; } },
		{ TEXT("free control level"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ControlRules[0].RequiredEffort = 0; } },
		{ TEXT("decreasing effort"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ControlRules[4].RequiredEffort = 1; } },
		{ TEXT("negative contact cost"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ContactCost = -1.f; } },
		{ TEXT("infinite contact cost"), [](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.ContactCost = std::numeric_limits<float>::infinity(); } },
		{ TEXT("inactive sight stat"), [](FWorld& W, FScenarioFactionStart&) { W.Stats.Reset(); } },
		{ TEXT("guarded fact that cannot be guarded"), [](FWorld&, FScenarioFactionStart& S) { FWorld::Guard(S, FKnowledgeModel::SiteOwnerFactId, EControl::Secret); } },
		{ TEXT("guarded metric without a resource"), [](FWorld&, FScenarioFactionStart& S) { FWorld::Guard(S, TEXT("Metric.Ghosts"), EControl::Secret); } },
		{ TEXT("fact guarded twice"), [](FWorld&, FScenarioFactionStart& S) { FWorld::Hide(S, EControl::Secret); FWorld::Hide(S, EControl::Public); } },
		{ TEXT("aging map"), [Row](FWorld& W, FScenarioFactionStart&)
			{
				FFactDefinition Fact = Row(FKnowledgeModel::SiteExitsFactId, TEXT("Site"), EFactValue::Routes);
				Fact.HalfLifeDays = 3.f;
				W.Scenario->Knowledge.Facts.Add(Fact);
			} },
		{ TEXT("guarded existence"), [Row](FWorld& W, FScenarioFactionStart&)
			{
				FFactDefinition Fact = Row(FKnowledgeModel::SiteExistsFactId, TEXT("Site"), EFactValue::Bool);
				Fact.bOverrideInformationControl = true;
				W.Scenario->Knowledge.Facts.Add(Fact);
			} },
		{ TEXT("reshaped built-in fact"), [Row](FWorld& W, FScenarioFactionStart&) { W.Scenario->Knowledge.Facts.Add(Row(FKnowledgeModel::SiteOwnerFactId, TEXT("Site"), EFactValue::Bool)); } },
		{ TEXT("report about an unknown site"), [Seed](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Seed(SiteKey(TEXT("Atlantis"), FKnowledgeModel::SiteOwnerFactId), EFactValue::Entity)); } },
		{ TEXT("report of an empty site"), [Seed](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Seed(SiteKey(TEXT("Home"), FKnowledgeModel::SitePresenceFactId), EFactValue::Bool)); } },
		{ TEXT("unknown owner"), [EntitySeed, OwnerKey](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(EntitySeed(OwnerKey, TEXT("Faction"), TEXT("Nobody"))); } },
		{ TEXT("site as owner"), [EntitySeed, OwnerKey](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(EntitySeed(OwnerKey, TEXT("Site"), TEXT("Away"))); } },
		{ TEXT("sighting without a place"), [EntitySeed, SightingKey](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(EntitySeed(SightingKey, NAME_None, NAME_None)); } },
		{ TEXT("sighting at an unknown site"), [EntitySeed, SightingKey](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(EntitySeed(SightingKey, TEXT("Site"), TEXT("Atlantis"))); } },
		{ TEXT("route to an unknown site"), [Routes, Route](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Routes({ Route(TEXT("Atlantis")) })); } },
		{ TEXT("route to itself"), [Routes, Route](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Routes({ Route(TEXT("Home")) })); } },
		{ TEXT("free route"), [Routes, Route](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Routes({ Route(TEXT("Away"), 0.f) })); } },
		{ TEXT("repeated route"), [Routes, Route](FWorld&, FScenarioFactionStart& S) { S.StartingReports.Add(Routes({ Route(TEXT("Away")), Route(TEXT("Away"), 2.f) })); } },
	};

	for (const FCase& Case : Cases)
	{
		FWorld World({ TEXT("Home"), TEXT("Away") });
		World.Connect(TEXT("Home"), TEXT("Away"));
		World.AddFaction(TEXT("Host"), TEXT("Home"), true, World.Scout.Get());
		TestTrue(*FString::Printf(TEXT("Stages before the mistake: %s"), Case.Label), World.Start());

		Case.Break(World, World.Scenario->FactionStarts[0]);
		TestFalse(*FString::Printf(TEXT("Rejected: %s"), Case.Label), World.Start());
		TestTrue(*FString::Printf(TEXT("Reported as a knowledge problem: %s"), Case.Label),
			World.Diagnostics.ContainsByPredicate([](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code == ELivingWorldDefinitionDiagnosticCode::InvalidKnowledgeConfiguration;
			}));

		// With knowledge off the same data is ignored and nobody observes.
		World.Scenario->bEnableKnowledge = false;
		TestTrue(*FString::Printf(TEXT("Ignored when knowledge is off: %s"), Case.Label), World.Start());
		World.NextDay();
		TestTrue(TEXT("Nothing is observed when knowledge is off"),
			World.Faction(TEXT("Host")).Knowledge.Claims.IsEmpty() && World.State.Knowledge.EffortByObserver.IsEmpty());
	}

	// The facade commits nothing when the start is rejected.
	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	FWorld World({ TEXT("Home"), TEXT("Away") });
	World.Connect(TEXT("Home"), TEXT("Away"));
	World.AddFaction(TEXT("Host"), TEXT("Home"), true, World.Scout.Get());
	TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
	Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
	Subsystem->SetSimulationDefinitions({ World.Strength.Get() }, {}, {}, {},
		{ World.Crew.Get(), World.Scout.Get() }, { World.Sight.Get() }, {}, nullptr, {}, 3);
	TestTrue(TEXT("The facade loads a valid start"), Subsystem->LoadScenarioDefinition(World.Scenario.Get()));
	Subsystem->RunDailySimulationTick();
	const FString Before = FLivingWorldPlannerTestFixture::FingerprintSimulationState(Subsystem->GetSimulationState());
	TestTrue(TEXT("The facade observes every day"),
		Subsystem->GetSimulationState().Factions[0].Knowledge.Claims
			.FindChecked(SiteKey(TEXT("Away"), FKnowledgeModel::SiteExitsFactId)).ObservedDay == 1);
	World.Scenario->Knowledge.ControlRules.Pop();
	TestFalse(TEXT("The facade rejects a broken one"), Subsystem->LoadScenarioDefinition(World.Scenario.Get()));
	TestEqual(TEXT("...and the running world is untouched"),
		FLivingWorldPlannerTestFixture::FingerprintSimulationState(Subsystem->GetSimulationState()), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeObservationOrderTest,
	"LivingWorldSim.Knowledge.Observation.EverybodyObservesBeforeAnybodyActs", ObservationTestFlags)

bool FLivingWorldKnowledgeObservationOrderTest::RunTest(const FString& Parameters)
{
	auto RunDay = [](bool bKnowledge)
	{
		FLivingWorldSimulationState State;
		State.Knowledge.bEnabled = bKnowledge;
		State.Factions.SetNum(2);
		State.Factions[0].FactionId = TEXT("1");
		State.Factions[1].FactionId = TEXT("2");
		TArray<FString> Calls;
		FDailySimulationOperations Operations;
		Operations.RegenerateSiteResources = [&Calls]() { Calls.Add(TEXT("Regenerate")); };
		Operations.SyncDerivedStats = [&Calls](FFactionInstanceState& Faction) { Calls.Add(TEXT("Sync") + Faction.FactionId.ToString()); };
		Operations.ObserveWorld = [&Calls]() { Calls.Add(TEXT("Observe")); };
		FDailySimulationRunner(State, Operations, FDailySimulationLogging()).RunDay();
		Calls.SetNum(FMath::Min(Calls.Num(), 5));
		return FString::Join(Calls, TEXT(">"));
	};
	TestEqual(TEXT("One shared observation after everybody's stats are current"),
		RunDay(true), FString(TEXT("Regenerate>Sync1>Sync2>Observe>Sync1")));
	TestEqual(TEXT("With knowledge off the step does not exist"),
		RunDay(false), FString(TEXT("Regenerate>Sync1>Sync2>Sync1>Sync1")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeObservationFiveRegionTest,
	"LivingWorldSim.Knowledge.Observation.FiveRegionThirtyDaysInAnyOrder", ObservationTestFlags)

bool FLivingWorldKnowledgeObservationFiveRegionTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldPhase3BContent;

	FLegacyArrays Original;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Original.Load()))
	{
		return false;
	}

	auto Copy = [](const UScenarioDefinition* Source)
	{
		TStrongObjectPtr<UScenarioDefinition> Result(DuplicateObject<UScenarioDefinition>(Source, GetTransientPackage()));
		Result->SetFlags(RF_Transient);
		return Result;
	};
	// The real scenario with wide sight and contact, so that there is a lot to
	// see, and with one faction hiding. No starting reports: everything that is
	// known was observed. Any stat works for sight; the content has none for it.
	const TStrongObjectPtr<UScenarioDefinition> Observing = Copy(Original.Scenario);
	Observing->bEnableKnowledge = true;
	Observing->Knowledge.ContactCost = 6.f;
	UStatDefinition* const* AttackStat = Original.Stats.FindByPredicate(
		[](const UStatDefinition* Stat) { return Stat && Stat->StatId == TEXT("Attack"); });
	Observing->Knowledge.SightStat = AttackStat ? *AttackStat : Original.Stats[0];
	FWorld::Hide(Observing->FactionStarts[0], EInformationControl::Secret);

	auto Start = [](const FLegacyArrays& Arrays, const UScenarioDefinition* Scenario)
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Arrays.Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		Subsystem->LoadScenarioDefinition(Scenario);
		return Subsystem;
	};

	FLegacyArrays Reordered = Original;
	Algo::Reverse(Reordered.Resources);
	Algo::Reverse(Reordered.Needs);
	Algo::Reverse(Reordered.Goals);
	Algo::Reverse(Reordered.Actions);
	Algo::Reverse(Reordered.Units);
	Algo::Reverse(Reordered.Stats);

	// Factions and connections the other way round as well.
	const TStrongObjectPtr<UScenarioDefinition> Shuffled = Copy(Observing.Get());
	const TStrongObjectPtr<UWorldGeographyDefinition> ShuffledMap(
		DuplicateObject<UWorldGeographyDefinition>(Observing->AuthoredGeography, GetTransientPackage()));
	ShuffledMap->SetFlags(RF_Transient);
	Algo::Reverse(ShuffledMap->Geography.SiteConnections);
	Shuffled->AuthoredGeography = ShuffledMap.Get();
	Algo::Reverse(Shuffled->FactionStarts);

	// Group IDs are handed out in creation order, so they are left out, and
	// factions and groups are compared as sets.
	auto Describe = [](const ULivingWorldSimSubsystem& Subsystem)
	{
		FLivingWorldSimulationState State = Subsystem.GetSimulationState();
		State.Factions.Sort([](const FFactionInstanceState& A, const FFactionInstanceState& B)
		{
			return A.FactionId.ToString() < B.FactionId.ToString();
		});
		for (FWorldUnitGroupState& Group : State.UnitGroups)
		{
			Group.GroupId = NAME_None;
		}
		State.UnitGroups.Sort([](const FWorldUnitGroupState& A, const FWorldUnitGroupState& B)
		{
			const FString Left = A.OwningFactionId.ToString() + TEXT("|") + A.UnitTypeId.ToString() + TEXT("|") + A.CurrentSiteId.ToString();
			const FString Right = B.OwningFactionId.ToString() + TEXT("|") + B.UnitTypeId.ToString() + TEXT("|") + B.CurrentSiteId.ToString();
			return Left == Right ? A.Count < B.Count : Left < Right;
		});
		FString Effort;
		for (const FFactionInstanceState& Faction : State.Factions)
		{
			TArray<FString> Lines;
			for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry :
				State.Knowledge.EffortByObserver.FindChecked(Faction.FactionId).Entries)
			{
				Lines.Add(FString::Printf(TEXT("%s/%s/%s=%d@%d"), *Entry.Key.Fact.Subject.Id.ToString(),
					*Entry.Key.Fact.FactId.ToString(), *Entry.Key.ControllerId.ToString(),
					Entry.Value.Effort, Entry.Value.StartDay));
			}
			Lines.Sort();
			Effort += TEXT("|") + Faction.FactionId.ToString() + TEXT(":") + FString::Join(Lines, TEXT(","));
		}
		return OrderInsensitiveFingerprint(State) + Effort;
	};

	const TStrongObjectPtr<ULivingWorldSimSubsystem> Off = Start(Original, Original.Scenario);
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Forward = Start(Original, Observing.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Backward = Start(Reordered, Shuffled.Get());
	if (!TestTrue(TEXT("Knowledge is on in both runs"),
		Forward->GetSimulationState().Knowledge.bEnabled && Backward->GetSimulationState().Knowledge.bEnabled))
	{
		return false;
	}

	double OffSeconds = 0.0;
	double OnSeconds = 0.0;
	auto Tick = [](ULivingWorldSimSubsystem& Subsystem, double& Seconds)
	{
		const double Before = FPlatformTime::Seconds();
		Subsystem.RunDailySimulationTick();
		Seconds += FPlatformTime::Seconds() - Before;
	};
	for (int32 Day = 0; Day <= 30; ++Day)
	{
		if (Day > 0)
		{
			Tick(*Off, OffSeconds);
			Tick(*Forward, OnSeconds);
			Backward->RunDailySimulationTick();
		}
		if (!TestEqual(*FString::Printf(TEXT("Order does not matter, day %d"), Day), Describe(*Backward), Describe(*Forward)))
		{
			return false;
		}
	}

	// The comparison is worth little if nobody saw anything.
	int32 LeastSites = MAX_int32;
	int32 Identified = 0;
	TSet<FString> Maps;
	for (const FFactionInstanceState& Faction : Forward->GetSimulationState().Factions)
	{
		TArray<FString> Exits;
		for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
		{
			if (Claim.Key.FactId == FKnowledgeModel::SiteExitsFactId)
			{
				Exits.Add(Claim.Key.Subject.Id.ToString());
			}
			Identified += Claim.Key.FactId == FKnowledgeModel::FactionExistsFactId ? 1 : 0;
		}
		LeastSites = FMath::Min(LeastSites, Exits.Num());
		Exits.Sort();
		Maps.Add(FString::Join(Exits, TEXT(",")));
	}
	TestTrue(TEXT("Everybody mapped something"), LeastSites > 0);
	TestTrue(TEXT("Different starts learned different maps"), Maps.Num() > 1);
	TestTrue(TEXT("Some factions met"), Identified > 0);
	TestTrue(TEXT("Nothing is observed with knowledge off"),
		Off->GetSimulationState().Factions[0].Knowledge.Claims.IsEmpty() &&
		Off->GetSimulationState().Knowledge.EffortByObserver.IsEmpty());

	// The pass alone, because whole days also differ by what factions decide.
	FLivingWorldSimulationState Scratch = Forward->GetSimulationState();
	TArray<TObjectPtr<UUnitDefinition>> Units(Original.Units);
	TArray<TObjectPtr<UStatDefinition>> Stats(Original.Stats);
	const double Before = FPlatformTime::Seconds();
	for (int32 Pass = 0; Pass < 100; ++Pass)
	{
		++Scratch.SimulatedDayCount;
		FKnowledgeObservation::ObserveDay(Units, Stats, Scratch);
	}
	const double PassSeconds = (FPlatformTime::Seconds() - Before) / 100.0;
	AddInfo(FString::Printf(
		TEXT("Average day over 30 days: %.3f ms with knowledge off, %.3f ms with it on. Observation pass alone: %.4f ms. Fewest sites mapped: %d. Identifications: %d."),
		OffSeconds * 1000.0 / 30.0, OnSeconds * 1000.0 / 30.0, PassSeconds * 1000.0, LeastSites, Identified));
	return true;
}

} // namespace LivingWorldKnowledgeObservationTests

#endif
