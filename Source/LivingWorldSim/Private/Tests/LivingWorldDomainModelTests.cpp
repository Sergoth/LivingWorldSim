#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Simulation/GeographyModel.h"
#include "Simulation/IdGenerator.h"
#include "Simulation/TerritoryModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldIdGeneratorTest,
	"LivingWorldSim.Domains.Ids.UseAggregateCounters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldIdGeneratorTest::RunTest(const FString& Parameters)
{
	FLivingWorldSimulationState State;
	TestEqual(
		TEXT("Region IDs use their aggregate counter"),
		FSimulationIdGenerator::GenerateRegionId(State),
		FName(TEXT("Reg1"))
	);
	TestEqual(
		TEXT("Unit-group IDs use an independent aggregate counter"),
		FSimulationIdGenerator::GenerateUnitGroupId(State),
		FName(TEXT("Group1"))
	);
	TestEqual(
		TEXT("Faction counters are scoped by type"),
		FSimulationIdGenerator::GenerateFactionId(State, TEXT("Human")),
		FName(TEXT("Human1"))
	);
	TestEqual(
		TEXT("A second faction type starts at one"),
		FSimulationIdGenerator::GenerateFactionId(State, TEXT("Orc")),
		FName(TEXT("Orc1"))
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldGeographyModelTest,
	"LivingWorldSim.Domains.Geography.QueriesDirectedWeightedGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldGeographyModelTest::RunTest(const FString& Parameters)
{
	FLivingWorldSimulationState State;
	for (const FName SiteId : { FName(TEXT("A")), FName(TEXT("B")), FName(TEXT("C")) })
	{
		FSiteState Site;
		Site.SiteId = SiteId;
		State.Sites.Add(Site);
	}

	auto AddConnection =
		[&State](FName From, FName To, float Cost, bool bBidirectional)
		{
			FSiteConnectionState Connection;
			Connection.FromSiteId = From;
			Connection.ToSiteId = To;
			Connection.TravelCost = Cost;
			Connection.bBidirectional = bBidirectional;
			State.SiteConnections.Add(Connection);
		};
	AddConnection(TEXT("A"), TEXT("B"), 1.f, true);
	AddConnection(TEXT("B"), TEXT("C"), 2.f, true);
	AddConnection(TEXT("A"), TEXT("C"), 10.f, false);

	TArray<FName> Path;
	float Cost = 0.f;
	TestTrue(
		TEXT("A route exists"),
		FGeographyModel::FindShortestSitePath(
			State,
			TEXT("A"),
			TEXT("C"),
			Path,
			Cost
		)
	);
	TestEqual(TEXT("The cheaper path contains three sites"), Path.Num(), 3);
	if (Path.Num() == 3)
	{
		TestEqual(TEXT("The path starts at A"), Path[0], FName(TEXT("A")));
		TestEqual(TEXT("The path crosses B"), Path[1], FName(TEXT("B")));
		TestEqual(TEXT("The path ends at C"), Path[2], FName(TEXT("C")));
	}
	TestEqual(TEXT("Travel cost is accumulated"), Cost, 3.f);
	TestEqual(
		TEXT("Hop distance remains edge-based"),
		FGeographyModel::GetSiteHopDistance(State, TEXT("A"), TEXT("C")),
		1
	);
	TestFalse(
		TEXT("The one-way edge cannot be traversed in reverse"),
		FGeographyModel::AreSitesAdjacent(State, TEXT("C"), TEXT("A"))
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTerritoryModelTest,
	"LivingWorldSim.Domains.Territory.CalculatesControl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldTerritoryModelTest::RunTest(const FString& Parameters)
{
	FLivingWorldSimulationState State;
	FDistrictState District;
	District.DistrictId = TEXT("District");

	for (int32 Index = 0; Index < 3; ++Index)
	{
		FSiteState Site;
		Site.SiteId = FName(*FString::Printf(TEXT("Site%d"), Index + 1));
		Site.OwningFactionId = Index < 2 ? FName(TEXT("A")) : FName(TEXT("B"));
		District.SiteIds.Add(Site.SiteId);
		State.Sites.Add(Site);
	}

	FTerritoryLayerControlRules Rules;
	Rules.ContestedControlThreshold = 0.6f;
	FTerritoryModel::RecalculateDistrictControl(State, District, Rules);

	TestEqual(TEXT("The two-thirds stakeholder controls the district"), District.OwningFactionId, FName(TEXT("A")));
	TestEqual(TEXT("The district is controlled"), District.ControlStatus, ETerritoryControlStatus::Controlled);
	TestEqual(TEXT("Both meaningful stakes are retained"), District.FactionStakes.Num(), 2);
	return true;
}

#endif
