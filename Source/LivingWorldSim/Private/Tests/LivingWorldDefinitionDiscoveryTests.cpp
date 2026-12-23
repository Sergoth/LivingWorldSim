#if WITH_DEV_AUTOMATION_TESTS

#include "Definitions/LivingWorldDefinitionDiscovery.h"

#include "Data/LivingWorldContentSetDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Definitions/LivingWorldDefinitionBundles.h"
#include "Engine/AssetManager.h"
#include "Engine/AssetManagerSettings.h"
#include "Misc/AutomationTest.h"
#include "Settings/LivingWorldDefinitionDiscoverySettings.h"
#include "UObject/UnrealType.h"

namespace LivingWorldDefinitionDiscoveryTests
{
	constexpr EAutomationTestFlags DefinitionDiscoveryTestFlags =
		EAutomationTestFlags::EditorContext
		| EAutomationTestFlags::EngineFilter;

	FPrimaryAssetId Id(const TCHAR* Type, const TCHAR* Name)
	{
		return FPrimaryAssetId(FPrimaryAssetType(Type), FName(Name));
	}

	FSoftObjectPath Path(const TCHAR* PackagePath)
	{
		const FString Package(PackagePath);
		const FString AssetName = FPackageName::GetShortName(Package);
		return FSoftObjectPath(Package + TEXT(".") + AssetName);
	}

	TArray<FPrimaryAssetId> RequiredIds()
	{
		return {
			Id(TEXT("ScenarioDefinition"), TEXT("DA_Scenario_FiveRegionTest")),
			Id(TEXT("WorldGeographyDefinition"), TEXT("DA_Geography_FiveRegionTest")),
			Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_CoreSimulation")),
			Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_FiveRegionTest")),
			Id(TEXT("TerritoryControlRulesDefinition"), TEXT("DA_TerritoryControlRules_Default")),
			Id(TEXT("SimulationRuleDefinition"), TEXT("DA_Rule_FactionFoodUpkeep")),
			Id(TEXT("EvaluationRuleDefinition"), TEXT("DA_Eval_LargestPerceivedThreatLevel")),
			Id(TEXT("ActionDefinition"), TEXT("DA_Action_BasicGatherFoodMission"))
		};
	}

	TArray<FSoftObjectPath> CoreMembers()
	{
		return {
			Path(TEXT("/Game/DataAssets/Resources/DA_Resource_Food")),
			Path(TEXT("/Game/DataAssets/Resources/DA_Resource_FoodUpkeep")),
			Path(TEXT("/Game/DataAssets/Resources/DA_Resource_LaborCapacity")),
			Path(TEXT("/Game/DataAssets/Resources/DA_Resource_LargestPerceivedThreatLevel")),
			Path(TEXT("/Game/DataAssets/Resources/DA_Resource_MilitaryStrength")),
			Path(TEXT("/Game/DataAssets/Needs/DA_Need_FoodSecurity")),
			Path(TEXT("/Game/DataAssets/Needs/DA_Need_Security")),
			Path(TEXT("/Game/DataAssets/Goals/DA_Goal_ImproveSecurity")),
			Path(TEXT("/Game/DataAssets/Goals/DA_Goal_IncreaseFoodSupply")),
			Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicDemoteWarrior")),
			Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicGatherFoodMission")),
			Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicRecruitWorker")),
			Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicScavengeFood")),
			Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicTrainWarrior")),
			Path(TEXT("/Game/DataAssets/Units/DA_Unit_Drake")),
			Path(TEXT("/Game/DataAssets/Units/DA_Unit_Scout")),
			Path(TEXT("/Game/DataAssets/Units/DA_Unit_Warrior")),
			Path(TEXT("/Game/DataAssets/Units/DA_Unit_Worker")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_Attack")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_Defense")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_FoodConsumption")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_FoodUpkeep")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_LaborCapacity")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_LaborOutput")),
			Path(TEXT("/Game/DataAssets/Stats/DA_Stat_MilitaryStrength")),
			Path(TEXT("/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep")),
			Path(TEXT("/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel")),
			Path(TEXT("/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default"))
		};
	}

	bool Discover(
		FAutomationTestBase& Test,
		FLivingWorldDefinitionDiscoveryInventory& OutInventory
	)
	{
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		const bool bResult = FLivingWorldDefinitionDiscovery::Discover(
			UAssetManager::Get(),
			OutInventory,
			Diagnostics
		);
		Test.TestTrue(TEXT("Discovery audit succeeds"), bResult);
		Test.TestEqual(TEXT("Discovery emits no diagnostics"), Diagnostics.Num(), 0);
		return bResult;
	}

	bool IsCanonical(const TArray<FPrimaryAssetId>& Ids)
	{
		for (int32 Index = 1; Index < Ids.Num(); ++Index)
		{
			if (Ids[Index].ToString() < Ids[Index - 1].ToString())
			{
				return false;
			}
		}
		return true;
	}
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldDefinitionDiscoveryTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryConfigurationTest,
	"LivingWorldSim.Definitions.Discovery.Configuration",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryConfigurationTest::RunTest(const FString& Parameters)
{
	const UAssetManagerSettings* Settings = GetDefault<UAssetManagerSettings>();
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("All fourteen narrow type contracts are configured"),
		FLivingWorldDefinitionDiscovery::AuditConfiguration(
			Settings->PrimaryAssetTypesToScan,
			Diagnostics));
	TestEqual(TEXT("No configuration diagnostics"), Diagnostics.Num(), 0);
	TestEqual(TEXT("Fifteen LivingWorldSim type contracts"),
		FLivingWorldDefinitionDiscovery::GetContracts().Num(), 15);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryInventoryTest,
	"LivingWorldSim.Definitions.Discovery.Inventory",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryInventoryTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	if (!Discover(*this, Inventory))
	{
		return false;
	}
	struct FExpectedCount { const TCHAR* Type; int32 Count; };
	const FExpectedCount Counts[] = {
		// The original content, plus what the scripts CreateKnowledgeExample.py,
		// CreateTraitExample.py and CreateHardTimesExample.py create.
		{ TEXT("ResourceDefinition"), 5 + 12 }, { TEXT("NeedDefinition"), 2 + 6 },
		{ TEXT("GoalDefinition"), 2 + 5 }, { TEXT("ActionDefinition"), 5 + 5 },
		{ TEXT("UnitDefinition"), 4 + 3 }, { TEXT("StatDefinition"), 7 + 7 },
		{ TEXT("SimulationRuleDefinition"), 1 + 1 }, { TEXT("EvaluationRuleDefinition"), 1 + 1 },
		{ TEXT("TerritoryControlRulesDefinition"), 1 }, { TEXT("ScenarioDefinition"), 1 + 1 + 1 + 1 },
		{ TEXT("WorldGeographyDefinition"), 2 + 1 }, { TEXT("LivingWorldContentSetDefinition"), 2 + 1 + 1 + 1 },
		{ TEXT("TraitDefinition"), 5 + 3 }, { TEXT("TraitPackageDefinition"), 2 },
		{ TEXT("TraitRuleDefinition"), 2 }
	};
	for (const FExpectedCount& Expected : Counts)
	{
		TestEqual(*FString::Printf(TEXT("%s count"), Expected.Type),
			Inventory.GetIds(FPrimaryAssetType(Expected.Type)).Num(),
			Expected.Count);
	}
	TestEqual(TEXT("Canonical discovery inventory contains 33 assets, 43 of the knowledge example and 9 of the trait example"),
		Inventory.Assets.Num(), 33 + 43 + 9 + 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryRequiredIdsTest,
	"LivingWorldSim.Definitions.Discovery.RequiredIds",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryRequiredIdsTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	const TArray<FPrimaryAssetId> Expected = RequiredIds();
	TestTrue(TEXT("Every explicitly required Primary Asset ID is discovered"),
		FLivingWorldDefinitionDiscovery::VerifyRequiredAssets(
			Inventory, Expected, Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryWrongTypeTest,
	"LivingWorldSim.Definitions.Discovery.WrongTypeRejected",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryWrongTypeTest::RunTest(const FString& Parameters)
{
	FAssetData ScenarioData;
	const FPrimaryAssetId ScenarioId = Id(
		TEXT("ScenarioDefinition"), TEXT("DA_Scenario_FiveRegionTest"));
	TestTrue(TEXT("Scenario metadata exists"),
		UAssetManager::Get().GetPrimaryAssetData(ScenarioId, ScenarioData));
	const FLivingWorldPrimaryAssetTypeContract* ActionContract =
		FLivingWorldDefinitionDiscovery::GetContracts().FindByPredicate(
			[](const FLivingWorldPrimaryAssetTypeContract& Contract)
			{
				return Contract.Category == ELivingWorldDefinitionCategory::Action;
			});
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Scenario metadata is rejected as an Action"),
		FLivingWorldDefinitionDiscovery::VerifyAssetData(
			ScenarioData, *ActionContract, ScenarioId, Diagnostics));
	TestTrue(TEXT("Wrong type uses a structured diagnostic"),
		Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code
					== ELivingWorldDefinitionDiagnosticCode::UnexpectedDiscoveredClass;
			}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryRedirectorTest,
	"LivingWorldSim.Definitions.Discovery.RedirectorsExcluded",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryRedirectorTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	const FSoftObjectPath ActionRedirect = Path(
		TEXT("/Game/DataAssets/Actions/DA_Action_BasicGatherFood"));
	const FSoftObjectPath RuleRedirect = Path(
		TEXT("/Game/DataAssets/Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep"));
	TestTrue(TEXT("Action redirector remains visible to Asset Registry audit"),
		Inventory.RedirectorPaths.Contains(ActionRedirect));
	TestTrue(TEXT("Rule redirector remains visible to Asset Registry audit"),
		Inventory.RedirectorPaths.Contains(RuleRedirect));
	TestFalse(TEXT("Action redirector is not a canonical Primary Asset"),
		Inventory.Contains(Id(TEXT("ActionDefinition"), TEXT("DA_Action_BasicGatherFood"))));
	TestFalse(TEXT("Rule redirector is not an Evaluation Primary Asset"),
		Inventory.Contains(Id(TEXT("EvaluationRuleDefinition"), TEXT("DA_Rule_FactionFoodUpkeep"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryScenarioBundleTest,
	"LivingWorldSim.Definitions.Discovery.Bundle.Scenario",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryScenarioBundleTest::RunTest(const FString& Parameters)
{
	const TArray<FSoftObjectPath> Expected = {
		Path(TEXT("/Game/DataAssets/ContentSets/DA_ContentSet_FiveRegionTest")) };
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Scenario Definitions bundle selects Five Region"),
		FLivingWorldDefinitionDiscovery::VerifyBundleMembers(
			UAssetManager::Get(),
			Id(TEXT("ScenarioDefinition"), TEXT("DA_Scenario_FiveRegionTest")),
			LivingWorldDefinitionBundles::Definitions,
			Expected,
			Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryFiveRegionBundleTest,
	"LivingWorldSim.Definitions.Discovery.Bundle.FiveRegion",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryFiveRegionBundleTest::RunTest(const FString& Parameters)
{
	const TArray<FSoftObjectPath> Expected = {
		Path(TEXT("/Game/DataAssets/ContentSets/DA_ContentSet_CoreSimulation")) };
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Five Region Definitions bundle composes Core"),
		FLivingWorldDefinitionDiscovery::VerifyBundleMembers(
			UAssetManager::Get(),
			Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_FiveRegionTest")),
			LivingWorldDefinitionBundles::Definitions,
			Expected,
			Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryCoreBundleTest,
	"LivingWorldSim.Definitions.Discovery.Bundle.Core",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryCoreBundleTest::RunTest(const FString& Parameters)
{
	const TArray<FSoftObjectPath> Expected = CoreMembers();
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestEqual(TEXT("Core baseline has 28 active members"), Expected.Num(), 28);
	TestTrue(TEXT("Core Definitions bundle exactly matches Phase 3B"),
		FLivingWorldDefinitionDiscovery::VerifyBundleMembers(
			UAssetManager::Get(),
			Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_CoreSimulation")),
			LivingWorldDefinitionBundles::Definitions,
			Expected,
			Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryActivationBoundaryTest,
	"LivingWorldSim.Definitions.Discovery.DiscoveredNotActive",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryActivationBoundaryTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	const FPrimaryAssetId SmokeId = Id(
		TEXT("WorldGeographyDefinition"), TEXT("DA_Geography_SmokeTest"));
	TestTrue(TEXT("Smoke Test geography is discovered"), Inventory.Contains(SmokeId));
	const TArray<FSoftObjectPath> ActiveDefinitions = CoreMembers();
	TestFalse(TEXT("Smoke Test geography is not activated by Core"),
		ActiveDefinitions.Contains(Path(TEXT("/Game/DataAssets/Geography/DA_Geography_SmokeTest"))));
	TestFalse(TEXT("Action redirector is not activated"),
		ActiveDefinitions.Contains(Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicGatherFood"))));
	TestEqual(TEXT("Activation remains exactly the 28 authored definitions"),
		ActiveDefinitions.Num(), 28);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryOrderingTest,
	"LivingWorldSim.Definitions.Discovery.CanonicalOrdering",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryOrderingTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	for (const FLivingWorldPrimaryAssetTypeContract& Contract :
		FLivingWorldDefinitionDiscovery::GetContracts())
	{
		const TArray<FPrimaryAssetId> Ids = Inventory.GetIds(
			Contract.PrimaryAssetType);
		TestTrue(*FString::Printf(TEXT("%s IDs are canonical"),
			*Contract.PrimaryAssetType.ToString()), IsCanonical(Ids));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryEnumerationBoundaryTest,
	"LivingWorldSim.Definitions.Discovery.EnumerationIsNotActivation",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryEnumerationBoundaryTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	TestEqual(TEXT("Both original geographies and the example's are inventoried"),
		Inventory.GetIds(FPrimaryAssetType(TEXT("WorldGeographyDefinition"))).Num(), 2 + 1);
	TestEqual(TEXT("No geography asset is a Content Set vocabulary member"),
		CoreMembers().FilterByPredicate(
			[](const FSoftObjectPath& Member)
			{
				return Member.ToString().Contains(TEXT("/Geography/"));
			}).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryMissingConfigurationTest,
	"LivingWorldSim.Definitions.Discovery.MissingConfiguration",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryMissingConfigurationTest::RunTest(const FString& Parameters)
{
	TArray<FPrimaryAssetTypeInfo> Empty;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Missing configuration fails"),
		FLivingWorldDefinitionDiscovery::AuditConfiguration(Empty, Diagnostics));
	TestEqual(TEXT("Every missing type is diagnosed"), Diagnostics.Num(), 15);
	TestTrue(TEXT("Missing configuration uses stable code"),
		Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code == ELivingWorldDefinitionDiagnosticCode::MissingPrimaryAssetTypeConfiguration;
			}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryMissingAssetTest,
	"LivingWorldSim.Definitions.Discovery.MissingRequiredAsset",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryMissingAssetTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionDiscoveryInventory Inventory;
	Discover(*this, Inventory);
	const TArray<FPrimaryAssetId> Missing = {
		Id(TEXT("ActionDefinition"), TEXT("DA_Action_MissingForTest")) };
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Missing required canonical asset fails"),
		FLivingWorldDefinitionDiscovery::VerifyRequiredAssets(
			Inventory, Missing, Diagnostics));
	TestEqual(TEXT("One missing asset diagnostic"), Diagnostics.Num(), 1);
	TestEqual(TEXT("Missing asset uses stable code"), Diagnostics[0].Code,
		ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoverySettingsBundleBoundaryTest,
	"LivingWorldSim.Definitions.Discovery.SettingsAreNotBundleOwners",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoverySettingsBundleBoundaryTest::RunTest(const FString& Parameters)
{
	const FProperty* Property = FindFProperty<FProperty>(
		ULivingWorldDefinitionDiscoverySettings::StaticClass(),
		GET_MEMBER_NAME_CHECKED(ULivingWorldDefinitionDiscoverySettings,
			ProjectDefaultContentSets));
	TestNotNull(TEXT("Project default property exists"), Property);
#if WITH_METADATA // Property metadata is editor-only; game targets compile tests without it.
	if (Property)
	{
		TestFalse(TEXT("Developer Settings root has no ineffective bundle metadata"),
			Property->HasMetaData(TEXT("AssetBundles")));
	}
#endif
	TestFalse(TEXT("Discovery settings are not Primary Data Assets"),
		ULivingWorldDefinitionDiscoverySettings::StaticClass()->IsChildOf(
			UPrimaryDataAsset::StaticClass()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDiscoveryBundleConstantTest,
	"LivingWorldSim.Definitions.Discovery.Bundle.SharedConstant",
	DefinitionDiscoveryTestFlags
)

bool FLivingWorldDiscoveryBundleConstantTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Shared bundle constant is Definitions"),
		LivingWorldDefinitionBundles::Definitions, FName(TEXT("Definitions")));
	const FProperty* ScenarioSets = FindFProperty<FProperty>(
		UScenarioDefinition::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UScenarioDefinition, ContentSets));
	TestNotNull(TEXT("Scenario ContentSets property exists"), ScenarioSets);
#if WITH_METADATA // Property metadata is editor-only; game targets compile tests without it.
	if (ScenarioSets)
	{
		TestEqual(TEXT("Scenario metadata matches the shared contract"),
			FName(*ScenarioSets->GetMetaData(TEXT("AssetBundles"))),
			LivingWorldDefinitionBundles::Definitions);
	}
#endif
	return true;
}

} // namespace LivingWorldDefinitionDiscoveryTests

#endif
