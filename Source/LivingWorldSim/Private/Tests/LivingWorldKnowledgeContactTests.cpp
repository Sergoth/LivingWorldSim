#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"

// Seeing somebody and knowing who it is are two things. What lies between them is a contact.

namespace LivingWorldKnowledgeContactTests
{
	constexpr EAutomationTestFlags ContactTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeTestWorld;

	const FName Friend(TEXT("Friends"));
	const FName Rival(TEXT("Rivals"));
	const FName StrengthFact(TEXT("Metric.Strength"));

	/** The exploring world with investigations, and contacts of whatever kind a test asks for. */
	struct FContactWorld : FExploringWorld
	{
		FInvestigationContent Knowing{ StrengthFact };
		TStrongObjectPtr<UResourceDefinition> Named{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Nameable{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Identity{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Meet{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Talk{ NewDefinition<UActionDefinition>() };

		explicit FContactWorld(const TArray<FName>& SiteIds, bool bInvestigations = false) : FExploringWorld(SiteIds)
		{
			bSurveys = false;
			Named->ResourceId = TEXT("NamedGroups");
			Nameable->ResourceId = TEXT("NameableGroups");
			FInvestigationContent::SetUp(*Identity, TEXT("Identity"), *Named, *Nameable,
				ECoverageMode::Identified, NAME_None, 1.f, 20.f, 0.25f);
			Meet->GoalId = TEXT("Meet");
			Meet->RelevantNeeds = { Identity.Get() };
			Talk->ActionId = TEXT("Talk");
			Talk->LinkedGoal = Meet.Get();
			Talk->MinimumPlanScore = 0.f;
			Talk->KnowledgeEffect.Mode = EKnowledgeMode::Contact;
			RequireHands(*Talk, 3.f);
			MoreResources = { Named.Get(), Nameable.Get() };
			MoreNeeds = { Identity.Get() };
			MoreGoals = { Meet.Get() };
			MoreActions = { Talk.Get() };
			if (bInvestigations)
			{
				RequireHands(*Knowing.Investigate, 3.f);
				MoreResources.Append({ Knowing.Read.Get(), Knowing.Readable.Get(), Knowing.Fresh.Get(), Knowing.Refreshable.Get() });
				MoreNeeds.Append({ Knowing.Discover.Get(), Knowing.Refresh.Get() });
				MoreGoals.Add(Knowing.Goal.Get());
				MoreActions.Add(Knowing.Investigate.Get());
			}
		}

		void Give(FScenarioFactionStart& Start, float Amount) const
		{
			FScenarioFactionResourceStart& Entry = Start.StartingResources.AddDefaulted_GetRef();
			Entry.ResourceDefinition = Strength.Get();
			Entry.StartingAmount = Amount;
		}

		FLivingWorldSimulationState& Truth() const
		{
			return const_cast<FLivingWorldSimulationState&>(Subsystem->GetSimulationState());
		}

		FName Called(FName FactionId, FName ObserverId = Explorer) const
		{
			if (Live(ObserverId).Knowledge.Claims.Contains(FactionKey(FactionId, FKnowledgeModel::FactionExistsFactId)))
			{
				return FactionId;
			}
			const FUnknownGroups* Groups = Truth().Knowledge.UnknownGroupsByObserver.Find(ObserverId);
			return Groups ? Groups->StandInByFaction.FindRef(FactionId) : NAME_None;
		}

		/** Which actions the faction started today. */
		TArray<FName> Started(FName FactionId = Explorer) const
		{
			const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(FactionId);
			return Plan && Plan->Days.IsValidIndex(Plan->NextDayIndex - 1) ? Plan->Days[Plan->NextDayIndex - 1].ActionIds : TArray<FName>();
		}
	};

	/** Queues finished work, as completing the action yesterday would have. */
	void Queue(FLivingWorldSimulationState& State, FName ObserverId, const TArray<FName>& Route, EKnowledgeMode Mode,
		FName SubjectId = NAME_None, int32 Effort = 1, bool bNoticed = true)
	{
		FPendingObservation& Pending = State.Knowledge.PendingObservations.AddDefaulted_GetRef();
		Pending.ObserverId = ObserverId;
		Pending.ActionId = TEXT("Work");
		Pending.DueDay = State.SimulatedDayCount + 1;
		Pending.Effect.Mode = Mode;
		Pending.Effect.DiscoveryEffort = Effort;
		Pending.Effect.bNoticed = bNoticed;
		Pending.Job.SiteId = Route.Last();
		Pending.Job.Route = Route;
		Pending.Job.SubjectId = SubjectId;
		if (Mode == EKnowledgeMode::Investigate)
		{
			Pending.Effect.FactId = Pending.Job.FactId = StrengthFact;
		}
		else if (Mode == EKnowledgeMode::Contact)
		{
			Pending.Job.FactId = FKnowledgeModel::FactionIdentityFactId;
		}
	}

	void GiveStrength(const FWorld& World, FScenarioFactionStart& Start, float Amount)
	{
		FScenarioFactionResourceStart& Entry = Start.StartingResources.AddDefaulted_GetRef();
		Entry.ResourceDefinition = World.Strength.Get();
		Entry.StartingAmount = Amount;
	}

	/** Reports about amounts that anybody may pass on. */
	void MakeStrengthPublic(FWorld& World)
	{
		FFactDefinition Row;
		Row.FactId = StrengthFact;
		Row.SubjectKind = FKnowledgeModel::FactionSubjectKind;
		Row.HalfLifeDays = 4.f;
		Row.bOverrideInformationControl = true;
		Row.InformationControl = EInformationControl::Public;
		World.Scenario->Knowledge.Facts.Add(Row);
	}

	/** The finished half of the work on a fact, or 0. */
	int32 EffortOn(const FLivingWorldSimulationState& State, FName ObserverId, const FFactKey& Fact)
	{
		for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry : State.Knowledge.EffortByObserver.FindRef(ObserverId).Entries)
		{
			if (Entry.Key.Fact == Fact)
			{
				return Entry.Value.Effort;
			}
		}
		return 0;
	}

	template <typename TStruct>
	FString ExportText(const TStruct& Value)
	{
		FString Text;
		TStruct::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
		return Text;
	}

	bool Report(FLivingWorldSimulationState& State, FName ObserverId, FName TargetId, bool bNoticed, float Reliability = 1.f)
	{
		FReportedContact Contact;
		FString Error;
		if (!FKnowledgeIdentity::MakeReportedContact(State, ObserverId, TargetId, bNoticed, Reliability, Contact, Error))
		{
			return false;
		}
		State.Knowledge.ReportedContacts.Add(Contact);
		return true;
	}
}

// Test bodies live inside the helper namespace so unity builds cannot mix up
// same-named helpers from other test files.
namespace LivingWorldKnowledgeContactTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactSeeingTest,
	"LivingWorldSim.Knowledge.Contact.SeeingNeverSaysWho", ContactTestFlags)

bool FLivingWorldContactSeeingTest::RunTest(const FString& Parameters)
{
	// The rivals hold Fort and camp at Glade too. The explorers do everything but talk, for a
	// month: they watch, survey, investigate, and share a site with them.
	FWorld World({ TEXT("Camp"), TEXT("Fort"), TEXT("Glade") });
	World.Connect(TEXT("Camp"), TEXT("Fort"));
	World.Connect(TEXT("Camp"), TEXT("Glade"));
	World.Scenario->Knowledge.ContactCost = 10.f;
	World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get());
	FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Fort"), true, World.Crew.Get());
	Other.EntityTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Unit.Military")));
	GiveStrength(World, Other, 120.f);
	TestTrue(TEXT("World starts"), World.Start());
	FWorldUnitGroupState Camped = *World.State.UnitGroups.FindByPredicate(
		[](const FWorldUnitGroupState& Group) { return Group.OwningFactionId == Rival; });
	Camped.GroupId = TEXT("Campers");
	for (const TCHAR* SiteId : { TEXT("Glade"), TEXT("Camp") })
	{
		Camped.CurrentSiteId = SiteId;
		World.State.UnitGroups.Add(Camped);
	}

	for (int32 Day = 1; Day <= 30; ++Day)
	{
		for (const TCHAR* SiteId : { TEXT("Fort"), TEXT("Glade") })
		{
			Queue(World.State, Explorer, { TEXT("Camp"), SiteId }, EKnowledgeMode::Survey, NAME_None, 10);
			Queue(World.State, Explorer, { TEXT("Camp"), SiteId }, EKnowledgeMode::Investigate, NAME_None, 10);
		}
		World.NextDay();
		if (!TestFalse(*FString::Printf(TEXT("Nothing the explorers hold says who it is, day %d"), Day),
			World.ReadBook(Explorer).Contains(Rival.ToString())))
		{
			return false;
		}
	}
	const FName Banner = World.NameOf(Explorer, Rival);
	TestEqual(TEXT("It is one unknown group"), Banner, FKnowledgeIdentity::MakeStandIn(1));
	const FKnowledgeReport* Strength = World.Find(Explorer, FactionKey(Banner, StrengthFact));
	TestTrue(TEXT("...whose warriors were counted"), Strength && Strength->Value.Number == 120.f);
	TestFalse(TEXT("...and whose kind is not known"), World.KnowsFaction(Explorer, Banner, FKnowledgeModel::FactionTagsFactId));

	// A threat is a threat.
	const TStrongObjectPtr<UEvaluationRuleDefinition> Rule(NewDefinition<UEvaluationRuleDefinition>());
	Rule->MetricDefinition = World.Strength.Get();
	Rule->bOnlyKnownEntities = true;
	const FEvaluationEvidence Evidence = FKnowledgeModel::EvaluateRule(*Rule, Explorer,
		World.Faction(Explorer).Knowledge, World.State.Knowledge.Settings, World.State.SimulatedDayCount);
	TestEqual(TEXT("The unknown army counts"), Evidence.Output, 120.f);
	TestEqual(TEXT("...once"), Evidence.EligibleCount, 1);

	// Nobody there is still an answer of its own.
	World.State.Sites.FindByPredicate([](const FSiteState& Site) { return Site.SiteId == TEXT("Fort"); })->OwningFactionId = NAME_None;
	World.NextDay();
	const FKnowledgeReport* Owner = World.Find(Explorer, SiteKey(TEXT("Fort"), FKnowledgeModel::SiteOwnerFactId));
	TestTrue(TEXT("That nobody holds a place can be known"), Owner && Owner->Value.Entity.Id.IsNone() && Owner->ObservedDay == 31);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactBannerTest,
	"LivingWorldSim.Knowledge.Contact.OneBannerIsOneGroupAndTwoAreTwo", ContactTestFlags)

bool FLivingWorldContactBannerTest::RunTest(const FString& Parameters)
{
	const FName Blue(TEXT("Blue"));
	FWorld World({ TEXT("Middle"), TEXT("East"), TEXT("West"), TEXT("North"), TEXT("Far") });
	for (const TCHAR* SiteId : { TEXT("East"), TEXT("West"), TEXT("North") })
	{
		World.Connect(TEXT("Middle"), SiteId);
	}
	World.Connect(TEXT("North"), TEXT("Far"));
	World.AddFaction(Explorer, TEXT("Middle"), true, World.Scout.Get());
	World.AddFaction(Friend, TEXT("Far"), true, World.Scout.Get());
	World.AddFaction(Rival, TEXT("East"), true, World.Crew.Get());
	World.AddFaction(Blue, TEXT("North"), true);
	TestTrue(TEXT("World starts"), World.Start());
	World.State.Sites.FindByPredicate([](const FSiteState& Site) { return Site.SiteId == TEXT("West"); })->OwningFactionId = Rival;
	World.NextDay();
	auto Owner = [&World](FName ObserverId, FName SiteId)
	{
		const FKnowledgeReport* Report = World.Find(ObserverId, SiteKey(SiteId, FKnowledgeModel::SiteOwnerFactId));
		return Report ? Report->Value.Entity.Id : NAME_None;
	};
	const FName Banner = Owner(Explorer, TEXT("East"));
	TestTrue(TEXT("An unknown group holds the east"), FKnowledgeIdentity::IsStandIn(Banner));
	TestEqual(TEXT("...the same one holds the west"), Owner(Explorer, TEXT("West")), Banner);
	TestEqual(TEXT("...and has units in the east"), World.SightedAt(Explorer, Banner), FName(TEXT("East")));
	TestTrue(TEXT("Another one holds the north"),
		FKnowledgeIdentity::IsStandIn(Owner(Explorer, TEXT("North"))) && Owner(Explorer, TEXT("North")) != Banner);

	// The numbers are everybody's own. They say nothing to anybody else.
	TestEqual(TEXT("The first banner the friends saw is their first"), Owner(Friend, TEXT("North")), FKnowledgeIdentity::MakeStandIn(1));

	// Out of sight for weeks, then back somewhere else.
	for (FSiteState& Site : World.State.Sites)
	{
		Site.OwningFactionId = Site.OwningFactionId == Rival ? FName() : Site.OwningFactionId;
	}
	World.State.UnitGroups.FindByPredicate([](const FWorldUnitGroupState& Group) { return Group.OwningFactionId == Rival; })->CurrentSiteId = TEXT("Far");
	for (int32 Day = 0; Day < 20; ++Day)
	{
		World.NextDay();
	}
	World.State.UnitGroups.FindByPredicate([](const FWorldUnitGroupState& Group) { return Group.OwningFactionId == Rival; })->CurrentSiteId = TEXT("West");
	World.NextDay();
	TestEqual(TEXT("It is recognised when it comes back"), World.SightedAt(Explorer, Banner), FName(TEXT("West")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactLeakTest,
	"LivingWorldSim.Knowledge.Contact.TheRealIdShowsNowhere", ContactTestFlags)

bool FLivingWorldContactLeakTest::RunTest(const FString& Parameters)
{
	// Two worlds that differ only in what the strangers are really called, so that they sort
	// first in one and last in the other. Whatever anybody can read has to be the same.
	const FName Names[2][2] = { { TEXT("Aardvarks"), TEXT("Badgers") }, { TEXT("Zebras"), TEXT("Yaks") } };
	auto Make = [&Names](int32 Version, bool bReversed)
	{
		TUniquePtr<FContactWorld> World = MakeUnique<FContactWorld>(
			TArray<FName>{ TEXT("Camp"), TEXT("Fort"), TEXT("Glade"), TEXT("Town") }, true);
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->Connect(TEXT("Camp"), TEXT("Glade"));
		World->Connect(TEXT("Camp"), TEXT("Town"));
		World->bSurveys = true;
		World->DecisionDays = 3;
		World->Scenario->Knowledge.ContactCost = 1.f;
		MakeStrengthPublic(*World);
		// Never found out within the test: a name guarded this well takes five visits.
		World->Scenario->Knowledge.IdentityControl = EInformationControl::TopSecret;
		World->Talk->DurationDays = 3;
		FWorld::Introduce(World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get()), { Friend });
		// Nobody to send, so all they ever learn about the strangers, they are told.
		FWorld::Introduce(World->AddFaction(Friend, TEXT("Town"), true), { Explorer });
		World->Give(World->AddFaction(Names[Version][0], TEXT("Fort"), true, World->Crew.Get()), 120.f);
		World->Give(World->AddFaction(Names[Version][1], TEXT("Glade"), true, World->Crew.Get()), 80.f);
		if (bReversed)
		{
			Algo::Reverse(World->Scenario->FactionStarts);
		}
		return World;
	};
	TArray<TUniquePtr<FContactWorld>> Worlds;
	for (const int32 Version : { 0, 1 })
	{
		Worlds.Add(Make(Version, false));
		Worlds.Add(Make(Version, true));
	}
	for (const TUniquePtr<FContactWorld>& World : Worlds)
	{
		if (!TestTrue(TEXT("Scenario loads"), World->Load()))
		{
			return false;
		}
	}
	auto ReadEverything = [](const FContactWorld& World, FName ObserverId)
	{
		const ULivingWorldSimSubsystem& Asked = *World.Subsystem;
		FString Text = World.DescribeMind(ObserverId);
		for (const FKnowledgeBelief& Belief : Asked.GetBeliefs(ObserverId, {}))
		{
			Text += ExportText(Belief) + ExportText(Asked.GetDiscoveryProgress(ObserverId, Belief.Report.Key));
		}
		for (int32 Number = 1; Number <= 3; ++Number)
		{
			Text += ExportText(Asked.GetDiscoveryProgress(
				ObserverId, FactionKey(FKnowledgeIdentity::MakeStandIn(Number), FKnowledgeModel::FactionIdentityFactId)));
		}
		Text += ExportText(Asked.GetInvestigationTargets(ObserverId)) + ExportText(Asked.GetKnownFrontier(ObserverId));
		for (const TCHAR* NeedId : { TEXT("Identity"), TEXT("Discovery"), TEXT("Refresh"), TEXT("Exploration") })
		{
			Text += ExportText(Asked.GetKnowledgeCoverage(ObserverId, NeedId));
		}
		return Text;
	};
	bool bTold = false;
	bool bContacted = false;
	for (int32 Day = 1; Day <= 12; ++Day)
	{
		for (const TUniquePtr<FContactWorld>& World : Worlds)
		{
			World->Tick();
		}
		for (const FName& ObserverId : { FName(Explorer), Friend })
		{
			const FString Expected = ReadEverything(*Worlds[0], ObserverId);
			for (int32 Index = 0; Index < Worlds.Num(); ++Index)
			{
				const FString Read = ReadEverything(*Worlds[Index], ObserverId);
				if (!TestEqual(*FString::Printf(TEXT("%s, day %d, world %d"), *ObserverId.ToString(), Day, Index), Read, Expected))
				{
					return false;
				}
				for (const FName& Id : Names[Index / 2])
				{
					TestFalse(TEXT("No answer has the real name in it"), Read.Contains(Id.ToString()));

					// Asking with the real name is no way to find out that it is right.
					FKnowledgeReport Report;
					float Confidence = 0.f;
					const ULivingWorldSimSubsystem& Asked = *Worlds[Index]->Subsystem;
					TestTrue(TEXT("Asking for the real name finds nothing"),
						Asked.TryGetBelief(ObserverId, FactionKey(Id, FKnowledgeModel::FactionExistsFactId), Report, Confidence) == EKnowledgeAnswer::NoEvidence &&
						Asked.GetDiscoveryProgress(ObserverId, FactionKey(Id, FKnowledgeModel::FactionIdentityFactId)).Answer ==
						Asked.GetDiscoveryProgress(ObserverId, FactionKey(TEXT("Nobody"), FKnowledgeModel::FactionIdentityFactId)).Answer);
				}
			}
		}
		bContacted |= Worlds[0]->Started().Contains(TEXT("Talk"));
		for (const FKnowledgeBelief& Belief : Worlds[0]->Subsystem->GetBeliefs(Friend, {}))
		{
			bTold |= FKnowledgeIdentity::IsStandIn(Belief.Report.Key.Subject.Id) && Belief.Report.Key.FactId == StrengthFact && Belief.Report.Hops > 0;
		}
	}
	TestTrue(TEXT("The comparison covers attempts at a contact"), bContacted);
	TestTrue(TEXT("...and reports about strangers told to others"), bTold);

	// What a Blueprint could read of the state behind it.
	for (const TPair<const UScriptStruct*, const TCHAR*>& Secret : {
		TPair<const UScriptStruct*, const TCHAR*>(FKnowledgeWorldState::StaticStruct(), TEXT("UnknownGroupsByObserver")),
		TPair<const UScriptStruct*, const TCHAR*>(FKnowledgeWorldState::StaticStruct(), TEXT("ReportedContacts")),
		TPair<const UScriptStruct*, const TCHAR*>(FUnknownGroups::StaticStruct(), TEXT("StandInByFaction")),
		TPair<const UScriptStruct*, const TCHAR*>(FFactionInstanceState::StaticStruct(), TEXT("BannerKey")) })
	{
		const FProperty* Property = Secret.Key->FindPropertyByName(Secret.Value);
		TestTrue(*FString::Printf(TEXT("%s is saved, and no Blueprint can read it"), Secret.Value),
			Property && !Property->HasAnyPropertyFlags(CPF_BlueprintVisible | CPF_Transient));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactCarryTest,
	"LivingWorldSim.Knowledge.Contact.WhatWasKnownCarriesOver", ContactTestFlags)

bool FLivingWorldContactCarryTest::RunTest(const FString& Parameters)
{
	FContactWorld World({ TEXT("Camp"), TEXT("Fort") }, true);
	World.Connect(TEXT("Camp"), TEXT("Fort"));
	FFactDefinition Mood;
	Mood.FactId = TEXT("Court.Mood");
	Mood.SubjectKind = FKnowledgeModel::FactionSubjectKind;
	World.Scenario->Knowledge.Facts = { Mood };
	World.Knowing.Investigate->KnowledgeEffect.Reliability = 0.8f;
	World.Knowing.Investigate->DurationDays = 6;
	World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get());
	FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Fort"), true, World.Crew.Get());
	World.Give(Other, 120.f);
	World.MoreActions.Remove(World.Talk.Get());
	World.MoreGoals.Remove(World.Meet.Get());
	World.MoreNeeds.Remove(World.Identity.Get());
	TestTrue(TEXT("Scenario loads"), World.Load());

	// An earlier visit measured them, and the next one is on its way.
	FLivingWorldSimulationState& State = World.Truth();
	Queue(State, Explorer, { TEXT("Camp"), TEXT("Fort") }, EKnowledgeMode::Investigate, NAME_None, 2);
	State.Knowledge.PendingObservations.Last().Effect.Reliability = 0.8f;
	World.Tick();
	const FName Banner = World.Called(Rival);
	TestTrue(TEXT("The group is unknown"), FKnowledgeIdentity::IsStandIn(Banner));
	for (int32 Day = 2; Day <= 12 && !World.Live().ActiveActions.ContainsByPredicate(
		[Banner](const FActiveFactionAction& Active) { return Active.KnowledgeJob.SubjectId == Banner; }); ++Day)
	{
		World.Tick();
	}
	TestTrue(TEXT("A job looks for the unknown group"), World.Live().ActiveActions.ContainsByPredicate(
		[Banner](const FActiveFactionAction& Active) { return Active.KnowledgeJob.SubjectId == Banner; }));

	// Half of the work on something guarded.
	FDiscoveryEffortKey Half;
	Half.Fact = FactionKey(Banner, TEXT("Metric.Food"));
	Half.ControllerId = Banner;
	State.Knowledge.EffortByObserver.FindOrAdd(Explorer).Entries.Add(Half, { 3, 1 });

	const FKnowledgeBook Before = World.Live().Knowledge;
	const FKnowledgeReport Measured = Before.Claims.FindRef(FactionKey(Banner, StrengthFact));
	TestTrue(TEXT("It was measured"), Measured.Value.Number == 120.f && FMath::IsNearlyEqual(Measured.SourceReliability, 0.8f));
	FString Error;
	TestTrue(TEXT("The game reports a contact"), World.Subsystem->ReportContact(Explorer, Rival, true, 0.9f, Error));
	TestEqual(TEXT("Nothing changes before the morning"), World.Called(Rival), Banner);
	World.Tick();

	TestEqual(TEXT("They have a name"), World.Called(Rival), Rival);
	const FKnowledgeBook& After = World.Live().Knowledge;
	int32 Moved = 0;
	for (const TPair<FFactKey, FKnowledgeReport>& Claim : Before.Claims)
	{
		FFactKey Key = Claim.Key;
		Key.Subject.Id = Key.Subject.Id == Banner ? Rival : Key.Subject.Id;
		const FKnowledgeReport* Now = After.Claims.Find(Key);
		TestNotNull(*FString::Printf(TEXT("Still held: %s"), *FKnowledgeModel::DescribeKey(Key)), Now);
		Moved += Key != Claim.Key ? 1 : 0;
	}
	TestTrue(TEXT("There was something to carry over"), Moved >= 3);
	TestEqual(TEXT("No report was added on the side"), After.Claims.Num(), Before.Claims.Num());
	for (const TPair<FFactKey, FKnowledgeReport>& Claim : After.Claims)
	{
		FKnowledgeIdentity::ForEachGroup(Claim.Value, [&](const FName Id)
		{
			TestFalse(TEXT("Nothing is left under the stand-in"), FKnowledgeIdentity::IsStandIn(Id));
		});
	}
	const FKnowledgeReport Strength = After.Claims.FindRef(FactionKey(Rival, StrengthFact));
	TestTrue(TEXT("The measurement kept its date and its trust"), Strength.ObservedDay == Measured.ObservedDay &&
		Strength.ReceivedDay == Measured.ReceivedDay && Strength.SourceReliability == Measured.SourceReliability &&
		Strength.Value.Number == 120.f && Strength.Method == EObservationMethod::Investigation);
	const FKnowledgeReport Existence = After.Claims.FindRef(FactionKey(Rival, FKnowledgeModel::FactionExistsFactId));
	TestTrue(TEXT("Who it is rests on the contact"), Existence.Method == EObservationMethod::Contact &&
		FMath::IsNearlyEqual(Existence.SourceReliability, 0.9f));
	TestEqual(TEXT("The unfinished work goes on under the name"),
		EffortOn(State, Explorer, FactionKey(Rival, TEXT("Metric.Food"))), 3);
	TestEqual(TEXT("...and only there"), EffortOn(State, Explorer, Half.Fact), 0);
	TestTrue(TEXT("The job knows whom it looks for"), World.Live().ActiveActions.ContainsByPredicate(
		[](const FActiveFactionAction& Active) { return Active.KnowledgeJob.SubjectId == Rival; }));
	TestTrue(TEXT("The others know the explorers too"), World.Called(Explorer, Rival) == Explorer);

	const TStrongObjectPtr<UEvaluationRuleDefinition> Rule(NewDefinition<UEvaluationRuleDefinition>());
	Rule->MetricDefinition = World.Strength.Get();
	Rule->bOnlyKnownEntities = true;
	TestEqual(TEXT("The army counts once"), FKnowledgeModel::EvaluateRule(*Rule, Explorer, After,
		State.Knowledge.Settings, State.SimulatedDayCount).EligibleCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactNoticedTest,
	"LivingWorldSim.Knowledge.Contact.NoticedTellsBothUnnoticedOne", ContactTestFlags)

bool FLivingWorldContactNoticedTest::RunTest(const FString& Parameters)
{
	// Two units of effort per visit against names that need 1, 2, 3, 4 and 5.
	for (const bool bNoticed : { false, true })
	for (const bool bHiding : { false, true })
	for (int32 Level = 0; Level < 5; ++Level)
	{
		const FString Label = FString::Printf(TEXT("%s, %s, name guarded %d"),
			bNoticed ? TEXT("noticed") : TEXT("unnoticed"), bHiding ? TEXT("hiding") : TEXT("in the open"), Level);
		FWorld World({ TEXT("Camp"), TEXT("Glade") });
		World.Connect(TEXT("Camp"), TEXT("Glade"));
		World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get());
		FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Glade"), false, World.Crew.Get());
		FWorld::Guard(Other, FKnowledgeModel::FactionIdentityFactId, static_cast<EInformationControl>(Level));
		if (bHiding)
		{
			FWorld::Hide(Other, EInformationControl::Restricted);
		}
		if (!TestTrue(*(Label + TEXT(": starts")), World.Start()))
		{
			return false;
		}
		World.NextDay();
		const FName Banner = World.NameOf(Explorer, Rival);
		TestTrue(*(Label + TEXT(": they are seen")), FKnowledgeIdentity::IsStandIn(Banner));
		int32 Visits = 0;
		while (Visits < 10 && !World.KnowsFaction(Explorer, Rival))
		{
			TestFalse(*(Label + TEXT(": an attempt that found out nothing gave nothing away")), World.KnowsFaction(Rival, Explorer));
			Queue(World.State, Explorer, { TEXT("Camp"), TEXT("Glade") }, EKnowledgeMode::Contact, Banner, 2, bNoticed);
			World.NextDay();
			++Visits;
		}
		TestEqual(*(Label + TEXT(": visits")), Visits, FMath::DivideAndRoundUp(Level + 1, 2));
		TestEqual(*(Label + TEXT(": the other side knows who came only if it noticed")), World.KnowsFaction(Rival, Explorer), bNoticed);
		TestEqual(*(Label + TEXT(": no work is left over")), EffortOn(World.State, Explorer,
			FactionKey(Banner, FKnowledgeModel::FactionIdentityFactId)) + EffortOn(World.State, Explorer,
			FactionKey(Rival, FKnowledgeModel::FactionIdentityFactId)), 0);
		TestTrue(*(Label + TEXT(": the name is as guarded as its owner keeps it")),
			World.Find(Explorer, FactionKey(Rival, FKnowledgeModel::FactionExistsFactId))->InformationControl >= static_cast<EInformationControl>(Level));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactTalkingTest,
	"LivingWorldSim.Knowledge.Contact.OnlyAcquaintancesExchangeReports", ContactTestFlags)

bool FLivingWorldContactTalkingTest::RunTest(const FString& Parameters)
{
	FFactDefinition Rumour;
	Rumour.FactId = TEXT("Tale.Told");
	Rumour.SubjectKind = TEXT("Tale");
	Rumour.bOverrideInformationControl = true;
	Rumour.InformationControl = EInformationControl::Public;
	auto Tale = [](const TCHAR* Id)
	{
		FKnowledgeSeed Seed;
		Seed.Key.Subject.Kind = TEXT("Tale");
		Seed.Key.Subject.Id = Id;
		Seed.Key.FactId = TEXT("Tale.Told");
		return Seed;
	};

	// Both live at the same place. Who knows whom at the start, and how they get in contact.
	for (int32 Case = 0; Case < 6; ++Case)
	{
		const bool bFirstKnows = (Case & 1) != 0;
		const bool bSecondKnows = (Case & 2) != 0;
		const bool bContact = Case >= 4;
		FWorld World({ TEXT("Town"), TEXT("Next") });
		World.Connect(TEXT("Town"), TEXT("Next"));
		World.Scenario->Knowledge.ContactCost = 1.f;
		World.Scenario->Knowledge.Facts = { Rumour };
		FScenarioFactionStart& First = World.AddFaction(Explorer, TEXT("Town"), true, World.Scout.Get());
		First.StartingReports = { Tale(TEXT("Dragon")) };
		if (bFirstKnows)
		{
			FWorld::Introduce(First, { Friend });
		}
		FScenarioFactionStart& Second = World.AddFaction(Friend, TEXT("Next"), true, World.Scout.Get());
		Second.StartingReports = { Tale(TEXT("Giant")) };
		if (bSecondKnows)
		{
			FWorld::Introduce(Second, { Explorer });
		}
		TestTrue(TEXT("World starts"), World.Start());
		if (bContact)
		{
			TestTrue(TEXT("Contact reported"), Report(World.State, Explorer, Friend, Case == 4));
		}
		int32 FirstHeard = 0;
		int32 SecondHeard = 0;
		for (int32 Day = 1; Day <= 10; ++Day)
		{
			World.NextDay();
			FirstHeard = FirstHeard == 0 && World.Find(Explorer, Tale(TEXT("Giant")).Key) ? Day : FirstHeard;
			SecondHeard = SecondHeard == 0 && World.Find(Friend, Tale(TEXT("Dragon")).Key) ? Day : SecondHeard;
		}
		// Acquaintances talk on the first morning. A noticed contact on that morning lets
		// them talk from the next one on, an unnoticed one never.
		const int32 Expected = bFirstKnows && bSecondKnows ? 1 : Case == 4 ? 2 : 0;
		TestEqual(*FString::Printf(TEXT("Case %d: the first hears"), Case), FirstHeard, Expected);
		TestEqual(*FString::Printf(TEXT("Case %d: the second hears"), Case), SecondHeard, Expected);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactThirdPartyTest,
	"LivingWorldSim.Knowledge.Contact.AThirdFactionSaysWhoseBannerItIs", ContactTestFlags)

bool FLivingWorldContactThirdPartyTest::RunTest(const FString& Parameters)
{
	for (const EInformationControl Guard : { EInformationControl::Public, EInformationControl::Restricted, EInformationControl::Secret })
	{
		const bool bOpen = Guard == EInformationControl::Public;
		const FString Label = FString::Printf(TEXT("Name guarded %d"), static_cast<int32>(Guard));
		FWorld World({ TEXT("Camp"), TEXT("Fort"), TEXT("Town") });
		World.Connect(TEXT("Camp"), TEXT("Fort"));
		World.Connect(TEXT("Camp"), TEXT("Town"));
		World.Scenario->Knowledge.ContactCost = 1.f;
		MakeStrengthPublic(World);
		FWorld::Introduce(World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get()), { Friend });

		// The friends know the rivals of old and once heard how strong they are.
		FScenarioFactionStart& Knowing = World.AddFaction(Friend, TEXT("Town"), true, World.Crew.Get());
		FWorld::Introduce(Knowing, { Explorer, Rival });
		FKnowledgeSeed Old;
		Old.Key = FactionKey(Rival, StrengthFact);
		Old.Value.Number = 40.f;
		Old.AgeDays = 3;
		Knowing.StartingReports.Add(Old);
		FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Fort"), true, World.Crew.Get());
		GiveStrength(World, Other, 120.f);
		FWorld::Guard(Other, FKnowledgeModel::FactionIdentityFactId, Guard);
		TestTrue(*(Label + TEXT(": starts")), World.Start());
		TestTrue(*(Label + TEXT(": the banner is seen on the first day")), FKnowledgeIdentity::IsStandIn(World.NameOf(Explorer, Rival)));
		Queue(World.State, Explorer, { TEXT("Camp"), TEXT("Fort") }, EKnowledgeMode::Investigate, NAME_None, 2);
		World.NextDay();
		World.NextDay();
		TestEqual(*(Label + TEXT(": the friends say who it is only if they may")), World.KnowsFaction(Explorer, Rival), bOpen);
		const FName Name = World.NameOf(Explorer, Rival);
		const FKnowledgeReport* Strength = World.Find(Explorer, FactionKey(Name, StrengthFact));
		TestTrue(*(Label + TEXT(": the own measurement stands, with its date")),
			Strength && Strength->Value.Number == 120.f && Strength->ObservedDay == 1 && Strength->Hops == 0);
		int32 Readings = 0;
		for (const TPair<FFactKey, FKnowledgeReport>& Claim : World.Faction(Explorer).Knowledge.Claims)
		{
			Readings += Claim.Key.FactId == StrengthFact ? 1 : 0;
		}
		TestEqual(*(Label + TEXT(": two reports on one group stay one")), Readings, 1);
		if (bOpen)
		{
			const FKnowledgeReport* Existence = World.Find(Explorer, FactionKey(Rival, FKnowledgeModel::FactionExistsFactId));
			TestTrue(TEXT("The name is as good as those who told it"), Existence->Hops == 1 && Existence->ViaId == Friend &&
				Existence->PathReliability == World.State.Knowledge.Settings.RelayReliability);
			TestFalse(TEXT("Being told about somebody is no contact with them"), World.KnowsFaction(Rival, Explorer));
		}
		else
		{
			TestFalse(*(Label + TEXT(": nothing gives it away")), World.ReadBook(Explorer).Contains(Rival.ToString()));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactSaveTest,
	"LivingWorldSim.Knowledge.Contact.UnknownGroupsSurviveASave", ContactTestFlags)

bool FLivingWorldContactSaveTest::RunTest(const FString& Parameters)
{
	auto Make = []()
	{
		TUniquePtr<FContactWorld> World = MakeUnique<FContactWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Fort"), TEXT("Glade") }, true);
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->Connect(TEXT("Camp"), TEXT("Glade"));
		World->DecisionDays = 3;
		World->Scenario->ScenarioId = TEXT("Scenario.Strangers");
		World->Scenario->Knowledge.IdentityControl = EInformationControl::Confidential;
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get());
		World->Give(World->AddFaction(Rival, TEXT("Fort"), true, World->Crew.Get()), 120.f);
		World->Give(World->AddFaction(Friend, TEXT("Glade"), false, World->Crew.Get()), 30.f);
		World->Load();
		return World;
	};
	auto Describe = [](const FContactWorld& World)
	{
		FString Text;
		for (const FName& Id : { FName(Explorer), Rival, Friend })
		{
			Text += World.DescribeMind(Id) + TEXT("\n");
			TArray<FString> Lines;
			for (const TPair<FName, FName>& Group : World.Truth().Knowledge.UnknownGroupsByObserver.FindRef(Id).StandInByFaction)
			{
				Lines.Add(Group.Key.ToString() + TEXT("=") + Group.Value.ToString());
			}
			for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry : World.Truth().Knowledge.EffortByObserver.FindRef(Id).Entries)
			{
				Lines.Add(FString::Printf(TEXT("%s %s %d %d"), *FKnowledgeModel::DescribeKey(Entry.Key.Fact),
					*Entry.Key.ControllerId.ToString(), Entry.Value.Effort, Entry.Value.StartDay));
			}
			Lines.Sort();
			Text += FString::Join(Lines, TEXT("\n"));
		}
		return Text;
	};
	auto Meet = [](FContactWorld& World, int32 Day)
	{
		// Waits for the morning while the game is saved.
		FString Error;
		return Day != 6 || World.Subsystem->ReportContact(Friend, Explorer, false, 1.f, Error);
	};
	const TUniquePtr<FContactWorld> Whole = Make();
	TArray<TUniquePtr<FContactWorld>> Continued;
	int32 Strangers = 0;
	int32 HalfNamed = 0;
	for (int32 Day = 0; Day <= 25; ++Day)
	{
		if (Day > 0)
		{
			Whole->Tick();
		}
		TestTrue(TEXT("Reported"), Meet(*Whole, Day));
		const FString Expected = Describe(*Whole);
		for (const TUniquePtr<FContactWorld>& Other : Continued)
		{
			Other->Tick();
			Meet(*Other, Day);
			if (!TestEqual(*FString::Printf(TEXT("Continued, day %d"), Day), Describe(*Other), Expected))
			{
				return false;
			}
		}
		if (Day <= 8)
		{
			FLivingWorldSimulationSave Save;
			FString Error;
			TestTrue(TEXT("Saved"), Whole->Subsystem->SaveSimulation(Save));
			Strangers += FKnowledgeIdentity::IsStandIn(Whole->Called(Rival)) ? 1 : 0;
			HalfNamed += EffortOn(Save.State, Explorer, FactionKey(Whole->Called(Rival), FKnowledgeModel::FactionIdentityFactId)) > 0 ? 1 : 0;
			TUniquePtr<FContactWorld>& Other = Continued.Add_GetRef(Make());
			const bool bRestored = Other->Subsystem->RestoreSimulation(Save, Error);
			TestTrue(*(TEXT("Restored: ") + Error), bRestored);
			TestEqual(TEXT("The restored world is the same"), Describe(*Other), Expected);
		}
	}
	TestTrue(TEXT("Some saves held unknown groups"), Strangers > 0);
	TestTrue(TEXT("...and unfinished work on a name"), HalfNamed > 0);
	TestTrue(TEXT("In the end everybody the explorers saw has a name"), Whole->Called(Rival) == Rival && Whole->Called(Friend) == Friend);
	TestTrue(TEXT("The contact reported before a save happened"), Whole->Called(Explorer, Friend) == Explorer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactPriorityTest,
	"LivingWorldSim.Knowledge.Contact.AContactCompetesWithUrgentNeeds", ContactTestFlags)

bool FLivingWorldContactPriorityTest::RunTest(const FString& Parameters)
{
	auto Make = [](float Food, int32 DecisionDays, bool bTalks = true)
	{
		TUniquePtr<FContactWorld> World = MakeUnique<FContactWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Fort") });
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->DecisionDays = DecisionDays;
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get());
		World->AddFaction(Rival, TEXT("Fort"), true);
		World->AddFood(Food);
		// As in the shortage test: going hungry longer is worse.
		World->FoodNeed->DeficitExposureWeight = 0.25f;
		if (!bTalks)
		{
			World->MoreNeeds.Reset();
			World->MoreGoals.Reset();
			World->MoreActions.Reset();
		}
		return World;
	};
	for (const int32 DecisionDays : { 1, 3 })
	{
		// One crew. Hungry, it gathers first; fed, it goes to talk at once.
		for (const float Food : { 0.f, 4.f })
		{
			const TUniquePtr<FContactWorld> World = Make(Food, DecisionDays);
			const TUniquePtr<FContactWorld> Silent = Make(Food, DecisionDays, false);
			TestTrue(TEXT("Scenarios load"), World->Load() && Silent->Load());
			int32 FedOn = 0;
			int32 TalkedOn = 0;
			for (int32 Day = 1; Day <= 10; ++Day)
			{
				World->Tick();
				Silent->Tick();
				TestEqual(*FString::Printf(TEXT("%d decision days, day %d: as hungry as without anybody to talk to"), DecisionDays, Day),
					World->NeedValue(TEXT("Supply")), Silent->NeedValue(TEXT("Supply")));
				FedOn = FedOn == 0 && World->NeedValue(TEXT("Supply")) <= 0.f ? Day : FedOn;
				TalkedOn = TalkedOn == 0 && World->Started().Contains(TEXT("Talk")) ? Day : TalkedOn;
			}
			TestTrue(*FString::Printf(TEXT("%d decision days, food %.0f: the talk waits for the food and no longer (fed %d, talked %d)"),
				DecisionDays, Food, FedOn, TalkedOn), FedOn > 0 && TalkedOn >= FedOn && (Food == 0.f ? TalkedOn > 1 : TalkedOn == 1));
			TestEqual(TEXT("Then they know who it is"), World->Called(Rival), Rival);
			TestEqual(TEXT("...and the need is met"), World->NeedValue(TEXT("Identity")), 0.f);
		}
	}

	// The plan counts on knowing who they are, and says nothing about who that will be.
	const TUniquePtr<FContactWorld> World = Make(4.f, 3);
	TestTrue(TEXT("Scenario loads"), World->Load());
	World->Tick();
	const FHorizonPlanCommitment* Plan = World->Subsystem->FindPlanCommitment(Explorer);
	const FFactionNeedState* Expected = Plan->Days[1].ExpectedNeeds.FindByPredicate(
		[](const FFactionNeedState& Need) { return Need.NeedId == TEXT("Identity"); });
	TestTrue(TEXT("The plan expects to know"), World->NeedValue(TEXT("Identity")) > 0.f && Expected && Expected->Value == 0.f);
	TestFalse(TEXT("...but not whom"), World->DescribeMind().Contains(Rival.ToString()));

	// Somebody else says it first: the talk that was planned has nothing left to find out.
	FWorld::Introduce(World->Scenario->FactionStarts[0], { Rival });
	TestTrue(TEXT("Scenario loads"), World->Load());
	World->Tick();
	TestFalse(TEXT("Nobody asks for a name it knows"), World->Started().Contains(TEXT("Talk")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactOrderTest,
	"LivingWorldSim.Knowledge.Contact.OrderDoesNotMatterForThirtyDays", ContactTestFlags)

bool FLivingWorldContactOrderTest::RunTest(const FString& Parameters)
{
	constexpr int32 Count = 8;
	auto Make = [](bool bReversed)
	{
		TArray<FName> SiteIds;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			SiteIds.Add(FName(*FString::Printf(TEXT("Home%d"), Index)));
		}
		TUniquePtr<FContactWorld> World = MakeUnique<FContactWorld>(SiteIds, true);
		World->bSurveys = true;
		World->DecisionDays = 3;
		World->Scenario->Knowledge.ContactCost = 1.f;
		MakeStrengthPublic(*World);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			World->Connect(SiteIds[Index], SiteIds[(Index + 1) % Count]);
			FScenarioFactionStart& Start = World->AddFaction(
				FName(*FString::Printf(TEXT("People%d"), (Index * 5) % Count)), SiteIds[Index], Index % 3 != 0, World->Scout.Get());
			World->Give(Start, 10.f * Index);
			FWorld::Guard(Start, FKnowledgeModel::FactionIdentityFactId, static_cast<EInformationControl>(Index % 4));
			if (Index % 4 == 1)
			{
				FWorld::Hide(Start, EInformationControl::Confidential);
			}
		}
		if (bReversed)
		{
			Algo::Reverse(World->Scenario->FactionStarts);
			Algo::Reverse(World->Geography->Geography.SiteConnections);
			Algo::Reverse(World->MoreResources);
			Algo::Reverse(World->MoreNeeds);
			Algo::Reverse(World->MoreGoals);
			Algo::Reverse(World->MoreActions);
		}
		return World;
	};
	auto Describe = [](const FContactWorld& World, FName Id)
	{
		// Sorted by line of the fingerprint, because lists follow the order of registration.
		TArray<FString> Parts;
		World.DescribeMind(Id).ParseIntoArray(Parts, TEXT("|"));
		Parts.Sort();
		return FString::Join(Parts, TEXT("|"));
	};
	const TUniquePtr<FContactWorld> Forward = Make(false);
	const TUniquePtr<FContactWorld> Backward = Make(true);
	if (!TestTrue(TEXT("Both load"), Forward->Load() && Backward->Load()))
	{
		return false;
	}
	int32 Names = 0;
	int32 Strangers = 0;
	int32 Told = 0;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Forward->Tick();
		Backward->Tick();
		for (const FFactionInstanceState& Faction : Forward->Truth().Factions)
		{
			if (!TestEqual(*FString::Printf(TEXT("%s, day %d"), *Faction.FactionId.ToString(), Day),
				Describe(*Backward, Faction.FactionId), Describe(*Forward, Faction.FactionId)))
			{
				return false;
			}
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
			{
				if (Claim.Key.FactId == FKnowledgeModel::FactionExistsFactId)
				{
					const bool bStandIn = FKnowledgeIdentity::IsStandIn(Claim.Key.Subject.Id);
					Strangers += bStandIn ? 1 : 0;
					Names += bStandIn ? 0 : 1;
					Told += !bStandIn && Claim.Value.Hops > 0 ? 1 : 0;
				}
			}
		}
	}
	TestTrue(TEXT("There were strangers, contacts and names heard from others"), Strangers > 0 && Names > 0 && Told > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactEndsTest,
	"LivingWorldSim.Knowledge.Contact.NobodyTriesForever", ContactTestFlags)

bool FLivingWorldContactEndsTest::RunTest(const FString& Parameters)
{
	enum class EGroup : uint8 { Stays, Leaves, Hides };
	for (const EGroup Group : { EGroup::Stays, EGroup::Leaves, EGroup::Hides })
	for (const bool bWatch : { false, true })
	for (const int32 DecisionDays : { 1, 3 })
	for (int32 Level = 0; Level < 5; ++Level)
	{
		const FString Label = FString::Printf(TEXT("group %d, %s, planning %d, name guarded %d"),
			static_cast<int32>(Group), bWatch ? TEXT("watched") : TEXT("not watched"), DecisionDays, Level);
		// An investigation would end the trace of somebody who is gone before anybody goes to
		// talk. So there is one only next to a group that stays.
		FContactWorld World({ TEXT("Camp"), TEXT("Glade"), TEXT("Away") }, Group == EGroup::Stays);
		World.Connect(TEXT("Camp"), TEXT("Glade"));
		World.Connect(TEXT("Glade"), TEXT("Away"), 50.f);
		World.DecisionDays = DecisionDays;
		World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get());
		FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Glade"), false, World.Crew.Get());
		World.Give(Other, 55.f);
		FWorld::Guard(Other, FKnowledgeModel::FactionIdentityFactId, static_cast<EInformationControl>(Level));
		if (!TestTrue(*(Label + TEXT(": loads")), World.Load()))
		{
			return false;
		}
		int32 Talks = 0;
		int32 LastTalk = 0;
		for (int32 Day = 1; Day <= 60; ++Day)
		{
			World.Tick();
			if (World.Started().Contains(TEXT("Talk")))
			{
				++Talks;
				LastTalk = Day;
			}
			if (Day == 1)
			{
				// Seen on day zero. Then they pack up, or take cover, or do neither.
				for (FWorldUnitGroupState& Units : World.Truth().UnitGroups)
				{
					Units.CurrentSiteId = Units.OwningFactionId == Rival && Group == EGroup::Leaves ? FName(TEXT("Away")) : Units.CurrentSiteId;
				}
				if (Group == EGroup::Hides)
				{
					FInformationControlOverride Cover;
					Cover.FactId = FKnowledgeModel::SitePresenceFactId;
					Cover.InformationControl = EInformationControl::TopSecret;
					World.Truth().Factions.FindByPredicate([](const FFactionInstanceState& Faction) { return Faction.FactionId == Rival; })
						->InformationControls.Add(Cover);
				}
				if (!bWatch)
				{
					// Only the sight: the scouts keep their hands.
					World.Scout->UnitStats[0].Value = 0.f;
				}
			}
		}
		// Whoever stays gets a name after as many visits as it takes. Whoever does not is
		// looked for where it was seen, and that trace ends with not finding anybody there.
		TestTrue(*FString::Printf(TEXT("%s: %d talks, the last on day %d"), *Label, Talks, LastTalk),
			Talks > 0 && (Group == EGroup::Stays ? Talks == Level + 1 : Group == EGroup::Leaves ? Talks <= 1 : Talks <= 2 * (Level + 1) + 5) && LastTalk < 40);
		if (Group == EGroup::Stays)
		{
			TestEqual(*(Label + TEXT(": known in the end")), World.Called(Rival), Rival);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContactValidationTest,
	"LivingWorldSim.Knowledge.Contact.WrongSetupsAreNamed", ContactTestFlags)

bool FLivingWorldContactValidationTest::RunTest(const FString& Parameters)
{
	auto Make = []()
	{
		TUniquePtr<FContactWorld> World = MakeUnique<FContactWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Fort") });
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get());
		World->AddFaction(Rival, TEXT("Fort"), true);
		return World;
	};
	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("ReportContact refused"), EAutomationExpectedErrorFlags::Contains, 0);
	const TPair<const TCHAR*, TFunction<void(FContactWorld&)>> Mistakes[] = {
		{ TEXT("a faction called like a stand-in"), [](FContactWorld& World) { World.Scenario->FactionStarts[1].FactionId = TEXT("Unknown.1"); } },
		{ TEXT("the same in other letters"), [](FContactWorld& World) { World.Scenario->FactionStarts[1].FactionId = TEXT("unknown.friend"); } },
		{ TEXT("a guard that does not exist"), [](FContactWorld& World) { World.Scenario->Knowledge.IdentityControl = static_cast<EInformationControl>(9); } },
		{ TEXT("a contact that measures"), [](FContactWorld& World) { World.Talk->KnowledgeEffect.FactId = StrengthFact; } },
		{ TEXT("a contact from afar for free"), [](FContactWorld& World)
			{ World.Talk->KnowledgeEffect.Access = EScoutAccess::Remote; World.Talk->UnitStatRequirements.Reset(); } },
		{ TEXT("a need for names with a fact"), [](FContactWorld& World) { World.Identity->KnowledgeTerms[0].FactId = StrengthFact; } },
		{ TEXT("a need for names that nothing serves"), [](FContactWorld& World) { World.MoreActions.Reset(); } },
		{ TEXT("reporting identity as a fact"), [](FContactWorld& World)
			{
				FKnowledgeSeed Seed;
				Seed.Key = FactionKey(Rival, FKnowledgeModel::FactionIdentityFactId);
				World.Scenario->FactionStarts[0].StartingReports = { Seed };
			} } };
	for (const TPair<const TCHAR*, TFunction<void(FContactWorld&)>>& Mistake : Mistakes)
	{
		const TUniquePtr<FContactWorld> World = Make();
		TestTrue(TEXT("Fine without the mistake"), World->Load());
		Mistake.Value(*World);
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Mistake.Key), World->Load());
	}
	const TUniquePtr<FContactWorld> Remote = Make();
	Remote->Talk->KnowledgeEffect.Access = EScoutAccess::Remote;
	TestTrue(TEXT("A letter with a price is fine"), Remote->Load());
	Remote->Tick();
	Remote->Tick();
	TestEqual(TEXT("...and works"), Remote->Called(Rival), Rival);

	const TUniquePtr<FContactWorld> World = Make();
	TestTrue(TEXT("Loads"), World->Load());
	FString Error;
	auto Refuse = [&](const TCHAR* What, FName ObserverId, FName TargetId, float Reliability, const TCHAR* Named)
	{
		TestFalse(What, World->Subsystem->ReportContact(ObserverId, TargetId, true, Reliability, Error));
		TestTrue(*FString::Printf(TEXT("%s, and says so: %s"), What, *Error), Error.Contains(Named));
	};
	Refuse(TEXT("Nobody met them"), TEXT("Nobody"), Rival, 1.f, TEXT("Nobody"));
	Refuse(TEXT("They met nobody"), Explorer, TEXT("Nobody"), 1.f, TEXT("Nobody"));
	Refuse(TEXT("They met themselves"), Explorer, Explorer, 1.f, TEXT("itself"));
	Refuse(TEXT("Not trusted at all"), Explorer, Rival, 0.f, TEXT("Reliability"));
	Refuse(TEXT("Trusted too much"), Explorer, Rival, 1.5f, TEXT("Reliability"));
	Refuse(TEXT("A stand-in is no faction"), Explorer, World->Called(Rival), 1.f, TEXT("no faction"));
	TestTrue(TEXT("Nothing was kept of it"), World->Truth().Knowledge.ReportedContacts.IsEmpty());
	World->Scenario->bEnableKnowledge = false;
	World->MoreNeeds.Reset();
	World->MoreGoals.Reset();
	World->MoreActions.Reset();
	TestTrue(TEXT("Loads without knowledge"), World->Load());
	Refuse(TEXT("Without knowledge there are no strangers"), Explorer, Rival, 1.f, TEXT("without knowledge"));

	for (const TCHAR* Name : { TEXT("ReportContact"), TEXT("IsUnknownGroup") })
	{
		const UFunction* Function = ULivingWorldSimSubsystem::StaticClass()->FindFunctionByName(Name);
		TestTrue(*FString::Printf(TEXT("%s can be called from Blueprints"), Name), Function && Function->HasAnyFunctionFlags(FUNC_BlueprintCallable));
	}
	return true;
}

} // namespace LivingWorldKnowledgeContactTests

#endif
