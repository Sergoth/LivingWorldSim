#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTestFixtures.h"
#include "Simulation/PlanningModel.h"

namespace LivingWorldHorizonPlannerTests
{
	struct FBasicMotivation
	{
		UResourceDefinition* Baseline = nullptr;
		UResourceDefinition* Target = nullptr;
		UNeedDefinition* Need = nullptr;
		UGoalDefinition* Goal = nullptr;
	};

	FBasicMotivation AddBasicMotivation(
		FLivingWorldPlannerTestFixture& Fixture
	)
	{
		FBasicMotivation Result;
		Result.Baseline = Fixture.AddResource(TEXT("Population"));
		Result.Target = Fixture.AddResource(TEXT("Food"));
		Result.Need = Fixture.AddNeed(
			TEXT("FoodSecurity"),
			Result.Target,
			Result.Baseline
		);
		Result.Goal = Fixture.AddGoal(
			TEXT("IncreaseFood"),
			Result.Need
		);
		return Result;
	}

	FFactionInstanceState MakeMotivatedFaction(
		FLivingWorldPlannerTestFixture& Fixture,
		const FBasicMotivation& Motivation,
		UActionDefinition* Action,
		float TargetAmount = 0.0f,
		float BaselineAmount = 10.0f
	)
	{
		FFactionInstanceState Faction = Fixture.MakeFaction();
		Fixture.AddResourceState(
			Faction,
			Motivation.Baseline,
			BaselineAmount
		);
		Fixture.AddResourceState(
			Faction,
			Motivation.Target,
			TargetAmount
		);
		Fixture.AddMotivationState(
			Faction,
			Motivation.Need,
			Motivation.Goal,
			Action
		);
		return Faction;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldEmptyPlanIsSafeTest,
	"LivingWorldSim.Planning.Horizon.EmptyPlanIsSafe",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldEmptyPlanIsSafeTest::RunTest(const FString& Parameters)
{
	FLivingWorldPlannerTestFixture Fixture;
	Fixture.CommitDefinitions();

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(Fixture.MakeFaction());

	TestEqual(TEXT("An empty scenario produces no actions"), Plan.Actions.Num(), 0);
	TestTrue(TEXT("The empty plan has a finite score"), FMath::IsFinite(Plan.PlanScore));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldHorizonPlannerFacadeParityTest,
	"LivingWorldSim.Planning.Horizon.FacadeMatchesDirectPlanner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldHorizonPlannerFacadeParityTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	const FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Gather
	);
	const FFactionActionPlan DirectPlan = Fixture.GeneratePlan(Faction);
	const FFactionActionPlan FacadePlan = Fixture.GenerateFacadePlan(Faction);

	TestEqual(
		TEXT("The Blueprint-facing subsystem facade matches the direct planner"),
		Fixture.FingerprintPlan(FacadePlan),
		Fixture.FingerprintPlan(DirectPlan)
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldSingleValidActionTest,
	"LivingWorldSim.Planning.Horizon.SingleValidAction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldSingleValidActionTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Gather
		));

	TestEqual(
		*FString::Printf(TEXT("Expected one action, got %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);

	if (Plan.Actions.Num() == 1)
	{
		TestEqual(
			TEXT("The only useful action is selected"),
			Plan.Actions[0].ActionId,
			FName(TEXT("GatherFood"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRejectsUnaffordableActionTest,
	"LivingWorldSim.Planning.Horizon.RejectsUnaffordableAction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldRejectsUnaffordableActionTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal);
	Fixture.AddCost(BuyFood, Currency, 6.0f);
	Fixture.AddOutput(BuyFood, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		BuyFood
	);
	Fixture.AddResourceState(Faction, Currency, 5.0f);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Unaffordable action must be rejected: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		0
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDoesNotDoubleSpendResourcesTest,
	"LivingWorldSim.Planning.Horizon.DoesNotDoubleSpendResources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldDoesNotDoubleSpendResourcesTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal);
	Fixture.AddCost(BuyFood, Currency, 6.0f);
	Fixture.AddOutput(BuyFood, Motivation.Target, 5.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		BuyFood
	);
	Fixture.AddResourceState(Faction, Currency, 10.0f);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Only one six-unit purchase can use a ten-unit budget: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRespectsResourceReservationsTest,
	"LivingWorldSim.Planning.Horizon.RespectsResourceReservations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldRespectsResourceReservationsTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Labor = Fixture.AddResource(TEXT("Labor"));
	UActionDefinition* Work =
		Fixture.AddAction(TEXT("Work"), Motivation.Goal, 2);
	Fixture.AddReservation(Work, Labor, 6.0f);
	Fixture.AddOutput(Work, Motivation.Target, 5.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Work
	);
	Fixture.AddResourceState(Faction, Labor, 10.0f);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Only one action can reserve six of ten labor: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRejectsUnmetUnitRequirementTest,
	"LivingWorldSim.Planning.Horizon.RejectsUnmetUnitRequirement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldRejectsUnmetUnitRequirementTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UStatDefinition* LaborStat = Fixture.AddStat(TEXT("Labor"));
	UActionDefinition* Work =
		Fixture.AddAction(TEXT("SkilledWork"), Motivation.Goal, 2);
	Fixture.AddUnitStatRequirement(Work, LaborStat, 1.0f);
	Fixture.AddOutput(Work, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions();

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Work
		));

	TestEqual(
		*FString::Printf(TEXT("An action requiring absent units must be rejected: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		0
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDoesNotDoubleAssignUnitsTest,
	"LivingWorldSim.Planning.Horizon.DoesNotDoubleAssignUnits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldDoesNotDoubleAssignUnitsTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UStatDefinition* LaborStat = Fixture.AddStat(TEXT("Labor"));
	UUnitDefinition* Worker =
		Fixture.AddUnit(TEXT("Worker"), LaborStat, 1.0f);
	UActionDefinition* Work =
		Fixture.AddAction(TEXT("SkilledWork"), Motivation.Goal, 2);
	Fixture.AddUnitStatRequirement(Work, LaborStat, 1.0f);
	Fixture.AddOutput(Work, Motivation.Target, 5.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	TestTrue(
		TEXT("The fixture can seed one worker through the public scenario API"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), Worker, 1.0f)
	);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Work
		));

	TestEqual(
		*FString::Printf(TEXT("One worker cannot be assigned to two concurrent actions: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerDoesNotMutateInputTest,
	"LivingWorldSim.Planning.Horizon.DoesNotMutateInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerDoesNotMutateInputTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Gather
	);
	const FString Before =
		FLivingWorldPlannerTestFixture::FingerprintFaction(Faction);

	Fixture.GeneratePlan(Faction);

	const FString After =
		FLivingWorldPlannerTestFixture::FingerprintFaction(Faction);
	TestEqual(TEXT("Planning does not mutate the supplied faction"), After, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerRespectsMaximumPlanLengthTest,
	"LivingWorldSim.Planning.Horizon.RespectsMaximumPlanLength",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerRespectsMaximumPlanLengthTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 1.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Gather
		));

	TestTrue(
		*FString::Printf(TEXT("Plan must contain at most two actions: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num() <= 2
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerIsDeterministicTest,
	"LivingWorldSim.Planning.Horizon.IsDeterministic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerIsDeterministicTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* GatherB =
		Fixture.AddAction(TEXT("GatherFoodB"), Motivation.Goal);
	UActionDefinition* GatherA =
		Fixture.AddAction(TEXT("GatherFoodA"), Motivation.Goal);
	Fixture.AddOutput(GatherA, Motivation.Target, 5.0f);
	Fixture.AddOutput(GatherB, Motivation.Target, 5.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		GatherB
	);
	Fixture.AddActionState(
		Faction,
		Motivation.Goal,
		GatherA
	);

	const FString First =
		Fixture.FingerprintPlan(Fixture.GeneratePlan(Faction));
	const FString Second =
		Fixture.FingerprintPlan(Fixture.GeneratePlan(Faction));

	TestEqual(TEXT("Identical planning inputs produce identical output"), Second, First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerPrefersGreaterImmediateBenefitTest,
	"LivingWorldSim.Planning.Horizon.Characterization.PrefersGreaterImmediateBenefit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerPrefersGreaterImmediateBenefitTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Small =
		Fixture.AddAction(TEXT("SmallGather"), Motivation.Goal);
	UActionDefinition* Large =
		Fixture.AddAction(TEXT("LargeGather"), Motivation.Goal);
	Fixture.AddOutput(Small, Motivation.Target, 4.0f);
	Fixture.AddOutput(Large, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Small
	);
	Fixture.AddActionState(Faction, Motivation.Goal, Large);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Expected one selected action: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);

	if (Plan.Actions.Num() == 1)
	{
		TestEqual(
			TEXT("The action with the larger immediate outcome is preferred"),
			Plan.Actions[0].ActionId,
			FName(TEXT("LargeGather"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerUsesStableTieBreakTest,
	"LivingWorldSim.Planning.Horizon.Characterization.UsesStableActionIdTieBreak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerUsesStableTieBreakTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* ActionB =
		Fixture.AddAction(TEXT("ActionB"), Motivation.Goal);
	UActionDefinition* ActionA =
		Fixture.AddAction(TEXT("ActionA"), Motivation.Goal);
	Fixture.AddOutput(ActionA, Motivation.Target, 10.0f);
	Fixture.AddOutput(ActionB, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		ActionB
	);
	Fixture.AddActionState(Faction, Motivation.Goal, ActionA);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Expected one selected action: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);

	if (Plan.Actions.Num() == 1)
	{
		TestEqual(
			TEXT("Equal candidates are ordered by ActionId"),
			Plan.Actions[0].ActionId,
			FName(TEXT("ActionA"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerBuildsImmediateResourceChainTest,
	"LivingWorldSim.Planning.Horizon.Characterization.BuildsImmediateResourceChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerBuildsImmediateResourceChainTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UActionDefinition* Earn =
		Fixture.AddAction(TEXT("EarnCurrency"), Motivation.Goal, 0);
	UActionDefinition* Buy =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal, 0);
	Fixture.AddOutput(Earn, Currency, 5.0f);
	Fixture.AddCost(Buy, Currency, 5.0f);
	Fixture.AddOutput(Buy, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Earn
	);
	Fixture.AddResourceState(Faction, Currency, 0.0f);
	Fixture.AddActionState(Faction, Motivation.Goal, Buy);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Expected a two-action enabling chain: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		2
	);

	if (Plan.Actions.Num() == 2)
	{
		TestEqual(
			TEXT("The enabling action comes first"),
			Plan.Actions[0].ActionId,
			FName(TEXT("EarnCurrency"))
		);
		TestEqual(
			TEXT("The newly affordable action follows"),
			Plan.Actions[1].ActionId,
			FName(TEXT("BuyFood"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerValuesMultiDayCompletionTest,
	"LivingWorldSim.Planning.Horizon.Characterization.ValuesMultiDayCompletionWithinHorizon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerValuesMultiDayCompletionTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Farm =
		Fixture.AddAction(TEXT("Farm"), Motivation.Goal, 3);
	Fixture.AddOutput(Farm, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Farm
		));

	TestEqual(
		*FString::Printf(TEXT("An action completing on the horizon boundary is valued: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerValuesCompletionBeyondDecisionHorizonTest,
	"LivingWorldSim.Planning.Horizon.ValuesCompletionBeyondDecisionHorizon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerValuesCompletionBeyondDecisionHorizonTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Farm =
		Fixture.AddAction(TEXT("Farm"), Motivation.Goal, 4);
	Fixture.AddOutput(Farm, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Farm
		));

	TestEqual(
		*FString::Printf(TEXT("A multi-day action that completes after the last decision day is still valued by its completion: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerCandidateBudgetIncludesRootTest,
	"LivingWorldSim.Planning.Horizon.Characterization.CandidateBudgetIncludesRoot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerCandidateBudgetIncludesRootTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 1, 4, 1);

	const FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Gather
	);
	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	FHorizonPlannerSettings IdleSettings = Fixture.MakePlannerSettings();
	IdleSettings.bContinueWithGreedyRollout = false;
	TestEqual(
		TEXT("Without the greedy continuation, the root alone plans nothing"),
		Fixture.GeneratePlan(Faction, IdleSettings).Actions.Num(),
		0
	);

	// The root consumes the entire budget, so nothing is searched; the plan is
	// the root's greedy continuation, which still gathers today.
	TestEqual(
		TEXT("With a candidate budget of one, the plan is the root's greedy continuation"),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerBuildsDelayedEnablingChainTest,
	"LivingWorldSim.Planning.Horizon.BuildsDelayedEnablingChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerBuildsDelayedEnablingChainTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UActionDefinition* Earn =
		Fixture.AddAction(TEXT("EarnCurrency"), Motivation.Goal, 1);
	UActionDefinition* Buy =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal, 0);
	Fixture.AddOutput(Earn, Currency, 5.0f);
	Fixture.AddCost(Buy, Currency, 5.0f);
	Fixture.AddOutput(Buy, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 2);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Earn
	);
	Fixture.AddResourceState(Faction, Currency, 0.0f);
	Fixture.AddActionState(Faction, Motivation.Goal, Buy);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestTrue(
		*FString::Printf(TEXT("The planner starts a one-day enabling action today so it can use the result tomorrow: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num() >= 1
	);

	if (Plan.Actions.Num() >= 1)
	{
		TestEqual(
			TEXT("Today's first action is the enabling action"),
			Plan.Actions[0].ActionId,
			FName(TEXT("EarnCurrency"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerDoesNotReverseUnitConversionsTest,
	"LivingWorldSim.Planning.Horizon.ReversalMustBeatTheDecisionItUndoes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerDoesNotReverseUnitConversionsTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UUnitDefinition* UnitA = Fixture.AddUnit(TEXT("UnitA"), nullptr, 0.0f);
	UUnitDefinition* UnitB = Fixture.AddUnit(TEXT("UnitB"), nullptr, 0.0f);

	// Each conversion pays out on its own, so a planner that only adds up
	// outputs would convert A to B and straight back again to collect both.
	// Converting back pays less than the conversion it undoes, so the round
	// trip is not worth it once the reversal is priced.
	UActionDefinition* AToB =
		Fixture.AddAction(TEXT("ConvertAToB"), Motivation.Goal, 0);
	UActionDefinition* BToA =
		Fixture.AddAction(TEXT("ConvertBToA"), Motivation.Goal, 1);
	Fixture.AddOutput(AToB, Motivation.Target, 3.0f);
	Fixture.AddOutput(BToA, Motivation.Target, 2.0f);

	FUnitConversionAmount Forward;
	Forward.FromUnit = UnitA;
	Forward.ToUnit = UnitB;
	Forward.Count = 1.0f;
	AToB->UnitConversions.Add(Forward);

	FUnitConversionAmount Backward;
	Backward.FromUnit = UnitB;
	Backward.ToUnit = UnitA;
	Backward.Count = 1.0f;
	BToA->UnitConversions.Add(Backward);

	Fixture.CommitDefinitions(3, 256, 4, 4);

	TestTrue(
		TEXT("The fixture can seed one unit through the public scenario API"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), UnitA, 1.0f)
	);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		AToB
	);
	Fixture.AddActionState(Faction, Motivation.Goal, BToA);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	bool bHasForward = false;
	bool bHasBackward = false;

	for (const FPlannedFactionAction& Action : Plan.Actions)
	{
		bHasForward |= Action.ActionId == FName(TEXT("ConvertAToB"));
		bHasBackward |= Action.ActionId == FName(TEXT("ConvertBToA"));
	}

	TestTrue(
		*FString::Printf(TEXT("The available conversion is still used: %s"), *Fixture.DescribePlan(Plan)),
		bHasForward
	);
	TestFalse(
		*FString::Printf(TEXT("A plan does not undo a conversion for less than it was worth: %s"), *Fixture.DescribePlan(Plan)),
		bHasForward && bHasBackward
	);

	// Nothing is forbidden: when converting back is worth far more than the
	// conversion it undoes, the plan does it.
	BToA->ResourceOutputs[0].Amount = 9.0f;
	const FFactionActionPlan Lucrative = Fixture.GeneratePlan(Faction);
	bool bLucrativeBackward = false;

	for (const FPlannedFactionAction& Action : Lucrative.Actions)
	{
		bLucrativeBackward |= Action.ActionId == FName(TEXT("ConvertBToA"));
	}

	TestTrue(
		*FString::Printf(TEXT("A clearly better reversal is still taken: %s"), *Fixture.DescribePlan(Lucrative)),
		bLucrativeBackward
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerIgnoresBaseUtilityWeightTest,
	"LivingWorldSim.Planning.Horizon.KnownIssue.IgnoresBaseUtilityWeight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerIgnoresBaseUtilityWeightTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* LowWeight =
		Fixture.AddAction(TEXT("ActionA"), Motivation.Goal);
	UActionDefinition* HighWeight =
		Fixture.AddAction(TEXT("ActionB"), Motivation.Goal);
	LowWeight->BaseUtilityWeight = 0.0f;
	HighWeight->BaseUtilityWeight = 100.0f;
	Fixture.AddOutput(LowWeight, Motivation.Target, 10.0f);
	Fixture.AddOutput(HighWeight, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		LowWeight
	);
	Fixture.AddActionState(Faction, Motivation.Goal, HighWeight);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Expected one selected action: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);

	if (Plan.Actions.Num() == 1)
	{
		TestEqual(
			TEXT("BaseUtilityWeight currently does not affect horizon selection, leaving the ActionId tie-break to choose ActionA"),
			Plan.Actions[0].ActionId,
			FName(TEXT("ActionA"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerIgnoresSuccessChanceTest,
	"LivingWorldSim.Planning.Horizon.KnownIssue.IgnoresSuccessChance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerIgnoresSuccessChanceTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Certain =
		Fixture.AddAction(TEXT("CertainGather"), Motivation.Goal);
	UActionDefinition* Impossible =
		Fixture.AddAction(TEXT("ImpossibleGather"), Motivation.Goal);
	Certain->SuccessChance = 1.0f;
	Impossible->SuccessChance = 0.0f;
	Fixture.AddOutput(Certain, Motivation.Target, 5.0f);
	Fixture.AddOutput(Impossible, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	FFactionInstanceState Faction = MakeMotivatedFaction(
		Fixture,
		Motivation,
		Certain
	);
	Fixture.AddActionState(Faction, Motivation.Goal, Impossible);

	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction);

	TestEqual(
		*FString::Printf(TEXT("Expected one selected action: %s"), *Fixture.DescribePlan(Plan)),
		Plan.Actions.Num(),
		1
	);

	if (Plan.Actions.Num() == 1)
	{
		TestEqual(
			TEXT("SuccessChance currently does not affect horizon selection"),
			Plan.Actions[0].ActionId,
			FName(TEXT("ImpossibleGather"))
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlannerIgnoresGoalActivationThresholdTest,
	"LivingWorldSim.Planning.Horizon.KnownIssue.IgnoresGoalMinimumActivationScore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlannerIgnoresGoalActivationThresholdTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	Motivation.Goal->MinimumActivationScore = 200.0f;
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionActionPlan Plan =
		Fixture.GeneratePlan(MakeMotivatedFaction(
			Fixture,
			Motivation,
			Gather
		));

	TestEqual(
		TEXT("The current evaluator does not enforce the goal's MinimumActivationScore"),
		Plan.Actions.Num(),
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDayDiscountTest,
	"LivingWorldSim.Planning.Horizon.DayDiscountWeightsNearDaysMore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldDayDiscountTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionInstanceState Faction =
		MakeMotivatedFaction(Fixture, Motivation, Gather);

	FHorizonPlannerSettings Undiscounted = Fixture.MakePlannerSettings();
	Undiscounted.DayDiscountFactor = 1.0f;
	FHorizonPlannerSettings Discounted = Fixture.MakePlannerSettings();
	Discounted.DayDiscountFactor = 0.5f;

	const FFactionActionPlan UndiscountedPlan =
		Fixture.GeneratePlan(Faction, Undiscounted);
	const FFactionActionPlan DiscountedPlan =
		Fixture.GeneratePlan(Faction, Discounted);

	TestTrue(TEXT("The undiscounted plan has a positive score"), UndiscountedPlan.PlanScore > 0.0f);
	TestTrue(TEXT("The discounted plan has a positive score"), DiscountedPlan.PlanScore > 0.0f);
	TestTrue(
		*FString::Printf(
			TEXT("Discounting later days lowers the value of a lasting gain (%.2f vs %.2f)"),
			DiscountedPlan.PlanScore,
			UndiscountedPlan.PlanScore
		),
		DiscountedPlan.PlanScore < UndiscountedPlan.PlanScore
	);
	auto ActionIds = [](const FFactionActionPlan& Plan)
	{
		TArray<FString> Ids;

		for (const FPlannedFactionAction& Action : Plan.Actions)
		{
			Ids.Add(Action.ActionId.ToString());
		}

		return FString::Join(Ids, TEXT(","));
	};

	TestEqual(
		TEXT("The discount does not change which action is worth taking today"),
		ActionIds(DiscountedPlan),
		ActionIds(UndiscountedPlan)
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldCommitmentFollowsPlanTest,
	"LivingWorldSim.Planning.Horizon.Commitment.FollowsPlanUntilItRunsOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldCommitmentFollowsPlanTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	// The only action needs a resource the faction never has, so the plan is
	// "do nothing" and the world does not change between days.
	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Coin = Fixture.AddResource(TEXT("Coin"));
	UActionDefinition* Buy =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal);
	Fixture.AddCost(Buy, Coin, 5.0f);
	Fixture.AddOutput(Buy, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionInstanceState Faction =
		MakeMotivatedFaction(Fixture, Motivation, Buy);
	const FHorizonPlannerSettings Settings = Fixture.MakePlannerSettings();
	FHorizonPlanCommitment Commitment;

	Fixture.GeneratePlan(Faction, Settings, &Commitment);
	TestFalse(TEXT("Day 1 searches because there is no plan yet"), Commitment.bLastCallFollowedCommitment);
	TestEqual(TEXT("The plan covers every decision day"), Commitment.Days.Num(), 3);
	TestEqual(TEXT("The next call executes plan day 2"), Commitment.NextDayIndex, 1);

	Fixture.GeneratePlan(Faction, Settings, &Commitment);
	TestTrue(TEXT("Day 2 follows the unchanged plan"), Commitment.bLastCallFollowedCommitment);

	Fixture.GeneratePlan(Faction, Settings, &Commitment);
	TestTrue(TEXT("Day 3 follows the unchanged plan"), Commitment.bLastCallFollowedCommitment);

	Fixture.GeneratePlan(Faction, Settings, &Commitment);
	TestFalse(TEXT("Day 4 replans because the plan ran out"), Commitment.bLastCallFollowedCommitment);
	TestTrue(
		*FString::Printf(TEXT("Replan reason names completion: %s"), *Commitment.LastReplanReason),
		Commitment.LastReplanReason.Contains(TEXT("completed"))
	);

	FHorizonPlannerSettings Disabled = Settings;
	Disabled.bEnablePlanCommitment = false;
	FHorizonPlanCommitment Untouched;
	Fixture.GeneratePlan(Faction, Disabled, &Untouched);
	TestEqual(TEXT("A disabled commitment is left untouched"), Untouched.Days.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldCommitmentReplansOnDriftTest,
	"LivingWorldSim.Planning.Horizon.Commitment.ReplansWhenNeedsDrift",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldCommitmentReplansOnDriftTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UActionDefinition* Gather =
		Fixture.AddAction(TEXT("GatherFood"), Motivation.Goal);
	Fixture.AddOutput(Gather, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	// The plan expects food to rise after today's gathering. Planning again from
	// the same (ungathered) state means the world did not go as forecast.
	const FFactionInstanceState Faction =
		MakeMotivatedFaction(Fixture, Motivation, Gather);

	FHorizonPlannerSettings Settings = Fixture.MakePlannerSettings();
	FHorizonPlanCommitment Commitment;
	Fixture.GeneratePlan(Faction, Settings, &Commitment);
	Fixture.GeneratePlan(Faction, Settings, &Commitment);

	TestFalse(TEXT("A large forecast miss triggers a replan"), Commitment.bLastCallFollowedCommitment);
	TestTrue(
		*FString::Printf(TEXT("Replan reason names the drift: %s"), *Commitment.LastReplanReason),
		Commitment.LastReplanReason.Contains(TEXT("drifted"))
	);
	TestTrue(TEXT("The measured drift exceeds the threshold"), Commitment.LastNeedChange > Settings.ReplanNeedChangeThreshold);

	// With a tolerance wide enough to accept the miss, the faction keeps its plan.
	Settings.ReplanNeedChangeThreshold = 1.0e6f;
	FHorizonPlanCommitment Tolerant;
	Fixture.GeneratePlan(Faction, Settings, &Tolerant);
	Fixture.GeneratePlan(Faction, Settings, &Tolerant);
	TestTrue(TEXT("Drift within tolerance keeps the plan"), Tolerant.bLastCallFollowedCommitment);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldCommitmentReplansWhenInfeasibleTest,
	"LivingWorldSim.Planning.Horizon.Commitment.ReplansWhenActionInfeasible",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldCommitmentReplansWhenInfeasibleTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UResourceDefinition* Coin = Fixture.AddResource(TEXT("Coin"));
	UActionDefinition* Buy =
		Fixture.AddAction(TEXT("BuyFood"), Motivation.Goal);
	Fixture.AddCost(Buy, Coin, 5.0f);
	Fixture.AddOutput(Buy, Motivation.Target, 10.0f);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	const FFactionInstanceState Faction =
		MakeMotivatedFaction(Fixture, Motivation, Buy);

	// A plan made when the faction could still pay, scheduling a purchase for
	// today. The faction has no coin now, so the step cannot be taken.
	FHorizonPlanCommitment Commitment;
	Commitment.Days.SetNum(2);
	Commitment.Days[1].ActionIds.Add(Buy->ActionId);
	Commitment.NextDayIndex = 1;

	FHorizonPlannerSettings Settings = Fixture.MakePlannerSettings();
	Settings.ReplanNeedChangeThreshold = 1.0e6f;
	const FFactionActionPlan Plan = Fixture.GeneratePlan(Faction, Settings, &Commitment);

	TestFalse(TEXT("An infeasible committed action triggers a replan"), Commitment.bLastCallFollowedCommitment);
	TestTrue(
		*FString::Printf(TEXT("Replan reason names the infeasible action: %s"), *Commitment.LastReplanReason),
		Commitment.LastReplanReason.Contains(TEXT("no longer feasible"))
	);
	TestEqual(TEXT("The replanned day does not include the unaffordable action"), Plan.Actions.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldConversionMemoryTest,
	"LivingWorldSim.Planning.Horizon.ConversionMemoryPricesReversals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldConversionMemoryTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldHorizonPlannerTests;

	FLivingWorldPlannerTestFixture Fixture;
	const FBasicMotivation Motivation = AddBasicMotivation(Fixture);
	UUnitDefinition* UnitA = Fixture.AddUnit(TEXT("UnitA"), nullptr, 0.0f);
	UUnitDefinition* UnitB = Fixture.AddUnit(TEXT("UnitB"), nullptr, 0.0f);

	// Converting B back into A is mildly useful on its own.
	UActionDefinition* BToA =
		Fixture.AddAction(TEXT("ConvertBToA"), Motivation.Goal, 0);
	Fixture.AddOutput(BToA, Motivation.Target, 3.0f);
	FUnitConversionAmount Backward;
	Backward.FromUnit = UnitB;
	Backward.ToUnit = UnitA;
	Backward.Count = 1.0f;
	BToA->UnitConversions.Add(Backward);
	Fixture.CommitDefinitions(3, 64, 4, 1);

	TestTrue(
		TEXT("The fixture can seed one unit through the public scenario API"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), UnitB, 1.0f)
	);

	const FFactionInstanceState Faction =
		MakeMotivatedFaction(Fixture, Motivation, BToA);
	const FHorizonPlannerSettings Settings = Fixture.MakePlannerSettings();

	auto UsesReversal = [](const FFactionActionPlan& Plan)
	{
		for (const FPlannedFactionAction& Action : Plan.Actions)
		{
			if (Action.ActionId == FName(TEXT("ConvertBToA")))
			{
				return true;
			}
		}

		return false;
	};

	const FFactionActionPlan Fresh = Fixture.GeneratePlan(Faction, Settings);
	TestTrue(TEXT("Without memory the useful conversion is taken"), UsesReversal(Fresh));

	// Yesterday the faction judged converting A into B to be worth a lot.
	FHorizonConversionMemory Memory;
	Memory.FromUnitTypeId = UnitA->UnitTypeId;
	Memory.ToUnitTypeId = UnitB->UnitTypeId;
	Memory.Value = 1000.0f;
	Memory.DaysAgo = 1;

	const FFactionActionPlan Recent =
		Fixture.GeneratePlan(Faction, Settings, nullptr, {Memory});
	TestFalse(
		*FString::Printf(TEXT("Undoing a recent, highly valued decision is not worth it: %s"), *Fixture.DescribePlan(Recent)),
		UsesReversal(Recent)
	);

	// Long ago, the same decision barely weighs on the choice any more.
	Memory.DaysAgo = 200;
	const FFactionActionPlan Old =
		Fixture.GeneratePlan(Faction, Settings, nullptr, {Memory});
	TestTrue(TEXT("An old decision no longer stops a useful change"), UsesReversal(Old));

	// And a decision that was barely worth anything does not hold the faction back.
	Memory.DaysAgo = 1;
	Memory.Value = 0.01f;
	const FFactionActionPlan Weak =
		Fixture.GeneratePlan(Faction, Settings, nullptr, {Memory});
	TestTrue(TEXT("A marginal past decision does not block a better one"), UsesReversal(Weak));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldNeedDeficitExposureTest,
	"LivingWorldSim.Planning.Needs.DeficitExposureGrowsWithShortfallAndRisk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldNeedDeficitExposureTest::RunTest(const FString& Parameters)
{
	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Baseline = Fixture.AddResource(TEXT("Population"));
	UResourceDefinition* Target = Fixture.AddResource(TEXT("Food"));
	UResourceDefinition* Risk = Fixture.AddResource(TEXT("Threat"));
	UNeedDefinition* Need = Fixture.AddNeed(TEXT("FoodSecurity"), Target, Baseline);

	auto Evaluate =
		[&](const float TargetAmount, const float RiskAmount)
		{
			TArray<FFactionNeedState> Needs;
			Needs.AddDefaulted_GetRef().NeedId = Need->NeedId;
			TArray<FResourceState> Resources;

			auto AddState = [&Resources](UResourceDefinition* Definition, const float Amount)
			{
				FResourceState& State = Resources.AddDefaulted_GetRef();
				State.Resource = Definition;
				State.ResourceId = Definition->ResourceId;
				State.CurrentAmount = Amount;
			};

			AddState(Baseline, 10.f);
			AddState(Target, TargetAmount);
			AddState(Risk, RiskAmount);

			TArray<TObjectPtr<UNeedDefinition>> Definitions;
			Definitions.Add(Need);
			FPlanningModel::EvaluateNeeds(Needs, Resources, Definitions, false);
			return Needs[0].DeficitExposure;
		};

	// Default curve: weight 1, exponent 2, scale 100.
	TestEqual(TEXT("Nothing is exposed at the desired coverage"), Evaluate(10.f, 0.f), 0.f);
	TestEqual(TEXT("Half covered costs a quarter of the scale per day"), Evaluate(5.f, 0.f), 25.f, 0.01f);
	TestEqual(TEXT("Fully uncovered costs the whole scale per day"), Evaluate(0.f, 0.f), 100.f, 0.01f);
	TestTrue(TEXT("The cost is convex in the shortfall"), Evaluate(5.f, 0.f) * 2.f < Evaluate(0.f, 0.f));

	Need->DeficitExposureRiskResource = Risk;
	Need->DeficitExposureRiskScale = 0.1f;
	TestEqual(TEXT("Risk scales the exposure"), Evaluate(5.f, 10.f), 50.f, 0.01f);
	TestEqual(TEXT("Without risk present the base cost remains"), Evaluate(5.f, 0.f), 25.f, 0.01f);

	Need->DeficitExposureWeight = 0.f;
	TestEqual(TEXT("A zero weight disables exposure"), Evaluate(0.f, 10.f), 0.f);
	return true;
}

#endif
