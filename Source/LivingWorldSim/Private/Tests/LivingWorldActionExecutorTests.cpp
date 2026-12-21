#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTestFixtures.h"

namespace LivingWorldActionExecutorTests
{
	FFactionActionPlan MakePlan(FName ActionId, int32 Repetitions = 1)
	{
		FFactionActionPlan Plan;

		for (int32 Index = 0; Index < Repetitions; ++Index)
		{
			FPlannedFactionAction Action;
			Action.ActionId = ActionId;
			Plan.Actions.Add(Action);
		}

		return Plan;
	}

	float GetResourceAmount(
		const FFactionInstanceState& Faction,
		FName ResourceId
	)
	{
		for (const FResourceState& Resource : Faction.Resources)
		{
			if (Resource.ResourceId == ResourceId)
			{
				return Resource.CurrentAmount;
			}
		}

		return 0.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorAppliesInstantActionTest,
	"LivingWorldSim.Execution.AppliesInstantAction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorAppliesInstantActionTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), nullptr, 0);
	Fixture.AddCost(BuyFood, Currency, 6.f);
	Fixture.AddOutput(BuyFood, Food, 5.f);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Currency, 10.f);
	Fixture.AddResourceState(Faction, Food, 0.f);
	TArray<FWorldUnitGroupState> UnitGroups;

	Fixture.ExecutePlanDirect(
		Faction,
		MakePlan(BuyFood->ActionId),
		UnitGroups
	);

	TestEqual(TEXT("The cost is paid"), GetResourceAmount(Faction, TEXT("Currency")), 4.f);
	TestEqual(TEXT("The output is applied"), GetResourceAmount(Faction, TEXT("Food")), 5.f);
	TestEqual(TEXT("No active action remains"), Faction.ActiveActions.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorRejectsUnaffordableActionTest,
	"LivingWorldSim.Execution.RejectsUnaffordableActionAtomically",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorRejectsUnaffordableActionTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), nullptr, 0);
	Fixture.AddCost(BuyFood, Currency, 6.f);
	Fixture.AddOutput(BuyFood, Food, 5.f);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Currency, 5.f);
	Fixture.AddResourceState(Faction, Food, 0.f);
	TArray<FWorldUnitGroupState> UnitGroups;
	const FString Before =
		Fixture.FingerprintExecutionState(Faction, UnitGroups);

	Fixture.ExecutePlanDirect(
		Faction,
		MakePlan(BuyFood->ActionId),
		UnitGroups
	);

	TestEqual(
		TEXT("Rejected execution leaves authoritative state unchanged"),
		Fixture.FingerprintExecutionState(Faction, UnitGroups),
		Before
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorDoesNotDoubleSpendTest,
	"LivingWorldSim.Execution.DoesNotDoubleSpendResources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorDoesNotDoubleSpendTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), nullptr, 0);
	Fixture.AddCost(BuyFood, Currency, 6.f);
	Fixture.AddOutput(BuyFood, Food, 5.f);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Currency, 10.f);
	Fixture.AddResourceState(Faction, Food, 0.f);
	TArray<FWorldUnitGroupState> UnitGroups;

	Fixture.ExecutePlanDirect(
		Faction,
		MakePlan(BuyFood->ActionId, 2),
		UnitGroups
	);

	TestEqual(TEXT("Only one cost is paid"), GetResourceAmount(Faction, TEXT("Currency")), 4.f);
	TestEqual(TEXT("Only one output is applied"), GetResourceAmount(Faction, TEXT("Food")), 5.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorCompletesMultiDayActionTest,
	"LivingWorldSim.Execution.CompletesMultiDayAction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorCompletesMultiDayActionTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UResourceDefinition* Labor = Fixture.AddResource(TEXT("Labor"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UActionDefinition* Farm = Fixture.AddAction(TEXT("Farm"), nullptr, 2);
	Fixture.AddCost(Farm, Currency, 2.f);
	Fixture.AddReservation(Farm, Labor, 3.f);
	Fixture.AddOutput(Farm, Food, 10.f);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Currency, 10.f);
	Fixture.AddResourceState(Faction, Labor, 5.f);
	Fixture.AddResourceState(Faction, Food, 0.f);
	TArray<FWorldUnitGroupState> UnitGroups;

	Fixture.ExecutePlanDirect(Faction, MakePlan(Farm->ActionId), UnitGroups);

	TestEqual(TEXT("The action becomes active"), Faction.ActiveActions.Num(), 1);
	TestEqual(TEXT("The immediate cost is paid"), GetResourceAmount(Faction, TEXT("Currency")), 8.f);
	TestEqual(TEXT("The capacity is reserved"), GetResourceAmount(Faction, TEXT("Labor")), 2.f);
	TestEqual(TEXT("The output waits for completion"), GetResourceAmount(Faction, TEXT("Food")), 0.f);

	Fixture.ProgressActionsDirect(Faction, UnitGroups);
	TestEqual(TEXT("One day remains"), Faction.ActiveActions[0].RemainingDays, 1);
	TestEqual(TEXT("The output still waits"), GetResourceAmount(Faction, TEXT("Food")), 0.f);

	Fixture.ProgressActionsDirect(Faction, UnitGroups);
	TestEqual(TEXT("The action is removed on completion"), Faction.ActiveActions.Num(), 0);
	TestEqual(TEXT("The completion output is applied"), GetResourceAmount(Faction, TEXT("Food")), 10.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorFacadeParityTest,
	"LivingWorldSim.Execution.FacadeMatchesDirectExecutor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorFacadeParityTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Currency = Fixture.AddResource(TEXT("Currency"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UActionDefinition* BuyFood =
		Fixture.AddAction(TEXT("BuyFood"), nullptr, 0);
	Fixture.AddCost(BuyFood, Currency, 6.f);
	Fixture.AddOutput(BuyFood, Food, 5.f);
	Fixture.CommitDefinitions();

	FFactionInstanceState DirectFaction = Fixture.MakeFaction();
	Fixture.AddResourceState(DirectFaction, Currency, 10.f);
	Fixture.AddResourceState(DirectFaction, Food, 0.f);
	FFactionInstanceState FacadeFaction = DirectFaction;
	TArray<FWorldUnitGroupState> DirectUnitGroups;
	const FFactionActionPlan Plan = MakePlan(BuyFood->ActionId);

	Fixture.ExecutePlanDirect(DirectFaction, Plan, DirectUnitGroups);
	Fixture.ExecutePlanFacade(FacadeFaction, Plan);

	TestEqual(
		TEXT("The subsystem facade matches direct authoritative execution"),
		Fixture.FingerprintFaction(FacadeFaction),
		Fixture.FingerprintFaction(DirectFaction)
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorConvertsUnitsTest,
	"LivingWorldSim.Execution.ConvertsUnitsAndUsesAuthoritativeIds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorConvertsUnitsTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UUnitDefinition* Worker = Fixture.AddUnit(TEXT("Worker"), nullptr, 0.f);
	UUnitDefinition* Soldier = Fixture.AddUnit(TEXT("Soldier"), nullptr, 0.f);
	UActionDefinition* Train =
		Fixture.AddAction(TEXT("Train"), nullptr, 0);

	FUnitConversionAmount Conversion;
	Conversion.FromUnit = Worker;
	Conversion.ToUnit = Soldier;
	Conversion.Count = 2.f;
	Train->UnitConversions.Add(Conversion);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	TArray<FWorldUnitGroupState> UnitGroups;
	FWorldUnitGroupState Workers;
	Workers.GroupId = TEXT("ExistingWorkers");
	Workers.OwningFactionId = Faction.FactionId;
	Workers.UnitTypeId = Worker->UnitTypeId;
	Workers.Count = 2.f;
	Workers.CurrentSiteId = TEXT("Site1");
	UnitGroups.Add(Workers);

	Fixture.ExecutePlanDirect(
		Faction,
		MakePlan(Train->ActionId),
		UnitGroups
	);

	TestEqual(TEXT("The converted group replaces the source group"), UnitGroups.Num(), 1);
	TestEqual(TEXT("The target unit type is produced"), UnitGroups[0].UnitTypeId, Soldier->UnitTypeId);
	TestEqual(TEXT("The converted count is preserved"), UnitGroups[0].Count, 2.f);
	TestEqual(TEXT("The source site is preserved"), UnitGroups[0].CurrentSiteId, FName(TEXT("Site1")));
	TestEqual(TEXT("The authoritative ID format is used"), UnitGroups[0].GroupId, FName(TEXT("Group1")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldActionExecutorAppliesUnitOutputsTest,
	"LivingWorldSim.Execution.AppliesUnitOutputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldActionExecutorAppliesUnitOutputsTest::RunTest(
	const FString& Parameters
)
{
	using namespace LivingWorldActionExecutorTests;

	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UUnitDefinition* Worker = Fixture.AddUnit(TEXT("Worker"), nullptr, 0.0f);
	UActionDefinition* Recruit =
		Fixture.AddAction(TEXT("Recruit"), nullptr, 0);
	Fixture.AddCost(Recruit, Food, 25.f);
	FUnitOutputAmount Output;
	Output.Unit = Worker;
	Output.Count = 1.f;
	Recruit->UnitOutputs.Add(Output);
	Fixture.CommitDefinitions();

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Food, 30.f);

	TArray<FWorldUnitGroupState> UnitGroups;
	FWorldUnitGroupState Existing;
	Existing.GroupId = TEXT("Existing");
	Existing.OwningFactionId = Faction.FactionId;
	Existing.UnitTypeId = Worker->UnitTypeId;
	Existing.Count = 2.f;
	Existing.CurrentSiteId = TEXT("Home");
	UnitGroups.Add(Existing);

	Fixture.ExecutePlanDirect(Faction, MakePlan(Recruit->ActionId), UnitGroups);

	float Workers = 0.f;

	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.UnitTypeId == Worker->UnitTypeId && Group.OwningFactionId == Faction.FactionId)
		{
			TestEqual(TEXT("New units join the faction's existing site"), Group.CurrentSiteId, FName(TEXT("Home")));
			Workers += Group.Count;
		}
	}

	TestEqual(TEXT("The cost is paid"), GetResourceAmount(Faction, TEXT("Food")), 5.f);
	TestEqual(TEXT("One worker is added"), Workers, 3.f);
	return true;
}

#endif
