#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTestFixtures.h"
#include "Types/SimulationState.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldSimulationStateDefaultsTest,
	"LivingWorldSim.State.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldSimulationStateDefaultsTest::RunTest(
	const FString& Parameters
)
{
	const FLivingWorldSimulationState State;

	TestTrue(TEXT("Factions start empty"), State.Factions.IsEmpty());
	TestTrue(TEXT("Regions start empty"), State.Regions.IsEmpty());
	TestTrue(TEXT("Districts start empty"), State.Districts.IsEmpty());
	TestTrue(TEXT("Sites start empty"), State.Sites.IsEmpty());
	TestTrue(TEXT("Connections start empty"), State.SiteConnections.IsEmpty());
	TestTrue(TEXT("Unit groups start empty"), State.UnitGroups.IsEmpty());
	TestTrue(TEXT("Faction counters start empty"), State.FactionTypeCounters.IsEmpty());
	TestEqual(TEXT("Region IDs start at one"), State.NextRegionIdNumber, 1);
	TestEqual(TEXT("District IDs start at one"), State.NextDistrictIdNumber, 1);
	TestEqual(TEXT("Site IDs start at one"), State.NextSiteIdNumber, 1);
	TestEqual(TEXT("Unit-group IDs start at one"), State.NextUnitGroupIdNumber, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldSimulationStateCopiesIndependentlyTest,
	"LivingWorldSim.State.CopyIsIndependent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldSimulationStateCopiesIndependentlyTest::RunTest(
	const FString& Parameters
)
{
	FLivingWorldSimulationState Original;
	FSiteState Site;
	Site.SiteId = TEXT("Site.Original");
	Original.Sites.Add(Site);

	FLivingWorldSimulationState Copy = Original;
	Copy.Sites[0].SiteId = TEXT("Site.Copy");
	Copy.NextSiteIdNumber = 12;

	TestEqual(
		TEXT("Changing a copied site does not change the original"),
		Original.Sites[0].SiteId,
		FName(TEXT("Site.Original"))
	);
	TestEqual(
		TEXT("Changing a copied counter does not change the original"),
		Original.NextSiteIdNumber,
		1
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldScenarioPopulatesAggregateStateTest,
	"LivingWorldSim.State.ScenarioPopulatesAggregate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldScenarioPopulatesAggregateStateTest::RunTest(
	const FString& Parameters
)
{
	FLivingWorldPlannerTestFixture Fixture;
	UStatDefinition* Labor = Fixture.AddStat(TEXT("Labor"));
	UUnitDefinition* Worker = Fixture.AddUnit(TEXT("Worker"), Labor, 1.0f);
	Fixture.CommitDefinitions();

	TestTrue(
		TEXT("The in-memory scenario loads"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), Worker, 1.0f)
	);

	const FLivingWorldSimulationState& State = Fixture.GetState();
	TestEqual(TEXT("The world ID is loaded"), State.WorldState.WorldId, FName(TEXT("World.AutomationTest")));
	TestEqual(TEXT("One region is loaded"), State.Regions.Num(), 1);
	TestEqual(TEXT("One district is loaded"), State.Districts.Num(), 1);
	TestEqual(TEXT("One site is loaded"), State.Sites.Num(), 1);
	TestEqual(TEXT("One faction is loaded"), State.Factions.Num(), 1);
	TestEqual(TEXT("One unit group is loaded"), State.UnitGroups.Num(), 1);

	const ULivingWorldSimSubsystem& Subsystem = Fixture.GetSubsystem();
	TestEqual(
		TEXT("The region getter reads aggregate state"),
		Subsystem.GetWorldRegions().Num(),
		State.Regions.Num()
	);
	TestEqual(
		TEXT("The district getter reads aggregate state"),
		Subsystem.GetWorldDistricts().Num(),
		State.Districts.Num()
	);
	TestEqual(
		TEXT("The site getter reads aggregate state"),
		Subsystem.GetWorldSites().Num(),
		State.Sites.Num()
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRepeatedScenarioLoadReplacesAggregateStateTest,
	"LivingWorldSim.State.RepeatedScenarioLoadReplacesAggregate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldRepeatedScenarioLoadReplacesAggregateStateTest::RunTest(
	const FString& Parameters
)
{
	FLivingWorldPlannerTestFixture Fixture;
	UStatDefinition* Labor = Fixture.AddStat(TEXT("Labor"));
	UUnitDefinition* Worker = Fixture.AddUnit(TEXT("Worker"), Labor, 1.0f);
	Fixture.CommitDefinitions();

	TestTrue(
		TEXT("The first scenario load succeeds"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), Worker, 1.0f)
	);
	TestTrue(
		TEXT("The second scenario load succeeds"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), Worker, 1.0f)
	);

	const FLivingWorldSimulationState& State = Fixture.GetState();
	TestEqual(TEXT("Regions are replaced, not duplicated"), State.Regions.Num(), 1);
	TestEqual(TEXT("Districts are replaced, not duplicated"), State.Districts.Num(), 1);
	TestEqual(TEXT("Sites are replaced, not duplicated"), State.Sites.Num(), 1);
	TestEqual(TEXT("Factions are replaced, not duplicated"), State.Factions.Num(), 1);
	TestEqual(TEXT("Unit groups are replaced, not duplicated"), State.UnitGroups.Num(), 1);
	TestEqual(
		TEXT("One generated unit-group ID has been consumed"),
		State.NextUnitGroupIdNumber,
		2
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldPlanningDoesNotMutateAggregateStateTest,
	"LivingWorldSim.State.PlanningDoesNotMutateAggregate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldPlanningDoesNotMutateAggregateStateTest::RunTest(
	const FString& Parameters
)
{
	FLivingWorldPlannerTestFixture Fixture;
	UResourceDefinition* Population = Fixture.AddResource(TEXT("Population"));
	UResourceDefinition* Food = Fixture.AddResource(TEXT("Food"));
	UNeedDefinition* Need = Fixture.AddNeed(
		TEXT("FoodSecurity"),
		Food,
		Population
	);
	UGoalDefinition* Goal = Fixture.AddGoal(TEXT("IncreaseFood"), Need);
	UActionDefinition* Gather = Fixture.AddAction(TEXT("GatherFood"), Goal);
	Fixture.AddOutput(Gather, Food, 10.0f);
	UStatDefinition* Labor = Fixture.AddStat(TEXT("Labor"));
	UUnitDefinition* Worker = Fixture.AddUnit(TEXT("Worker"), Labor, 1.0f);
	Fixture.CommitDefinitions();

	TestTrue(
		TEXT("The in-memory scenario loads"),
		Fixture.SeedUnitsThroughScenario(TEXT("TestFaction"), Worker, 1.0f)
	);

	FFactionInstanceState Faction = Fixture.MakeFaction();
	Fixture.AddResourceState(Faction, Population, 10.0f);
	Fixture.AddResourceState(Faction, Food, 0.0f);
	Fixture.AddMotivationState(Faction, Need, Goal, Gather);

	const FString Before =
		FLivingWorldPlannerTestFixture::FingerprintSimulationState(
			Fixture.GetState()
		);

	Fixture.GeneratePlan(Faction);

	const FString After =
		FLivingWorldPlannerTestFixture::FingerprintSimulationState(
			Fixture.GetState()
		);

	TestEqual(
		TEXT("Planning does not mutate authoritative aggregate state"),
		After,
		Before
	);
	return true;
}

#endif
