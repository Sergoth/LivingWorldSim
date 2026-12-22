#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

// Whether the days a plan imagines unfold like the real ones. When nothing from
// outside interferes, every difference is a mistake in the forecast, and each one
// can make a faction drop a plan that was going well.

namespace LivingWorldForecastTests
{
	constexpr EAutomationTestFlags ForecastTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeTestWorld;
	using LivingWorldPhase3BContent::FLegacyArrays;
	using LivingWorldPhase3BContent::OrderInsensitiveFingerprint;

	/**
	 * One faction, alone, with two stores that empty every day and one crew to fill
	 * them. A surplus counts for less while income is stable, so the crew stops
	 * gathering when it has enough and starts again later.
	 */
	struct FStoresWorld : FExploringWorld
	{
		TStrongObjectPtr<UResourceDefinition> Fuel{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> FuelWanted{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> FuelNeed{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> FuelGoal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Chop{ NewDefinition<UActionDefinition>() };
		TStrongObjectPtr<USimulationRuleDefinition> Eat{ NewDefinition<USimulationRuleDefinition>() };
		TStrongObjectPtr<USimulationRuleDefinition> Burn{ NewDefinition<USimulationRuleDefinition>() };

		explicit FStoresWorld(float StartingFood = 8.f, float StartingFuel = 5.f)
			: FExploringWorld({ TEXT("Home") })
		{
			bSurveys = false;
			DecisionDays = 5;
			Scenario->bEnableKnowledge = false;
			AddFaction(Explorer, TEXT("Home"), true, Crew.Get());

			AddFood(StartingFood);
			Gather->ResourceOutputs[0].Amount = 9.f;
			SetUp(*FoodNeed, 2, 0.f);
			SetUp(*Eat, TEXT("Eat"), *FoodWanted, *Food);

			Fuel->ResourceId = TEXT("Fuel");
			FuelWanted->ResourceId = TEXT("FuelWanted");
			FuelNeed->NeedId = TEXT("Warmth");
			FuelNeed->TrackedResource = Fuel.Get();
			FuelNeed->BaselineResource = FuelWanted.Get();
			FuelNeed->NeedScoreScale = 60.f;
			SetUp(*FuelNeed, 3, 1.f);
			SetUp(*Burn, TEXT("Burn"), *FuelWanted, *Fuel);
			FuelGoal->GoalId = TEXT("Warmth");
			FuelGoal->RelevantNeeds.Add(FuelNeed.Get());
			Chop->ActionId = TEXT("Chop");
			Chop->LinkedGoal = FuelGoal.Get();
			Chop->MinimumPlanScore = 0.f;
			FResourceAmount Output;
			Output.Resource = Fuel.Get();
			Output.Amount = 7.f;
			Chop->ResourceOutputs.Add(Output);
			RequireHands(*Chop, 3.f);

			for (const TPair<UResourceDefinition*, float>& Amount :
				{ TPair<UResourceDefinition*, float>(Fuel.Get(), StartingFuel), TPair<UResourceDefinition*, float>(FuelWanted.Get(), 2.f) })
			{
				FScenarioFactionResourceStart Entry;
				Entry.ResourceDefinition = Amount.Key;
				Entry.StartingAmount = Amount.Value;
				Scenario->FactionStarts[0].StartingResources.Add(Entry);
			}

			MoreResources = { Fuel.Get(), FuelWanted.Get() };
			MoreNeeds = { FuelNeed.Get() };
			MoreGoals = { FuelGoal.Get() };
			MoreActions = { Chop.Get() };
			Upkeep = { Eat.Get(), Burn.Get() };
		}

		static void SetUp(UNeedDefinition& Need, int32 WindowDays, float Tolerance)
		{
			Need.DesiredCoverageRatio = 2.f;
			Need.MaxSurplusValue = 0.5f;
			Need.DeficitExposureWeight = 1.f;
			Need.bDiminishSurplusWhenIncomeStable = true;
			Need.SurplusDiminishingCoverageRatio = 1.5f;
			Need.SurplusHalfValueCoverage = 1.f;
			Need.IncomeStabilityWindowDays = WindowDays;
			Need.IncomeStabilityTolerance = Tolerance;
		}

		static void SetUp(USimulationRuleDefinition& Rule, FName RuleId, UResourceDefinition& Driver, UResourceDefinition& Affected)
		{
			Rule.RuleId = RuleId;
			Rule.DriverResource = &Driver;
			Rule.DriverAmount = 1.f;
			Rule.AffectedResource = &Affected;
			Rule.AffectedAmountPerDriverUnit = -1.f;
		}

		const FHorizonPlanCommitment& Plan() const
		{
			return *Subsystem->FindPlanCommitment(Explorer);
		}

		/** Today's needs and actions, and why there is a new plan, whatever order anything is stored in. */
		FString DescribeDay() const
		{
			TArray<FString> Parts;
			for (const FFactionNeedState& Need : Live().Needs)
			{
				Parts.Add(FString::Printf(TEXT("%s %.6f %.6f %d"),
					*Need.NeedId.ToString(), Need.Value, Need.DeficitExposure, Need.bTrackedIncomeStable));
			}
			Parts.Sort();
			for (const FName ActionId : Plan().Days[Plan().NextDayIndex - 1].ActionIds)
			{
				Parts.Add(ActionId.ToString());
			}
			return FString::Join(Parts, TEXT(", ")) + FString::Printf(TEXT(" | %.6f | %s"), Plan().PlanScore, *Plan().LastReplanReason);
		}
	};

	using FExpectations = TMap<FName, TArray<FFactionNeedState>>;

	/** What every running plan expects of the next morning. */
	FExpectations ReadExpectations(const ULivingWorldSimSubsystem& Subsystem)
	{
		FExpectations Expected;
		for (const FFactionInstanceState& Faction : Subsystem.GetSimulationState().Factions)
		{
			const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(Faction.FactionId);
			if (Plan && Plan->HasRemainingDays())
			{
				Expected.Add(Faction.FactionId, Plan->Days[Plan->NextDayIndex].ExpectedNeeds);
			}
		}
		return Expected;
	}

	const FFactionNeedState* FindNeed(const TArray<FFactionNeedState>& Needs, FName NeedId)
	{
		return Needs.FindByPredicate([NeedId](const FFactionNeedState& Need) { return Need.NeedId == NeedId; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldForecastMatchesDaysTest,
	"LivingWorldSim.Planning.Forecast.PlansUnfoldAsImagined", LivingWorldForecastTests::ForecastTestFlags)

bool FLivingWorldForecastMatchesDaysTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldForecastTests;

	const FStoresWorld World;
	FStoresWorld Reversed;
	Algo::Reverse(Reversed.Upkeep);
	if (!TestTrue(TEXT("The world loads"), World.Load() && Reversed.Load()))
	{
		return false;
	}
	// The same definitions the other way round, registered by hand because Load has one order.
	Reversed.Subsystem->SetSimulationDefinitions(
		{ Reversed.FoodWanted.Get(), Reversed.Food.Get(), Reversed.FuelWanted.Get(), Reversed.Fuel.Get(),
			Reversed.Content.Reachable.Get(), Reversed.Content.Known.Get(), Reversed.Strength.Get() },
		{ Reversed.FoodNeed.Get(), Reversed.FuelNeed.Get() },
		{ Reversed.FoodGoal.Get(), Reversed.FuelGoal.Get() },
		{ Reversed.Gather.Get(), Reversed.Chop.Get() },
		{ Reversed.Scout.Get(), Reversed.Crew.Get() }, { Reversed.Hands.Get(), Reversed.Sight.Get() },
		Reversed.Upkeep, nullptr, {}, Reversed.DecisionDays);
	Reversed.Subsystem->SetHorizonPlannerSettings(Reversed.DecisionDays, 1024, 4, 3);
	TestTrue(TEXT("...in the other order too"), Reversed.Subsystem->LoadScenarioDefinition(Reversed.Scenario.Get()));

	TMap<FName, int32> Started;
	TMap<FName, int32> Stopped;
	int32 Compared = 0;
	int32 IdleDays = 0;
	for (int32 Day = 1; Day <= 40; ++Day)
	{
		const FExpectations Expected = ReadExpectations(*World.Subsystem);
		World.Tick();
		Reversed.Tick();
		TestEqual(*FString::Printf(TEXT("Order does not matter, day %d"), Day), Reversed.DescribeDay(), World.DescribeDay());
		IdleDays += World.Plan().Days[World.Plan().NextDayIndex - 1].ActionIds.IsEmpty() ? 1 : 0;

		const TArray<FFactionNeedState>* Then = Expected.Find(Explorer);
		if (!Then)
		{
			continue;
		}

		// Nothing interferes, so only the end of a plan may lead to a new one.
		const FString& Reason = World.Plan().LastReplanReason;
		TestTrue(*FString::Printf(TEXT("Day %d follows the plan, not: %s"), Day, *Reason), Reason.IsEmpty());
		for (const FFactionNeedState& Need : World.Live().Needs)
		{
			const FFactionNeedState& Imagined = *FindNeed(*Then, Need.NeedId);
			const FString What = FString::Printf(TEXT("%s on day %d"), *Need.NeedId.ToString(), Day);
			TestEqual(*(What + TEXT(", stable income")), Imagined.bTrackedIncomeStable, Need.bTrackedIncomeStable);
			TestEqual(*(What + TEXT(", value")), Imagined.Value, Need.Value, 0.001f);
			TestEqual(*(What + TEXT(", exposure")), Imagined.DeficitExposure, Need.DeficitExposure, 0.001f);
			++Compared;
		}
		// Changes since yesterday that the plan had to see coming.
		if (const FHorizonPlanCommitment& Plan = World.Plan(); Plan.NextDayIndex >= 2)
		{
			for (const FFactionNeedState& Need : World.Live().Needs)
			{
				const bool bBefore = FindNeed(Plan.Days[Plan.NextDayIndex - 2].ExpectedNeeds, Need.NeedId)->bTrackedIncomeStable;
				Started.FindOrAdd(Need.NeedId) += !bBefore && Need.bTrackedIncomeStable ? 1 : 0;
				Stopped.FindOrAdd(Need.NeedId) += bBefore && !Need.bTrackedIncomeStable ? 1 : 0;
			}
		}
	}

	TestTrue(TEXT("Most days were inside a plan"), Compared >= 60);
	TestTrue(TEXT("The crew rested on some days and worked on others"), IdleDays > 0 && IdleDays < 40);
	for (const FName NeedId : { FName(TEXT("Supply")), FName(TEXT("Warmth")) })
	{
		TestTrue(*FString::Printf(TEXT("%s: income became stable during a plan"), *NeedId.ToString()), Started.FindRef(NeedId) > 0);
		TestTrue(*FString::Printf(TEXT("%s: ...and stopped being stable during one"), *NeedId.ToString()), Stopped.FindRef(NeedId) > 0);
	}
	AddInfo(FString::Printf(TEXT("%d forecasts compared, %d idle days in 40."), Compared, IdleDays));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldForecastSurpriseTest,
	"LivingWorldSim.Planning.Forecast.RealSurprisesStillCount", LivingWorldForecastTests::ForecastTestFlags)

bool FLivingWorldForecastSurpriseTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldForecastTests;

	int32 Compared = 0;
	for (int32 Day = 1; Day <= 12; ++Day)
	{
		// The same faction twice. One of them loses its food overnight.
		const FStoresWorld Calm;
		const FStoresWorld Robbed;
		if (!TestTrue(TEXT("The worlds load"), Calm.Load() && Robbed.Load()))
		{
			return false;
		}
		Calm.Subsystem->RunMultipleDailySimulationTicks(Day);
		Robbed.Subsystem->RunMultipleDailySimulationTicks(Day);
		if (!Robbed.Plan().HasRemainingDays())
		{
			continue;
		}

		FLivingWorldSimulationSave Night;
		FString Error;
		TestTrue(TEXT("The night is reached"), Robbed.Subsystem->SaveSimulation(Night));
		for (FResourceState& Resource : Night.State.Factions[0].Resources)
		{
			Resource.CurrentAmount = Resource.ResourceId == TEXT("Food") ? 0.f : Resource.CurrentAmount;
		}
		TestTrue(TEXT("The food is gone"), Robbed.Subsystem->RestoreSimulation(Night, Error));

		Calm.Tick();
		Robbed.Tick();
		TestTrue(*FString::Printf(TEXT("Nothing happened after day %d, so the plan goes on"), Day),
			Calm.Plan().bLastCallFollowedCommitment);
		TestTrue(*FString::Printf(TEXT("A theft after day %d causes a new plan"), Day),
			Robbed.Plan().LastReplanReason.StartsWith(TEXT("needs drifted")));
		++Compared;
	}
	TestTrue(TEXT("Several nights were tried"), Compared >= 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldForecastMergingTest,
	"LivingWorldSim.Planning.Forecast.DifferentPastsAreNotMerged", LivingWorldForecastTests::ForecastTestFlags)

bool FLivingWorldForecastMergingTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldForecastTests;

	// Gathering today and resting tomorrow can leave the same stores as the other way
	// round, but not the same history, and so not the same future. The planner expands
	// equal states once. The diary keeps every schedule apart: each day it doubles, and
	// gathering adds to it, so it spells out who worked when. No need reads it. If only
	// equal futures are ever merged, it cannot lead to a better plan.
	int32 Tried = 0;
	int32 Helped = 0;
	for (int32 Food = 0; Food <= 24; ++Food)
	{
		for (const int32 History : { 0, 6, 12, 18 })
		{
			auto Score = [Food, History](const bool bDiary)
			{
				FLivingWorldPlannerTestFixture Fixture;
				UResourceDefinition* Stock = Fixture.AddResource(TEXT("Stock"));
				UResourceDefinition* Wanted = Fixture.AddResource(TEXT("Wanted"));
				UResourceDefinition* Diary = Fixture.AddResource(TEXT("Diary"), 0.f, 1.e6f);
				UNeedDefinition* Need = Fixture.AddNeed(TEXT("Supply"), Stock, Wanted);
				FStoresWorld::SetUp(*Need, 2, 0.f);
				UGoalDefinition* Goal = Fixture.AddGoal(TEXT("Supply"), Need);
				UActionDefinition* Gather = Fixture.AddAction(TEXT("Gather"), Goal);
				Gather->MinimumPlanScore = 0.f;
				Fixture.AddOutput(Gather, Stock, 6.f);
				Fixture.AddOutput(Gather, Diary, bDiary ? 1.f : 0.f);
				Fixture.CommitDefinitions(5, 4096, 4, 1);

				const TStrongObjectPtr<USimulationRuleDefinition> Eat(NewDefinition<USimulationRuleDefinition>());
				FStoresWorld::SetUp(*Eat, TEXT("Eat"), *Wanted, *Stock);
				const TStrongObjectPtr<USimulationRuleDefinition> Double(NewDefinition<USimulationRuleDefinition>());
				FStoresWorld::SetUp(*Double, TEXT("Double"), *Diary, *Diary);
				Double->AffectedAmountPerDriverUnit = 1.f;

				FFactionInstanceState Faction = Fixture.MakeFaction();
				Fixture.AddResourceState(Faction, Stock, Food);
				Fixture.AddResourceState(Faction, Wanted, 4.f);
				Fixture.AddResourceState(Faction, Diary, bDiary ? 1.f : 0.f);
				Fixture.AddMotivationState(Faction, Need, Goal, Gather);
				Faction.Needs[0].TrackedAmountHistory = { float(History), float(Food + 4), float(Food) };
				Faction.Needs[0].bTrackedIncomeStable = Food >= History;

				FHorizonPlannerInput Input;
				Input.Faction = &Faction;
				Input.PlanningData.NeedDefinitions = { Need };
				Input.PlanningData.GoalDefinitions = { Goal };
				Input.PlanningData.ActionDefinitions = { Gather };
				Input.PlanningData.SimulationRuleDefinitions = { Eat.Get(), Double.Get() };
				Input.Settings.HorizonTicks = 5;
				Input.Settings.MaxCandidatePlans = 4096;
				Input.Settings.MaxActionsPerPlan = 1;
				// The rollout finds most plans by itself and would hide a lost one.
				Input.Settings.bContinueWithGreedyRollout = false;
				return FHorizonPlanner().GeneratePlan(Input).PlanScore;
			};

			const float Merged = Score(false);
			const float Apart = Score(true);
			++Tried;
			Helped += Apart > Merged + 0.001f ? 1 : 0;
		}
	}
	TestEqual(*FString::Printf(TEXT("Cases of %d in which merging lost the best plan"), Tried), Helped, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldForecastFiveRegionTest,
	"LivingWorldSim.Planning.Forecast.FiveRegionReview", LivingWorldForecastTests::ForecastTestFlags)

bool FLivingWorldForecastFiveRegionTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldForecastTests;

	FLegacyArrays Plain;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Plain.Load()))
	{
		return false;
	}
	const FName MetricId = FKnowledgeModel::MakeMetricFactId(Plain.EvaluationRules[0]->MetricDefinition->ResourceId);
	const FExplorationContent Mapping;
	const FInvestigationContent Knowing(MetricId);
	for (UActionDefinition* Action : { Mapping.Survey.Get(), Knowing.Investigate.Get() })
	{
		Action->UnitStatRequirements = Plain.Actions[0]->UnitStatRequirements;
		Action->RequiredUnitTags = Plain.Actions[0]->RequiredUnitTags;
		Action->ResourceReservations = Plain.Actions[0]->ResourceReservations;
	}
	FLegacyArrays Exploring = Plain;
	Exploring.Resources.Append({ Mapping.Known.Get(), Mapping.Reachable.Get() });
	Exploring.Needs.Add(Mapping.Need.Get());
	Exploring.Goals.Add(Mapping.Goal.Get());
	Exploring.Actions.Add(Mapping.Survey.Get());
	FLegacyArrays Investigating = Exploring;
	Investigating.Resources.Append({ Knowing.Read.Get(), Knowing.Readable.Get(), Knowing.Fresh.Get(), Knowing.Refreshable.Get() });
	Investigating.Needs.Append({ Knowing.Discover.Get(), Knowing.Refresh.Get() });
	Investigating.Goals.Add(Knowing.Goal.Get());
	Investigating.Actions.Add(Knowing.Investigate.Get());

	const TStrongObjectPtr<UScenarioDefinition> Aware(
		DuplicateObject<UScenarioDefinition>(Plain.Scenario, GetTransientPackage()));
	Aware->SetFlags(RF_Transient);
	Aware->bEnableKnowledge = true;
	Aware->Knowledge.ContactCost = 6.f;

	struct FCase
	{
		const TCHAR* Name;
		const FLegacyArrays* Content;
		const UScenarioDefinition* Scenario;
	};
	const FCase Cases[] = {
		{ TEXT("Knowledge off"), &Plain, Plain.Scenario },
		{ TEXT("Knowledge on"), &Plain, Aware.Get() },
		{ TEXT("Surveys"), &Exploring, Aware.Get() },
		{ TEXT("Surveys and investigations"), &Investigating, Aware.Get() } };

	const FName FoodNeedId = Plain.Needs[0]->NeedId;
	const FName FoodId = Plain.Resources[0]->ResourceId;
	const FName StrengthId = Plain.Resources[1]->ResourceId;
	TArray<FString> Lines;
	for (const FCase& Case : Cases)
	{
		const TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Case.Content->Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		// The planner limits BP_SimRunner uses, as in the 30-day record.
		Subsystem->SetHorizonPlannerSettings(3, 1024, 5, 20);
		if (!TestTrue(TEXT("The scenario loads"), Subsystem->LoadScenarioDefinition(Case.Scenario)))
		{
			return false;
		}

		struct FOutcome
		{
			float Needs = 0.f, Exposure = 0.f;
			int32 HungryDays = 0, EmptyDays = 0, IdleDays = 0, WrongFood = 0, Plans = 0;
		};
		TMap<FName, FOutcome> Outcomes;
		TMap<FString, int32> Reasons;
		double DaySeconds = 0.0, PlanningSeconds = 0.0;
		int32 NewPlans = 0;
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			const FExpectations Expected = ReadExpectations(*Subsystem);
			double Began = FPlatformTime::Seconds();
			Subsystem->RunDailySimulationTick();
			DaySeconds += FPlatformTime::Seconds() - Began;
			const TArray<FFactionInstanceState> Factions = Subsystem->GetSimulationState().Factions;
			Began = FPlatformTime::Seconds();
			for (const FFactionInstanceState& Faction : Factions)
			{
				Subsystem->GenerateHorizonActionPlan(Faction);
			}
			PlanningSeconds += FPlatformTime::Seconds() - Began;

			for (const FFactionInstanceState& Faction : Factions)
			{
				FOutcome& Outcome = Outcomes.FindOrAdd(Faction.FactionId);
				const FHorizonPlanCommitment& Plan = *Subsystem->FindPlanCommitment(Faction.FactionId);
				const TArray<FFactionNeedState> Then = Expected.FindRef(Faction.FactionId);
				FString Drifter = TEXT("nothing");
				float Largest = 0.f;
				for (const FFactionNeedState& Need : Faction.Needs)
				{
					Outcome.Needs += FMath::Max(0.f, Need.Value);
					Outcome.Exposure += Need.DeficitExposure;
					Outcome.HungryDays += Need.NeedId == FoodNeedId && Need.Value > 0.f ? 1 : 0;
					if (const FFactionNeedState* Imagined = FindNeed(Then, Need.NeedId))
					{
						const float Change = FMath::Abs(Need.Value - Imagined->Value);
						// Nobody else touches a faction's food, so its forecast has no excuse.
						Outcome.WrongFood += Need.NeedId == FoodNeedId && Change > 0.01f ? 1 : 0;
						if (Change > Largest)
						{
							Largest = Change;
							Drifter = Need.NeedId.ToString();
						}
					}
				}
				for (const FResourceState& Resource : Faction.Resources)
				{
					Outcome.EmptyDays += Resource.ResourceId == FoodId && Resource.CurrentAmount <= 0.f ? 1 : 0;
				}
				Outcome.IdleDays += Plan.Days[Plan.NextDayIndex - 1].ActionIds.IsEmpty() && Faction.ActiveActions.IsEmpty() ? 1 : 0;
				if (!Plan.bLastCallFollowedCommitment)
				{
					const FString& Reason = Plan.LastReplanReason;
					++NewPlans;
					++Outcome.Plans;
					++Reasons.FindOrAdd(
						Reason.StartsWith(TEXT("needs drifted")) ? TEXT("total drift, mostly ") + Drifter :
						Reason.StartsWith(TEXT("need ")) ? Reason.Left(Reason.Find(TEXT(" is "))) + TEXT(" alone") :
						Reason.StartsWith(TEXT("committed action")) ? FString(TEXT("action impossible or pointless")) : Reason);
				}
			}
		}

		Reasons.KeySort([](const FString& A, const FString& B) { return A < B; });
		FString ReasonText;
		for (const TPair<FString, int32>& Reason : Reasons)
		{
			ReasonText += FString::Printf(TEXT(", %s %d"), *Reason.Key, Reason.Value);
		}
		Lines.Add(FString::Printf(TEXT("%s | %d new plans in 120 faction days%s | a day %.1f ms | planning all from scratch %.1f ms"),
			Case.Name, NewPlans, *ReasonText, DaySeconds * 1000.0 / 30.0, PlanningSeconds * 1000.0 / 30.0));
		for (const FFactionInstanceState& Faction : Subsystem->GetSimulationState().Factions)
		{
			const FOutcome& Outcome = Outcomes[Faction.FactionId];
			float Food = 0.f, Strength = 0.f;
			for (const FResourceState& Resource : Faction.Resources)
			{
				Food = Resource.ResourceId == FoodId ? Resource.CurrentAmount : Food;
				Strength = Resource.ResourceId == StrengthId ? Resource.CurrentAmount : Strength;
			}
			TMap<FName, float> Units;
			for (const FWorldUnitGroupState& Group : Subsystem->GetSimulationState().UnitGroups)
			{
				if (Group.OwningFactionId == Faction.FactionId)
				{
					Units.FindOrAdd(Group.UnitTypeId) += Group.Count;
				}
			}
			Units.KeySort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
			FString UnitText;
			for (const TPair<FName, float>& Unit : Units)
			{
				UnitText += FString::Printf(TEXT(" %s %.0f"), *Unit.Key.ToString(), Unit.Value);
			}
			Lines.Add(FString::Printf(
				TEXT("  %-8s | unmet needs per day %.2f | exposure per day %.2f | days short of food %d, without any %d | idle days %d | new plans %d | wrong food forecasts %d | ends with food %.0f, strength %.0f,%s"),
				*Faction.FactionId.ToString(), Outcome.Needs / 30.f, Outcome.Exposure / 30.f, Outcome.HungryDays, Outcome.EmptyDays,
				Outcome.IdleDays, Outcome.Plans, Outcome.WrongFood, Food, Strength, *UnitText));
			TestEqual(*FString::Printf(TEXT("%s, %s: mornings on which food was not as forecast"), Case.Name, *Faction.FactionId.ToString()),
				Outcome.WrongFood, 0);
		}
	}
	for (const FString& Line : Lines)
	{
		AddInfo(Line);
	}
	FFileHelper::SaveStringArrayToFile(Lines, *(FPaths::ProjectSavedDir() / TEXT("LivingWorldSim/ForecastReview.txt")));
	return true;
}

#endif
