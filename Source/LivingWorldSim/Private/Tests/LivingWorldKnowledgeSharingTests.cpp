#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Simulation/KnowledgeSharing.h"
#include "Tests/LivingWorldKnowledgeTestWorld.h"

#include <limits>

// What factions tell each other, and what must never reach somebody that way.

namespace LivingWorldKnowledgeSharingTests
{
	using namespace LivingWorldKnowledgeTestWorld;

	constexpr EAutomationTestFlags SharingTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using EControl = EInformationControl;

	const FName A(TEXT("A"));
	const FName B(TEXT("B"));
	const FName C(TEXT("C"));
	const FName D(TEXT("D"));

	// Functions, not constants: they need names another source file initializes.
	FName StrengthFact()
	{
		return FKnowledgeModel::MakeMetricFactId(TEXT("Strength"));
	}

	FKnowledgeSeed AmountSeed(FName SubjectId, float Amount, int32 AgeDays = 0)
	{
		FKnowledgeSeed Seed;
		Seed.Key = FactionKey(SubjectId, StrengthFact());
		Seed.Value.Number = Amount;
		Seed.AgeDays = AgeDays;
		return Seed;
	}

	/** A designer fact about something the framework has never heard of. */
	FKnowledgeSeed PermitSeed(FName PermitId, float Value, float Reliability = 1.f, FName FactId = TEXT("Permit.Fee"))
	{
		FKnowledgeSeed Seed;
		Seed.Key.Subject.Kind = TEXT("Permit");
		Seed.Key.Subject.Id = PermitId;
		Seed.Key.FactId = FactId;
		Seed.Value.Number = Value;
		Seed.Reliability = Reliability;
		return Seed;
	}

	FFactDefinition FactRow(FName FactId, FName SubjectKind, EFactValue Kind, float HalfLifeDays, EControl Control)
	{
		FFactDefinition Row;
		Row.FactId = FactId;
		Row.SubjectKind = SubjectKind;
		Row.ValueKind = Kind;
		Row.HalfLifeDays = HalfLifeDays;
		Row.bOverrideInformationControl = true;
		Row.InformationControl = Control;
		return Row;
	}

	FMetricDisclosure Disclose(EDisclosure Mode, const TArray<FName>& Recipients = {})
	{
		FMetricDisclosure Row;
		Row.FactId = StrengthFact();
		Row.Mode = Mode;
		Row.AuthorizedRecipients = Recipients;
		return Row;
	}

	void SetAmount(const FWorld& World, FScenarioFactionStart& Start, float Amount)
	{
		FScenarioFactionResourceStart Resource;
		Resource.ResourceDefinition = World.Strength.Get();
		Resource.StartingAmount = Amount;
		Start.StartingResources = { Resource };
	}

	FScenarioFactionStart& StartOf(const FWorld& World, FName FactionId)
	{
		return *World.Scenario->FactionStarts.FindByPredicate(
			[FactionId](const FScenarioFactionStart& Start) { return Start.FactionId == FactionId; });
	}

	/** A meets B and B meets C, but A and C are too far apart. D is out of reach. */
	TUniquePtr<FWorld> MakeChain(bool bReversed = false, bool bExtraContacts = false)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("SiteA"), TEXT("SiteB"), TEXT("SiteC"), TEXT("SiteD"), TEXT("Crossing") });
		World->bAcquainted = true;
		World->Strength->MaxValue = 1000.f;
		World->Scenario->Knowledge.ContactCost = 1.f;
		World->Connect(TEXT("SiteA"), TEXT("SiteB"));
		World->Connect(TEXT("SiteB"), TEXT("SiteC"));
		World->Connect(TEXT("SiteC"), TEXT("SiteD"), 100.f);
		World->Connect(TEXT("SiteD"), TEXT("Crossing"), 100.f);
		World->AddFaction(A, TEXT("SiteA"), true);
		World->AddFaction(B, TEXT("SiteB"), true);
		World->AddFaction(C, TEXT("SiteC"), true);
		World->AddFaction(D, TEXT("SiteD"), true);
		if (bExtraContacts)
		{
			// A second place for A and B to meet, once B holds it, and more people.
			World->Connect(TEXT("SiteA"), TEXT("Crossing"), 0.5f);
			World->Connect(TEXT("Crossing"), TEXT("SiteB"), 0.5f);
			FScenarioUnitStart Units;
			Units.UnitDefinition = World->Crew.Get();
			Units.StartingCount = 5.f;
			StartOf(*World, B).StartingUnits.Add(Units);
		}
		if (bReversed)
		{
			Algo::Reverse(World->Scenario->FactionStarts);
			Algo::Reverse(World->Geography->Geography.SiteConnections);
		}
		return World;
	}

	/** The freight example: A has measured D's throughput, which is no secret. */
	TUniquePtr<FWorld> MakeFreight(bool bReversed = false, bool bExtraContacts = false)
	{
		TUniquePtr<FWorld> World = MakeChain(bReversed, bExtraContacts);
		World->Scenario->Knowledge.Facts = {
			FactRow(StrengthFact(), FKnowledgeModel::FactionSubjectKind, EFactValue::Number, 4.f, EControl::Public) };
		StartOf(*World, A).StartingReports = { AmountSeed(D, 100.f) };
		return World;
	}

	/** One day's exchange between factions that all know each other. */
	TArray<FKnowledgeInbox> ExchangeAmongFriends(
		const TArray<FFactionInstanceState>& Factions, const TArray<FKnowledgeContact>& Contacts, const FKnowledgeSettings& Settings)
	{
		TSet<FName> Everybody;
		for (const FFactionInstanceState& Faction : Factions)
		{
			Everybody.Add(Faction.FactionId);
		}
		TArray<TSet<FName>> Known;
		Known.Init(Everybody, Factions.Num());
		return FKnowledgeSharing::Exchange(Factions, Known, {}, {}, Contacts, Settings, 1);
	}

	void GiveCrossingToB(FWorld& World)
	{
		World.State.Sites.FindByPredicate(
			[](const FSiteState& Site) { return Site.SiteId == TEXT("Crossing"); })->OwningFactionId = B;
	}

	const FKnowledgeReport* FindAnnouncement(FWorld& World, FName ObserverId, FName SubjectId)
	{
		return World.Faction(ObserverId).Knowledge.Announcements.Find(FactionKey(SubjectId, StrengthFact()));
	}

	FEvaluationEvidence Evaluate(FWorld& World, FName ObserverId, float Prior, EEvaluationAggregationMode Mode = EEvaluationAggregationMode::Max)
	{
		const TStrongObjectPtr<UEvaluationRuleDefinition> Rule(NewDefinition<UEvaluationRuleDefinition>());
		Rule->MetricDefinition = World.Strength.Get();
		Rule->AggregationMode = Mode;
		Rule->UnknownMetricPrior = Prior;
		return FKnowledgeModel::EvaluateRule(*Rule, ObserverId, World.Faction(ObserverId).Knowledge,
			World.State.Knowledge.Settings, World.State.SimulatedDayCount);
	}

	/** Reports a faction got from others, without the names implied by them. */
	int32 CountReceived(FWorld& World, FName ObserverId, int32 Day)
	{
		int32 Count = 0;
		for (const TPair<FFactKey, FKnowledgeReport>& Claim : World.Faction(ObserverId).Knowledge.Claims)
		{
			Count += Claim.Value.Hops > 0 && Claim.Value.ReceivedDay == Day ? 1 : 0;
		}
		return Count;
	}

	FFactionInstanceState MakeHolder(FName FactionId, const TArray<FKnowledgeSeed>& Seeds, const FKnowledgeSettings& Settings)
	{
		FFactionInstanceState Faction;
		Faction.FactionId = FactionId;
		TArray<FKnowledgeReport> Reports;
		for (const FKnowledgeSeed& Seed : Seeds)
		{
			FKnowledgeReport& Report = Reports.AddDefaulted_GetRef();
			Report.Key = Seed.Key;
			Report.Value = Seed.Value;
			Report.OriginId = FactionId;
			Report.ObservedDay = -Seed.AgeDays;
			Report.SourceReliability = Seed.Reliability;
			Report.InformationControl = EControl::Public;
		}
		FKnowledgeModel::MergeReports(Faction.Knowledge, Settings, Reports);
		return Faction;
	}

	FString DescribeSubjects(const TArray<FKnowledgeReport>& Reports)
	{
		TArray<FString> Names;
		for (const FKnowledgeReport& Report : Reports)
		{
			Names.Add(Report.Key.Subject.Id.ToString());
		}
		Names.Sort();
		return FString::Join(Names, TEXT(","));
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingFreightTest,
	"LivingWorldSim.Knowledge.Sharing.ReportsTravelOneMeetingADay", SharingTestFlags)

bool FLivingWorldSharingFreightTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(D, StrengthFact());
	const TUniquePtr<FWorld> World = MakeFreight();
	const TUniquePtr<FWorld> Reversed = MakeFreight(true);
	const TUniquePtr<FWorld> Crowded = MakeFreight(false, true);
	// B knows more places here, so give it the time to talk about all of them.
	Crowded->Scenario->Knowledge.ReportsPerContact = 100;
	if (!TestTrue(TEXT("Worlds stage"), World->Start() && Reversed->Start() && Crowded->Start()))
	{
		return false;
	}

	GiveCrossingToB(*Crowded);

	TestTrue(TEXT("Day 0: nothing is exchanged yet"), !World->Find(B, Key) && !World->Find(C, Key));
	TestEqual(TEXT("Day 0: A's own estimate"), Evaluate(*World, A, 20.f).Output, 100.f);

	World->NextDay();
	const FKnowledgeReport* AtB = World->Find(B, Key);
	if (!TestNotNull(TEXT("Day 1: B has heard"), AtB))
	{
		return false;
	}
	TestTrue(TEXT("Day 1: B's copy says where it came from"),
		AtB->OriginId == A && AtB->ViaId == A && AtB->Hops == 1 && AtB->ObservedDay == 0 && AtB->ReceivedDay == 1 &&
		AtB->Method == EObservationMethod::Seed && AtB->InformationControl == EControl::Public && AtB->Value.Number == 100.f);
	TestTrue(TEXT("Day 1: B trusts it at 0.6727"),
		FMath::IsNearlyEqual(FKnowledgeModel::CalculateConfidence(*AtB, 4.f, 1), 0.67272f, 0.0001f));
	TestTrue(TEXT("Day 1: B's estimate"), FMath::IsNearlyEqual(Evaluate(*World, B, 20.f).Output, 73.82f, 0.01f));
	TestNull(TEXT("Day 1: C cannot know yet"), World->Find(C, Key));

	World->NextDay();
	const FKnowledgeReport* AtC = World->Find(C, Key);
	if (!TestNotNull(TEXT("Day 2: C has heard"), AtC))
	{
		return false;
	}
	TestTrue(TEXT("Day 2: C's copy keeps the origin and date"),
		AtC->OriginId == A && AtC->ViaId == B && AtC->Hops == 2 && AtC->ObservedDay == 0 && AtC->ReceivedDay == 2);
	TestTrue(TEXT("Day 2: C trusts it at 0.45255"),
		FMath::IsNearlyEqual(FKnowledgeModel::CalculateConfidence(*AtC, 4.f, 2), 0.45255f, 0.0001f));
	TestTrue(TEXT("Day 2: C's estimate"), FMath::IsNearlyEqual(Evaluate(*World, C, 20.f).Output, 56.20f, 0.01f));

	World->NextDay();
	World->NextDay();
	TestTrue(TEXT("Day 4: C's estimate has aged"), FMath::IsNearlyEqual(Evaluate(*World, C, 20.f).Output, 45.6f, 0.01f));

	// Everything has had time to come back by now.
	const FKnowledgeReport* AtA = World->Find(A, Key);
	TestTrue(TEXT("A's own report never returns to it"), AtA && AtA->Hops == 0 && AtA->ViaId.IsNone());
	AtB = World->Find(B, Key);
	TestTrue(TEXT("B keeps the shorter path"), AtB && AtB->Hops == 1 && AtB->ReceivedDay == 1);
	for (const FName& Observer : { A, B, C, D })
	{
		for (const TPair<FFactKey, FKnowledgeReport>& Claim : World->Faction(Observer).Knowledge.Claims)
		{
			TestFalse(TEXT("Nobody is told about itself"), Claim.Key.Subject.Id == Observer);
			TestFalse(TEXT("Nobody gets its own observation back"), Claim.Value.Hops > 0 && Claim.Value.OriginId == Observer);
		}
	}

	for (int32 Day = 0; Day < 4; ++Day)
	{
		Reversed->NextDay();
		Crowded->NextDay();
	}
	for (const FName& Observer : { A, B, C, D })
	{
		TestEqual(TEXT("The authoring order does not matter"), Reversed->ReadBook(Observer), World->ReadBook(Observer));
	}
	const FKnowledgeReport* ThroughCrowd = Crowded->Find(C, Key);
	TestTrue(TEXT("Meeting in several places adds neither speed nor trust"),
		ThroughCrowd && ThroughCrowd->Hops == 2 && ThroughCrowd->ReceivedDay == 2 &&
		ThroughCrowd->PathReliability == World->Find(C, Key)->PathReliability);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingDayZeroTest,
	"LivingWorldSim.Knowledge.Sharing.WrongStartingReportsAreNotPassedOn", SharingTestFlags)

bool FLivingWorldSharingDayZeroTest::RunTest(const FString& Parameters)
{
	// A starts with fresh, fully trusted and wrong reports about its own site: a
	// road to SiteD instead of SiteB, and C as the owner. On day 1 it meets B and
	// speaks from its day-zero book. B cannot see SiteA itself.
	for (const bool bReversed : { false, true })
	{
		const TUniquePtr<FWorld> World = MakeChain(bReversed);
		FKnowledgeSeed Exits;
		Exits.Key = SiteKey(TEXT("SiteA"), FKnowledgeModel::SiteExitsFactId);
		Exits.Value.Kind = EFactValue::Routes;
		Exits.Value.Routes.AddDefaulted_GetRef().ToSiteId = TEXT("SiteD");
		FKnowledgeSeed Owner;
		Owner.Key = SiteKey(TEXT("SiteA"), FKnowledgeModel::SiteOwnerFactId);
		Owner.Value.Kind = EFactValue::Entity;
		Owner.Value.Entity.Kind = FKnowledgeModel::FactionSubjectKind;
		Owner.Value.Entity.Id = C;
		StartOf(*World, A).StartingReports = { Exits, Owner };
		if (bReversed)
		{
			Algo::Reverse(StartOf(*World, A).StartingReports);
		}
		if (!TestTrue(TEXT("Scenario stages"), World->Start()))
		{
			return false;
		}

		const FString Order = bReversed ? TEXT(" (reversed)") : TEXT("");
		auto OwnerOfSiteA = [&World](FName ObserverId)
		{
			const FKnowledgeReport* Report = World->Find(ObserverId, SiteKey(TEXT("SiteA"), FKnowledgeModel::SiteOwnerFactId));
			return Report ? Report->Value.Entity.Id.ToString() : FString(TEXT("?"));
		};
		TestEqual(*(TEXT("Day 0: A believes the road it sees") + Order), World->Exits(A, TEXT("SiteA")), FString(TEXT("SiteB")));
		TestEqual(*(TEXT("Day 0: A knows that it owns SiteA") + Order), OwnerOfSiteA(A), FString(TEXT("A")));
		TestEqual(*(TEXT("Day 0: B has heard nothing") + Order), World->Exits(B, TEXT("SiteA")), FString(TEXT("?")));

		// C hears on day 2 what B was told on day 1.
		for (const FName& Listener : { B, C })
		{
			World->NextDay();
			const FKnowledgeReport* Road = World->Find(Listener, SiteKey(TEXT("SiteA"), FKnowledgeModel::SiteExitsFactId));
			TestTrue(*FString::Printf(TEXT("%s is told what was seen on day 0%s"), *Listener.ToString(), *Order),
				Road && Road->Hops > 0 && Road->ObservedDay == 0 && Road->Method == EObservationMethod::Local);
			TestEqual(*FString::Printf(TEXT("%s is told of the real road%s"), *Listener.ToString(), *Order),
				World->Exits(Listener, TEXT("SiteA")), FString(TEXT("SiteB")));
			TestEqual(*FString::Printf(TEXT("%s is told of the real owner%s"), *Listener.ToString(), *Order),
				OwnerOfSiteA(Listener), FString(TEXT("A")));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingTopologyTest,
	"LivingWorldSim.Knowledge.Sharing.ReportsFollowTheRoads", SharingTestFlags)

bool FLivingWorldSharingTopologyTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(D, StrengthFact());
	{
		// The road beyond B closes after everybody met on day zero.
		const TUniquePtr<FWorld> World = MakeFreight();
		if (!TestTrue(TEXT("Scenario stages"), World->Start()))
		{
			return false;
		}
		for (FSiteConnectionState& Connection : World->State.SiteConnections)
		{
			Connection.bEnabled = Connection.FromSiteId == TEXT("SiteA");
		}
		bool bHeard = false;
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			World->NextDay();
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : World->Faction(C).Knowledge.Claims)
			{
				bHeard |= Claim.Value.Hops > 0;
			}
		}
		TestFalse(TEXT("Nothing reaches C in 30 days without a road"), bHeard);
		TestNull(TEXT("...least of all the report"), World->Find(C, Key));
		TestTrue(TEXT("B did hear"), World->Find(B, Key) != nullptr);
		TestEqual(TEXT("...once, and holds it as received"), World->Find(B, Key)->ReceivedDay, 1);
	}
	{
		// Downstream -> Upstream does not exist. Both sides have something to tell.
		FWorld World({ TEXT("Up"), TEXT("Down") });
		World.Connect(TEXT("Up"), TEXT("Down"), 1.f, false);
		World.Connect(TEXT("Down"), TEXT("Up"), 50.f, false);
		World.Scenario->Knowledge.ContactCost = 1.f;
		World.Scenario->Knowledge.Facts = {
			FactRow(TEXT("Permit.Fee"), TEXT("Permit"), EFactValue::Number, 0.f, EControl::Public) };
		World.AddFaction(A, TEXT("Up"), true).StartingReports = { PermitSeed(TEXT("North"), 1.f) };
		World.AddFaction(B, TEXT("Down"), true).StartingReports = { PermitSeed(TEXT("South"), 2.f) };
		World.bAcquainted = true;
		if (!TestTrue(TEXT("One-way world stages"), World.Start()))
		{
			return false;
		}
		for (int32 Day = 0; Day < 5; ++Day)
		{
			World.NextDay();
		}
		TestTrue(TEXT("Both know each other"), World.KnowsFaction(A, B) && World.KnowsFaction(B, A));
		TestNotNull(TEXT("Reports go down the one-way road"), World.Find(B, PermitSeed(TEXT("North"), 0.f).Key));
		TestNull(TEXT("...and never up"), World.Find(A, PermitSeed(TEXT("South"), 0.f).Key));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingBudgetTest,
	"LivingWorldSim.Knowledge.Sharing.LimitedTimeGoesToTheMostUsefulReports", SharingTestFlags)

bool FLivingWorldSharingBudgetTest::RunTest(const FString& Parameters)
{
	FKnowledgeSettings Settings;
	Settings.Facts = { FactRow(TEXT("Permit.Fee"), TEXT("Permit"), EFactValue::Number, 10.f, EControl::Public) };

	FKnowledgeSeed Old = PermitSeed(TEXT("Old"), 1.f);
	Old.AgeDays = 6;
	FKnowledgeSeed Older = PermitSeed(TEXT("Older"), 1.f);
	Older.AgeDays = 9;
	auto Aged = [](FKnowledgeSeed Seed, int32 AgeDays)
	{
		Seed.AgeDays = AgeDays;
		return Seed;
	};

	// The recipient has poor copies of Old and Older and nothing on the rest.
	// Same would lose against what the recipient has.
	const FFactionInstanceState Sender = MakeHolder(A, {
		PermitSeed(TEXT("Same"), 1.f), Aged(Old, 0), Aged(Older, 0),
		PermitSeed(TEXT("Weak"), 1.f, 0.3f), PermitSeed(TEXT("Zeta"), 1.f), PermitSeed(TEXT("Beta"), 1.f) }, Settings);
	const FFactionInstanceState Recipient = MakeHolder(B, { PermitSeed(TEXT("Same"), 1.f), Old, Older }, Settings);
	const TArray<FFactionInstanceState> Factions = { Sender, Recipient };
	const TArray<FFactionInstanceState> Swapped = { Recipient, Sender };

	auto Send = [&](int32 Budget, const TArray<FKnowledgeContact>& Contacts = { { 0, 1 } })
	{
		Settings.ReportsPerContact = Budget;
		return DescribeSubjects(ExchangeAmongFriends(Factions, Contacts, Settings)[1].Reports);
	};
	TestEqual(TEXT("Unknown and trusted comes first, then by name"), Send(1), FString(TEXT("Beta")));
	TestEqual(TEXT("Then the next name"), Send(2), FString(TEXT("Beta,Zeta")));
	TestEqual(TEXT("Unknown beats known, even when weak"), Send(3), FString(TEXT("Beta,Weak,Zeta")));
	TestEqual(TEXT("Then what is most out of date"), Send(4), FString(TEXT("Beta,Older,Weak,Zeta")));
	TestEqual(TEXT("What the recipient has already is never sent"), Send(100), FString(TEXT("Beta,Old,Older,Weak,Zeta")));
	TestEqual(TEXT("Meeting twice does not double the time"), Send(1, { { 0, 1 }, { 0, 1 } }), FString(TEXT("Beta")));
	TestEqual(TEXT("No time, no reports"), Send(0), FString());
	Settings.ReportsPerContact = 2;
	TestEqual(TEXT("The choice does not depend on the order of factions"),
		DescribeSubjects(ExchangeAmongFriends(Swapped, { { 1, 0 } }, Settings)[0].Reports), FString(TEXT("Beta,Zeta")));
	Settings.RelayReliability = 0.f;
	TestEqual(TEXT("Worthless relays are not sent"), Send(8), FString());

	// In a running world with time for one report, news still arrives one by one.
	const TUniquePtr<FWorld> World = MakeFreight(false, true);
	World->Scenario->Knowledge.ReportsPerContact = 1;
	World->Scenario->Knowledge.Facts.Add(FactRow(TEXT("Permit.Fee"), TEXT("Permit"), EFactValue::Number, 0.f, EControl::Public));
	for (const TCHAR* PermitId : { TEXT("P1"), TEXT("P2"), TEXT("P3") })
	{
		StartOf(*World, D).StartingReports.Add(PermitSeed(PermitId, 1.f));
		StartOf(*World, A).StartingReports.Add(PermitSeed(PermitId, 1.f));
	}
	if (!TestTrue(TEXT("Scenario stages"), World->Start()))
	{
		return false;
	}
	GiveCrossingToB(*World);
	for (int32 Day = 1; Day <= 12; ++Day)
	{
		World->NextDay();
		// C meets only B, and B meets A and C, however many places that happens at.
		for (const TPair<FName, int32>& Limit : { TPair<FName, int32>(C, 1), TPair<FName, int32>(B, 2) })
		{
			int32 Explicit = 0;
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : World->Faction(Limit.Key).Knowledge.Claims)
			{
				// Names that came along with another report are free.
				const bool bName = Claim.Key.FactId == FKnowledgeModel::SiteExistsFactId ||
					Claim.Key.FactId == FKnowledgeModel::FactionExistsFactId;
				Explicit += Claim.Value.Hops > 0 && Claim.Value.ReceivedDay == Day && !bName ? 1 : 0;
			}
			TestTrue(*FString::Printf(TEXT("%s gets at most %d on day %d"), *Limit.Key.ToString(), Limit.Value, Day),
				Explicit <= Limit.Value);
		}
	}
	TestTrue(TEXT("Something did arrive"), CountReceived(*World, B, 1) > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingBroadcastTest,
	"LivingWorldSim.Knowledge.Sharing.AnnouncementsAreHeardButNotVerified", SharingTestFlags)

bool FLivingWorldSharingBroadcastTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(A, StrengthFact());
	auto Make = [](EDisclosure Mode)
	{
		TUniquePtr<FWorld> World = MakeChain();
		FScenarioFactionStart& Issuer = StartOf(*World, A);
		SetAmount(*World, Issuer, 120.f);
		Issuer.Disclosure = { Disclose(Mode) };
		// That the amount is a secret must neither stop nor accompany the statement.
		FWorld::Guard(Issuer, StrengthFact(), EControl::Secret);
		return World;
	};
	const TUniquePtr<FWorld> Private = Make(EDisclosure::Private);
	const TUniquePtr<FWorld> Broadcast = Make(EDisclosure::Broadcast);
	if (!TestTrue(TEXT("Worlds stage"), Private->Start() && Broadcast->Start()))
	{
		return false;
	}
	TestNull(TEXT("Nothing is announced on day 0"), FindAnnouncement(*Broadcast, B, A));

	Private->NextDay();
	Broadcast->NextDay();
	const FKnowledgeReport* AtB = FindAnnouncement(*Broadcast, B, A);
	if (!TestNotNull(TEXT("Day 1: B hears the announcement"), AtB))
	{
		return false;
	}
	TestTrue(TEXT("It is a public statement by A about today"),
		AtB->Value.Number == 120.f && AtB->OriginId == A && AtB->ViaId == A && AtB->Hops == 1 && AtB->ObservedDay == 1 &&
		AtB->Method == EObservationMethod::Broadcast && AtB->InformationControl == EControl::Public);
	TestTrue(TEXT("B's estimate is 88"), FMath::IsNearlyEqual(Evaluate(*Broadcast, B, 40.f).Output, 88.f, 0.0001f));
	TestNull(TEXT("It is not independent evidence"), Broadcast->Find(B, Key));
	TestTrue(TEXT("It gives no location"), Broadcast->SightedAt(B, A).IsNone());
	TestNull(TEXT("Day 1: C has not heard"), FindAnnouncement(*Broadcast, C, A));
	TestTrue(TEXT("A does not collect statements about itself"), Broadcast->Faction(A).Knowledge.Announcements.IsEmpty());

	Private->NextDay();
	Broadcast->NextDay();
	const FKnowledgeReport* AtC = FindAnnouncement(*Broadcast, C, A);
	TestTrue(TEXT("Day 2: C hears yesterday's statement from B"),
		AtC && AtC->ObservedDay == 1 && AtC->Hops == 2 && AtC->ViaId == B && AtC->OriginId == A);
	TestTrue(TEXT("B has today's"), FindAnnouncement(*Broadcast, B, A)->ObservedDay == 2);
	for (const FName& Observer : { B, C })
	{
		TestTrue(TEXT("A private amount is never announced or passed on"),
			!FindAnnouncement(*Private, Observer, A) && !Private->Find(Observer, Key));
	}

	// The planner expects announcements to age like any other report.
	const TStrongObjectPtr<UEvaluationRuleDefinition> Rule(NewDefinition<UEvaluationRuleDefinition>());
	const TStrongObjectPtr<UResourceDefinition> Threat(NewDefinition<UResourceDefinition>());
	Threat->ResourceId = TEXT("Threat");
	Rule->MetricDefinition = Broadcast->Strength.Get();
	Rule->OutputResource = Threat.Get();
	Rule->UnknownMetricPrior = 40.f;
	const TArray<TObjectPtr<UEvaluationRuleDefinition>> Rules = { Rule.Get() };
	const TArray<FBeliefForecastDay> Forecast = FKnowledgeModel::BuildForecast(
		Rules, B, Broadcast->Faction(B).Knowledge, Broadcast->State.Knowledge.Settings, 2, 4);
	TestTrue(TEXT("Forecast today"), FMath::IsNearlyEqual(Forecast[0].AmountByResource.FindRef(TEXT("Threat")), 88.f, 0.0001f));
	TestTrue(TEXT("Forecast after one half-life"), FMath::IsNearlyEqual(Forecast[4].AmountByResource.FindRef(TEXT("Threat")), 64.f, 0.0001f));

	// Next to a measurement the subject still counts once.
	FKnowledgeReport Measured;
	Measured.Key = Key;
	Measured.Value.Number = 100.f;
	Measured.OriginId = B;
	Measured.ObservedDay = 2;
	Measured.Method = EObservationMethod::Investigation;
	FKnowledgeBook& BookOfB = Broadcast->Faction(B).Knowledge;
	FKnowledgeModel::MergeReports(BookOfB, Broadcast->State.Knowledge.Settings, { Measured });
	const FEvaluationEvidence Sum = Evaluate(*Broadcast, B, 40.f, EEvaluationAggregationMode::Sum);
	TestTrue(TEXT("A fresh measurement wins, and nothing is counted twice"), Sum.ReadingCount == 1 && Sum.Output == 100.f);
	TestEqual(TEXT("The statement is still on record"), FindAnnouncement(*Broadcast, B, A)->Value.Number, 120.f);
	for (int32 Day = 0; Day < 4; ++Day)
	{
		Broadcast->NextDay();
	}
	TestTrue(TEXT("Once the measurement is old, the daily statement counts again"),
		FMath::IsNearlyEqual(Evaluate(*Broadcast, B, 40.f, EEvaluationAggregationMode::Sum).Output, 88.f, 0.0001f));

	// Exactly the same trust: independent evidence is preferred.
	FKnowledgeReport Equal = *FindAnnouncement(*Broadcast, B, A);
	Equal.Method = EObservationMethod::Investigation;
	Equal.Value.Number = 70.f;
	BookOfB.Claims.Add(Key, Equal);
	TestTrue(TEXT("A tie goes to the measurement"),
		FMath::IsNearlyEqual(Evaluate(*Broadcast, B, 40.f).Output, 0.6f * 70.f + 0.4f * 40.f, 0.0001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingPermissionTest,
	"LivingWorldSim.Knowledge.Sharing.GuardedReportsNeedPermissionAtEveryStep", SharingTestFlags)

bool FLivingWorldSharingPermissionTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(D, StrengthFact());
	// A holds a secret about D. Who gets to hear it over ten days?
	auto Run = [this, &Key](const TArray<FName>& Authorized, ERelayPermission TopRelay, const TCHAR* Label)
	{
		TUniquePtr<FWorld> World = MakeChain();
		StartOf(*World, A).StartingReports = { AmountSeed(D, 100.f) };
		FScenarioFactionStart& Subject = StartOf(*World, D);
		FWorld::Guard(Subject, StrengthFact(), EControl::Secret);
		Subject.Disclosure = { Disclose(EDisclosure::Private, Authorized) };
		for (FControlRule& Rule : World->Scenario->Knowledge.ControlRules)
		{
			if (Rule.Class >= EControl::Secret)
			{
				Rule.Relay = TopRelay;
			}
		}
		TestTrue(*FString::Printf(TEXT("%s: stages"), Label), World->Start());
		FString Heard;
		for (int32 Day = 1; Day <= 10; ++Day)
		{
			World->NextDay();
			for (const FName& Observer : { B, C })
			{
				const FKnowledgeReport* Report = World->Find(Observer, Key);
				if (Report && Report->ReceivedDay == Day)
				{
					Heard += FString::Printf(TEXT("%s%d "), *Observer.ToString(), Day);
					TestTrue(*FString::Printf(TEXT("%s: the copy keeps its level and date"), Label),
						Report->InformationControl == EControl::Secret && Report->ObservedDay == 0);
				}
			}
		}
		return Heard;
	};
	TestEqual(TEXT("Without a grant nobody hears"), Run({}, ERelayPermission::AuthorizedOnly, TEXT("No grant")), FString());
	TestEqual(TEXT("Only the authorized faction hears, and does not forward"),
		Run({ B }, ERelayPermission::AuthorizedOnly, TEXT("B")), FString(TEXT("B1 ")));
	TestEqual(TEXT("With both authorized it travels on"),
		Run({ C, B }, ERelayPermission::AuthorizedOnly, TEXT("B and C")), FString(TEXT("B1 C2 ")));
	TestEqual(TEXT("It does not pass through somebody who may not know"),
		Run({ C }, ERelayPermission::AuthorizedOnly, TEXT("C")), FString());
	TestEqual(TEXT("Closed blocks even the authorized"), Run({ B, C }, ERelayPermission::Closed, TEXT("Closed")), FString());

	// What a faction is has nobody in particular who could authorize it.
	const TUniquePtr<FWorld> World = MakeChain();
	FKnowledgeSeed Tags;
	Tags.Key = FactionKey(D, FKnowledgeModel::FactionTagsFactId);
	Tags.Value.Kind = EFactValue::Tags;
	StartOf(*World, A).StartingReports = { Tags };
	World->Start();
	for (int32 Day = 0; Day < 5; ++Day)
	{
		World->NextDay();
	}
	TestFalse(TEXT("A restricted classification stays where it is"), World->KnowsFaction(B, D, FKnowledgeModel::FactionTagsFactId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingHiddenTest,
	"LivingWorldSim.Knowledge.Sharing.HiddenUnitsAreNotGivenAway", SharingTestFlags)

bool FLivingWorldSharingHiddenTest::RunTest(const FString& Parameters)
{
	const FName Raiders(TEXT("Raiders"));
	enum class ERaiders { Absent, Open, Hidden };

	// Town (C) - Camp (B, with scouts) - Woods. C never gets near the woods.
	auto Make = [&](ERaiders Mode)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("Town"), TEXT("Camp"), TEXT("Woods"), TEXT("Remote") });
		World->Connect(TEXT("Town"), TEXT("Camp"));
		World->Connect(TEXT("Camp"), TEXT("Woods"));
		World->Connect(TEXT("Woods"), TEXT("Remote"), 100.f);
		World->Scenario->Knowledge.ContactCost = 1.f;
		// The most talkative scenario: even sightings and classifications are free
		// to spread unless the group itself guards them.
		World->Scenario->Knowledge.ReportsPerContact = 100;
		World->Scenario->Knowledge.Facts = {
			FactRow(FKnowledgeModel::FactionSightingFactId, TEXT("Faction"), EFactValue::Entity, 2.f, EControl::Public),
			FactRow(FKnowledgeModel::FactionTagsFactId, TEXT("Faction"), EFactValue::Tags, 0.f, EControl::Public) };
		// The two neighbours know each other. Nobody knows the raiders.
		FWorld::Introduce(World->AddFaction(C, TEXT("Town"), true), { B });
		FWorld::Introduce(World->AddFaction(B, TEXT("Camp"), true, World->Scout.Get()), { C });
		FScenarioFactionStart& Start = World->AddFaction(
			Raiders, Mode == ERaiders::Absent ? TEXT("Remote") : TEXT("Woods"), false, World->Scout.Get());
		if (Mode == ERaiders::Hidden)
		{
			FWorld::Hide(Start, EControl::Secret);
		}
		return World;
	};
	const TUniquePtr<FWorld> Absent = Make(ERaiders::Absent);
	const TUniquePtr<FWorld> Open = Make(ERaiders::Open);
	const TUniquePtr<FWorld> Hidden = Make(ERaiders::Hidden);
	if (!TestTrue(TEXT("Worlds stage"), Absent->Start() && Open->Start() && Hidden->Start()))
	{
		return false;
	}

	for (int32 Day = 1; Day <= 20; ++Day)
	{
		Absent->NextDay();
		Open->NextDay();
		Hidden->NextDay();
		if (Day < 3)
		{
			TestEqual(*FString::Printf(TEXT("B hears nothing from units it has not found, day %d"), Day),
				Hidden->ReadBook(B), Absent->ReadBook(B));
		}
		if (!TestEqual(*FString::Printf(TEXT("C cannot tell that anybody hides there, day %d"), Day),
			Hidden->ReadBook(C), Absent->ReadBook(C)))
		{
			return false;
		}
	}

	TestEqual(TEXT("B did find them"), Hidden->SightedAt(B, Hidden->NameOf(B, Raiders)), FName(TEXT("Woods")));
	const FKnowledgeReport* Sighting = Hidden->Find(B, FactionKey(Hidden->NameOf(B, Raiders), FKnowledgeModel::FactionSightingFactId));
	TestTrue(TEXT("...and knows that this is a secret"), Sighting && Sighting->InformationControl == EControl::Secret);
	TestTrue(TEXT("Units in the open are talked about"),
		Open->SightedAt(C, Open->NameOf(C, Raiders)) == TEXT("Woods") && !Open->KnowsFaction(C, Raiders) &&
		Open->KnowsSite(C, TEXT("Woods"), FKnowledgeModel::SitePresenceFactId));
	TestFalse(TEXT("Nobody is told about its own units as if they were somebody else's"),
		Open->KnowsSite(Raiders, TEXT("Woods"), FKnowledgeModel::SitePresenceFactId));

	// By default even an open group's place stays with whoever saw it.
	{
		const TUniquePtr<FWorld> World = Make(ERaiders::Open);
		World->Scenario->Knowledge.Facts.Reset();
		World->Start();
		for (int32 Day = 0; Day < 5; ++Day)
		{
			World->NextDay();
		}
		TestTrue(TEXT("The presence spreads without a name to it"),
			World->KnowsSite(C, TEXT("Woods"), FKnowledgeModel::SitePresenceFactId) && World->NameOf(C, Raiders).IsNone());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingEffortTest,
	"LivingWorldSim.Knowledge.Sharing.AnAnswerEndsUnfinishedWork", SharingTestFlags)

bool FLivingWorldSharingEffortTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(D, StrengthFact());
	FDiscoveryEffortKey Work;
	Work.Fact = Key;
	Work.ControllerId = D;

	auto Remaining = [&](const FDiscoveryEffortKey& Unfinished, int32 ObservedDay, EObservationMethod Method, bool bBetterKnown = false)
	{
		FDiscoveryLedger Ledger;
		FKnowledgeObservation::AddDiscoveryEffort(Ledger, Unfinished, 1, 4, 5);
		FKnowledgeBook Book;
		FKnowledgeReport Incoming;
		Incoming.Key = Unfinished.Fact;
		Incoming.OriginId = A;
		Incoming.ViaId = B;
		Incoming.Hops = 1;
		Incoming.PathReliability = 0.8f;
		Incoming.ObservedDay = ObservedDay;
		Incoming.ReceivedDay = 8;
		Incoming.Method = Method;
		FKnowledgeReport Known = Incoming;
		Known.Hops = 0;
		Known.PathReliability = 1.f;
		Known.ReceivedDay = 7;
		TArray<FKnowledgeReport> Reports = { Incoming };
		if (bBetterKnown)
		{
			Reports.Add(Known);
		}
		FKnowledgeModel::MergeReports(Book, FKnowledgeSettings(), Reports);
		FKnowledgeObservation::DropAnsweredEffort(Ledger, Book, 8);
		return Ledger.Entries.Num();
	};
	TestEqual(TEXT("A report as recent as the work answers it"), Remaining(Work, 5, EObservationMethod::Investigation), 0);
	TestEqual(TEXT("An older one does not"), Remaining(Work, 4, EObservationMethod::Investigation), 1);
	TestEqual(TEXT("Nor does one that was not believed"), Remaining(Work, 5, EObservationMethod::Investigation, true), 1);
	TestEqual(TEXT("An announcement never does"), Remaining(Work, 7, EObservationMethod::Broadcast), 1);
	FDiscoveryEffortKey Presence;
	Presence.Fact = SiteKey(TEXT("Woods"), FKnowledgeModel::SitePresenceFactId);
	Presence.ControllerId = D;
	TestEqual(TEXT("Word of somebody does not end the search for a hidden group"),
		Remaining(Presence, 7, EObservationMethod::Local), 1);

	// In a running world: B looks at A's site and needs three days to work out
	// who holds it. A tells it on day 1, which makes the work so far obsolete.
	auto Run = [](float RelayReliability)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("SiteA"), TEXT("SiteB") });
		World->Connect(TEXT("SiteA"), TEXT("SiteB"));
		World->Scenario->Knowledge.ContactCost = 1.f;
		World->Scenario->Knowledge.RelayReliability = RelayReliability;
		for (FControlRule& Rule : World->Scenario->Knowledge.ControlRules)
		{
			Rule.Relay = ERelayPermission::Open;
		}
		World->Scenario->Knowledge.Facts = { FactRow(
			FKnowledgeModel::SitePresenceFactId, TEXT("Site"), EFactValue::Bool, 2.f, EControl::Public), FactRow(
			FKnowledgeModel::SiteExitsFactId, TEXT("Site"), EFactValue::Routes, 0.f, EControl::Confidential) };
		World->AddFaction(A, TEXT("SiteA"), true);
		World->AddFaction(B, TEXT("SiteB"), true, World->Scout.Get());
		World->bAcquainted = true;
		World->Start();
		World->NextDay();
		FDiscoveryEffortKey Exits;
		Exits.Fact = SiteKey(TEXT("SiteA"), FKnowledgeModel::SiteExitsFactId);
		return World->State.Knowledge.EffortByObserver.FindChecked(B).Entries.FindRef(Exits).Effort;
	};
	TestEqual(TEXT("Without sharing the work goes on"), Run(0.f), 2);
	TestEqual(TEXT("With sharing the neighbour's answer ends it"), Run(0.8f), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingDesignerFactTest,
	"LivingWorldSim.Knowledge.Sharing.DesignerFactsTravelWithinALimit", SharingTestFlags)

bool FLivingWorldSharingDesignerFactTest::RunTest(const FString& Parameters)
{
	auto Make = [](int32 Limit)
	{
		TUniquePtr<FWorld> World = MakeChain();
		World->Scenario->Knowledge.Facts = {
			FactRow(TEXT("Permit.Fee"), TEXT("Permit"), EFactValue::Number, 0.f, EControl::Public),
			FactRow(TEXT("Permit.Bribe"), TEXT("Permit"), EFactValue::Number, 0.f, EControl::Restricted) };
		World->Scenario->Knowledge.MaxExternalKeysPerObserver = Limit;
		StartOf(*World, A).StartingReports = {
			PermitSeed(TEXT("P1"), 1.f), PermitSeed(TEXT("P2"), 2.f, 0.9f), PermitSeed(TEXT("P1"), 9.f, 1.f, TEXT("Permit.Bribe")) };
		StartOf(*World, C).StartingReports = { PermitSeed(TEXT("P3"), 3.f), PermitSeed(TEXT("P4"), 4.f, 0.5f) };
		return World;
	};
	auto Permits = [](FWorld& World, FName ObserverId)
	{
		TArray<FString> Names;
		for (const TPair<FFactKey, FKnowledgeReport>& Claim : World.Faction(ObserverId).Knowledge.Claims)
		{
			if (Claim.Key.Subject.Kind == TEXT("Permit"))
			{
				Names.Add(Claim.Key.Subject.Id.ToString() + (Claim.Key.FactId == TEXT("Permit.Bribe") ? TEXT("!") : TEXT("")));
			}
		}
		Names.Sort();
		return FString::Join(Names, TEXT(","));
	};

	const TUniquePtr<FWorld> Roomy = Make(1024);
	const TUniquePtr<FWorld> Tight = Make(3);
	const TUniquePtr<FWorld> None = Make(0);
	if (!TestTrue(TEXT("Worlds stage"), Roomy->Start() && Tight->Start() && None->Start()))
	{
		return false;
	}
	for (int32 Day = 0; Day < 3; ++Day)
	{
		Roomy->NextDay();
		Tight->NextDay();
		None->NextDay();
	}
	TestEqual(TEXT("A public designer fact reaches everybody, a restricted one stays"), Permits(*Roomy, B), FString(TEXT("P1,P2,P3,P4")));
	TestEqual(TEXT("...also two meetings away"), Permits(*Roomy, C), FString(TEXT("P1,P2,P3,P4")));
	const FKnowledgeReport* Fee = Roomy->Find(C, PermitSeed(TEXT("P2"), 0.f).Key);
	TestTrue(TEXT("...with its value and history"), Fee && Fee->Value.Number == 2.f && Fee->Hops == 2 && Fee->OriginId == A);

	// B met everybody's permits on day 1: 0.8, 0.72, 0.8 and 0.4 in trust.
	TestEqual(TEXT("Over the limit the least trusted is forgotten"), Permits(*Tight, B), FString(TEXT("P1,P2,P3")));
	const FKnowledgeReport* Kept = Tight->Find(B, PermitSeed(TEXT("P3"), 0.f).Key);
	TestTrue(TEXT("...and not learned again every day"), Kept && Kept->ReceivedDay == 1);
	TestTrue(TEXT("The map does not count towards the limit"), Tight->KnowsSite(B, TEXT("SiteB"), FKnowledgeModel::SiteExitsFactId));
	TestEqual(TEXT("A limit of 0 keeps no designer facts, not even authored ones"), Permits(*None, A) + Permits(*None, B), FString());

	// A full memory must not cost speaking time either.
	FKnowledgeSettings Settings = Tight->State.Knowledge.Settings;
	const TArray<FFactionInstanceState> Pair = {
		MakeHolder(A, { PermitSeed(TEXT("Rumour"), 1.f, 0.2f) }, Settings),
		MakeHolder(B, { PermitSeed(TEXT("X"), 1.f), PermitSeed(TEXT("Y"), 1.f), PermitSeed(TEXT("Z"), 1.f) }, Settings) };
	TestTrue(TEXT("What would be forgotten on arrival is not sent"),
		ExchangeAmongFriends(Pair, { { 0, 1 } }, Settings)[1].Reports.IsEmpty());
	return true;
}

/**
 * Many factions with everything switched on: announcements, grants, hiding,
 * designer facts, one-way roads and long sight.
 */
TUniquePtr<FWorld> MakeBusyWorld(bool bReversed)
{
	constexpr int32 Count = 9;
	TArray<FName> SiteIds;
	auto Site = [](int32 Index) { return FName(*FString::Printf(TEXT("Site%d"), Index % Count)); };
	auto Id = [](int32 Index) { return FName(*FString::Printf(TEXT("Faction%d"), Index % Count)); };
	for (int32 Index = 0; Index < Count; ++Index)
	{
		SiteIds.Add(Site(Index));
	}
	if (bReversed)
	{
		Algo::Reverse(SiteIds);
	}
	TUniquePtr<FWorld> World = MakeUnique<FWorld>(SiteIds);
	World->bAcquainted = true;
	World->Strength->MaxValue = 1000.f;
	FKnowledgeSettings& Settings = World->Scenario->Knowledge;
	Settings.ContactCost = 1.f;
	Settings.ReportsPerContact = 4;
	Settings.MaxExternalKeysPerObserver = 5;
	Settings.Facts = {
		FactRow(TEXT("Permit.Fee"), TEXT("Permit"), EFactValue::Number, 6.f, EControl::Public),
		FactRow(FKnowledgeModel::SiteOwnerFactId, TEXT("Site"), EFactValue::Entity, 10.f, EControl::Restricted),
		FactRow(FKnowledgeModel::FactionSightingFactId, TEXT("Faction"), EFactValue::Entity, 2.f, EControl::Public) };
	for (int32 Index = 0; Index < Count; ++Index)
	{
		World->Connect(Site(Index), Site(Index + 1), 1.f, Index % 3 != 0);
		if (Index % 4 == 0)
		{
			World->Connect(Site(Index), Site(Index + 4), 0.75f);
		}
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FScenarioFactionStart& Start = World->AddFaction(
			Id(Index), Site(Index), Index % 3 != 2, Index % 2 ? World->Crew.Get() : World->Scout.Get());
		SetAmount(*World, Start, 10.f * (Index + 1));
		FKnowledgeSeed Report = AmountSeed(Id(Index + 5), 7.f * Index, Index);
		Start.StartingReports = { Report, PermitSeed(Id(Index), Index), PermitSeed(Id(Index + 1), -1.f, 0.6f) };
		Start.Disclosure = { Disclose(Index % 2 ? EDisclosure::Broadcast : EDisclosure::Private,
			{ Id(Index + 1), Id(Index + 4), Id(Index + 6) }) };
		if (Index % 4 == 1)
		{
			FWorld::Hide(Start, EControl::Confidential);
			FWorld::Guard(Start, StrengthFact(), EControl::Secret);
		}
		if (bReversed)
		{
			Algo::Reverse(Start.StartingReports);
			Algo::Reverse(Start.Disclosure[0].AuthorizedRecipients);
			Algo::Reverse(Start.InformationControls);
		}
	}
	if (bReversed)
	{
		Algo::Reverse(World->Scenario->FactionStarts);
		Algo::Reverse(World->Geography->Geography.SiteConnections);
		Algo::Reverse(Settings.Facts);
		Algo::Reverse(Settings.ControlRules);
		Algo::Reverse(World->Units);
	}
	return World;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingOrderTest,
	"LivingWorldSim.Knowledge.Sharing.ThirtyDaysInAnyOrder", SharingTestFlags)

bool FLivingWorldSharingOrderTest::RunTest(const FString& Parameters)
{
	const TUniquePtr<FWorld> Forward = MakeBusyWorld(false);
	const TUniquePtr<FWorld> Backward = MakeBusyWorld(true);
	if (!TestTrue(TEXT("Worlds stage"), Forward->Start() && Backward->Start()))
	{
		return false;
	}
	TArray<FName> FactionIds;
	for (const FFactionInstanceState& Faction : Forward->State.Factions)
	{
		FactionIds.Add(Faction.FactionId);
	}

	// Without the units' and factions' order, which is allowed to differ.
	auto DescribeEffort = [](FWorld& World, FName ObserverId)
	{
		TArray<FString> Lines;
		for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry : World.State.Knowledge.EffortByObserver.FindChecked(ObserverId).Entries)
		{
			Lines.Add(FKnowledgeModel::DescribeKey(Entry.Key.Fact) + FString::Printf(TEXT("/%s=%d@%d"),
				*Entry.Key.ControllerId.ToString(), Entry.Value.Effort, Entry.Value.StartDay));
		}
		Lines.Sort();
		return FString::Join(Lines, TEXT("|"));
	};
	int32 Relayed = 0;
	int32 FarTravelled = 0;
	for (int32 Day = 0; Day <= 30; ++Day)
	{
		if (Day > 0)
		{
			// Amounts change, so that announcements have something to say.
			for (const TUniquePtr<FWorld>* World : { &Forward, &Backward })
			{
				for (const FName& FactionId : FactionIds)
				{
					(*World)->Faction(FactionId).Resources[0].CurrentAmount += static_cast<float>(Day % 5) - 1.5f;
				}
				(*World)->NextDay();
			}
		}
		for (const FName& FactionId : FactionIds)
		{
			if (!TestEqual(*FString::Printf(TEXT("%s believes the same on day %d"), *FactionId.ToString(), Day),
					Backward->ReadBook(FactionId), Forward->ReadBook(FactionId)) ||
				!TestEqual(TEXT("...and has the same work left"),
					DescribeEffort(*Backward, FactionId), DescribeEffort(*Forward, FactionId)))
			{
				return false;
			}
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : Forward->Faction(FactionId).Knowledge.Claims)
			{
				Relayed += Claim.Value.Hops > 0 && Claim.Value.ReceivedDay == Day ? 1 : 0;
				FarTravelled += Claim.Value.Hops > 1 && Claim.Value.ReceivedDay == Day ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("The comparison covers plenty of sharing"), Relayed > 200 && FarTravelled > 50);
	TestTrue(TEXT("...and announcements"), !Forward->Faction(FactionIds[0]).Knowledge.Announcements.IsEmpty());
	AddInfo(FString::Printf(TEXT("Reports received in 30 days: %d, of which %d over more than one step."), Relayed, FarTravelled));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingValidationTest,
	"LivingWorldSim.Knowledge.Sharing.InvalidSetupIsRejected", SharingTestFlags)

bool FLivingWorldSharingValidationTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Label;
		TFunction<void(FKnowledgeSettings&, FScenarioFactionStart&)> Break;
	};
	const float NotANumber = std::numeric_limits<float>::quiet_NaN();
	const FCase Cases[] = {
		{ TEXT("negative relay reliability"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.RelayReliability = -0.1f; } },
		{ TEXT("relay reliability above 1"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.RelayReliability = 1.1f; } },
		{ TEXT("relay reliability that is no number"), [NotANumber](FKnowledgeSettings& K, FScenarioFactionStart&) { K.RelayReliability = NotANumber; } },
		{ TEXT("negative budget"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.ReportsPerContact = -1; } },
		{ TEXT("negative memory"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.MaxExternalKeysPerObserver = -1; } },
		{ TEXT("secrets freer than public facts"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.ControlRules[4].Relay = ERelayPermission::Open; } },
		{ TEXT("unknown relay permission"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.ControlRules[4].Relay = static_cast<ERelayPermission>(9); } },
		{ TEXT("untrusted broadcasts"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.Facts[0].BroadcastReliability = 0.f; } },
		{ TEXT("over-trusted broadcasts"), [](FKnowledgeSettings& K, FScenarioFactionStart&) { K.Facts[0].BroadcastReliability = 1.5f; } },
		{ TEXT("disclosing something that is no amount"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure[0].FactId = FKnowledgeModel::FactionTagsFactId; } },
		{ TEXT("disclosing an unknown amount"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure[0].FactId = TEXT("Metric.Ghosts"); } },
		{ TEXT("disclosing twice"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure.Add(Disclose(EDisclosure::Private)); } },
		{ TEXT("unknown disclosure mode"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure[0].Mode = static_cast<EDisclosure>(9); } },
		{ TEXT("authorizing a stranger"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure[0].AuthorizedRecipients = { TEXT("Nobody") }; } },
		{ TEXT("authorizing twice"), [](FKnowledgeSettings&, FScenarioFactionStart& S) { S.Disclosure[0].AuthorizedRecipients = { B, B }; } },
	};

	for (const FCase& Case : Cases)
	{
		const TUniquePtr<FWorld> World = MakeFreight();
		StartOf(*World, A).Disclosure = { Disclose(EDisclosure::Broadcast, { B }) };
		TestTrue(*FString::Printf(TEXT("Stages before the mistake: %s"), Case.Label), World->Start());
		Case.Break(World->Scenario->Knowledge, StartOf(*World, A));
		TestFalse(*FString::Printf(TEXT("Rejected: %s"), Case.Label), World->Start());
		TestTrue(*FString::Printf(TEXT("Reported as a knowledge problem: %s"), Case.Label),
			World->Diagnostics.ContainsByPredicate([](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code == ELivingWorldDefinitionDiagnosticCode::InvalidKnowledgeConfiguration;
			}));

		World->Scenario->bEnableKnowledge = false;
		TestTrue(*FString::Printf(TEXT("Ignored when knowledge is off: %s"), Case.Label), World->Start());
		World->NextDay();
		TestTrue(TEXT("Nothing is shared when knowledge is off"),
			World->Faction(B).Knowledge.Claims.IsEmpty() && World->Faction(B).Knowledge.Announcements.IsEmpty() &&
			World->Faction(A).Disclosure.IsEmpty());
	}

	// The facade keeps the running world when a new one is rejected.
	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	const TUniquePtr<FWorld> World = MakeFreight();
	World->IntroduceEverybody();
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
	Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
	Subsystem->SetSimulationDefinitions({ World->Strength.Get() }, {}, {}, {},
		{ World->Crew.Get(), World->Scout.Get() }, { World->Sight.Get() }, {}, nullptr, {}, 3);
	TestTrue(TEXT("The facade loads a valid start"), Subsystem->LoadScenarioDefinition(World->Scenario.Get()));
	Subsystem->RunDailySimulationTick();
	const FString Before = FLivingWorldPlannerTestFixture::FingerprintSimulationState(Subsystem->GetSimulationState());
	TestTrue(TEXT("Its daily tick shares"), Subsystem->GetSimulationState().Factions[1].Knowledge.Claims.Contains(FactionKey(D, StrengthFact())));
	World->Scenario->Knowledge.RelayReliability = 2.f;
	TestFalse(TEXT("The facade rejects a broken one"), Subsystem->LoadScenarioDefinition(World->Scenario.Get()));
	TestEqual(TEXT("...and the running world is untouched"),
		FLivingWorldPlannerTestFixture::FingerprintSimulationState(Subsystem->GetSimulationState()), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSharingDenseTest,
	"LivingWorldSim.Knowledge.Sharing.FiftyFactionsAllInContact", SharingTestFlags)

bool FLivingWorldSharingDenseTest::RunTest(const FString& Parameters)
{
	constexpr int32 Count = 50;
	auto Id = [](int32 Index) { return FName(*FString::Printf(TEXT("Faction%02d"), Index)); };
	auto Run = [&](float RelayReliability, double& OutAverageMs, double& OutWorstMs, int32& OutClaims, int32& OutHeard)
	{
		// Everybody lives half a day from one hub, so everybody meets everybody.
		TArray<FName> SiteIds = { TEXT("Hub") };
		for (int32 Index = 0; Index < Count; ++Index)
		{
			SiteIds.Add(FName(*FString::Printf(TEXT("Home%02d"), Index)));
		}
		FWorld World(SiteIds);
		World.bAcquainted = true;
		World.Strength->MaxValue = 1000.f;
		World.SetScoutSight(2.f);
		World.Scenario->Knowledge.ContactCost = 1.f;
		World.Scenario->Knowledge.RelayReliability = RelayReliability;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			World.Connect(TEXT("Hub"), SiteIds[Index + 1], 0.5f);
			FScenarioFactionStart& Start = World.AddFaction(Id(Index), SiteIds[Index + 1], true, World.Scout.Get());
			SetAmount(World, Start, 10.f + Index);
			Start.Disclosure = { Disclose(EDisclosure::Broadcast) };
		}
		if (!TestTrue(TEXT("Dense world stages"), World.Start()))
		{
			return;
		}
		OutAverageMs = 0.0;
		OutWorstMs = 0.0;
		for (int32 Day = 0; Day < 30; ++Day)
		{
			const double Before = FPlatformTime::Seconds();
			World.NextDay();
			const double Milliseconds = (FPlatformTime::Seconds() - Before) * 1000.0;
			OutAverageMs += Milliseconds / 30.0;
			OutWorstMs = FMath::Max(OutWorstMs, Milliseconds);
		}
		OutClaims = World.Faction(Id(0)).Knowledge.Claims.Num();
		OutHeard = World.Faction(Id(0)).Knowledge.Announcements.Num();
	};

	double AverageOff = 0.0, WorstOff = 0.0, AverageOn = 0.0, WorstOn = 0.0;
	int32 ClaimsOff = 0, HeardOff = 0, ClaimsOn = 0, HeardOn = 0;
	Run(0.f, AverageOff, WorstOff, ClaimsOff, HeardOff);
	Run(0.8f, AverageOn, WorstOn, ClaimsOn, HeardOn);
	TestEqual(TEXT("Nothing is heard with sharing off"), HeardOff, 0);
	TestEqual(TEXT("Everybody's announcement is heard with sharing on"), HeardOn, Count - 1);
	AddInfo(FString::Printf(
		TEXT("50 factions, all in contact, 30 days. Knowledge pass per day: %.2f ms average and %.2f ms worst with sharing, %.2f ms and %.2f ms without. Reports held per faction: %d and %d."),
		AverageOn, WorstOn, AverageOff, WorstOff, ClaimsOn + HeardOn, ClaimsOff + HeardOff));
	return true;
}

} // namespace LivingWorldKnowledgeSharingTests

#endif
