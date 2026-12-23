#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

// Finding out about other factions: what an investigation measures, when a faction
// wants one, what planning it must not know, and when a result changes the plan.

namespace LivingWorldKnowledgeInvestigationTests
{
	constexpr EAutomationTestFlags InvestigationTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeTestWorld;
	using LivingWorldPhase3BContent::FLegacyArrays;
	using LivingWorldPhase3BContent::OrderInsensitiveFingerprint;

	const TCHAR* const Rival = TEXT("Rivals");
	const TCHAR* const StrengthFact = TEXT("Metric.Strength");

	/** Whole days with rivals to investigate and a defence that depends on how strong they seem. */
	struct FInvestigatingWorld : FExploringWorld
	{
		FInvestigationContent Knowing{ StrengthFact };
		TStrongObjectPtr<UResourceDefinition> Threat{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Defence{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UEvaluationRuleDefinition> Rule{ NewDefinition<UEvaluationRuleDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Safety{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Defend{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Fortify{ NewDefinition<UActionDefinition>() };

		explicit FInvestigatingWorld(const TArray<FName>& SiteIds) : FExploringWorld(SiteIds)
		{
			bSurveys = false;
			RequireHands(*Knowing.Investigate, 3.f);
			MoreResources = { Knowing.Read.Get(), Knowing.Readable.Get(), Knowing.Fresh.Get(), Knowing.Refreshable.Get() };
			MoreNeeds = { Knowing.Discover.Get(), Knowing.Refresh.Get() };
			MoreGoals = { Knowing.Goal.Get() };
			MoreActions = { Knowing.Investigate.Get() };

			Threat->ResourceId = TEXT("Threat");
			Defence->ResourceId = TEXT("Defence");
			Rule->RuleId = TEXT("StrongestRival");
			Rule->OutputResource = Threat.Get();
			Rule->MetricDefinition = Strength.Get();
			Rule->UnknownMetricPrior = 40.f;
			Rule->MinimumOutputValue = 40.f;
			Safety->NeedId = TEXT("Safety");
			Safety->TrackedResource = Defence.Get();
			Safety->BaselineResource = Threat.Get();
			Safety->DesiredCoverageRatio = 1.f;
			Safety->NeedScoreScale = 100.f;
			Safety->MaxSurplusValue = 0.f;
			Safety->DeficitExposureWeight = 0.f;
			Defend->GoalId = TEXT("Defend");
			Defend->RelevantNeeds.Add(Safety.Get());
			Fortify->ActionId = TEXT("Fortify");
			Fortify->LinkedGoal = Defend.Get();
			Fortify->MinimumPlanScore = 0.f;
			FResourceAmount Walls;
			Walls.Resource = Defence.Get();
			Walls.Amount = 50.f;
			Fortify->ResourceOutputs.Add(Walls);
			RequireHands(*Fortify, 3.f);
		}

		static void Give(FScenarioFactionStart& Start, UResourceDefinition* Resource, float Amount)
		{
			FScenarioFactionResourceStart& Entry = Start.StartingResources.AddDefaulted_GetRef();
			Entry.ResourceDefinition = Resource;
			Entry.StartingAmount = Amount;
		}

		void AddDefence(FScenarioFactionStart& Start, float Amount)
		{
			Give(Start, Defence.Get(), Amount);
			MoreResources.Append({ Threat.Get(), Defence.Get() });
			MoreRules.Add(Rule.Get());
			MoreNeeds.Add(Safety.Get());
			MoreGoals.Add(Defend.Get());
			MoreActions.Add(Fortify.Get());
		}

		/** The world itself, to change it behind everybody's back. */
		FLivingWorldSimulationState& Truth() const
		{
			return const_cast<FLivingWorldSimulationState&>(Subsystem->GetSimulationState());
		}

		float& TrueStrength(FName FactionId = Rival) const
		{
			FFactionInstanceState& Faction = *Truth().Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
			return Faction.Resources.FindByPredicate(
				[](const FResourceState& Entry) { return Entry.ResourceId == TEXT("Strength"); })->CurrentAmount;
		}

		const FKnowledgeReport* Reading(FName SubjectId = Rival, FName ObserverId = Explorer) const
		{
			return Live(ObserverId).Knowledge.Claims.Find(FactionKey(SubjectId, StrengthFact));
		}

		/** What the observer calls a faction: its name, a stand-in, or None if it never saw it. */
		FName Called(FName FactionId, FName ObserverId = Explorer) const
		{
			if (Live(ObserverId).Knowledge.Claims.Contains(FactionKey(FactionId, FKnowledgeModel::FactionExistsFactId)))
			{
				return FactionId;
			}
			const FUnknownGroups* Groups = Truth().Knowledge.UnknownGroupsByObserver.Find(ObserverId);
			return Groups ? Groups->StandInByFaction.FindRef(FactionId) : NAME_None;
		}

		float Amount(FName ResourceId) const
		{
			return Live().Resources.FindByPredicate(
				[ResourceId](const FResourceState& Entry) { return Entry.ResourceId == ResourceId; })->CurrentAmount;
		}

		/** What the faction started today. */
		FString Started() const
		{
			TArray<FString> Names;
			const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(Explorer);
			if (Plan && Plan->Days.IsValidIndex(Plan->NextDayIndex - 1))
			{
				for (const FName& ActionId : Plan->Days[Plan->NextDayIndex - 1].ActionIds)
				{
					Names.Add(ActionId.ToString());
				}
			}
			return FString::Join(Names, TEXT("+"));
		}

		FString ReplanReason() const
		{
			const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(Explorer);
			return !Plan ? FString(TEXT("no plan")) : Plan->bLastCallFollowedCommitment ? FString() : Plan->LastReplanReason;
		}
	};

	FKnowledgeSeed EntitySeed(const FFactKey& Key, FName Kind, FName Id, int32 AgeDays = 0)
	{
		FKnowledgeSeed Seed;
		Seed.Key = Key;
		Seed.Value.Kind = EFactValue::Entity;
		Seed.Value.Entity.Kind = Kind;
		Seed.Value.Entity.Id = Id;
		Seed.AgeDays = AgeDays;
		return Seed;
	}

	FKnowledgeSeed OwnerSeed(FName SiteId, FName OwnerId, int32 AgeDays = 0)
	{
		return EntitySeed(SiteKey(SiteId, FKnowledgeModel::SiteOwnerFactId), TEXT("Faction"), OwnerId, AgeDays);
	}

	FKnowledgeSeed SightingSeed(FName FactionId, FName SiteId, int32 AgeDays = 0)
	{
		return EntitySeed(FactionKey(FactionId, FKnowledgeModel::FactionSightingFactId), TEXT("Site"), SiteId, AgeDays);
	}

	FKnowledgeSeed StrengthSeed(FName FactionId, float Amount, int32 AgeDays)
	{
		FKnowledgeSeed Seed;
		Seed.Key = FactionKey(FactionId, StrengthFact);
		Seed.Value.Number = Amount;
		Seed.AgeDays = AgeDays;
		return Seed;
	}

	FKnowledgeSeed PresenceSeed(FName SiteId)
	{
		FKnowledgeSeed Seed;
		Seed.Key = SiteKey(SiteId, FKnowledgeModel::SitePresenceFactId);
		Seed.Value.Kind = EFactValue::Bool;
		Seed.Value.bValue = true;
		return Seed;
	}

	/** Queues finished work, as completing an investigation yesterday would have. */
	void Queue(FLivingWorldSimulationState& State, const TArray<FName>& Route, FName SubjectId, int32 Effort = 2,
		EScoutAccess Access = EScoutAccess::Route)
	{
		FPendingObservation& Pending = State.Knowledge.PendingObservations.AddDefaulted_GetRef();
		Pending.ObserverId = Explorer;
		Pending.ActionId = TEXT("Investigate");
		Pending.DueDay = State.SimulatedDayCount + 1;
		Pending.Effect.Mode = EKnowledgeMode::Investigate;
		Pending.Effect.FactId = StrengthFact;
		Pending.Effect.Access = Access;
		Pending.Effect.DiscoveryEffort = Effort;
		Pending.Job.SiteId = Route.Last();
		Pending.Job.SubjectId = SubjectId;
		Pending.Job.FactId = StrengthFact;
		Pending.Job.Route = Route;
	}

	/** Camp - Fort, held by a rival of the given strength who has nobody to send. */
	TUniquePtr<FInvestigatingWorld> MakeRivalry(float TrueStrength, TOptional<EInformationControl> Guarded = {})
	{
		TUniquePtr<FInvestigatingWorld> World = MakeUnique<FInvestigatingWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Fort") });
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get()).StartingReports = { OwnerSeed(TEXT("Fort"), Rival) };
		FScenarioFactionStart& Other = World->AddFaction(Rival, TEXT("Fort"), true);
		FInvestigatingWorld::Give(Other, World->Strength.Get(), TrueStrength);
		if (Guarded)
		{
			FWorld::Guard(Other, StrengthFact, *Guarded);
		}
		return World;
	}
}

namespace LivingWorldKnowledgeInvestigationTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationDecisionTest,
	"LivingWorldSim.Knowledge.Investigation.MeasuringARivalChangesALaterDecision", InvestigationTestFlags)

bool FLivingWorldInvestigationDecisionTest::RunTest(const FString& Parameters)
{
	// A defence of 70 is enough against the 40 the faction assumes. Really it is 120.
	auto Run = [this](bool bInvestigates, float TrueStrength, TArray<FString>& OutDays)
	{
		TUniquePtr<FInvestigatingWorld> World = MakeRivalry(TrueStrength);
		World->AddDefence(World->Scenario->FactionStarts[0], 70.f);
		World->DecisionDays = 3;
		if (!bInvestigates)
		{
			World->MoreNeeds = { World->Safety.Get() };
			World->MoreGoals = { World->Defend.Get() };
			World->MoreActions = { World->Fortify.Get() };
		}
		TestTrue(TEXT("Scenario loads"), World->Load());
		for (int32 Day = 1; Day <= 4; ++Day)
		{
			World->Tick();
			const FKnowledgeReport* Report = World->Reading();
			OutDays.Add(World->Started());
			AddInfo(FString::Printf(TEXT("Trace, %s, true strength %.0f, day %d: reading %s, threat %.1f, defence %.1f, safety need %.2f, discovery need %.2f, starts [%s]%s"),
				bInvestigates ? TEXT("investigating") : TEXT("not investigating"), TrueStrength, Day,
				Report ? *FString::Printf(TEXT("%.0f from day %d"), Report->Value.Number, Report->ObservedDay) : TEXT("none"),
				World->Amount(TEXT("Threat")), World->Amount(TEXT("Defence")), World->NeedValue(TEXT("Safety")),
				bInvestigates ? World->NeedValue(TEXT("Discovery")) : 0.f, *World->Started(),
				World->ReplanReason().IsEmpty() ? TEXT("") : *(TEXT(", new plan: ") + World->ReplanReason())));
			if (bInvestigates)
			{
				TestEqual(TEXT("The report is there from the morning after"), Report != nullptr, Day >= 2);
				if (Report)
				{
					TestEqual(TEXT("...with the real amount"), Report->Value.Number, TrueStrength);
					TestTrue(TEXT("...measured by the faction itself"),
						Report->Method == EObservationMethod::Investigation && Report->Hops == 0 && Report->OriginId == Explorer);
				}
				TestEqual(TEXT("...together with what kind of faction it is"),
					World->Live().Knowledge.Claims.Contains(FactionKey(Rival, FKnowledgeModel::FactionTagsFactId)), Day >= 2);
			}
		}
		return World;
	};

	TArray<FString> Strong, Weak, Unaware;
	Run(true, 120.f, Strong);
	Run(true, 30.f, Weak);
	Run(false, 120.f, Unaware);
	TestEqual(TEXT("First it looks"), Strong[0], FString(TEXT("Investigate")));
	TestEqual(TEXT("...then it reacts to what it found"), Strong[1], FString(TEXT("Fortify")));
	TestEqual(TEXT("A weak rival is measured as well"), Weak[0], FString(TEXT("Investigate")));
	TestFalse(TEXT("...and nothing is built against it"), Weak.Contains(TEXT("Fortify")));
	TestFalse(TEXT("Who never looks never reacts"), Unaware.Contains(TEXT("Fortify")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationStaleTest,
	"LivingWorldSim.Knowledge.Investigation.AStaleReportIsCorrected", InvestigationTestFlags)

bool FLivingWorldInvestigationStaleTest::RunTest(const FString& Parameters)
{
	// 80 measured four days before the start, really 120 by now.
	TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f);
	World->AddDefence(World->Scenario->FactionStarts[0], 70.f);
	World->Scenario->FactionStarts[0].StartingReports.Add(StrengthSeed(Rival, 80.f, 4));
	World->DecisionDays = 3;
	TestTrue(TEXT("Scenario loads"), World->Load());

	World->Tick();
	TestEqual(TEXT("A report of any age is a first reading"), World->NeedValue(TEXT("Discovery")), 0.f);
	TestTrue(TEXT("...but an old one leaves something to refresh"), World->NeedValue(TEXT("Refresh")) > 0.f);
	TestEqual(TEXT("It seems safe"), World->NeedValue(TEXT("Safety")), 0.f);
	TestEqual(TEXT("So it goes to look again"), World->Started(), FString(TEXT("Investigate")));

	World->Tick();
	TestEqual(TEXT("The new report replaces the old one"), World->Reading()->Value.Number, 120.f);
	TestEqual(TEXT("...dated the morning it arrived"), World->Reading()->ObservedDay, 2);
	TestEqual(TEXT("The need for a fresh report is met"), World->NeedValue(TEXT("Refresh")), 0.f);
	TestTrue(TEXT("Seventy is not enough against 120"), FMath::IsNearlyEqual(World->NeedValue(TEXT("Safety")), 100.f * 50.f / 120.f, 0.01f));
	TestTrue(TEXT("...which is a reason for a new plan, by name"), World->ReplanReason().Contains(TEXT("Safety")) || World->ReplanReason().Contains(TEXT("drifted")));
	TestEqual(TEXT("...and the new plan answers it"), World->Started(), FString(TEXT("Fortify")));
	AddInfo(FString::Printf(TEXT("New plan because: %s"), *World->ReplanReason()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationGuardTest,
	"LivingWorldSim.Knowledge.Investigation.GuardedAmountsTakeMoreEffort", InvestigationTestFlags)

bool FLivingWorldInvestigationGuardTest::RunTest(const FString& Parameters)
{
	// Two units of effort per investigation against 1, 2, 3, 4 and 5 needed.
	const int32 ExpectedVisits[] = { 1, 1, 2, 2, 3 };
	for (int32 Level = 0; Level < 5; ++Level)
	{
		const EInformationControl Control = static_cast<EInformationControl>(Level);
		TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f, Control);
		TestTrue(TEXT("Scenario loads"), World->Load());
		int32 Visits = 0;
		for (int32 Day = 1; Day <= 8 && !World->Reading(); ++Day)
		{
			World->Tick();
			Visits += World->Reading() || World->Started().IsEmpty() ? 0 : 1;
		}
		TestEqual(*FString::Printf(TEXT("Investigations needed at level %d"), Level), Visits, ExpectedVisits[Level]);
		if (const FKnowledgeReport* Report = World->Reading())
		{
			TestEqual(TEXT("The real amount in the end"), Report->Value.Number, 120.f);
			TestTrue(TEXT("...marked as guarded as it is"), Report->InformationControl == Control);
		}
		TestFalse(TEXT("The finished work is used up"), World->Truth().Knowledge.EffortByObserver.FindChecked(Explorer).Entries.Contains(
			FDiscoveryEffortKey{ FactionKey(Rival, StrengthFact), Rival }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationHiddenTest,
	"LivingWorldSim.Knowledge.Investigation.HiddenUnitsLeaveNoHintUntilTheyAreFound", InvestigationTestFlags)

bool FLivingWorldInvestigationHiddenTest::RunTest(const FString& Parameters)
{
	// Somebody was once reported at Glade. Are they gone, or are they hiding?
	auto Make = [](bool bThere, EInformationControl Hiding, bool bNamed)
	{
		TUniquePtr<FInvestigatingWorld> World = MakeUnique<FInvestigatingWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Glade"), TEXT("Away") });
		World->Connect(TEXT("Camp"), TEXT("Glade"));
		World->Connect(TEXT("Glade"), TEXT("Away"), 50.f);
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get()).StartingReports = {
			bNamed ? SightingSeed(TEXT("Nomads"), TEXT("Glade")) : PresenceSeed(TEXT("Glade")) };
		FScenarioFactionStart& Nomads = World->AddFaction(TEXT("Nomads"), bThere ? TEXT("Glade") : TEXT("Away"), false, World->Scout.Get());
		World->SetScoutSight(0.f);
		FWorld::Hide(Nomads, Hiding);
		FInvestigatingWorld::Give(Nomads, World->Strength.Get(), 55.f);
		return World;
	};

	for (const bool bNamed : { false, true })
	{
		TUniquePtr<FInvestigatingWorld> Hiding = Make(true, EInformationControl::Secret, bNamed);
		TUniquePtr<FInvestigatingWorld> Gone = Make(false, EInformationControl::Secret, bNamed);
		TestTrue(TEXT("Scenarios load"), Hiding->Load() && Gone->Load());
		for (int32 Day = 1; Day <= 10; ++Day)
		{
			Hiding->Tick();
			Gone->Tick();
			TestEqual(*FString::Printf(TEXT("Hiding looks like being gone, day %d"), Day), Hiding->DescribeMind(), Gone->DescribeMind());
			if (Day == 1)
			{
				TestEqual(TEXT("The trace is followed"), Hiding->Started(), FString(TEXT("Investigate")));
			}
		}
		TestTrue(TEXT("The trace is not followed twice"), Hiding->NeedValue(TEXT("Discovery")) == 0.f);
		TestTrue(TEXT("Nothing was measured"), Hiding->Reading(TEXT("Nomads")) == nullptr);
		TestTrue(TEXT("...and no banner was seen"), bNamed || Hiding->Called(TEXT("Nomads")).IsNone());

		// The work is not lost: another two units, for whatever reason, find them.
		Queue(Hiding->Truth(), { TEXT("Camp"), TEXT("Glade") }, NAME_None);
		Queue(Gone->Truth(), { TEXT("Camp"), TEXT("Glade") }, NAME_None);
		Hiding->Tick();
		Gone->Tick();
		TestTrue(TEXT("Enough effort finds who is hiding"),
			Hiding->Live().Knowledge.Claims.Contains(FactionKey(Hiding->Called(TEXT("Nomads")), FKnowledgeModel::FactionExistsFactId)) &&
			Hiding->Live().Knowledge.Claims.FindRef(FactionKey(Hiding->Called(TEXT("Nomads")), FKnowledgeModel::FactionSightingFactId)).Value.Entity.Id == TEXT("Glade"));
		TestEqual(TEXT("...under their name only if it was known before"), FKnowledgeIdentity::IsStandIn(Hiding->Called(TEXT("Nomads"))), !bNamed);
		const FKnowledgeReport* Reading = Hiding->Reading(Hiding->Called(TEXT("Nomads")));
		TestTrue(TEXT("...and measures them"), Reading && Reading->Value.Number == 55.f);
		TestTrue(TEXT("...as guarded as they are themselves"), Reading && Reading->InformationControl == EInformationControl::Secret);
		TestTrue(TEXT("Nobody is found where nobody is"), Gone->Reading(TEXT("Nomads")) == nullptr && (bNamed || Gone->Called(TEXT("Nomads")).IsNone()));
	}

	// Units in the open that nobody recognised: a closer look says how strong they are, never who.
	TUniquePtr<FInvestigatingWorld> Open = Make(true, EInformationControl::Public, false);
	TestTrue(TEXT("Scenario loads"), Open->Load());
	Open->Tick();
	TestFalse(TEXT("Seen is not recognised"), Open->Live().Knowledge.Claims.Contains(FactionKey(TEXT("Nomads"), FKnowledgeModel::FactionExistsFactId)));
	TestTrue(TEXT("...and worth a closer look"), Open->NeedValue(TEXT("Discovery")) > 0.f);
	Open->Tick();
	const FKnowledgeReport* Measured = Open->Reading(Open->Called(TEXT("Nomads")));
	TestTrue(TEXT("A closer look measures them"), Measured && Measured->Value.Number == 55.f);
	TestTrue(TEXT("...and they stay unknown"), FKnowledgeIdentity::IsStandIn(Open->Called(TEXT("Nomads"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationWatchedTest,
	"LivingWorldSim.Knowledge.Investigation.WatchingNeverUndoesTheWorkOfVisits", InvestigationTestFlags)

bool FLivingWorldInvestigationWatchedTest::RunTest(const FString& Parameters)
{
	// Visits of two effort to units that hide, next to a daily watch of one effort. The
	// watch may see them first. It must never cost the visits what they have built up.
	enum class EWatch : uint8 { None, NextDoor, Meeting };
	const TCHAR* const Watches[] = { TEXT("no watch"), TEXT("watch"), TEXT("watch and contact") };
	constexpr int32 LastDay = 60;

	for (const EWatch Watch : { EWatch::None, EWatch::NextDoor, EWatch::Meeting })
	{
		FString Table;
		for (int32 Level = 0; Level < 5; ++Level)
		{
			const int32 Required = Level + 1;
			const int32 VisitsAlone = FMath::DivideAndRoundUp(Required, 2);
			for (int32 Period = 1; Period <= 5; ++Period)
			for (const FName SubjectId : { FName(), FName(TEXT("Nomads")) })
			{
				auto Make = [&](bool bReversed)
				{
					TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Glade") });
					World->Connect(TEXT("Camp"), TEXT("Glade"));
					World->SetScoutSight(Watch == EWatch::None ? 0.f : 1.f);
					World->Scenario->Knowledge.ContactCost = Watch == EWatch::Meeting ? 1.f : 0.f;
					// Whom one looks for by name one has to know.
					FWorld::Introduce(World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get()),
						SubjectId.IsNone() ? TArray<FName>() : TArray<FName>{ SubjectId });
					FScenarioFactionStart& Nomads = World->AddFaction(TEXT("Nomads"), TEXT("Glade"), false, World->Crew.Get());
					FWorld::Hide(Nomads, static_cast<EInformationControl>(Level));
					FInvestigatingWorld::Give(Nomads, World->Strength.Get(), 55.f);
					if (bReversed)
					{
						Algo::Reverse(World->Scenario->FactionStarts);
					}
					return World;
				};
				TUniquePtr<FWorld> World = Make(false);
				TUniquePtr<FWorld> Reversed = Make(true);
				if (!TestTrue(TEXT("Worlds start"), World->Start() && Reversed->Start()))
				{
					return false;
				}

				const FString Name = FString::Printf(TEXT("%s, guard %d, a visit every %d days, %s"),
					Watches[static_cast<int32>(Watch)], Level, Period, SubjectId.IsNone() ? TEXT("whoever is there") : TEXT("by name"));
				int32 Visits = 0;
				int32 SinceFound = 0;
				int32 MostInARow = 0;
				int32 FirstFound = 0;
				for (int32 Day = 1; Day <= LastDay; ++Day)
				{
					const bool bVisit = Day % Period == 0;
					if (bVisit)
					{
						Queue(World->State, { TEXT("Camp"), TEXT("Glade") }, SubjectId);
						Queue(Reversed->State, { TEXT("Camp"), TEXT("Glade") }, SubjectId);
						++Visits;
						++SinceFound;
					}
					World->NextDay();
					Reversed->NextDay();
					const FKnowledgeReport* Reading = World->Find(Explorer, FactionKey(World->NameOf(Explorer, TEXT("Nomads")), StrengthFact));
					MostInARow = FMath::Max(MostInARow, SinceFound);
					if (Reading && Reading->ObservedDay == Day)
					{
						FirstFound = FirstFound == 0 ? Visits : FirstFound;
						SinceFound = 0;
					}
					if (!TestEqual(*(Name + TEXT(", in any order")), Reversed->ReadBook(Explorer), World->ReadBook(Explorer)))
					{
						return false;
					}
				}

				// The watch adds one on day zero and on every day before the visit.
				int32 Expected = 1;
				while (2 * Expected + (Watch == EWatch::None ? 0 : Expected * Period) < Required)
				{
					++Expected;
				}
				TestEqual(*(Name + TEXT(": visits until they are measured")), FirstFound, Expected);
				TestTrue(*(Name + FString::Printf(TEXT(": never more visits in a row than without a watch (%d, was %d)"), VisitsAlone, MostInARow)),
					MostInARow <= VisitsAlone);
				if (SubjectId.IsNone() && Period <= 3)
				{
					Table += FString::Printf(TEXT(" %d%s"), FirstFound, Period == 3 ? TEXT(" |") : TEXT(""));
				}
			}
		}
		AddInfo(FString::Printf(TEXT("Visits until found, per guard with a visit every 1, 2 and 3 days, %s:%s"),
			Watches[static_cast<int32>(Watch)], *Table));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationEndsTest,
	"LivingWorldSim.Knowledge.Investigation.AWatchedHidingPlaceIsNotVisitedForever", InvestigationTestFlags)

bool FLivingWorldInvestigationEndsTest::RunTest(const FString& Parameters)
{
	// The faction decides for itself. It watches Glade from next door and has heard that
	// somebody is there. They are there and hide, or they have long gone.
	auto Make = [](EInformationControl Hiding, int32 DecisionDays, bool bThere)
	{
		TUniquePtr<FInvestigatingWorld> World = MakeUnique<FInvestigatingWorld>(
			TArray<FName>{ TEXT("Camp"), TEXT("Glade"), TEXT("Away") });
		World->DecisionDays = DecisionDays;
		World->Connect(TEXT("Camp"), TEXT("Glade"));
		World->Connect(TEXT("Glade"), TEXT("Away"), 50.f);
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Scout.Get()).StartingReports = { PresenceSeed(TEXT("Glade")) };
		FScenarioFactionStart& Nomads = World->AddFaction(TEXT("Nomads"), bThere ? TEXT("Glade") : TEXT("Away"), false, World->Crew.Get());
		FWorld::Hide(Nomads, Hiding);
		FInvestigatingWorld::Give(Nomads, World->Strength.Get(), 55.f);
		return World;
	};

	int32 SavedInTheMiddle = 0;
	for (const int32 DecisionDays : { 1, 3 })
	for (int32 Level = 1; Level < 5; ++Level)
	{
		const EInformationControl Hiding = static_cast<EInformationControl>(Level);
		const FString Name = FString::Printf(TEXT("guard %d, planning %d days"), Level, DecisionDays);
		TUniquePtr<FInvestigatingWorld> World = Make(Hiding, DecisionDays, true);
		TUniquePtr<FInvestigatingWorld> Gone = Make(Hiding, DecisionDays, false);
		if (!TestTrue(TEXT("Scenarios load"), World->Load() && Gone->Load()))
		{
			return false;
		}

		// Continued from a save of every one of the first days, in a second simulation of
		// the same scenario.
		TArray<TStrongObjectPtr<ULivingWorldSimSubsystem>> Continued;
		int32 Visits = 0;
		int32 Found = 0;
		int32 FirstHint = 0;
		for (int32 Day = 1; Day <= 20; ++Day)
		{
			World->Tick();
			Gone->Tick();
			if (Found == 0)
			{
				Visits += World->Finished().IsEmpty() ? 0 : 1;
				Found = World->Reading(World->Called(TEXT("Nomads"))) ? Day : 0;
			}
			if (FirstHint == 0 && World->DescribeMind() != Gone->DescribeMind())
			{
				FirstHint = Day;
			}
			const FString Mind = World->DescribeMind();
			for (TStrongObjectPtr<ULivingWorldSimSubsystem>& Other : Continued)
			{
				Swap(World->Subsystem, Other);
				World->Tick();
				const FString ContinuedMind = World->DescribeMind();
				Swap(World->Subsystem, Other);
				if (!TestEqual(*FString::Printf(TEXT("%s, continued from a save, day %d"), *Name, Day), ContinuedMind, Mind))
				{
					return false;
				}
			}
			if (Day <= 5)
			{
				FLivingWorldSimulationSave Save;
				FString Error;
				TestTrue(TEXT("Saved"), World->Subsystem->SaveSimulation(Save));
				TStrongObjectPtr<ULivingWorldSimSubsystem>& Other = Continued.Emplace_GetRef(NewDefinition<ULivingWorldSimSubsystem>());
				Other->SetSimulationLoggingSettings(false, false, false, false, false, false);
				Swap(World->Subsystem, Other);
				TestTrue(TEXT("The other game loads"), World->Load());
				Swap(World->Subsystem, Other);
				const bool bRestored = Other->RestoreSimulation(Save, Error);
				TestTrue(*FString::Printf(TEXT("Restored: %s"), *Error), bRestored);
				SavedInTheMiddle += Found == 0 && !Save.State.Knowledge.EffortByObserver.FindRef(Explorer).Entries.IsEmpty() ? 1 : 0;
			}
		}
		TestTrue(*FString::Printf(TEXT("%s: they are found and measured within a week (day %d)"), *Name, Found), Found > 0 && Found <= 7);

		// The watch has one of effort on day zero and gets one a day. The first visit
		// reports on day two and brings two more.
		const int32 Earliest = FMath::Min(Level, 2);
		TestTrue(*FString::Printf(TEXT("%s: no hint before enough effort was spent (day %d)"), *Name, FirstHint), FirstHint >= Earliest);
		AddInfo(FString::Printf(TEXT("%s: first hint on day %d, measured on day %d, %d investigations finished by then"), *Name, FirstHint, Found, Visits));
	}
	TestTrue(TEXT("Some saves were made in the middle of the work"), SavedInTheMiddle > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationGuardedTwiceTest,
	"LivingWorldSim.Knowledge.Investigation.HidingAndGuardedAmountsTogetherTakeLimitedVisits", InvestigationTestFlags)

bool FLivingWorldInvestigationGuardedTwiceTest::RunTest(const FString& Parameters)
{
	// Units that hide and also guard their amount. Each visit that finds them adds to the
	// measurement, and that work is kept whatever the visits in between find.
	int32 Most = 0;
	for (const bool bWatch : { false, true })
	for (int32 Hiding = 0; Hiding < 5; ++Hiding)
	for (int32 Guarded = 0; Guarded < 5; ++Guarded)
	for (int32 Period = 1; Period <= 4; ++Period)
	{
		FWorld World(TArray<FName>{ TEXT("Camp"), TEXT("Glade") });
		World.Connect(TEXT("Camp"), TEXT("Glade"));
		World.SetScoutSight(bWatch ? 1.f : 0.f);
		World.AddFaction(Explorer, TEXT("Camp"), true, World.Scout.Get());
		FScenarioFactionStart& Nomads = World.AddFaction(TEXT("Nomads"), TEXT("Glade"), false, World.Crew.Get());
		FWorld::Hide(Nomads, static_cast<EInformationControl>(Hiding));
		FWorld::Guard(Nomads, StrengthFact, static_cast<EInformationControl>(Guarded));
		FInvestigatingWorld::Give(Nomads, World.Strength.Get(), 55.f);
		if (!TestTrue(TEXT("World starts"), World.Start()))
		{
			return false;
		}
		int32 Visits = 0;
		for (int32 Day = 1; Day <= 60 && !World.Find(Explorer, FactionKey(World.NameOf(Explorer, TEXT("Nomads")), StrengthFact)); ++Day)
		{
			if (Day % Period == 0)
			{
				Queue(World.State, { TEXT("Camp"), TEXT("Glade") }, NAME_None);
				++Visits;
			}
			World.NextDay();
		}
		const int32 Limit = FMath::DivideAndRoundUp(Hiding + 1, 2) * FMath::DivideAndRoundUp(Guarded + 1, 2);
		TestTrue(*FString::Printf(TEXT("%s, hiding %d, amount guarded %d, every %d days: measured after %d visits, at most %d"),
			bWatch ? TEXT("Watched") : TEXT("Not watched"), Hiding, Guarded, Period, Visits, Limit),
			Visits <= Limit && World.Find(Explorer, FactionKey(World.NameOf(Explorer, TEXT("Nomads")), StrengthFact)) != nullptr);
		Most = FMath::Max(Most, Visits);
	}
	AddInfo(FString::Printf(TEXT("Most visits needed: %d"), Most));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationUnseenTruthTest,
	"LivingWorldSim.Knowledge.Investigation.PlansUseNoUnseenTruth", InvestigationTestFlags)

bool FLivingWorldInvestigationUnseenTruthTest::RunTest(const FString& Parameters)
{
	// Four worlds that look the same from Camp, until the first report.
	TArray<TUniquePtr<FInvestigatingWorld>> Worlds;
	Worlds.Add(MakeRivalry(120.f, EInformationControl::Restricted));
	Worlds.Add(MakeRivalry(5.f, EInformationControl::Restricted));
	Worlds.Add(MakeRivalry(120.f, EInformationControl::Secret));
	Worlds.Add(MakeRivalry(5.f, EInformationControl::TopSecret));
	for (TUniquePtr<FInvestigatingWorld>& World : Worlds)
	{
		World->AddDefence(World->Scenario->FactionStarts[0], 30.f);
		World->DecisionDays = 3;
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		TestEqual(TEXT("Same beliefs, needs, plan and scores"), World->DescribeMind(), Worlds[0]->DescribeMind());
	}

	// Two that promise the same: planning never counts on a lower threat.
	const FHorizonPlanCommitment& Plan = *Worlds[0]->Subsystem->FindPlanCommitment(Explorer);
	const FFactionNeedState* Expected = Plan.Days[1].ExpectedNeeds.FindByPredicate(
		[](const FFactionNeedState& Need) { return Need.NeedId == TEXT("Safety"); });
	const float DefenceThen = 30.f + (Worlds[0]->Started().Contains(TEXT("Fortify")) ? 50.f : 0.f);
	const float Shortfall = FMath::Clamp((40.f - DefenceThen) / 40.f, 0.f, 1.f);
	TestTrue(TEXT("The plan expects the threat it believes in today"), Expected && FMath::IsNearlyEqual(Expected->Value, 100.f * Shortfall, 0.01f));

	// The forecast of a pending investigation is a fresher report, not a value.
	TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f);
	World->Scenario->FactionStarts[0].StartingReports.Add(StrengthSeed(Rival, 80.f, 8));
	World->DecisionDays = 3;
	TestTrue(TEXT("Scenario loads"), World->Load());
	World->Tick();
	TestEqual(TEXT("It refreshes"), World->Started(), FString(TEXT("Investigate")));
	const FFactionNeedState* Refreshed = World->Subsystem->FindPlanCommitment(Explorer)->Days[1].ExpectedNeeds.FindByPredicate(
		[](const FFactionNeedState& Need) { return Need.NeedId == TEXT("Refresh"); });
	TestTrue(TEXT("...and expects to know"), Refreshed && Refreshed->Value == 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationVanishedTest,
	"LivingWorldSim.Knowledge.Investigation.ARivalWhoMovedOrVanishedIsNotMeasured", InvestigationTestFlags)

bool FLivingWorldInvestigationVanishedTest::RunTest(const FString& Parameters)
{
	// The camp at Glade moved on after the investigation set out.
	TUniquePtr<FInvestigatingWorld> World = MakeUnique<FInvestigatingWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Glade"), TEXT("Far") });
	World->Connect(TEXT("Camp"), TEXT("Glade"));
	World->Connect(TEXT("Glade"), TEXT("Far"));
	World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get()).StartingReports = {
		SightingSeed(TEXT("Nomads"), TEXT("Glade")), StrengthSeed(TEXT("Nomads"), 80.f, 8) };
	FInvestigatingWorld::Give(World->AddFaction(TEXT("Nomads"), TEXT("Glade"), false, World->Scout.Get()), World->Strength.Get(), 55.f);
	World->SetScoutSight(0.f);
	TestTrue(TEXT("Scenario loads"), World->Load());
	World->Tick();
	TestEqual(TEXT("It sets out"), World->Started(), FString(TEXT("Investigate")));
	for (FWorldUnitGroupState& Group : World->Truth().UnitGroups)
	{
		Group.CurrentSiteId = Group.OwningFactionId == TEXT("Nomads") ? FName(TEXT("Far")) : Group.CurrentSiteId;
	}
	World->Tick();
	const FKnowledgeReport* Reading = World->Reading(TEXT("Nomads"));
	TestTrue(TEXT("Nothing is measured, and the old report stays as it was"), Reading && Reading->Value.Number == 80.f && Reading->ObservedDay == -8);
	const FKnowledgeReport* Sighting = World->Live().Knowledge.Claims.Find(FactionKey(TEXT("Nomads"), FKnowledgeModel::FactionSightingFactId));
	TestTrue(TEXT("They are known to be gone, but not where to"), Sighting && Sighting->Value.Entity.Id.IsNone() && Sighting->ObservedDay == 2);
	TestEqual(TEXT("With no trace there is nothing to do about it"), World->NeedValue(TEXT("Refresh")), 0.f);

	// Somebody else's older story must not start the search again.
	FKnowledgeReport Story;
	Story.Key = FactionKey(TEXT("Nomads"), FKnowledgeModel::FactionSightingFactId);
	Story.Value.Kind = EFactValue::Entity;
	Story.Value.Entity.Kind = TEXT("Site");
	Story.Value.Entity.Id = TEXT("Glade");
	Story.OriginId = TEXT("Neighbours");
	Story.ObservedDay = 1;
	Story.Hops = 1;
	Story.ViaId = TEXT("Neighbours");
	Story.PathReliability = 0.8f;
	Story.Method = EObservationMethod::Local;
	FFactionInstanceState& Self = *World->Truth().Factions.FindByPredicate(
		[](const FFactionInstanceState& Faction) { return Faction.FactionId == Explorer; });
	for (int32 Day = 3; Day <= 8; ++Day)
	{
		FKnowledgeModel::MergeReports(Self.Knowledge, World->Truth().Knowledge.Settings, { Story });
		World->Tick();
		TestTrue(TEXT("Nobody goes there again"), World->Started().IsEmpty());
	}

	// A fort that changed hands: somebody else's banner is seen, the old owner is not measured.
	for (const bool bGuestStays : { false, true })
	{
		FWorld Fort({ TEXT("Camp"), TEXT("Fort") });
		Fort.Connect(TEXT("Camp"), TEXT("Fort"));
		Fort.AddFaction(Explorer, TEXT("Camp"), true, Fort.Crew.Get()).StartingReports = { OwnerSeed(TEXT("Fort"), Rival, 5) };
		FInvestigatingWorld::Give(Fort.AddFaction(TEXT("Heirs"), TEXT("Fort"), true), Fort.Strength.Get(), 10.f);
		FScenarioFactionStart& Old = Fort.AddFaction(Rival, TEXT("Fort"), false, bGuestStays ? Fort.Crew.Get() : nullptr);
		FInvestigatingWorld::Give(Old, Fort.Strength.Get(), 120.f);
		TestTrue(TEXT("Scenario stages"), Fort.Start());
		Queue(Fort.State, { TEXT("Camp"), TEXT("Fort") }, Rival);
		Fort.NextDay();
		const FName Banner = Fort.NameOf(Explorer, TEXT("Heirs"));
		TestTrue(TEXT("The new owner is somebody unknown"), FKnowledgeIdentity::IsStandIn(Banner));
		TestEqual(TEXT("...whose banner is seen"), Fort.Find(Explorer, SiteKey(TEXT("Fort"), FKnowledgeModel::SiteOwnerFactId))->Value.Entity.Id, Banner);
		TestFalse(TEXT("...but not measured, that was not the task"), Fort.KnowsFaction(Explorer, Banner, StrengthFact));
		TestEqual(TEXT("The old one is measured only if its units are still there"), Fort.KnowsFaction(Explorer, Rival, StrengthFact), bGuestStays);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationPriorityTest,
	"LivingWorldSim.Knowledge.Investigation.HungerComesFirstAndFreshReportsAreLeftAlone", InvestigationTestFlags)

bool FLivingWorldInvestigationPriorityTest::RunTest(const FString& Parameters)
{
	TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f);
	World->AddFood(0.f);
	TestTrue(TEXT("Scenario loads"), World->Load());
	TArray<FString> Days;
	TArray<int32> Looked;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		World->Tick();
		Days.Add(World->Started());
		if (World->Started() == TEXT("Investigate"))
		{
			Looked.Add(Day);
			if (const FKnowledgeReport* Report = World->Reading())
			{
				// Results take a night, so it may leave a day ahead, but no earlier.
				const float ConfidenceTomorrow = FMath::Pow(2.f, -(Day + 1 - Report->ObservedDay) / 4.f);
				TestTrue(TEXT("Only a report about to be too old is refreshed"), ConfidenceTomorrow < 0.65f);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Investigations on days %s"), *FString::JoinBy(Looked, TEXT(", "), [](int32 Day) { return FString::FromInt(Day); })));
	TestTrue(TEXT("Food first, while there is none"), Days[0] == TEXT("Gather") && Days[1] == TEXT("Gather"));
	TestEqual(TEXT("...then the rival"), Days[2], FString(TEXT("Investigate")));
	TestTrue(TEXT("Again from time to time"), Looked.Num() >= 3 && Looked.Num() <= 10);

	// Without the need for fresh reports, one is enough for good.
	TUniquePtr<FInvestigatingWorld> Once = MakeRivalry(120.f);
	Once->MoreNeeds = { Once->Knowing.Discover.Get() };
	Once->Knowing.Goal->RelevantNeeds = { Once->Knowing.Discover.Get() };
	TestTrue(TEXT("Scenario loads"), Once->Load());
	int32 Visits = 0;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Once->Tick();
		Visits += Once->Started().IsEmpty() ? 0 : 1;
	}
	TestEqual(TEXT("A first reading is wanted once"), Visits, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationSurpriseTest,
	"LivingWorldSim.Knowledge.Investigation.OnlyARealSurpriseCausesANewPlan", InvestigationTestFlags)

bool FLivingWorldInvestigationSurpriseTest::RunTest(const FString& Parameters)
{
	// Everything the plan could foresee: reports age and the only crew is away.
	auto Make = [](float FoodWanted)
	{
		TUniquePtr<FInvestigatingWorld> World = MakeRivalry(80.f);
		World->AddDefence(World->Scenario->FactionStarts[0], 70.f);
		World->Scenario->FactionStarts[0].StartingReports.Add(StrengthSeed(Rival, 80.f, 0));
		World->AddFood(0.f);
		World->Scenario->FactionStarts[0].StartingResources.Last().StartingAmount = FoodWanted;
		// Hopeless hunger, so that its large need hides everything else in the total.
		World->FoodNeed->NeedScoreScale = 1000.f;
		World->DecisionDays = 5;
		World->Subsystem->SetHorizonPlanCommitmentSettings(0.9f, true, 0.25f);
		World->Gather->DurationDays = 2;
		return World;
	};
	auto StepReason = [](FInvestigatingWorld& World) { World.Tick(); return World.ReplanReason(); };

	{
		TUniquePtr<FInvestigatingWorld> World = Make(1000.f);
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		for (int32 Day = 2; Day <= 5; ++Day)
		{
			TestEqual(*FString::Printf(TEXT("Aging and a busy crew are expected, day %d"), Day), StepReason(*World), FString());
		}
	}

	// The same, but one morning the rival turns out much stronger than believed, or a little.
	auto Tell = [&](float Amount)
	{
		TUniquePtr<FInvestigatingWorld> World = Make(1000.f);
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		World->TrueStrength() = Amount;
		Queue(World->Truth(), { TEXT("Camp"), TEXT("Fort") }, Rival);
		return StepReason(*World);
	};
	const FString Surprised = Tell(120.f);
	TestTrue(TEXT("One need changing a lot is noticed behind a larger one"), Surprised.StartsWith(TEXT("need Safety")));
	AddInfo(Surprised);
	TestEqual(TEXT("A small difference is not worth a new plan"), Tell(85.f), FString());

	// Exactly at the threshold, and just beyond it, read from the planner itself.
	auto AtThreshold = [&](float Beyond)
	{
		TUniquePtr<FInvestigatingWorld> World = Make(1000.f);
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		FHorizonPlanCommitment& Plan = const_cast<FHorizonPlanCommitment&>(*World->Subsystem->FindPlanCommitment(Explorer));
		for (FFactionNeedState& Need : Plan.Days[Plan.NextDayIndex].ExpectedNeeds)
		{
			Need.Value += Need.NeedId == TEXT("Safety") ? 25.f + Beyond : 0.f;
		}
		return StepReason(*World);
	};
	TestEqual(TEXT("Exactly the threshold is not above it"), AtThreshold(0.f), FString());
	TestTrue(TEXT("A little more is"), AtThreshold(0.5f).StartsWith(TEXT("need Safety")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationSharingTest,
	"LivingWorldSim.Knowledge.Investigation.ResultsAreSharedOnlyWithinPermission", InvestigationTestFlags)

bool FLivingWorldInvestigationSharingTest::RunTest(const FString& Parameters)
{
	// Friends share Camp with the explorers. The rival decides who may be told.
	auto Run = [this](EInformationControl Control, bool bAuthorized)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(TArray<FName>{ TEXT("Camp"), TEXT("Fort") });
		World->bAcquainted = true;
		World->Connect(TEXT("Camp"), TEXT("Fort"));
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get());
		World->AddFaction(TEXT("Friends"), TEXT("Camp"), false, World->Crew.Get());
		FScenarioFactionStart& Other = World->AddFaction(Rival, TEXT("Fort"), true);
		FInvestigatingWorld::Give(Other, World->Strength.Get(), 120.f);
		FWorld::Guard(Other, StrengthFact, Control);
		if (bAuthorized)
		{
			FMetricDisclosure Row;
			Row.FactId = StrengthFact;
			Row.AuthorizedRecipients = { TEXT("Friends") };
			Other.Disclosure = { Row };
		}
		TestTrue(TEXT("Scenario stages"), World->Start());
		Queue(World->State, { TEXT("Camp"), TEXT("Fort") }, Rival, 5);
		World->NextDay();
		TestTrue(TEXT("Measured on the first morning"), World->KnowsFaction(Explorer, Rival, StrengthFact));
		TestFalse(TEXT("...and told to nobody that day"), World->KnowsFaction(TEXT("Friends"), Rival, StrengthFact));
		World->NextDay();
		World->NextDay();
		return World->KnowsFaction(TEXT("Friends"), Rival, StrengthFact);
	};
	TestTrue(TEXT("A public amount is passed on"), Run(EInformationControl::Public, false));
	TestFalse(TEXT("A guarded one is not"), Run(EInformationControl::Restricted, false));
	TestTrue(TEXT("...except to those the rival allows"), Run(EInformationControl::Restricted, true));
	TestFalse(TEXT("The same for a secret"), Run(EInformationControl::Secret, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationAcquisitionTest,
	"LivingWorldSim.Knowledge.Investigation.SurveyAndInvestigationAreSeparateSteps", InvestigationTestFlags)

bool FLivingWorldInvestigationAcquisitionTest::RunTest(const FString& Parameters)
{
	// Home - Fort - Beyond. One need for places and factions together.
	FInvestigatingWorld World({ TEXT("Home"), TEXT("Fort"), TEXT("Beyond") });
	World.Connect(TEXT("Home"), TEXT("Fort"));
	World.Connect(TEXT("Fort"), TEXT("Beyond"));
	World.AddFaction(Explorer, TEXT("Home"), true, World.Crew.Get());
	FInvestigatingWorld::Give(World.AddFaction(Rival, TEXT("Fort"), true), World.Strength.Get(), 120.f);
	FCoverageTerm Factions;
	Factions.Mode = ECoverageMode::FirstReading;
	Factions.FactId = StrengthFact;
	World.bSurveys = true;
	World.Content.Need->KnowledgeTerms.Add(Factions);
	World.MoreNeeds.Reset();
	World.MoreResources.Reset();
	World.MoreGoals.Reset();
	World.Knowing.Investigate->LinkedGoal = World.Content.Goal.Get();
	TestTrue(TEXT("Scenario loads"), World.Load());

	TArray<FString> Trace;
	for (int32 Day = 1; Day <= 5; ++Day)
	{
		World.Tick();
		Trace.Add(FString::Printf(TEXT("%.0f/%.0f %s"), World.Amount(TEXT("KnownSites")), World.Amount(TEXT("ReachableSites")), *World.Started()));
	}
	AddInfo(FString::Join(Trace, TEXT("; ")));
	TestEqual(TEXT("Look at the fort, then its owner, then the place beyond"), FString::Join(Trace, TEXT(";")),
		FString(TEXT("1/2 Survey;2/4 Investigate;3/4 Survey;4/4 ;4/4 ")));

	// The other way round if the place beyond matters more. Neither blocks the other.
	const TArray<FName> Way = { TEXT("Home"), TEXT("Fort") };
	FKnowledgeJob Map;
	Map.SiteId = TEXT("Fort");
	FKnowledgeJob Owner = Map;
	Owner.SubjectId = Rival;
	Owner.FactId = StrengthFact;
	TestFalse(TEXT("Mapping a site is not investigating it"), Map.IsSameWork(Owner));
	FKnowledgeJob Elsewhere = Owner;
	Elsewhere.SiteId = TEXT("Beyond");
	TestTrue(TEXT("The same faction somewhere else is the same work"), Owner.IsSameWork(Elsewhere));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationChoiceTest,
	"LivingWorldSim.Knowledge.Investigation.TheMostUsefulSubjectIsChosen", InvestigationTestFlags)

bool FLivingWorldInvestigationChoiceTest::RunTest(const FString& Parameters)
{
	const FKnowledgeSettings Settings;
	FInvestigationContent Content(StrengthFact);
	UActionDefinition& Action = *Content.Investigate;
	const TArray<TObjectPtr<UActionDefinition>> Actions = { &Action };
	const TArray<TObjectPtr<UNeedDefinition>> Needs = { Content.Discover.Get(), Content.Refresh.Get() };

	// Camp - Near(1, Bears) and Camp - Mid(2, Ants) - End(3, Bears again). Island(Owls) has no way.
	TArray<FKnowledgeReport> Reports;
	auto Add = [&Reports](const FFactKey& Key, int32 Day)-> FKnowledgeReport&
	{
		FKnowledgeReport& Report = Reports.AddDefaulted_GetRef();
		Report.Key = Key;
		Report.OriginId = Explorer;
		Report.ObservedDay = Day;
		Report.Method = EObservationMethod::Local;
		return Report;
	};
	auto Exits = [&Add](FName SiteId, const TArray<TPair<FName, float>>& Ways)
	{
		FFactValue& Value = Add(SiteKey(SiteId, FKnowledgeModel::SiteExitsFactId), 0).Value;
		Value.Kind = EFactValue::Routes;
		for (const TPair<FName, float>& Way : Ways)
		{
			Value.Routes.AddDefaulted_GetRef().ToSiteId = Way.Key;
			Value.Routes.Last().Cost = Way.Value;
		}
	};
	auto Owner = [&Add](FName SiteId, FName FactionId)
	{
		FFactValue& Value = Add(SiteKey(SiteId, FKnowledgeModel::SiteOwnerFactId), 0).Value;
		Value.Kind = EFactValue::Entity;
		Value.Entity.Kind = TEXT("Faction");
		Value.Entity.Id = FactionId;
	};
	Exits(TEXT("Camp"), { { TEXT("Near"), 1.f }, { TEXT("Mid"), 2.f } });
	Exits(TEXT("Mid"), { { TEXT("End"), 1.f } });
	Owner(TEXT("Near"), TEXT("Bears"));
	Owner(TEXT("End"), TEXT("Bears"));
	Owner(TEXT("Mid"), TEXT("Ants"));
	Owner(TEXT("Island"), TEXT("Owls"));
	Owner(TEXT("Camp"), Explorer);

	FDiscoveryLedger Ledger;
	auto View = [&](TArray<FActiveFactionAction> Active = {})
	{
		FFactionInstanceState Self;
		Self.FactionId = Explorer;
		Self.ActiveActions = Active;
		FKnowledgeModel::MergeReports(Self.Knowledge, Settings, Reports);
		return FKnowledgeExploration::BuildView(Self, { Self.Curiosity }, { TEXT("Camp") }, &Ledger, Settings, 0, Needs, Actions, { &Action });
	};
	auto Choose = [&](TArray<FActiveFactionAction> Active = {}, const FProjectedKnowledge& Progress = {}, int32 Day = 0)
	{
		FKnowledgeJob Job;
		return FKnowledgeExploration::ChooseJob(View(Active), Progress, Day, Active, Actions, Action, Job)
			? Job.SubjectId.ToString() + TEXT("@") + Job.SiteId.ToString() : FString();
	};

	TestEqual(TEXT("Everybody with a known place in reach, nobody else"), View().Targets.Num(), 2);
	TestEqual(TEXT("Equally useful, so the nearest, at the nearest place"), Choose(), FString(TEXT("Bears@Near")));
	const FExplorationView Before = View();
	Algo::Reverse(Reports);
	TestEqual(TEXT("...whatever the order of reports"), Choose(), FString(TEXT("Bears@Near")));

	FActiveFactionAction Out;
	Out.ActionId = Action.ActionId;
	Out.RemainingDays = 1;
	Out.KnowledgeJob.SiteId = TEXT("End");
	Out.KnowledgeJob.SubjectId = TEXT("Bears");
	Out.KnowledgeJob.FactId = StrengthFact;
	TestEqual(TEXT("Not somebody who is being investigated already, wherever"), Choose({ Out }), FString(TEXT("Ants@Mid")));

	Action.KnowledgeEffect.MaxRouteCost = 0.5f;
	TestTrue(TEXT("Nobody within half a day"), Choose().IsEmpty() && View().Targets.IsEmpty());
	Action.KnowledgeEffect.MaxRouteCost = 0.f;
	Action.KnowledgeEffect.Access = EScoutAccess::Remote;
	TestEqual(TEXT("From afar the island is within reach too"), View().Targets.Num(), 3);
	Action.KnowledgeEffect.Access = EScoutAccess::Route;

	// Half the work is worth half a report, and finishing it is worth as much as starting.
	FDiscoveryEffortKey Key;
	Key.Fact = FactionKey(TEXT("Ants"), StrengthFact);
	Key.ControllerId = TEXT("Ants");
	Ledger.Entries.Add(Key).Effort = 2;
	const FReadingTarget Ants = View().Targets[0];
	TestTrue(TEXT("Work that did not suffice needs at least one more"), Ants.Spent == 2 && Ants.Required == 3);
	TestEqual(TEXT("The larger gain first"), Choose(), FString(TEXT("Bears@Near")));

	// Work on hidden units is in the same ledger and changes nothing.
	Key.Fact = SiteKey(TEXT("Mid"), FKnowledgeModel::SitePresenceFactId);
	Key.ControllerId = TEXT("Ghosts");
	auto Known = [&]()
	{
		double A = 0.0, B = 0.0;
		const FExplorationView Now = View();
		FKnowledgeExploration::GetCoverage(Now, Now.Needs[0], {}, 0, A, B);
		return FString::Printf(TEXT("%.6f/%.6f/%d"), A, B, Now.Targets.Num());
	};
	const FString Unaware = Known();
	Ledger.Entries.Add(Key).Effort = 3;
	TestEqual(TEXT("Work on hidden units does not show"), Known(), Unaware);
	Ledger.Entries.Reset();

	// A report: first reading done for good, freshness fading with its half-life of four days.
	FKnowledgeReport& Reading = Add(FactionKey(TEXT("Bears"), StrengthFact), 0);
	Reading.Method = EObservationMethod::Investigation;
	Reading.SourceReliability = 0.8f;
	Reading.Value.Number = 0.f;
	const FExplorationView Holding = View();
	auto Coverage = [&](int32 NeedIndex, const FProjectedKnowledge& Progress, int32 Day)
	{
		double A = 0.0, B = 0.0;
		FKnowledgeExploration::GetCoverage(Holding, Holding.Needs[NeedIndex], Progress, Day, A, B);
		return FString::Printf(TEXT("%.3f of %.0f"), A, B);
	};
	TestEqual(TEXT("Even a zero is a reading"), Coverage(0, {}, 0), FString(TEXT("1.000 of 2")));
	TestEqual(TEXT("Only what was read can be fresh"), Coverage(1, {}, 0), FString(TEXT("0.800 of 1")));
	TestEqual(TEXT("...and is half as fresh after four days"), Coverage(1, {}, 4), FString(TEXT("0.400 of 1")));
	FProjectedKnowledge Done;
	FKnowledgeJob Job;
	Job.SiteId = TEXT("Mid");
	Job.SubjectId = TEXT("Ants");
	Job.FactId = StrengthFact;
	FKnowledgeExploration::AddProgress(Holding, Action, Job, 2, Done);
	TestEqual(TEXT("An expected report is a reading"), Coverage(0, Done, 2), FString(TEXT("2.000 of 2")));
	TestEqual(TEXT("...and joins those that can be fresh"), Coverage(1, Done, 2), FString(TEXT("1.566 of 2")));
	TestEqual(TEXT("...fading from the day it arrives"), Coverage(1, Done, 6), FString(TEXT("0.783 of 2")));

	// Planned work stops being useful for a reason that can be read.
	FString Reason;
	Job.Route = { TEXT("Camp"), TEXT("Mid") };
	TestTrue(TEXT("Planned work is fine"), FKnowledgeExploration::IsJobUseful(Holding, {}, 0, {}, Actions, Action, Job, Reason));
	TestFalse(TEXT("Not twice"), FKnowledgeExploration::IsJobUseful(Holding, Done, 2, {}, Actions, Action, Job, Reason));
	TestTrue(TEXT("...and it says so"), Reason.Contains(TEXT("nothing left to learn")));
	Job.SiteId = TEXT("Near");
	Job.Route = { TEXT("Camp"), TEXT("Near") };
	TestFalse(TEXT("Not where the subject is not believed to be"), FKnowledgeExploration::IsJobUseful(Holding, {}, 0, {}, Actions, Action, Job, Reason));
	TestTrue(TEXT("...and it says so"), Reason.Contains(TEXT("no longer believed")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationRemoteTest,
	"LivingWorldSim.Knowledge.Investigation.LookingFromAfarNeedsAPlaceAndAPrice", InvestigationTestFlags)

bool FLivingWorldInvestigationRemoteTest::RunTest(const FString& Parameters)
{
	// Secret strength on an island too far for a crew: two looks from afar.
	FInvestigatingWorld World({ TEXT("Camp"), TEXT("Island") });
	World.Connect(TEXT("Camp"), TEXT("Island"), 50.f);
	World.Knowing.Investigate->KnowledgeEffect.MaxRouteCost = 3.f;
	FScenarioFactionStart& Self = World.AddFaction(Explorer, TEXT("Camp"), true, World.Crew.Get());
	Self.StartingReports = { OwnerSeed(TEXT("Island"), Rival) };
	FScenarioFactionStart& Other = World.AddFaction(Rival, TEXT("Island"), true);
	FInvestigatingWorld::Give(Other, World.Strength.Get(), 120.f);
	FWorld::Guard(Other, StrengthFact, EInformationControl::Secret);
	TestTrue(TEXT("Scenario loads"), World.Load());
	World.Tick();
	TestTrue(TEXT("There is no way for a crew"), World.Started().IsEmpty() && World.NeedValue(TEXT("Discovery")) == 0.f);

	World.Knowing.Investigate->KnowledgeEffect.Access = EScoutAccess::Remote;
	World.Knowing.Investigate->KnowledgeEffect.MaxRouteCost = 0.f;
	TestTrue(TEXT("Scenario loads"), World.Load());
	World.Tick();
	TestEqual(TEXT("From afar there is"), World.Started(), FString(TEXT("Investigate")));
	World.Tick();
	TestTrue(TEXT("One look is not enough"), World.Reading() == nullptr);
	World.Tick();
	TestTrue(TEXT("Two are"), World.Reading() && World.Reading()->Value.Number == 120.f);

	// A name alone is no place to look at.
	World.Scenario->FactionStarts[0].StartingReports = { StrengthSeed(Rival, 50.f, 20) };
	TestTrue(TEXT("Scenario loads"), World.Load());
	World.Tick();
	TestTrue(TEXT("It never searches by itself"), World.Started().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationExecutionTest,
	"LivingWorldSim.Knowledge.Investigation.NothingIsPaidForWorkThatFindsNothingNew", InvestigationTestFlags)

bool FLivingWorldInvestigationExecutionTest::RunTest(const FString& Parameters)
{
	TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f);
	World->RequireHands(*World->Knowing.Investigate, 1.f);
	TestTrue(TEXT("Scenario loads"), World->Load());
	FFactionInstanceState Faction = World->Live();
	FFactionActionPlan Plan;
	FPlannedFactionAction& Planned = Plan.Actions.AddDefaulted_GetRef();
	Planned.ActionId = TEXT("Investigate");
	Planned.KnowledgeJob.SiteId = TEXT("Fort");
	Planned.KnowledgeJob.Route = { TEXT("Camp"), TEXT("Fort") };
	World->Subsystem->ExecuteActionPlan(Faction, Plan);
	TestTrue(TEXT("The job has to fit the action"), Faction.ActiveActions.IsEmpty());
	Plan.Actions[0].KnowledgeJob.SubjectId = Rival;
	Plan.Actions[0].KnowledgeJob.FactId = StrengthFact;
	const FPlannedFactionAction Twice = Plan.Actions[0];
	Plan.Actions.Add(Twice);
	World->Subsystem->ExecuteActionPlan(Faction, Plan);
	TestEqual(TEXT("One subject, one investigation at a time"), Faction.ActiveActions.Num(), 1);
	TestEqual(TEXT("...which keeps its subject"), Faction.ActiveActions[0].KnowledgeJob.SubjectId, FName(Rival));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationValidationTest,
	"LivingWorldSim.Knowledge.Investigation.InvalidSetupIsRejected", InvestigationTestFlags)

bool FLivingWorldInvestigationValidationTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Label;
		TFunction<void(FInvestigatingWorld&)> Break;
	};
	auto Effect = [](FInvestigatingWorld& W) -> FKnowledgeEffect& { return W.Knowing.Investigate->KnowledgeEffect; };
	const FCase Cases[] = {
		{ TEXT("nothing to measure"), [Effect](FInvestigatingWorld& W) { Effect(W).FactId = NAME_None; } },
		{ TEXT("amount that does not exist"), [Effect](FInvestigatingWorld& W) { Effect(W).FactId = TEXT("Metric.Nonsense"); } },
		{ TEXT("fact that is no amount"), [Effect](FInvestigatingWorld& W) { Effect(W).FactId = FKnowledgeModel::FactionTagsFactId; } },
		{ TEXT("survey that measures"), [](FInvestigatingWorld& W) { W.Content.Survey->KnowledgeEffect.FactId = StrengthFact; } },
		{ TEXT("survey from afar"), [](FInvestigatingWorld& W) { W.Content.Survey->KnowledgeEffect.Access = EScoutAccess::Remote; } },
		{ TEXT("reach of a look from afar"), [Effect](FInvestigatingWorld& W) { Effect(W).Access = EScoutAccess::Remote; Effect(W).MaxRouteCost = 3.f; } },
		{ TEXT("free look from afar"), [Effect](FInvestigatingWorld& W) { Effect(W).Access = EScoutAccess::Remote; W.Knowing.Investigate->UnitStatRequirements.Reset(); } },
		{ TEXT("instant investigation"), [](FInvestigatingWorld& W) { W.Knowing.Investigate->DurationDays = 0; } },
		{ TEXT("need without an amount"), [](FInvestigatingWorld& W) { W.Knowing.Discover->KnowledgeTerms[0].FactId = NAME_None; } },
		{ TEXT("need nobody can serve"), [](FInvestigatingWorld& W) { W.Knowing.Refresh->KnowledgeTerms[0].FactId = TEXT("Metric.Food"); } },
		{ TEXT("site term with an amount"), [](FInvestigatingWorld& W) { W.Content.Need->KnowledgeTerms[0].FactId = StrengthFact; } },
		{ TEXT("repeated term"), [](FInvestigatingWorld& W) { const FCoverageTerm Term = W.Knowing.Discover->KnowledgeTerms[0]; W.Knowing.Discover->KnowledgeTerms.Add(Term); } },
	};
	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	for (const FCase& Case : Cases)
	{
		TUniquePtr<FInvestigatingWorld> World = MakeRivalry(120.f);
		World->bSurveys = true;
		World->AddFood(4.f);
		TestTrue(*FString::Printf(TEXT("Loads before the mistake: %s"), Case.Label), World->Load());
		Case.Break(*World);
		TestFalse(*FString::Printf(TEXT("Rejected: %s"), Case.Label), World->Load());
		World->Scenario->bEnableKnowledge = false;
		TestTrue(*FString::Printf(TEXT("Ignored when knowledge is off: %s"), Case.Label), World->Load());
		TestFalse(TEXT("...with no trace of it"), World->Live().Actions.ContainsByPredicate(
			[](const FFactionActionState& Action) { return Action.ActionId == TEXT("Investigate"); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldInvestigationThirtyDaysTest,
	"LivingWorldSim.Knowledge.Investigation.FiveRegionThirtyDaysInAnyOrder", InvestigationTestFlags)

bool FLivingWorldInvestigationThirtyDaysTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Original;
	if (!TestTrue(TEXT("Phase 3B content loads"), Original.Load()))
	{
		return false;
	}
	const FName MetricId = FKnowledgeModel::MakeMetricFactId(Original.EvaluationRules[0]->MetricDefinition->ResourceId);

	// Surveys as in the exploration test, with and without investigations that take
	// the same people. The difference in time is what this step costs.
	const FExplorationContent Mapping;
	const FInvestigationContent Knowing(MetricId);
	for (UActionDefinition* Action : { Mapping.Survey.Get(), Knowing.Investigate.Get() })
	{
		Action->UnitStatRequirements = Original.Actions[0]->UnitStatRequirements;
		Action->RequiredUnitTags = Original.Actions[0]->RequiredUnitTags;
		Action->ResourceReservations = Original.Actions[0]->ResourceReservations;
	}
	FLegacyArrays Exploring = Original;
	Exploring.Resources.Append({ Mapping.Known.Get(), Mapping.Reachable.Get() });
	Exploring.Needs.Add(Mapping.Need.Get());
	Exploring.Goals.Add(Mapping.Goal.Get());
	Exploring.Actions.Add(Mapping.Survey.Get());
	FLegacyArrays Investigating = Exploring;
	Investigating.Resources.Append({ Knowing.Read.Get(), Knowing.Readable.Get(), Knowing.Fresh.Get(), Knowing.Refreshable.Get() });
	Investigating.Needs.Append({ Knowing.Discover.Get(), Knowing.Refresh.Get() });
	Investigating.Goals.Add(Knowing.Goal.Get());
	Investigating.Actions.Add(Knowing.Investigate.Get());

	auto Copy = [](const UScenarioDefinition* Source)
	{
		TStrongObjectPtr<UScenarioDefinition> Result(DuplicateObject<UScenarioDefinition>(Source, GetTransientPackage()));
		Result->SetFlags(RF_Transient);
		return Result;
	};
	const TStrongObjectPtr<UScenarioDefinition> Aware = Copy(Original.Scenario);
	Aware->bEnableKnowledge = true;
	Aware->Knowledge.ContactCost = 6.f;
	FWorld::Hide(Aware->FactionStarts[0], EInformationControl::Secret);
	FWorld::Guard(Aware->FactionStarts[1], MetricId, EInformationControl::Secret);
	Aware->FactionStarts.Last().Curiosity = 1.f;

	FLegacyArrays Reordered = Investigating;
	Algo::Reverse(Reordered.Resources);
	Algo::Reverse(Reordered.Needs);
	Algo::Reverse(Reordered.Goals);
	Algo::Reverse(Reordered.Actions);
	Algo::Reverse(Reordered.Units);
	Algo::Reverse(Reordered.Stats);
	const TStrongObjectPtr<UScenarioDefinition> Shuffled = Copy(Aware.Get());
	const TStrongObjectPtr<UWorldGeographyDefinition> ShuffledMap(
		DuplicateObject<UWorldGeographyDefinition>(Aware->AuthoredGeography, GetTransientPackage()));
	ShuffledMap->SetFlags(RF_Transient);
	Algo::Reverse(ShuffledMap->Geography.SiteConnections);
	Shuffled->AuthoredGeography = ShuffledMap.Get();
	Algo::Reverse(Shuffled->FactionStarts);

	auto Start = [](const FLegacyArrays& Arrays, const UScenarioDefinition* Scenario)
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Arrays.Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		Subsystem->LoadScenarioDefinition(Scenario);
		return Subsystem;
	};
	auto Describe = [](const ULivingWorldSimSubsystem& Subsystem)
	{
		FLivingWorldSimulationState State = Subsystem.GetSimulationState();
		TArray<FString> Parts;
		for (FFactionInstanceState& Faction : State.Factions)
		{
			if (const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(Faction.FactionId))
			{
				Parts.Add(FString::Printf(TEXT("%s %.4f %s"), *Faction.FactionId.ToString(), Plan->PlanScore, *Plan->LastReplanReason));
			}
		}
		for (const FPendingObservation& Pending : State.Knowledge.PendingObservations)
		{
			Parts.Add(Pending.ObserverId.ToString() + TEXT(">") + Pending.Job.SiteId.ToString() + TEXT(">") + Pending.Job.SubjectId.ToString());
		}
		Parts.Sort();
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
		return OrderInsensitiveFingerprint(State) + TEXT("|") + FString::Join(Parts, TEXT(","));
	};

	const TStrongObjectPtr<ULivingWorldSimSubsystem> Off = Start(Original, Original.Scenario);
	const TStrongObjectPtr<ULivingWorldSimSubsystem> OffWithAll = Start(Investigating, Original.Scenario);
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Surveying = Start(Exploring, Aware.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Forward = Start(Investigating, Aware.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Backward = Start(Reordered, Shuffled.Get());

	auto Tick = [](ULivingWorldSimSubsystem& Subsystem, double& Seconds)
	{
		const double Began = FPlatformTime::Seconds();
		Subsystem.RunDailySimulationTick();
		Seconds += FPlatformTime::Seconds() - Began;
	};
	auto TimePlanning = [](ULivingWorldSimSubsystem& Subsystem, double& Seconds)
	{
		const TArray<FFactionInstanceState> Factions = Subsystem.GetSimulationState().Factions;
		const double Began = FPlatformTime::Seconds();
		for (const FFactionInstanceState& Faction : Factions)
		{
			Subsystem.GenerateHorizonActionPlan(Faction);
		}
		Seconds += FPlatformTime::Seconds() - Began;
	};
	using FExpectations = TMap<FName, TArray<FFactionNeedState>>;
	auto Expect = [](const ULivingWorldSimSubsystem& Subsystem)
	{
		FExpectations Expected;
		for (const FFactionInstanceState& Faction : Subsystem.GetSimulationState().Factions)
		{
			const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(Faction.FactionId);
			if (Plan && Plan->Days.IsValidIndex(Plan->NextDayIndex))
			{
				Expected.Add(Faction.FactionId, Plan->Days[Plan->NextDayIndex].ExpectedNeeds);
			}
		}
		return Expected;
	};
	// The need that differs most from the plan's forecast, to say what the drift is about.
	auto FindDrifter = [](const FFactionInstanceState& Faction, const FExpectations& Expected)
	{
		FString Result(TEXT("?"));
		float Largest = 0.f;
		for (const FFactionNeedState& Then : Expected.FindRef(Faction.FactionId))
		{
			const FFactionNeedState* Now = Faction.Needs.FindByPredicate(
				[&Then](const FFactionNeedState& Need) { return Need.NeedId == Then.NeedId; });
			if (Now && FMath::Abs(Now->Value - Then.Value) > Largest)
			{
				Largest = FMath::Abs(Now->Value - Then.Value);
				Result = Then.NeedId.ToString();
			}
		}
		return Result;
	};
	auto CountReplans = [&FindDrifter](
		const ULivingWorldSimSubsystem& Subsystem, const FExpectations& Expected, TMap<FString, int32>& Counts)
	{
		for (const FFactionInstanceState& Faction : Subsystem.GetSimulationState().Factions)
		{
			const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(Faction.FactionId);
			if (Plan && !Plan->bLastCallFollowedCommitment)
			{
				const FString& Reason = Plan->LastReplanReason;
				++Counts.FindOrAdd(
					Reason.StartsWith(TEXT("needs drifted")) ? TEXT("total drift, mostly ") + FindDrifter(Faction, Expected) :
					Reason.StartsWith(TEXT("need ")) ? Reason.Left(Reason.Find(TEXT(" is "))) :
					Reason.StartsWith(TEXT("committed action")) ? FString(TEXT("action impossible or pointless")) : Reason);
			}
		}
	};
	auto DescribeReplans = [](TMap<FString, int32> Counts)
	{
		Counts.KeySort([](const FString& A, const FString& B) { return A < B; });
		int32 Total = 0;
		FString Text;
		for (const TPair<FString, int32>& Entry : Counts)
		{
			Total += Entry.Value;
			Text += FString::Printf(TEXT(", %s %d"), *Entry.Key, Entry.Value);
		}
		return FString::Printf(TEXT("%d%s"), Total, *Text);
	};

	double SurveyingSeconds = 0.0, ForwardSeconds = 0.0, SurveyingPlanning = 0.0, ForwardPlanning = 0.0;
	TMap<FString, int32> SurveyingReplans, ForwardReplans;
	int32 Investigations = 0;
	int32 Measured = 0;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Off->RunDailySimulationTick();
		OffWithAll->RunDailySimulationTick();
		const FExpectations SurveyingExpected = Expect(*Surveying);
		const FExpectations ForwardExpected = Expect(*Forward);
		Tick(*Surveying, SurveyingSeconds);
		Tick(*Forward, ForwardSeconds);
		Backward->RunDailySimulationTick();
		TimePlanning(*Surveying, SurveyingPlanning);
		TimePlanning(*Forward, ForwardPlanning);
		CountReplans(*Surveying, SurveyingExpected, SurveyingReplans);
		CountReplans(*Forward, ForwardExpected, ForwardReplans);
		for (const FPendingObservation& Pending : Forward->GetSimulationState().Knowledge.PendingObservations)
		{
			Investigations += Pending.Job.SeeksSomebody() ? 1 : 0;
		}
		for (const FFactionInstanceState& Faction : Forward->GetSimulationState().Factions)
		{
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
			{
				if (Claim.Key.FactId == MetricId && Claim.Value.Method == EObservationMethod::Investigation &&
					Claim.Value.Hops == 0 && Claim.Value.ObservedDay == Day)
				{
					++Measured;
				}
			}
		}

		// Unused resources and goals without needs are the only trace.
		FLivingWorldSimulationState Unused = OffWithAll->GetSimulationState();
		for (FFactionInstanceState& Faction : Unused.Factions)
		{
			Faction.Resources.RemoveAll([&Original](const FResourceState& Resource)
			{
				return !Original.Resources.ContainsByPredicate([&Resource](const UResourceDefinition* Known)
				{
					return Known && Known->ResourceId == Resource.ResourceId;
				});
			});
			Faction.Goals.RemoveAll([&](const FFactionGoalState& Goal)
			{
				return Goal.GoalId == Mapping.Goal->GoalId || Goal.GoalId == Knowing.Goal->GoalId;
			});
		}
		if (
			!TestEqual(*FString::Printf(TEXT("Order does not matter, day %d"), Day), Describe(*Backward), Describe(*Forward)) ||
			!TestEqual(*FString::Printf(TEXT("With knowledge off nothing changes, day %d"), Day),
				OrderInsensitiveFingerprint(Unused), OrderInsensitiveFingerprint(Off->GetSimulationState()))
		)
		{
			return false;
		}
	}
	TestTrue(TEXT("Somebody was measured"), Measured > 0);
	const double Days = 30.0;
	AddInfo(FString::Printf(
		TEXT("30 days, knowledge on. Average day: %.3f ms with surveys, %.3f ms with investigations too. Planning all factions from scratch: %.3f and %.3f ms."),
		SurveyingSeconds * 1000.0 / Days, ForwardSeconds * 1000.0 / Days, SurveyingPlanning * 1000.0 / Days, ForwardPlanning * 1000.0 / Days));
	AddInfo(FString::Printf(TEXT("New plans in 120 faction days. With surveys: %s. With investigations too: %s."),
		*DescribeReplans(SurveyingReplans), *DescribeReplans(ForwardReplans)));
	AddInfo(FString::Printf(TEXT("Investigations: %d finished, %d new measurements."), Investigations, Measured));
	return true;
}

} // namespace LivingWorldKnowledgeInvestigationTests

#endif
