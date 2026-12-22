#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Simulation/HorizonPlanner.h"
#include "Simulation/KnowledgeExploration.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldKnowledgeTestWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

#include <limits>

// Going to look at places: what a survey reports, when a faction wants one, and
// what planning it must not know.

namespace LivingWorldKnowledgeExplorationTests
{
	constexpr EAutomationTestFlags ExplorationTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeTestWorld;
	using LivingWorldPhase3BContent::FLegacyArrays;
	using LivingWorldPhase3BContent::OrderInsensitiveFingerprint;

	const TCHAR* const Explorer = TEXT("Explorers");

	/** A need for surveyed sites, with a goal and a survey that serve it. */
	struct FExplorationContent
	{
		TStrongObjectPtr<UResourceDefinition> Known{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Reachable{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Need{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Goal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Survey{ NewDefinition<UActionDefinition>() };

		FExplorationContent()
		{
			Known->ResourceId = TEXT("KnownSites");
			Reachable->ResourceId = TEXT("ReachableSites");

			Need->NeedId = TEXT("Exploration");
			Need->TrackedResource = Known.Get();
			Need->BaselineResource = Reachable.Get();
			Need->DesiredCoverageRatio = 1.f;
			Need->NeedScoreScale = 20.f;
			Need->MaxSurplusValue = 0.f;
			Need->DeficitExposureWeight = 0.25f;
			Need->CuriosityWeight = 1.f;
			Need->KnowledgeTerms.AddDefaulted();

			Goal->GoalId = TEXT("Explore");
			Goal->RelevantNeeds.Add(Need.Get());

			Survey->ActionId = TEXT("Survey");
			Survey->LinkedGoal = Goal.Get();
			Survey->MinimumPlanScore = 0.f;
			Survey->KnowledgeEffect.Mode = EKnowledgeMode::Survey;
		}
	};

	/** The small test world with whole days, a crew that can survey, and a rival use for it. */
	struct FExploringWorld : FWorld
	{
		FExplorationContent Content;
		TStrongObjectPtr<UStatDefinition> Hands{ NewDefinition<UStatDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Food{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> FoodWanted{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> FoodNeed{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> FoodGoal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Gather{ NewDefinition<UActionDefinition>() };
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem{ NewDefinition<ULivingWorldSimSubsystem>() };
		bool bFood = false;
		int32 DecisionDays = 1;

		explicit FExploringWorld(const TArray<FName>& SiteIds) : FWorld(SiteIds)
		{
			Hands->StatId = TEXT("Hands");
			Stats.Add(Hands.Get());
			FStatValue OneHand;
			OneHand.Stat = Hands.Get();
			OneHand.Value = 1.f;
			Crew->UnitStats = { OneHand };
			SetScoutSight(1.f);
			Scout->UnitStats.Add(OneHand);

			// Three units, all needed: one crew, one job at a time.
			RequireHands(*Content.Survey, 3.f);

			Food->ResourceId = TEXT("Food");
			FoodWanted->ResourceId = TEXT("FoodWanted");
			FoodNeed->NeedId = TEXT("Supply");
			FoodNeed->TrackedResource = Food.Get();
			FoodNeed->BaselineResource = FoodWanted.Get();
			FoodNeed->DesiredCoverageRatio = 1.f;
			FoodNeed->NeedScoreScale = 100.f;
			FoodNeed->MaxSurplusValue = 0.f;
			FoodNeed->DeficitExposureWeight = 0.f;
			FoodGoal->GoalId = TEXT("Supply");
			FoodGoal->RelevantNeeds.Add(FoodNeed.Get());
			Gather->ActionId = TEXT("Gather");
			Gather->LinkedGoal = FoodGoal.Get();
			Gather->MinimumPlanScore = 0.f;
			FResourceAmount Output;
			Output.Resource = Food.Get();
			Output.Amount = 2.f;
			Gather->ResourceOutputs.Add(Output);
			RequireHands(*Gather, 3.f);

			Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		}

		void RequireHands(UActionDefinition& Action, float Amount) const
		{
			FUnitStatRequirement Requirement;
			Requirement.RequiredStat = Hands.Get();
			Requirement.RequiredAmount = Amount;
			Action.UnitStatRequirements = { Requirement };
		}

		/** Gives everybody a food need with this much of the four wanted. */
		void AddFood(float Amount)
		{
			bFood = true;
			for (FScenarioFactionStart& Start : Scenario->FactionStarts)
			{
				FScenarioFactionResourceStart Entry;
				Entry.ResourceDefinition = Food.Get();
				Entry.StartingAmount = Amount;
				Start.StartingResources.Add(Entry);
				Entry.ResourceDefinition = FoodWanted.Get();
				Entry.StartingAmount = 4.f;
				Start.StartingResources.Add(Entry);
			}
		}

		bool Load() const
		{
			TArray<UResourceDefinition*> AllResources = { Strength.Get(), Content.Known.Get(), Content.Reachable.Get() };
			TArray<UNeedDefinition*> AllNeeds = { Content.Need.Get() };
			TArray<UGoalDefinition*> AllGoals = { Content.Goal.Get() };
			TArray<UActionDefinition*> AllActions = { Content.Survey.Get() };
			if (bFood)
			{
				AllResources.Append({ Food.Get(), FoodWanted.Get() });
				AllNeeds.Add(FoodNeed.Get());
				AllGoals.Add(FoodGoal.Get());
				AllActions.Add(Gather.Get());
			}
			Subsystem->SetSimulationDefinitions(AllResources, AllNeeds, AllGoals, AllActions,
				{ Crew.Get(), Scout.Get() }, { Sight.Get(), Hands.Get() }, {}, nullptr, {}, DecisionDays);
			// The search limits a scenario runs with unless somebody changes them.
			Subsystem->SetHorizonPlannerSettings(DecisionDays, 1024, 4, 3);
			return Subsystem->LoadScenarioDefinition(Scenario.Get());
		}

		void Tick() const
		{
			Subsystem->RunDailySimulationTick();
		}

		const FFactionInstanceState& Live(FName FactionId = Explorer) const
		{
			return *Subsystem->GetSimulationState().Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
		}

		bool Knows(FName SiteId, FName FactId) const
		{
			return Live().Knowledge.Claims.Contains(SiteKey(SiteId, FactId));
		}

		/** Sites whose ways out and owner are both known. */
		int32 CountSurveyed() const
		{
			int32 Count = 0;
			for (const FSiteState& Site : Subsystem->GetSimulationState().Sites)
			{
				Count += Knows(Site.SiteId, FKnowledgeModel::SiteExitsFactId) &&
					Knows(Site.SiteId, FKnowledgeModel::SiteOwnerFactId) ? 1 : 0;
			}
			return Count;
		}

		/** Sites of the surveys that finished today, comma-separated. */
		FString Finished(FName FactionId = Explorer) const
		{
			TArray<FString> Names;
			for (const FPendingObservation& Pending : Subsystem->GetSimulationState().Knowledge.PendingObservations)
			{
				if (Pending.ObserverId == FactionId)
				{
					Names.Add(Pending.Job.SiteId.ToString());
				}
			}
			Names.Sort();
			return FString::Join(Names, TEXT(","));
		}

		float NeedValue(FName NeedId = TEXT("Exploration")) const
		{
			const FFactionNeedState* Found = Live().Needs.FindByPredicate(
				[NeedId](const FFactionNeedState& Candidate) { return Candidate.NeedId == NeedId; });
			return Found ? Found->Value : -1.f;
		}

		/** Everything the faction believes, wants, does and plans. Not the hidden effort. */
		FString DescribeMind(FName FactionId = Explorer) const
		{
			FFactionInstanceState Mind = Live(FactionId);
			FString Jobs;
			for (FActiveFactionAction& Active : Mind.ActiveActions)
			{
				Active.ActionInstanceId.Invalidate();
				Jobs += TEXT("|") + Active.KnowledgeJob.SiteId.ToString();
			}
			if (const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(FactionId))
			{
				Jobs += FString::Printf(TEXT("|%.6f|%d|%s"), Plan->PlanScore, Plan->NextDayIndex, *Plan->LastReplanReason);
				for (const FHorizonPlanCommitmentDay& Day : Plan->Days)
				{
					for (int32 Index = 0; Index < Day.ActionIds.Num(); ++Index)
					{
						Jobs += FString::Printf(TEXT("|%s>%s=%.6f"), *Day.ActionIds[Index].ToString(),
							*Day.KnowledgeJobs[Index].SiteId.ToString(), Day.ActionScores[Index]);
					}
				}
			}
			return FLivingWorldPlannerTestFixture::FingerprintFaction(Mind) + Jobs + TEXT("|") + Finished(FactionId);
		}
	};

	TArray<FName> MakeChain(int32 Count)
	{
		TArray<FName> Sites;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Sites.Add(*FString::Printf(TEXT("Stop%d"), Index));
		}
		return Sites;
	}

	void ConnectChain(const FWorld& World, const TArray<FName>& Sites)
	{
		for (int32 Index = 1; Index < Sites.Num(); ++Index)
		{
			World.Connect(Sites[Index - 1], Sites[Index]);
		}
	}

	/** Queues finished work, as completing a survey yesterday would have. */
	void Queue(FWorld& World, FName ObserverId, const TArray<FName>& Route, float MaxRouteCost = 0.f, int32 Effort = 1)
	{
		FPendingObservation& Pending = World.State.Knowledge.PendingObservations.AddDefaulted_GetRef();
		Pending.ObserverId = ObserverId;
		Pending.ActionId = TEXT("Survey");
		Pending.DueDay = World.State.SimulatedDayCount + 1;
		Pending.Effect.Mode = EKnowledgeMode::Survey;
		Pending.Effect.MaxRouteCost = MaxRouteCost;
		Pending.Effect.DiscoveryEffort = Effort;
		Pending.Job.SiteId = Route.Last();
		Pending.Job.Route = Route;
	}

	FKnownRoute Way(FName To, float Cost = 1.f)
	{
		FKnownRoute Route;
		Route.ToSiteId = To;
		Route.Cost = Cost;
		return Route;
	}

	FKnowledgeSeed ExitsSeed(FName SiteId, const TArray<FKnownRoute>& Routes, int32 AgeDays)
	{
		FKnowledgeSeed Seed;
		Seed.Key = SiteKey(SiteId, FKnowledgeModel::SiteExitsFactId);
		Seed.Value.Kind = EFactValue::Routes;
		Seed.Value.Routes = Routes;
		Seed.AgeDays = AgeDays;
		return Seed;
	}
}

// Test bodies live inside the helper namespace so unity builds cannot mix up
// same-named helpers from other test files.
namespace LivingWorldKnowledgeExplorationTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationReportTest,
	"LivingWorldSim.Knowledge.Exploration.ASurveyReportsWhatALookAroundShows", ExplorationTestFlags)

bool FLivingWorldExplorationReportTest::RunTest(const FString& Parameters)
{
	// Camp - Glade - Far, and Camp - Village. The nomads at Glade own nothing.
	auto Look = [this](const TCHAR* Target, TOptional<EInformationControl> Hiding, bool bNomads, int32 Effort,
		TFunctionRef<void(FWorld&)> Check)
	{
		FWorld World({ TEXT("Camp"), TEXT("Glade"), TEXT("Far"), TEXT("Village") });
		World.Connect(TEXT("Camp"), TEXT("Glade"));
		World.Connect(TEXT("Glade"), TEXT("Far"));
		World.Connect(TEXT("Camp"), TEXT("Village"));
		World.AddFaction(Explorer, TEXT("Camp"), true, World.Crew.Get());
		World.AddFaction(TEXT("Settlers"), TEXT("Village"), true);
		FScenarioFactionStart& Nomads = World.AddFaction(
			TEXT("Nomads"), TEXT("Glade"), false, bNomads ? World.Crew.Get() : nullptr);
		if (Hiding)
		{
			FWorld::Hide(Nomads, *Hiding);
		}
		if (TestTrue(TEXT("Scenario stages"), World.Start()))
		{
			TestEqual(TEXT("Before, only the way there is known"), World.Exits(Explorer, Target), FString(TEXT("?")));
			for (int32 Day = 0; Day < 6; ++Day)
			{
				Queue(World, Explorer, { TEXT("Camp"), Target }, 0.f, Effort);
				World.NextDay();
			}
			Check(World);
		}
	};

	Look(TEXT("Village"), {}, true, 1, [this](FWorld& World)
	{
		const FKnowledgeReport* Owner = World.Find(Explorer, SiteKey(TEXT("Village"), FKnowledgeModel::SiteOwnerFactId));
		TestTrue(TEXT("The owner is identified"), Owner && Owner->Value.Entity.Id == TEXT("Settlers"));
		TestTrue(TEXT("...by a survey"), Owner && Owner->Method == EObservationMethod::Survey);
		TestTrue(TEXT("...and so known to exist"), World.KnowsFaction(Explorer, TEXT("Settlers")));
		TestTrue(TEXT("Finished surveys are cleared"), World.State.Knowledge.PendingObservations.IsEmpty());
	});

	FString WithNomads;
	FString NobodyThere;
	Look(TEXT("Glade"), {}, true, 1, [&](FWorld& World)
	{
		WithNomads = World.ReadBook(Explorer);
		TestEqual(TEXT("The ways out are known"), World.Exits(Explorer, TEXT("Glade")), FString(TEXT("Camp,Far")));
		TestTrue(TEXT("...so a new site is known to exist"),
			World.KnowsSite(Explorer, TEXT("Far"), FKnowledgeModel::SiteExistsFactId));
		const FKnowledgeReport* Owner = World.Find(Explorer, SiteKey(TEXT("Glade"), FKnowledgeModel::SiteOwnerFactId));
		TestTrue(TEXT("Nobody owns the place"), Owner && Owner->Value.Entity.Id.IsNone());
		const FKnowledgeReport* Presence = World.Find(Explorer, SiteKey(TEXT("Glade"), FKnowledgeModel::SitePresenceFactId));
		TestTrue(TEXT("...but somebody is there"), Presence && Presence->Value.bValue);
		TestFalse(TEXT("...and who it is stays unknown"), World.KnowsFaction(Explorer, TEXT("Nomads")));
		TestEqual(TEXT("...with no sighting"), World.SightedAt(Explorer, TEXT("Nomads")), FName(NAME_None));
	});
	Look(TEXT("Glade"), {}, false, 1, [&](FWorld& World)
	{
		NobodyThere = World.ReadBook(Explorer);
		TestFalse(TEXT("Nobody there, nothing reported"),
			World.KnowsSite(Explorer, TEXT("Glade"), FKnowledgeModel::SitePresenceFactId));
	});
	TestNotEqual(TEXT("Units in the open make a difference"), WithNomads, NobodyThere);

	// Six surveys with ten times the effort still find nobody who hides, and the
	// book reads exactly like that of an empty place.
	for (const EInformationControl Hiding : { EInformationControl::Restricted, EInformationControl::Secret })
	{
		Look(TEXT("Glade"), Hiding, true, 10, [&](FWorld& World)
		{
			TestEqual(TEXT("Hidden units leave no hint"), World.ReadBook(Explorer), NobodyThere);
			for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry :
				World.State.Knowledge.EffortByObserver.FindChecked(Explorer).Entries)
			{
				TestFalse(TEXT("...not even in the unfinished work"), Entry.Key.ControllerId == TEXT("Nomads"));
			}
		});
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationStaleMapTest,
	"LivingWorldSim.Knowledge.Exploration.AStaleMapIsCorrected", ExplorationTestFlags)

bool FLivingWorldExplorationStaleMapTest::RunTest(const FString& Parameters)
{
	auto Make = [](TArray<FKnownRoute> Told, float RealCost)
	{
		TUniquePtr<FWorld> World = MakeUnique<FWorld>(
			TArray<FName>{ TEXT("Camp"), TEXT("Pass"), TEXT("Old"), TEXT("New") });
		World->Connect(TEXT("Camp"), TEXT("Pass"));
		World->Connect(TEXT("Pass"), TEXT("New"), RealCost);
		World->Connect(TEXT("New"), TEXT("Old"));
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get())
			.StartingReports.Add(ExitsSeed(TEXT("Pass"), Told, 10));
		return World;
	};

	{
		TUniquePtr<FWorld> World = Make({ Way(TEXT("Old")) }, 1.f);
		TestTrue(TEXT("Scenario stages"), World->Start());
		TestEqual(TEXT("The old map is believed"), World->Exits(Explorer, TEXT("Pass")), FString(TEXT("Old")));
		Queue(*World, Explorer, { TEXT("Camp"), TEXT("Pass") });
		World->NextDay();
		TestEqual(TEXT("A survey corrects it"), World->Exits(Explorer, TEXT("Pass")), FString(TEXT("Camp,New")));
	}
	{
		TUniquePtr<FWorld> World = Make({ Way(TEXT("Old")) }, 1.f);
		TestTrue(TEXT("Scenario stages"), World->Start());
		Queue(*World, Explorer, { TEXT("Camp"), TEXT("Pass"), TEXT("Old") });
		World->NextDay();
		TestEqual(TEXT("A missing way is corrected where it should begin"),
			World->Exits(Explorer, TEXT("Pass")), FString(TEXT("Camp,New")));
		TestEqual(TEXT("...and the target stays unknown"), World->Exits(Explorer, TEXT("Old")), FString(TEXT("?")));
		TestFalse(TEXT("...with its owner"), World->KnowsSite(Explorer, TEXT("Old"), FKnowledgeModel::SiteOwnerFactId));
	}
	{
		// Believed 1 + 1, really 1 + 5.
		TUniquePtr<FWorld> World = Make({ Way(TEXT("New")) }, 5.f);
		TestTrue(TEXT("Scenario stages"), World->Start());
		Queue(*World, Explorer, { TEXT("Camp"), TEXT("Pass"), TEXT("New") }, 3.f);
		World->NextDay();
		const FKnowledgeReport* Exits = World->Find(Explorer, SiteKey(TEXT("Pass"), FKnowledgeModel::SiteExitsFactId));
		TestTrue(TEXT("A way that is too long is corrected"),
			Exits && Exits->Value.Routes.Num() == 2 && Exits->Value.Routes[1].Cost == 5.f);
		TestEqual(TEXT("...without seeing the target"), World->Exits(Explorer, TEXT("New")), FString(TEXT("?")));
	}
	{
		TUniquePtr<FWorld> World = Make({ Way(TEXT("New")) }, 1.f);
		TestTrue(TEXT("Scenario stages"), World->Start());
		Queue(*World, Explorer, { TEXT("Pass"), TEXT("New") });
		World->NextDay();
		TestEqual(TEXT("With nobody where it set out, nothing is learned"),
			World->Exits(Explorer, TEXT("New")), FString(TEXT("?")));
		TestEqual(TEXT("...on the way either"), World->Exits(Explorer, TEXT("Pass")), FString(TEXT("New")));
	}

	// The same through whole days: the wrong way is tried once, then the right one.
	FExploringWorld World({ TEXT("Camp"), TEXT("Pass"), TEXT("Old"), TEXT("New") });
	World.Connect(TEXT("Camp"), TEXT("Pass"));
	World.Connect(TEXT("Pass"), TEXT("New"));
	World.Connect(TEXT("New"), TEXT("Old"));
	FKnowledgeSeed PassOwner;
	PassOwner.Key = SiteKey(TEXT("Pass"), FKnowledgeModel::SiteOwnerFactId);
	PassOwner.Value.Kind = EFactValue::Entity;
	World.AddFaction(Explorer, TEXT("Camp"), true, World.Crew.Get())
		.StartingReports = { ExitsSeed(TEXT("Pass"), { Way(TEXT("Old")) }, 10), PassOwner };
	TestTrue(TEXT("Scenario loads"), World.Load());
	TArray<FString> Targets;
	for (int32 Day = 1; Day <= 6; ++Day)
	{
		World.Tick();
		Targets.Add(World.Finished());
	}
	TestEqual(TEXT("Old by the wrong way, New, then Old by the right one"),
		FString::Join(Targets, TEXT(";")), FString(TEXT("Old;New;Old;;;")));
	TestEqual(TEXT("Everything is known in the end"), World.CountSurveyed(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationChainTest,
	"LivingWorldSim.Knowledge.Exploration.ACalmFactionMapsEverythingAndStops", ExplorationTestFlags)

bool FLivingWorldExplorationChainTest::RunTest(const FString& Parameters)
{
	const TArray<FName> Sites = MakeChain(10);
	for (const int32 DecisionDays : { 1, 3 })
	{
		FExploringWorld World(Sites);
		ConnectChain(World, Sites);
		World.AddFaction(Explorer, Sites[0], true, World.Crew.Get());
		World.DecisionDays = DecisionDays;
		if (!TestTrue(TEXT("Scenario loads"), World.Load()))
		{
			return false;
		}

		TArray<FString> Trace;
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			World.Tick();
			const FString Target = World.Finished();
			if (Day <= 11)
			{
				Trace.Add(FString::Printf(TEXT("day %d: known %d, need %.3f, surveys [%s]"),
					Day, World.CountSurveyed(), World.NeedValue(), *Target));
			}
			if (DecisionDays == 1)
			{
				TestEqual(*FString::Printf(TEXT("Survey of day %d"), Day), Target,
					Day < 10 ? Sites[Day].ToString() : FString());
				TestEqual(*FString::Printf(TEXT("Known on day %d"), Day), World.CountSurveyed(), FMath::Min(Day, 10));
			}
		}
		AddInfo(FString::Printf(TEXT("%d decision days: %s"), DecisionDays, *FString::Join(Trace, TEXT("; "))));
		TestEqual(TEXT("Everything is known"), World.CountSurveyed(), 10);
		TestEqual(TEXT("The need is quiet"), World.NeedValue(), 0.f);
		TestTrue(TEXT("Nobody is out any more"), World.Live().ActiveActions.IsEmpty() && World.Finished().IsEmpty());
	}

	// Content with knowing half of it, a faction stops at half.
	FExploringWorld World(Sites);
	for (int32 Index = 1; Index < Sites.Num(); ++Index)
	{
		World.Connect(Sites[0], Sites[Index]);
	}
	World.AddFaction(Explorer, Sites[0], true, World.Crew.Get());
	World.Content.Need->DesiredCoverageRatio = 0.5f;
	TestTrue(TEXT("Scenario loads"), World.Load());
	for (int32 Day = 1; Day <= 15; ++Day)
	{
		World.Tick();
	}
	TestEqual(TEXT("A need for half the map stops at half"), World.CountSurveyed(), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationScoreTest,
	"LivingWorldSim.Knowledge.Exploration.ScoresFollowWhatIsLeftToLearnAndCuriosity", ExplorationTestFlags)

bool FLivingWorldExplorationScoreTest::RunTest(const FString& Parameters)
{
	// Scouts at A see A and B. B leads on to C and D: 2 of 4 known.
	auto Make = [](float Curiosity)
	{
		TUniquePtr<FExploringWorld> World = MakeUnique<FExploringWorld>(
			TArray<FName>{ TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D") });
		World->Connect(TEXT("A"), TEXT("B"));
		World->Connect(TEXT("B"), TEXT("C"));
		World->Connect(TEXT("B"), TEXT("D"));
		World->AddFaction(Explorer, TEXT("A"), true, World->Scout.Get()).Curiosity = Curiosity;
		return World;
	};
	for (const float Curiosity : { 0.f, 1.f })
	{
		TUniquePtr<FExploringWorld> World = Make(Curiosity);
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		const FHorizonPlanCommitment* Plan = World->Subsystem->FindPlanCommitment(Explorer);
		TestEqual(TEXT("Half known is half the need"), World->NeedValue(), 10.f * (1.f + Curiosity));
		TestTrue(*FString::Printf(TEXT("Hand-calculated gain at curiosity %.0f: %f"), Curiosity,
			Plan && Plan->Days.Num() > 0 && Plan->Days[0].ActionScores.Num() == 1 ? Plan->Days[0].ActionScores[0] : -1.f),
			Plan && Plan->Days.Num() > 0 && Plan->Days[0].ActionScores.Num() == 1 &&
			FMath::IsNearlyEqual(Plan->Days[0].ActionScores[0], 7.1875f * (1.f + Curiosity), 0.001f));
		TestEqual(TEXT("Of two equally good sites the first by name"), World->Finished(), FString(TEXT("C")));
		TestFalse(TEXT("...of which nothing is known that evening"), World->Knows(TEXT("C"), FKnowledgeModel::SiteExitsFactId));

		World->Tick();
		const FKnowledgeReport* Exits = World->Live().Knowledge.Claims.Find(SiteKey(TEXT("C"), FKnowledgeModel::SiteExitsFactId));
		TestTrue(TEXT("The report describes the next morning"), Exits && Exits->ObservedDay == 2);
		TestEqual(TEXT("The need falls as forecast"), World->NeedValue(), 5.f * (1.f + Curiosity));
		TestEqual(TEXT("...and the last site is next"), World->Finished(), FString(TEXT("D")));
	}

	// Gathering is worth 10 here: more than a survey to most, less to the curious.
	for (const float Curiosity : { 0.f, 1.f })
	{
		TUniquePtr<FExploringWorld> World = Make(Curiosity);
		World->FoodNeed->NeedScoreScale = 16.f;
		World->AddFood(2.f);
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		TestEqual(TEXT("Curiosity decides between two close calls"),
			World->Finished(), Curiosity > 0.f ? FString(TEXT("C")) : FString());
	}

	// The last of a thousand sites is worth very little, but not nothing.
	TArray<FName> Many = MakeChain(1000);
	FExploringWorld World(Many);
	for (int32 Index = 1; Index < 999; ++Index)
	{
		World.Connect(Many[0], Many[Index]);
	}
	World.Connect(Many[1], Many[999]);
	World.AddFaction(Explorer, Many[0], true, World.Scout.Get());
	TestTrue(TEXT("Scenario loads"), World.Load());
	const double Before = FPlatformTime::Seconds();
	World.Tick();
	AddInfo(FString::Printf(TEXT("One day with 1000 known sites: %.2f ms"), (FPlatformTime::Seconds() - Before) * 1000.0));
	const FHorizonPlanCommitment* Plan = World.Subsystem->FindPlanCommitment(Explorer);
	TestEqual(TEXT("The last site is still surveyed"), World.Finished(), Many[999].ToString());
	TestTrue(TEXT("...for a tiny gain"), Plan && Plan->Days.Num() > 0 && Plan->Days[0].ActionScores.Num() == 1 &&
		FMath::IsNearlyEqual(Plan->Days[0].ActionScores[0], 0.025005f, 0.0001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationUrgencyTest,
	"LivingWorldSim.Knowledge.Exploration.UrgentNeedsComeFirst", ExplorationTestFlags)

bool FLivingWorldExplorationUrgencyTest::RunTest(const FString& Parameters)
{
	const TArray<FName> Sites = MakeChain(10);
	FExploringWorld World(Sites);
	ConnectChain(World, Sites);
	World.AddFaction(Explorer, Sites[0], true, World.Crew.Get());
	World.AddFood(0.f);
	if (!TestTrue(TEXT("Scenario loads"), World.Load()))
	{
		return false;
	}
	for (int32 Day = 1; Day <= 15; ++Day)
	{
		World.Tick();
		TestEqual(*FString::Printf(TEXT("Two days for food, then exploring, day %d"), Day), World.Finished(),
			Day >= 3 && Day < 12 ? Sites[Day - 2].ToString() : FString());
	}
	TestEqual(TEXT("Everything is known two days later than without the shortage"), World.CountSurveyed(), 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationUnseenTruthTest,
	"LivingWorldSim.Knowledge.Exploration.PlansDoNotUseUnseenTruth", ExplorationTestFlags)

bool FLivingWorldExplorationUnseenTruthTest::RunTest(const FString& Parameters)
{
	enum class ETwin { Plain, Hidden, Open, OtherOwner, OtherMap };
	auto Make = [](ETwin Twin)
	{
		TUniquePtr<FExploringWorld> World = MakeUnique<FExploringWorld>(
			TArray<FName>{ TEXT("Camp"), TEXT("Glade"), TEXT("Hill"), TEXT("Far"), TEXT("Nowhere") });
		World->Connect(TEXT("Camp"), TEXT("Glade"));
		World->Connect(TEXT("Camp"), TEXT("Hill"), 2.f);
		World->Connect(Twin == ETwin::OtherMap ? TEXT("Hill") : TEXT("Glade"), TEXT("Far"));
		World->Connect(TEXT("Far"), TEXT("Nowhere"));
		World->AddFaction(Explorer, TEXT("Camp"), true, World->Crew.Get());
		const bool bUnits = Twin == ETwin::Hidden || Twin == ETwin::Open;
		FScenarioFactionStart& Others = World->AddFaction(TEXT("Others"), TEXT("Glade"),
			Twin == ETwin::OtherOwner, bUnits ? World->Crew.Get() : nullptr);
		if (Twin == ETwin::Hidden)
		{
			FWorld::Hide(Others, EInformationControl::Secret);
		}
		World->DecisionDays = 3;
		return World;
	};

	for (const ETwin Twin : { ETwin::Hidden, ETwin::Open, ETwin::OtherOwner, ETwin::OtherMap })
	{
		TUniquePtr<FExploringWorld> Plain = Make(ETwin::Plain);
		TUniquePtr<FExploringWorld> Other = Make(Twin);
		if (!TestTrue(TEXT("Both load"), Plain->Load() && Other->Load()))
		{
			return false;
		}
		int32 FirstDifference = 0;
		for (int32 Day = 1; Day <= 12 && FirstDifference == 0; ++Day)
		{
			Plain->Tick();
			Other->Tick();
			FirstDifference = Plain->DescribeMind() == Other->DescribeMind() ? 0 : Day;
		}
		// Glade is the nearest, so it is surveyed on day 1 and seen on day 2.
		TestEqual(*FString::Printf(TEXT("World %d differs to the faction only once it has seen it"), static_cast<int32>(Twin)),
			FirstDifference, Twin == ETwin::Hidden ? 0 : 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationBusyCrewTest,
	"LivingWorldSim.Knowledge.Exploration.ABusyCrewIsNoReasonToReplan", ExplorationTestFlags)

bool FLivingWorldExplorationBusyCrewTest::RunTest(const FString& Parameters)
{
	// Everything around the hub is known to exist from the start, so only the
	// crew's absence changes from day to day.
	auto Make = []()
	{
		const TArray<FName> Sites = MakeChain(6);
		TUniquePtr<FExploringWorld> World = MakeUnique<FExploringWorld>(Sites);
		for (int32 Index = 1; Index < Sites.Num(); ++Index)
		{
			World->Connect(Sites[0], Sites[Index]);
		}
		World->AddFaction(Explorer, Sites[0], true, World->Crew.Get());
		World->DecisionDays = 3;
		return World;
	};

	{
		TUniquePtr<FExploringWorld> World = Make();
		World->Content.Survey->DurationDays = 2;
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		TestEqual(TEXT("Out on day 1"), World->Live().ActiveActions.Num(), 1);
		TestEqual(TEXT("...with 1 of 6 known"), World->CountSurveyed(), 1);
		const float Before = World->NeedValue();

		World->Tick();
		const FHorizonPlanCommitment* Plan = World->Subsystem->FindPlanCommitment(Explorer);
		TestEqual(TEXT("Nothing is known early"), World->CountSurveyed(), 1);
		TestEqual(TEXT("The need stays the same while the crew is away"), World->NeedValue(), Before);
		TestTrue(TEXT("The plan is kept"), Plan && Plan->bLastCallFollowedCommitment);
		TestEqual(TEXT("...because nothing drifted"), Plan ? Plan->LastNeedChange : -1.f, 0.f);

		World->Tick();
		TestEqual(TEXT("Exactly one site is known when it is back"), World->CountSurveyed(), 2);
		TestTrue(TEXT("The result was forecast, so the plan is kept"), Plan && Plan->bLastCallFollowedCommitment);
	}
	{
		// The same with the crew away on other work.
		TUniquePtr<FExploringWorld> World = Make();
		World->AddFood(2.f);
		World->Gather->DurationDays = 3;
		// Every hungry day counts, so food is not put off for a quick look around.
		World->FoodNeed->DeficitExposureWeight = 1.f;
		TestTrue(TEXT("Scenario loads"), World->Load());
		for (int32 Day = 1; Day <= 3; ++Day)
		{
			World->Tick();
			const FHorizonPlanCommitment* Plan = World->Subsystem->FindPlanCommitment(Explorer);
			TestTrue(TEXT("The crew is away gathering"), World->Finished().IsEmpty() && World->CountSurveyed() == 1);
			TestTrue(TEXT("There is still as much to learn"), FMath::IsNearlyEqual(World->NeedValue(), 100.f / 6.f, 0.001f));
			TestTrue(*FString::Printf(TEXT("No replan on day %d (%s)"), Day, Plan ? *Plan->LastReplanReason : TEXT("no plan")),
				Plan && (Day == 1 || Plan->bLastCallFollowedCommitment));
		}
	}
	{
		// Without a crew at all it is not worth wanting.
		TUniquePtr<FExploringWorld> World = Make();
		World->Scenario->FactionStarts[0].StartingUnits[0].StartingCount = 2.f;
		TestTrue(TEXT("Scenario loads"), World->Load());
		World->Tick();
		TestEqual(TEXT("Nobody able to survey, no need"), World->NeedValue(), 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationJobTest,
	"LivingWorldSim.Knowledge.Exploration.SurveysGoWhereTheyTeachMost", ExplorationTestFlags)

bool FLivingWorldExplorationJobTest::RunTest(const FString& Parameters)
{
	// Two ways to Gate, equally long ways to East and West, and an island.
	FExploringWorld World({ TEXT("Home"), TEXT("Left"), TEXT("Right"), TEXT("Gate"), TEXT("Distant"), TEXT("Outpost") });
	World.Connect(TEXT("Home"), TEXT("Left"));
	World.Connect(TEXT("Home"), TEXT("Right"));
	World.Connect(TEXT("Left"), TEXT("Gate"), 2.f);
	World.Connect(TEXT("Right"), TEXT("Gate"), 2.f);
	World.Connect(TEXT("Gate"), TEXT("Distant"), 5.f);
	World.Connect(TEXT("Distant"), TEXT("Outpost"));
	World.AddFaction(Explorer, TEXT("Home"), true, World.Crew.Get());

	auto Report = [](FName SiteId, FName FactId, FFactValue Value)
	{
		FKnowledgeReport Result;
		Result.Key = SiteKey(SiteId, FactId);
		Result.Value = Value;
		return Result;
	};
	auto Exits = [&Report](FName SiteId, TArray<FKnownRoute> Routes)
	{
		FFactValue Value;
		Value.Kind = EFactValue::Routes;
		Value.Routes = Routes;
		return Report(SiteId, FKnowledgeModel::SiteExitsFactId, Value);
	};
	TArray<FKnowledgeReport> Reports = {
		Exits(TEXT("Home"), { Way(TEXT("Left")), Way(TEXT("Right")) }),
		Exits(TEXT("Left"), { Way(TEXT("Gate"), 2.f) }),
		Exits(TEXT("Right"), { Way(TEXT("Gate"), 2.f) }),
		Exits(TEXT("Gate"), { Way(TEXT("Distant"), 5.f) }),
		// Known, but no way there is.
		Exits(TEXT("Outpost"), { Way(TEXT("Distant")) }) };

	const FKnowledgeSettings Settings;
	const TArray<TObjectPtr<UNeedDefinition>> Needs = { World.Content.Need.Get() };
	const TArray<TObjectPtr<UActionDefinition>> Actions = { World.Content.Survey.Get() };
	UActionDefinition& Survey = *World.Content.Survey;
	auto View = [&](const FDiscoveryLedger* Ledger, TArray<FActiveFactionAction> Active = {})
	{
		FFactionInstanceState Self;
		Self.FactionId = Explorer;
		Self.ActiveActions = Active;
		FKnowledgeModel::MergeReports(Self.Knowledge, Settings, Reports);
		return FKnowledgeExploration::BuildView(Self, { TEXT("Home") }, Ledger, Settings, Needs, Actions, { &Survey });
	};
	auto Describe = [](const FExplorationView& Result)
	{
		FString Text;
		for (int32 Index = 0; Index < Result.Sites.Num(); ++Index)
		{
			TArray<FString> Names;
			for (const FName& SiteId : Result.MakeRoute(Index))
			{
				Names.Add(SiteId.ToString());
			}
			Text += FString::Printf(TEXT("%s=%.0f "), *FString::Join(Names, TEXT(">")), Result.Sites[Index].RouteCost);
		}
		return Text.TrimEnd();
	};

	const FString Expected(TEXT("Home=0 Home>Left=1 Home>Right=1 Home>Left>Gate=3 Home>Left>Gate>Distant=8"));
	TestEqual(TEXT("Every site once, by the shortest way"), Describe(View(nullptr)), Expected);
	Algo::Reverse(Reports);
	TestEqual(TEXT("...whatever the order of reports"), Describe(View(nullptr)), Expected);
	Survey.KnowledgeEffect.MaxRouteCost = 3.f;
	TestEqual(TEXT("...within the reach of the survey"), Describe(View(nullptr)),
		FString(TEXT("Home=0 Home>Left=1 Home>Right=1 Home>Left>Gate=3")));
	Survey.KnowledgeEffect.MaxRouteCost = 0.f;

	auto Choose = [&](const FExplorationView& From, TArray<FProjectedSurvey> Progress = {}, TArray<FActiveFactionAction> Active = {})
	{
		FKnowledgeJob Job;
		return FKnowledgeExploration::ChooseJob(From, Progress, Active, Actions, Survey, Job) ? Job.SiteId : FName(NAME_None);
	};
	TestEqual(TEXT("The nearest first"), Choose(View(nullptr)), FName(TEXT("Home")));
	FActiveFactionAction Out;
	Out.ActionId = Survey.ActionId;
	Out.KnowledgeJob.SiteId = TEXT("Home");
	Out.KnowledgeJob.Route = { TEXT("Home") };
	TestEqual(TEXT("Not where somebody is looking already"), Choose(View(nullptr, { Out }), {}, { Out }), FName(TEXT("Left")));

	// Guarded owners take two units of effort, so one survey is half the work.
	// Where half is done already, one more finishes it: no gain is larger.
	FDiscoveryLedger Ledger;
	FDiscoveryEffortKey Key;
	Key.Fact = SiteKey(TEXT("Gate"), FKnowledgeModel::SiteOwnerFactId);
	Ledger.Entries.Add(Key).Effort = 3;
	const FExplorationView Tried = View(&Ledger);
	TestEqual(TEXT("Unfinished work counts in part"), Tried.Sites[3].GetCredit(0), 0.75);
	TestEqual(TEXT("...and one more is expected to finish it"), Tried.Sites[3].GetCredit(1), 1.0);
	TestEqual(TEXT("The larger gain comes before the smaller"), Choose(Tried), FName(TEXT("Home")));

	// Work on hidden units is in the same ledger and changes nothing.
	FDiscoveryLedger Hidden;
	Key.Fact = SiteKey(TEXT("Left"), FKnowledgeModel::SitePresenceFactId);
	Key.ControllerId = TEXT("Nomads");
	Hidden.Entries.Add(Key).Effort = 3;
	const FExplorationView Unaware = View(&Hidden);
	const FExplorationView Nothing = View(nullptr);
	for (int32 Index = 0; Index < Nothing.Sites.Num(); ++Index)
	{
		TestEqual(TEXT("Work on hidden units does not show"), Unaware.Sites[Index].GetCredit(1), Nothing.Sites[Index].GetCredit(1));
		TestEqual(TEXT("...at all"), Unaware.Sites[Index].GetCredit(0), Nothing.Sites[Index].GetCredit(0));
	}

	// Planned surveys stop being useful for a reason that can be read.
	FString Reason;
	FKnowledgeJob Job;
	Job.SiteId = TEXT("Gate");
	Job.Route = { TEXT("Home"), TEXT("Right"), TEXT("Gate") };
	TestTrue(TEXT("Another believed way is fine"),
		FKnowledgeExploration::IsJobUseful(Nothing, {}, {}, Actions, Survey, Job, Reason));
	Job.Route = { TEXT("Home"), TEXT("Gate") };
	TestFalse(TEXT("A way nobody believes in is not"),
		FKnowledgeExploration::IsJobUseful(Nothing, {}, {}, Actions, Survey, Job, Reason));
	TestTrue(TEXT("...and it says so"), Reason.Contains(TEXT("no longer open")));
	FProjectedSurvey Done;
	Done.FrontierIndex = 0;
	Done.AddedEffort = 1;
	Job.SiteId = TEXT("Home");
	Job.Route = { TEXT("Home") };
	TestFalse(TEXT("A finished site is not"),
		FKnowledgeExploration::IsJobUseful(Nothing, { Done }, {}, Actions, Survey, Job, Reason));
	TestTrue(TEXT("...and it says so"), Reason.Contains(TEXT("nothing left to learn")));

	// Three crews on one day go to three different sites.
	FExploringWorld Crews(MakeChain(6));
	for (int32 Index = 1; Index < 6; ++Index)
	{
		Crews.Connect(TEXT("Stop0"), *FString::Printf(TEXT("Stop%d"), Index));
	}
	Crews.AddFaction(Explorer, TEXT("Stop0"), true, Crews.Crew.Get());
	Crews.RequireHands(*Crews.Content.Survey, 1.f);
	TestTrue(TEXT("Scenario loads"), Crews.Load());
	Crews.Tick();
	TestEqual(TEXT("Every crew has its own site"), Crews.Finished(), FString(TEXT("Stop1,Stop2,Stop3")));
	Crews.Tick();
	TestEqual(TEXT("The rest the day after"), Crews.Finished(), FString(TEXT("Stop4,Stop5")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationLoggingTest,
	"LivingWorldSim.Knowledge.Exploration.LoggingChangesNothing", ExplorationTestFlags)

bool FLivingWorldExplorationLoggingTest::RunTest(const FString& Parameters)
{
	// Everything is logged, down to why other sites were passed over.
	const TArray<FName> Sites = MakeChain(4);
	FExploringWorld Quiet(Sites);
	FExploringWorld Loud(Sites);
	for (FExploringWorld* World : { &Quiet, &Loud })
	{
		ConnectChain(*World, Sites);
		World->AddFaction(Explorer, Sites[0], true, World->Crew.Get()).Curiosity = 0.5f;
		World->DecisionDays = 3;
		TestTrue(TEXT("Scenario loads"), World->Load());
	}
	Loud.Subsystem->SetSimulationLoggingSettings(true, true, true, true, true, true);
	Loud.Subsystem->SetKnowledgeBookLogging(true);
	for (int32 Day = 1; Day <= 5; ++Day)
	{
		Quiet.Tick();
		Loud.Tick();
		TestEqual(*FString::Printf(TEXT("Logging changes nothing, day %d"), Day), Loud.DescribeMind(), Quiet.DescribeMind());
	}
	TestEqual(TEXT("Everything is known"), Loud.CountSurveyed(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationExecutionTest,
	"LivingWorldSim.Knowledge.Exploration.NothingIsPaidForASurveyWithoutASite", ExplorationTestFlags)

bool FLivingWorldExplorationExecutionTest::RunTest(const FString& Parameters)
{
	FExploringWorld World({ TEXT("Home"), TEXT("Away") });
	World.Connect(TEXT("Home"), TEXT("Away"));
	World.AddFaction(Explorer, TEXT("Home"), true, World.Crew.Get());
	World.AddFood(4.f);
	World.RequireHands(*World.Content.Survey, 1.f);
	FResourceAmount Provisions;
	Provisions.Resource = World.Food.Get();
	Provisions.Amount = 1.f;
	World.Content.Survey->ResourceCosts.Add(Provisions);
	TestTrue(TEXT("Scenario loads"), World.Load());

	FFactionInstanceState Faction = World.Live();
	auto FoodLeft = [&Faction]()
	{
		return Faction.Resources.FindByPredicate(
			[](const FResourceState& Entry) { return Entry.ResourceId == TEXT("Food"); })->CurrentAmount;
	};
	FFactionActionPlan Plan;
	FPlannedFactionAction& Planned = Plan.Actions.AddDefaulted_GetRef();
	Planned.ActionId = World.Content.Survey->ActionId;
	World.Subsystem->ExecuteActionPlan(Faction, Plan);
	TestTrue(TEXT("No site, no survey"), Faction.ActiveActions.IsEmpty() && FoodLeft() == 4.f);

	Plan.Actions[0].KnowledgeJob.SiteId = TEXT("Away");
	Plan.Actions[0].KnowledgeJob.Route = { TEXT("Home"), TEXT("Away") };
	const FPlannedFactionAction Twice = Plan.Actions[0];
	Plan.Actions.Add(Twice);
	World.Subsystem->ExecuteActionPlan(Faction, Plan);
	TestTrue(TEXT("The same site is surveyed and paid for once"), Faction.ActiveActions.Num() == 1 && FoodLeft() == 3.f);
	TestEqual(TEXT("The survey keeps its site"), Faction.ActiveActions[0].KnowledgeJob.SiteId, FName(TEXT("Away")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationTrustTest,
	"LivingWorldSim.Knowledge.Exploration.LessTrustedSurveysDoNotDependOnArrival", ExplorationTestFlags)

bool FLivingWorldExplorationTrustTest::RunTest(const FString& Parameters)
{
	// An own look that is not fully trusted, and better trusted reports from
	// before, the same day and after. All about a map, which never ages.
	const FKnowledgeSettings Settings;
	const FFactKey Key = SiteKey(TEXT("Gate"), FKnowledgeModel::SiteExitsFactId);
	auto Make = [&Key](FName ToSiteId, int32 Day, float Trust, EObservationMethod Method, int32 Hops)
	{
		FKnowledgeReport Report;
		Report.Key = Key;
		Report.Value.Kind = EFactValue::Routes;
		Report.Value.Routes = { Way(ToSiteId) };
		Report.OriginId = ToSiteId;
		Report.ObservedDay = Day;
		Report.SourceReliability = Trust;
		Report.Method = Method;
		Report.Hops = Hops;
		Report.ViaId = Hops > 0 ? FName(TEXT("Messenger")) : NAME_None;
		return Report;
	};
	const TArray<FKnowledgeReport> Reports = {
		Make(TEXT("OwnLook"), 5, 0.5f, EObservationMethod::Survey, 0),
		Make(TEXT("SameDay"), 5, 0.8f, EObservationMethod::Local, 1),
		Make(TEXT("Older"), 3, 0.9f, EObservationMethod::Local, 1),
		Make(TEXT("Later"), 6, 0.6f, EObservationMethod::Local, 1) };

	auto WinnerOf = [&Key](const FKnowledgeBook& Book)
	{
		return Book.Claims.FindChecked(Key).Value.Routes[0].ToSiteId;
	};
	TArray<int32> Order = { 0, 1, 2, 3 };
	int32 Orders = 0;
	TFunction<void(int32)> Permute = [&](int32 From)
	{
		if (From == Order.Num())
		{
			++Orders;
			// One by one, and also in two mornings, split at every point.
			for (int32 Split = 0; Split <= Order.Num(); ++Split)
			{
				FKnowledgeBook Book;
				TArray<FKnowledgeReport> First;
				TArray<FKnowledgeReport> Second;
				for (int32 Index = 0; Index < Order.Num(); ++Index)
				{
					(Index < Split ? First : Second).Add(Reports[Order[Index]]);
				}
				if (Split == 0)
				{
					for (const FKnowledgeReport& Report : Second)
					{
						// Sharing asks before it offers, and must get the same answer.
						const FKnowledgeReport* Held = Book.Claims.Find(Key);
						const bool bExpected = Held && FKnowledgeModel::WouldReplace(
							FReportStanding(Report, 0.f), FReportStanding(*Held, 0.f));
						const bool bHadOne = Held != nullptr;
						FKnowledgeModel::MergeReports(Book, Settings, { Report });
						if (bHadOne)
						{
							TestEqual(TEXT("Asking first agrees with merging"),
								WinnerOf(Book) == Report.Value.Routes[0].ToSiteId, bExpected);
						}
					}
				}
				else
				{
					FKnowledgeModel::MergeReports(Book, Settings, First);
					FKnowledgeModel::MergeReports(Book, Settings, Second);
				}
				TestEqual(TEXT("The own look settles the map, whenever the others arrive"), WinnerOf(Book), FName(TEXT("OwnLook")));
			}
			return;
		}
		for (int32 Index = From; Index < Order.Num(); ++Index)
		{
			Order.Swap(From, Index);
			Permute(From + 1);
			Order.Swap(From, Index);
		}
	};
	Permute(0);
	TestEqual(TEXT("Every order was tried"), Orders, 24);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationValidationTest,
	"LivingWorldSim.Knowledge.Exploration.InvalidSetupIsRejected", ExplorationTestFlags)

bool FLivingWorldExplorationValidationTest::RunTest(const FString& Parameters)
{
	const float NotFinite = std::numeric_limits<float>::infinity();
	struct FCase
	{
		const TCHAR* Label;
		TFunction<void(FExploringWorld&)> Break;
	};
	const FCase Cases[] = {
		{ TEXT("instant survey"), [](FExploringWorld& W) { W.Content.Survey->DurationDays = 0; } },
		{ TEXT("survey with a target of its own"), [](FExploringWorld& W) { W.Content.Survey->TargetMode = static_cast<EActionTargetMode>(1); } },
		{ TEXT("survey nobody trusts"), [](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.Reliability = 0.f; } },
		{ TEXT("survey trusted too much"), [](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.Reliability = 1.5f; } },
		{ TEXT("negative reach"), [](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.MaxRouteCost = -1.f; } },
		{ TEXT("infinite reach"), [NotFinite](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.MaxRouteCost = NotFinite; } },
		{ TEXT("survey without effort"), [](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.DiscoveryEffort = 0; } },
		{ TEXT("curiosity above 1"), [](FExploringWorld& W) { W.Scenario->FactionStarts[0].Curiosity = 1.5f; } },
		{ TEXT("negative curiosity"), [](FExploringWorld& W) { W.Scenario->FactionStarts[0].Curiosity = -0.5f; } },
		{ TEXT("negative curiosity weight"), [](FExploringWorld& W) { W.Content.Need->CuriosityWeight = -1.f; } },
		{ TEXT("curiosity about an ordinary need"), [](FExploringWorld& W) { W.FoodNeed->CuriosityWeight = 1.f; } },
		{ TEXT("more than everything wanted"), [](FExploringWorld& W) { W.Content.Need->DesiredCoverageRatio = 3.f; } },
		{ TEXT("nothing wanted"), [](FExploringWorld& W) { W.Content.Need->DesiredCoverageRatio = 0.f; } },
		{ TEXT("weightless term"), [](FExploringWorld& W) { W.Content.Need->KnowledgeTerms[0].Weight = 0.f; } },
		{ TEXT("repeated term"), [](FExploringWorld& W) { W.Content.Need->KnowledgeTerms.AddDefaulted(); } },
		{ TEXT("one resource for both amounts"), [](FExploringWorld& W) { W.Content.Need->BaselineResource = W.Content.Known.Get(); } },
		{ TEXT("resource of another need"), [](FExploringWorld& W) { W.Content.Need->BaselineResource = W.FoodWanted.Get(); } },
		{ TEXT("known amount that is produced"), [](FExploringWorld& W) { W.Gather->ResourceOutputs[0].Resource = W.Content.Known.Get(); } },
		{ TEXT("known amount to start with"), [](FExploringWorld& W) { W.Scenario->FactionStarts[0].StartingResources[0].ResourceDefinition = W.Content.Known.Get(); } },
		{ TEXT("known amount that refreshes"), [](FExploringWorld& W) { W.Content.Known->bRefreshesEachDay = true; } },
		{ TEXT("nothing that surveys"), [](FExploringWorld& W) { W.Content.Survey->KnowledgeEffect.Mode = EKnowledgeMode::None; } },
		{ TEXT("survey for another goal"), [](FExploringWorld& W) { W.Content.Survey->LinkedGoal = W.FoodGoal.Get(); } },
	};

	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	for (const FCase& Case : Cases)
	{
		FExploringWorld World({ TEXT("Home"), TEXT("Away") });
		World.Connect(TEXT("Home"), TEXT("Away"));
		World.AddFaction(Explorer, TEXT("Home"), true, World.Crew.Get());
		World.AddFood(4.f);
		TestTrue(*FString::Printf(TEXT("Loads before the mistake: %s"), Case.Label), World.Load());
		Case.Break(World);
		TestFalse(*FString::Printf(TEXT("Rejected: %s"), Case.Label), World.Load());

		World.Scenario->bEnableKnowledge = false;
		TestTrue(*FString::Printf(TEXT("Ignored when knowledge is off: %s"), Case.Label), World.Load());
	}

	// With knowledge off there is no such need and no such action.
	FExploringWorld World({ TEXT("Home"), TEXT("Away") });
	World.Connect(TEXT("Home"), TEXT("Away"));
	World.AddFaction(Explorer, TEXT("Home"), true, World.Crew.Get());
	World.Scenario->bEnableKnowledge = false;
	TestTrue(TEXT("Loads with knowledge off"), World.Load());
	World.Tick();
	TestTrue(TEXT("Nobody explores with knowledge off"),
		World.Live().Needs.IsEmpty() && World.Live().Actions.IsEmpty() && World.Finished().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldExplorationThirtyDaysTest,
	"LivingWorldSim.Knowledge.Exploration.FiveRegionThirtyDaysInAnyOrder", ExplorationTestFlags)

bool FLivingWorldExplorationThirtyDaysTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Original;
	if (!TestTrue(TEXT("Phase 3B content loads"), Original.Load()))
	{
		return false;
	}

	// The survey takes the same people as gathering food, so it has to compete.
	const FExplorationContent Content;
	Content.Survey->UnitStatRequirements = Original.Actions[0]->UnitStatRequirements;
	Content.Survey->RequiredUnitTags = Original.Actions[0]->RequiredUnitTags;
	Content.Survey->ResourceReservations = Original.Actions[0]->ResourceReservations;
	FLegacyArrays Exploring = Original;
	Exploring.Resources.Append({ Content.Known.Get(), Content.Reachable.Get() });
	Exploring.Needs.Add(Content.Need.Get());
	Exploring.Goals.Add(Content.Goal.Get());
	Exploring.Actions.Add(Content.Survey.Get());

	auto Copy = [](const UScenarioDefinition* Source)
	{
		TStrongObjectPtr<UScenarioDefinition> Result(DuplicateObject<UScenarioDefinition>(Source, GetTransientPackage()));
		Result->SetFlags(RF_Transient);
		return Result;
	};
	const TStrongObjectPtr<UScenarioDefinition> Knowing = Copy(Original.Scenario);
	Knowing->bEnableKnowledge = true;
	Knowing->Knowledge.ContactCost = 6.f;
	FWorld::Hide(Knowing->FactionStarts[0], EInformationControl::Secret);
	Knowing->FactionStarts.Last().Curiosity = 1.f;

	// For the timing only: the same need and the same work, but producing an
	// ordinary resource. What planning costs beyond this is due to exploring.
	const FExplorationContent Plain;
	Plain.Survey->UnitStatRequirements = Content.Survey->UnitStatRequirements;
	Plain.Survey->RequiredUnitTags = Content.Survey->RequiredUnitTags;
	Plain.Survey->ResourceReservations = Content.Survey->ResourceReservations;
	Plain.Survey->KnowledgeEffect.Mode = EKnowledgeMode::None;
	FResourceAmount OneMore;
	OneMore.Resource = Plain.Known.Get();
	OneMore.Amount = 1.f;
	Plain.Survey->ResourceOutputs.Add(OneMore);
	Plain.Need->KnowledgeTerms.Reset();
	Plain.Need->CuriosityWeight = 0.f;
	FLegacyArrays Working = Original;
	Working.Resources.Append({ Plain.Known.Get(), Plain.Reachable.Get() });
	Working.Needs.Add(Plain.Need.Get());
	Working.Goals.Add(Plain.Goal.Get());
	Working.Actions.Add(Plain.Survey.Get());
	const TStrongObjectPtr<UScenarioDefinition> Wanting = Copy(Knowing.Get());
	for (FScenarioFactionStart& Faction : Wanting->FactionStarts)
	{
		FScenarioFactionResourceStart& Wanted = Faction.StartingResources.AddDefaulted_GetRef();
		Wanted.ResourceDefinition = Plain.Reachable.Get();
		Wanted.StartingAmount = 60.f;
	}

	FLegacyArrays Reordered = Exploring;
	Algo::Reverse(Reordered.Resources);
	Algo::Reverse(Reordered.Needs);
	Algo::Reverse(Reordered.Goals);
	Algo::Reverse(Reordered.Actions);
	Algo::Reverse(Reordered.Units);
	Algo::Reverse(Reordered.Stats);
	const TStrongObjectPtr<UScenarioDefinition> Shuffled = Copy(Knowing.Get());
	const TStrongObjectPtr<UWorldGeographyDefinition> ShuffledMap(
		DuplicateObject<UWorldGeographyDefinition>(Knowing->AuthoredGeography, GetTransientPackage()));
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
		TArray<FString> Surveys;
		for (const FPendingObservation& Pending : State.Knowledge.PendingObservations)
		{
			FString Route;
			for (const FName& SiteId : Pending.Job.Route)
			{
				Route += TEXT(">") + SiteId.ToString();
			}
			Surveys.Add(Pending.ObserverId.ToString() + Route);
		}
		Surveys.Sort();
		return OrderInsensitiveFingerprint(State) + TEXT("|") + FString::Join(Surveys, TEXT(","));
	};

	const TStrongObjectPtr<ULivingWorldSimSubsystem> Off = Start(Original, Original.Scenario);
	const TStrongObjectPtr<ULivingWorldSimSubsystem> OffWithSurveys = Start(Exploring, Original.Scenario);
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Before = Start(Original, Knowing.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Control = Start(Working, Wanting.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Forward = Start(Exploring, Knowing.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Backward = Start(Reordered, Shuffled.Get());
	auto Tick = [](ULivingWorldSimSubsystem& Subsystem, double& Seconds)
	{
		const double Began = FPlatformTime::Seconds();
		Subsystem.RunDailySimulationTick();
		Seconds += FPlatformTime::Seconds() - Began;
	};
	// Planning alone, from scratch, for every faction as it stands.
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

	double BeforeSeconds = 0.0;
	double ExploringSeconds = 0.0;
	double ControlSeconds = 0.0;
	double BeforePlanning = 0.0;
	double ControlPlanning = 0.0;
	// Shortages of anything but knowledge, summed over factions and days.
	auto AddShortages = [&Content](const ULivingWorldSimSubsystem& Subsystem, float& Total)
	{
		for (const FFactionInstanceState& Faction : Subsystem.GetSimulationState().Factions)
		{
			for (const FFactionNeedState& Need : Faction.Needs)
			{
				Total += Need.NeedId == Content.Need->NeedId ? 0.f : FMath::Max(0.f, Need.Value);
			}
		}
	};
	float BeforeShortage = 0.f;
	float ExploringShortage = 0.f;
	double ExploringPlanning = 0.0;
	int32 Surveys = 0;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Off->RunDailySimulationTick();
		OffWithSurveys->RunDailySimulationTick();
		Tick(*Before, BeforeSeconds);
		Tick(*Forward, ExploringSeconds);
		Backward->RunDailySimulationTick();
		TimePlanning(*Before, BeforePlanning);
		Tick(*Control, ControlSeconds);
		TimePlanning(*Control, ControlPlanning);
		AddShortages(*Before, BeforeShortage);
		AddShortages(*Forward, ExploringShortage);
		TimePlanning(*Forward, ExploringPlanning);
		Surveys += Forward->GetSimulationState().Knowledge.PendingObservations.Num();

		// Two unused resources and a goal without needs are the only trace.
		FLivingWorldSimulationState Unused = OffWithSurveys->GetSimulationState();
		for (FFactionInstanceState& Faction : Unused.Factions)
		{
			Faction.Resources.RemoveAll([&Content](const FResourceState& Resource)
			{
				return Resource.ResourceId == Content.Known->ResourceId || Resource.ResourceId == Content.Reachable->ResourceId;
			});
			Faction.Goals.RemoveAll([&Content](const FFactionGoalState& Goal) { return Goal.GoalId == Content.Goal->GoalId; });
		}
		if (
			!TestEqual(*FString::Printf(TEXT("Order does not matter, day %d"), Day), Describe(*Backward), Describe(*Forward)) ||
			!TestEqual(*FString::Printf(TEXT("With knowledge off surveys change nothing, day %d"), Day),
				OrderInsensitiveFingerprint(Unused), OrderInsensitiveFingerprint(Off->GetSimulationState()))
		)
		{
			return false;
		}
	}

	auto CountMapped = [](const ULivingWorldSimSubsystem& Subsystem)
	{
		int32 Count = 0;
		for (const FFactionInstanceState& Faction : Subsystem.GetSimulationState().Factions)
		{
			for (const TPair<FFactKey, FKnowledgeReport>& Claim : Faction.Knowledge.Claims)
			{
				Count += Claim.Key.FactId == FKnowledgeModel::SiteExitsFactId ? 1 : 0;
			}
		}
		return Count;
	};
	TestTrue(TEXT("Somebody explored"), Surveys > 0);
	TestTrue(TEXT("...and knows more for it"), CountMapped(*Forward) > CountMapped(*Before));
	AddInfo(FString::Printf(
		TEXT("30 days, knowledge on. Average day: %.3f ms without exploration, %.3f ms with an ordinary need and action more, %.3f ms with exploration. Planning all factions from scratch: %.3f, %.3f and %.3f ms."),
		BeforeSeconds * 1000.0 / 30.0, ControlSeconds * 1000.0 / 30.0, ExploringSeconds * 1000.0 / 30.0,
		BeforePlanning * 1000.0 / 30.0, ControlPlanning * 1000.0 / 30.0, ExploringPlanning * 1000.0 / 30.0));
	AddInfo(FString::Printf(
		TEXT("Surveys: %d. Maps held: %d without, %d with. Average other needs per faction and day: %.2f without, %.2f with."),
		Surveys, CountMapped(*Before), CountMapped(*Forward),
		BeforeShortage / (30.f * Forward->GetSimulationState().Factions.Num()),
		ExploringShortage / (30.f * Forward->GetSimulationState().Factions.Num())));
	return true;
}

} // namespace LivingWorldKnowledgeExplorationTests

#endif
