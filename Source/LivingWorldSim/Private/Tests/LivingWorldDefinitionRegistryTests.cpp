#if WITH_DEV_AUTOMATION_TESTS

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/LivingWorldContentSetDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Data/TraitRuleDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Definitions/LivingWorldDefinitionBundles.h"
#include "Definitions/LivingWorldDefinitionRegistry.h"
#include "LivingWorldDefinitionRegistryTestTypes.h"
#include "Misc/AutomationTest.h"
#include "Settings/LivingWorldDefinitionDiscoverySettings.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#include <limits>
#include <type_traits>
#include <utility>

namespace LivingWorldDefinitionRegistryTests
{
	constexpr EAutomationTestFlags DefinitionRegistryTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	template <typename TDefinition>
	TDefinition* MakeDefinition(UObject* Outer, const TCHAR* ObjectName)
	{
		return NewObject<TDefinition>(
			Outer,
			FName(ObjectName),
			RF_Transient
		);
	}

	template <typename TDefinition>
	TDefinition* MakeAssetDefinition(
		const FString& PackageName,
		const TCHAR* ObjectName
	)
	{
		UPackage* Package = CreatePackage(*PackageName);
		return NewObject<TDefinition>(
			Package,
			FName(ObjectName),
			RF_Public | RF_Standalone
		);
	}

	FString DiagnosticFingerprint(
		const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		FString Result;
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : Diagnostics)
		{
			FString Sources;
			for (const FPrimaryAssetId& Source :
				Diagnostic.ContributingContentSetIds)
			{
				Sources += Source.ToString();
				Sources += TEXT(",");
			}

			Result += FString::Printf(
				TEXT("%u|%u|%u|%s|%s|%s|%s|%s|%s|%s|%s|%d|%s|%s\n"),
				static_cast<uint8>(Diagnostic.Severity),
				static_cast<uint8>(Diagnostic.Code),
				static_cast<uint8>(Diagnostic.DefinitionCategory),
				*Diagnostic.ExpectedPrimaryAssetType.ToString(),
				*Diagnostic.SubjectPrimaryAssetId.ToString(),
				*Diagnostic.SubjectPath.ToString(),
				*Diagnostic.ReferringPrimaryAssetId.ToString(),
				*Diagnostic.ReferringPath.ToString(),
				*Diagnostic.ReferringProperty.ToString(),
				*Diagnostic.ReferringPropertyPath,
				*Diagnostic.SemanticId.ToString(),
				Diagnostic.ElementIndex,
				*Diagnostic.ConflictedPrimaryAssetId.ToString(),
				*Sources
			);
		}
		return Result;
	}

	bool HasCode(
		const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics,
		ELivingWorldDefinitionDiagnosticCode Code
	)
	{
		return Diagnostics.ContainsByPredicate(
			[Code](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code == Code;
			}
		);
	}

	bool Build(
		const FLivingWorldDefinitionRegistryInput& Input,
		FLivingWorldDefinitionRegistry& Registry,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		return FLivingWorldDefinitionRegistry::Build(
			Input,
			Registry,
			Diagnostics
		);
	}

	struct FCompleteGraph
	{
		FCompleteGraph()
			: Owner(NewObject<UResourceDefinition>(
				GetTransientPackage(),
				NAME_None,
				RF_Transient
			))
		{
			Resource = Owner.Get();
			Resource->ResourceId = TEXT("Resource.Core");

			OutputResource = MakeDefinition<UResourceDefinition>(Owner.Get(), TEXT("RegistryOutput"));
			OutputResource->ResourceId = TEXT("Resource.Output");

			Need = MakeDefinition<UNeedDefinition>(Owner.Get(), TEXT("RegistryNeed"));
			Need->NeedId = TEXT("Need.Core");
			Need->TrackedResource = Resource;
			Need->BaselineResource = Resource;

			Goal = MakeDefinition<UGoalDefinition>(Owner.Get(), TEXT("RegistryGoal"));
			Goal->GoalId = TEXT("Goal.Core");
			Goal->RelevantNeeds.Add(Need);

			Stat = MakeDefinition<UStatDefinition>(Owner.Get(), TEXT("RegistryStat"));
			Stat->StatId = TEXT("Stat.Core");

			Unit = MakeDefinition<UUnitDefinition>(Owner.Get(), TEXT("RegistryUnit"));
			Unit->UnitTypeId = TEXT("Unit.Core");
			FStatValue StatValue;
			StatValue.Stat = Stat;
			StatValue.Value = 1.0f;
			Unit->UnitStats.Add(StatValue);

			Action = MakeDefinition<UActionDefinition>(Owner.Get(), TEXT("RegistryAction"));
			Action->ActionId = TEXT("Action.Core");
			FActionGoalInfluence Influence;
			Influence.Goal = Goal;
			Action->GoalInfluences.Add(Influence);
			FResourceAmount Cost;
			Cost.Resource = Resource;
			Cost.Amount = 1.0f;
			Action->ResourceCosts.Add(Cost);
			FResourceAmount Output;
			Output.Resource = OutputResource;
			Output.Amount = 1.0f;
			Action->ResourceOutputs.Add(Output);
			FUnitStatRequirement Requirement;
			Requirement.RequiredStat = Stat;
			Requirement.RequiredAmount = 1.0f;
			Action->UnitStatRequirements.Add(Requirement);

			SimulationRule = MakeDefinition<USimulationRuleDefinition>(
				Owner.Get(),
				TEXT("RegistrySimulationRule")
			);
			SimulationRule->RuleId = TEXT("Rule.Simulation.Core");
			SimulationRule->DriverResource = Resource;
			SimulationRule->AffectedResource = OutputResource;

			EvaluationRule = MakeDefinition<UEvaluationRuleDefinition>(
				Owner.Get(),
				TEXT("RegistryEvaluationRule")
			);
			EvaluationRule->RuleId = TEXT("Rule.Evaluation.Core");
			EvaluationRule->OutputResource = OutputResource;
			EvaluationRule->MetricDefinition = Resource;

			TerritoryRules = MakeDefinition<UTerritoryControlRulesDefinition>(
				Owner.Get(),
				TEXT("RegistryTerritoryRules")
			);
			TerritoryRules->TerritoryRulesId = TEXT("Territory.Core");

			Input.BuildMode =
				ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
			Input.Resources = { Resource, OutputResource };
			Input.Needs = { Need };
			Input.Goals = { Goal };
			Input.Actions = { Action };
			Input.Units = { Unit };
			Input.Stats = { Stat };
			Input.SimulationRules = { SimulationRule };
			Input.EvaluationRules = { EvaluationRule };
			Input.TerritoryRules = { TerritoryRules };
		}

		TStrongObjectPtr<UResourceDefinition> Owner;
		FLivingWorldDefinitionRegistryInput Input;
		UResourceDefinition* Resource = nullptr;
		UResourceDefinition* OutputResource = nullptr;
		UNeedDefinition* Need = nullptr;
		UGoalDefinition* Goal = nullptr;
		UActionDefinition* Action = nullptr;
		UUnitDefinition* Unit = nullptr;
		UStatDefinition* Stat = nullptr;
		USimulationRuleDefinition* SimulationRule = nullptr;
		UEvaluationRuleDefinition* EvaluationRule = nullptr;
		UTerritoryControlRulesDefinition* TerritoryRules = nullptr;
	};

	struct FStrictRoots
	{
		explicit FStrictRoots(const TCHAR* TestName)
		{
			const FString Root = FString::Printf(
				TEXT("/LivingWorldSimTests/Phase3A1/%s"),
				TestName
			);
			Geography = MakeAssetDefinition<UWorldGeographyDefinition>(
				Root + TEXT("/Geography"),
				TEXT("StrictGeography")
			);
			Geography->Geography.WorldId = TEXT("World.Strict");
			Scenario = MakeAssetDefinition<UScenarioDefinition>(
				Root + TEXT("/Scenario"),
				TEXT("StrictScenario")
			);
			Scenario->ScenarioId = TEXT("Scenario.Strict");
			Scenario->AuthoredGeography = Geography;
			Input.ActiveScenario = Scenario;
			Input.ActiveGeography = Geography;
		}

		FLivingWorldDefinitionRegistryInput Input;
		UScenarioDefinition* Scenario = nullptr;
		UWorldGeographyDefinition* Geography = nullptr;
	};

	using FResourceView = decltype(
		std::declval<const FLivingWorldDefinitionRegistry&>()
			.GetResourceDefinitions()
	);
	using FResourceIndexResult = decltype(
		std::declval<FResourceView>()[0]
	);
	using FResourceIterationResult = decltype(
		*std::declval<FResourceView>().begin()
	);
	using FResourceLookupResult = decltype(
		std::declval<const FLivingWorldDefinitionRegistry&>()
			.FindResourceById(NAME_None)
	);
	using FTerritoryLookupResult = decltype(
		std::declval<const FLivingWorldDefinitionRegistry&>()
			.FindTerritoryRulesById(NAME_None)
	);

	static_assert(std::is_same_v<
		FResourceIndexResult,
		const UResourceDefinition*
	>);
	static_assert(std::is_same_v<
		FResourceIterationResult,
		const UResourceDefinition*
	>);
	static_assert(std::is_same_v<
		FResourceLookupResult,
		const UResourceDefinition*
	>);
	static_assert(std::is_same_v<
		FTerritoryLookupResult,
		const UTerritoryControlRulesDefinition*
	>);
	static_assert(!std::is_assignable_v<
		decltype((std::declval<FResourceIndexResult>()->ResourceId)),
		FName
	>);
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldDefinitionRegistryTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDefaultStateTest,
	"LivingWorldSim.Definitions.Registry.DefaultState",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDefaultStateTest::RunTest(const FString& Parameters)
{
	const FLivingWorldDefinitionRegistry Registry;
	TestFalse(TEXT("A default registry is not valid"), Registry.IsValid());
	TestTrue(TEXT("A default registry is empty"), Registry.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryValidTransientGraphTest,
	"LivingWorldSim.Definitions.Registry.ValidTransientGraph",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryValidTransientGraphTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("A complete transient graph builds"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The completed registry is valid"), Registry.IsValid());
	TestFalse(TEXT("The completed registry is not empty"), Registry.IsEmpty());
	TestEqual(TEXT("No diagnostics are emitted"), Diagnostics.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryExactObjectDeduplicationTest,
	"LivingWorldSim.Definitions.Registry.ExactObjectDeduplication",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryExactObjectDeduplicationTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Input.Resources.Add(Graph.Resource);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Repeated exact objects are harmless"), Build(Graph.Input, Registry, Diagnostics));
	TestEqual(TEXT("The repeated Resource is retained once"), Registry.GetResourceDefinitions().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDuplicateSemanticIdTest,
	"LivingWorldSim.Definitions.Registry.DuplicateSemanticId",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDuplicateSemanticIdTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UResourceDefinition* Duplicate = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("DuplicateResource"));
	Duplicate->ResourceId = Graph.Resource->ResourceId;
	Graph.Input.Resources.Add(Duplicate);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Different Resources cannot share an ID"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The duplicate ID is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::DuplicateSemanticId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTypedSemanticNamespacesTest,
	"LivingWorldSim.Definitions.Registry.TypedSemanticNamespaces",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTypedSemanticNamespacesTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Resource->ResourceId = TEXT("Shared.SemanticId");
	Graph.Need->NeedId = TEXT("Shared.SemanticId");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Different categories may use the same text"), Build(Graph.Input, Registry, Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryMissingSemanticIdTest,
	"LivingWorldSim.Definitions.Registry.MissingSemanticId",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryMissingSemanticIdTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Resource->ResourceId = NAME_None;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("NAME_None IDs fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing ID is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingSemanticId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryCanonicalOrderingTest,
	"LivingWorldSim.Definitions.Registry.CanonicalOrdering",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryCanonicalOrderingTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UResourceDefinition* Alpha = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("AlphaResource"));
	Alpha->ResourceId = TEXT("A.Resource");
	UResourceDefinition* Zulu = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("ZuluResource"));
	Zulu->ResourceId = TEXT("Z.Resource");
	Graph.Input.Resources.Insert(Zulu, 0);
	Graph.Input.Resources.Insert(Alpha, 2);

	FLivingWorldDefinitionRegistry First;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestTrue(TEXT("Shuffled input builds"), Build(Graph.Input, First, FirstDiagnostics));
	Algo::Reverse(Graph.Input.Resources);
	FLivingWorldDefinitionRegistry Second;
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestTrue(TEXT("Reversed input builds"), Build(Graph.Input, Second, SecondDiagnostics));

	TestEqual(TEXT("Both builds contain the same number of Resources"), First.GetResourceDefinitions().Num(), Second.GetResourceDefinitions().Num());
	for (int32 Index = 0; Index < First.GetResourceDefinitions().Num(); ++Index)
	{
		TestEqual(
			FString::Printf(TEXT("Canonical Resource ID at index %d"), Index),
			First.GetResourceDefinitions()[Index]->ResourceId,
			Second.GetResourceDefinitions()[Index]->ResourceId
		);
	}
	TestEqual(TEXT("The first canonical ID is lexical"), First.GetResourceDefinitions()[0]->ResourceId, FName(TEXT("A.Resource")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTypedLookupsTest,
	"LivingWorldSim.Definitions.Registry.TypedLookups",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTypedLookupsTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("The graph builds"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("Resource lookup is typed"), Registry.FindResourceById(Graph.Resource->ResourceId) == Graph.Resource);
	TestTrue(TEXT("Need lookup is typed"), Registry.FindNeedById(Graph.Need->NeedId) == Graph.Need);
	TestTrue(TEXT("Goal lookup is typed"), Registry.FindGoalById(Graph.Goal->GoalId) == Graph.Goal);
	TestTrue(TEXT("Action lookup is typed"), Registry.FindActionById(Graph.Action->ActionId) == Graph.Action);
	TestTrue(TEXT("Unit lookup is typed"), Registry.FindUnitById(Graph.Unit->UnitTypeId) == Graph.Unit);
	TestTrue(TEXT("Stat lookup is typed"), Registry.FindStatById(Graph.Stat->StatId) == Graph.Stat);
	TestTrue(TEXT("Simulation Rule lookup is typed"), Registry.FindSimulationRuleById(Graph.SimulationRule->RuleId) == Graph.SimulationRule);
	TestTrue(TEXT("Evaluation Rule lookup is typed"), Registry.FindEvaluationRuleById(Graph.EvaluationRule->RuleId) == Graph.EvaluationRule);
	TestTrue(TEXT("Territory lookup uses its semantic ID"), Registry.FindTerritoryRulesById(Graph.TerritoryRules->TerritoryRulesId) == Graph.TerritoryRules);
	TestNull(TEXT("Unknown typed IDs return null"), Registry.FindResourceById(TEXT("Missing")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryNeedDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingNeedResource",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryNeedDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Need->TrackedResource = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InactiveNeedResource"));
	Graph.Need->TrackedResource->ResourceId = TEXT("Resource.Inactive");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Need Resources fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryGoalDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingGoalNeed",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryGoalDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UNeedDefinition* Inactive = MakeDefinition<UNeedDefinition>(Graph.Owner.Get(), TEXT("InactiveGoalNeed"));
	Inactive->NeedId = TEXT("Need.Inactive");
	Graph.Goal->RelevantNeeds = { Inactive };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Goal Needs fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryActionGoalDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingActionGoal",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryActionGoalDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UGoalDefinition* Inactive = MakeDefinition<UGoalDefinition>(Graph.Owner.Get(), TEXT("InactiveActionGoal"));
	Inactive->GoalId = TEXT("Goal.Inactive");
	Graph.Action->GoalInfluences[0].Goal = Inactive;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Action Goals fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryActionResourceDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingActionResource",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryActionResourceDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Action->ResourceCosts[0].Resource = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InactiveActionResource"));
	Graph.Action->ResourceCosts[0].Resource->ResourceId = TEXT("Resource.Inactive");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Action Resources fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryActionUnitStatDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingActionUnitOrStat",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryActionUnitStatDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UUnitDefinition* InactiveUnit = MakeDefinition<UUnitDefinition>(Graph.Owner.Get(), TEXT("InactiveActionUnit"));
	InactiveUnit->UnitTypeId = TEXT("Unit.Inactive");
	FUnitConversionAmount Conversion;
	Conversion.FromUnit = InactiveUnit;
	Conversion.ToUnit = Graph.Unit;
	Graph.Action->UnitConversions.Add(Conversion);
	UStatDefinition* InactiveStat = MakeDefinition<UStatDefinition>(Graph.Owner.Get(), TEXT("InactiveActionStat"));
	InactiveStat->StatId = TEXT("Stat.Inactive");
	Graph.Action->UnitStatRequirements[0].RequiredStat = InactiveStat;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Action Unit or Stat references fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryUnitStatDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingUnitStat",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryUnitStatDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UStatDefinition* Inactive = MakeDefinition<UStatDefinition>(Graph.Owner.Get(), TEXT("InactiveUnitStat"));
	Inactive->StatId = TEXT("Stat.Inactive");
	Graph.Unit->UnitStats[0].Stat = Inactive;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Unit Stats fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDuplicateUnitStatTest,
	"LivingWorldSim.Definitions.Registry.DuplicateUnitStat",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDuplicateUnitStatTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	const FStatValue DuplicateStat = Graph.Unit->UnitStats[0];
	Graph.Unit->UnitStats.Add(DuplicateStat);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Duplicate Unit stat entries fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The authored-value error is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::InvalidAuthoredValue));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDerivedStatDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingDerivedStatSource",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDerivedStatDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UStatDefinition* Inactive = MakeDefinition<UStatDefinition>(Graph.Owner.Get(), TEXT("InactiveDerivedSource"));
	Inactive->StatId = TEXT("Stat.Inactive");
	FDerivedStatRule Rule;
	Rule.SourceStat = Inactive;
	Graph.Stat->DerivedRules.Add(Rule);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive derived Stat sources fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDerivedStatSelfCycleTest,
	"LivingWorldSim.Definitions.Registry.DerivedStatSelfCycle",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDerivedStatSelfCycleTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	FDerivedStatRule Rule;
	Rule.SourceStat = Graph.Stat;
	Graph.Stat->DerivedRules.Add(Rule);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("A derived Stat self-cycle fails"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The cycle is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::DerivedStatDependencyCycle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDerivedStatMultiCycleTest,
	"LivingWorldSim.Definitions.Registry.DerivedStatMultiNodeCycle",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDerivedStatMultiCycleTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UStatDefinition* Second = MakeDefinition<UStatDefinition>(Graph.Owner.Get(), TEXT("SecondCycleStat"));
	Second->StatId = TEXT("Stat.Second");
	FDerivedStatRule FirstRule;
	FirstRule.SourceStat = Second;
	Graph.Stat->DerivedRules.Add(FirstRule);
	FDerivedStatRule SecondRule;
	SecondRule.SourceStat = Graph.Stat;
	Second->DerivedRules.Add(SecondRule);
	Graph.Input.Stats.Add(Second);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("A multi-node derived Stat cycle fails"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The cycle is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::DerivedStatDependencyCycle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistrySimulationRuleDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingSimulationRuleResource",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistrySimulationRuleDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.SimulationRule->DriverResource = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InactiveSimulationResource"));
	Graph.SimulationRule->DriverResource->ResourceId = TEXT("Resource.Inactive");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Simulation Rule Resources fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryEvaluationRuleDependencyTest,
	"LivingWorldSim.Definitions.Registry.MissingEvaluationRuleResource",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryEvaluationRuleDependencyTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.EvaluationRule->MetricDefinition = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InactiveEvaluationResource"));
	Graph.EvaluationRule->MetricDefinition->ResourceId = TEXT("Resource.Inactive");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Inactive Evaluation Rule Resources fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing dependency is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MissingDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryEvaluationWriterConflictTest,
	"LivingWorldSim.Definitions.Registry.EvaluationWriterConflict",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryEvaluationWriterConflictTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UEvaluationRuleDefinition* Second = MakeDefinition<UEvaluationRuleDefinition>(Graph.Owner.Get(), TEXT("SecondEvaluationWriter"));
	Second->RuleId = TEXT("Rule.Evaluation.Second");
	Second->OutputResource = Graph.OutputResource;
	Second->MetricDefinition = Graph.Resource;
	Graph.Input.EvaluationRules.Add(Second);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Multiple Evaluation writers fail"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The writer conflict is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::MultipleEvaluationRuleWriters));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTerritorySelectionTest,
	"LivingWorldSim.Definitions.Registry.InvalidTerritorySelection",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTerritorySelectionTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	Graph.Input.SelectedTerritoryRules = MakeDefinition<UTerritoryControlRulesDefinition>(Graph.Owner.Get(), TEXT("InactiveTerritoryRules"));
	Graph.Input.SelectedTerritoryRules->TerritoryRulesId =
		TEXT("Territory.InactiveCompatibilitySelection");
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("An inactive selected territory profile fails"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The selection is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::InvalidTerritoryRulesSelection));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryExplicitTransientIdentityTest,
	"LivingWorldSim.Definitions.Registry.ExplicitTransientIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryExplicitTransientIdentityTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UResourceDefinition> Resource(NewObject<UResourceDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
	Resource->ResourceId = TEXT("Resource.Transient");
	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode = ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.Resources.Add(Resource.Get());
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Explicit resolved input accepts transient definitions"), Build(Input, Registry, Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryActivationIdentityTest,
	"LivingWorldSim.Definitions.Registry.AssetManagerActivationIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryActivationIdentityTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UResourceDefinition> Resource(NewObject<UResourceDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
	Resource->ResourceId = TEXT("Resource.Transient");
	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode = ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation;
	Input.Resources.Add(Resource.Get());
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Activation input rejects transient definitions"), Build(Input, Registry, Diagnostics));
	TestTrue(TEXT("The missing load identity is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::InvalidPrimaryAssetId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryContentSetOrderingTest,
	"LivingWorldSim.Definitions.Registry.ContentSetOrdering",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryContentSetOrderingTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	const FPrimaryAssetType ContentSetType(TEXT("LivingWorldContentSetDefinition"));
	const FPrimaryAssetId SetA(ContentSetType, TEXT("SetA"));
	const FPrimaryAssetId SetB(ContentSetType, TEXT("SetB"));
	const FPrimaryAssetId SetZ(ContentSetType, TEXT("SetZ"));
	Graph.Input.ActiveContentSetIds = { SetZ, SetB, SetA, SetB };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Valid Content Set IDs build"), Build(Graph.Input, Registry, Diagnostics));
	TestEqual(TEXT("Repeated IDs are deduplicated"), Registry.GetActiveContentSetIds().Num(), 3);
	TestEqual(TEXT("Names are sorted canonically"), Registry.GetActiveContentSetIds()[0], SetA);
	TestEqual(TEXT("The middle name is retained"), Registry.GetActiveContentSetIds()[1], SetB);
	TestEqual(TEXT("The final name is retained"), Registry.GetActiveContentSetIds()[2], SetZ);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryNullDefinitionTest,
	"LivingWorldSim.Definitions.Registry.NullDefinition",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryNullDefinitionTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionRegistryInput Input;
	Input.Resources.Add(nullptr);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Null definitions fail"), Build(Input, Registry, Diagnostics));
	TestTrue(TEXT("Null definitions are diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::NullDefinition));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTransactionalBuildTest,
	"LivingWorldSim.Definitions.Registry.TransactionalBuild",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTransactionalBuildTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("The initial candidate builds"), Build(Graph.Input, Registry, Diagnostics));

	FLivingWorldDefinitionRegistryInput InvalidInput;
	UResourceDefinition* Invalid = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InvalidReplacement"));
	InvalidInput.Resources.Add(Invalid);
	TestFalse(TEXT("The replacement candidate fails"), Build(InvalidInput, Registry, Diagnostics));
	TestTrue(TEXT("The prior registry remains valid"), Registry.IsValid());
	TestTrue(TEXT("The prior registry remains intact"), Registry.FindResourceById(Graph.Resource->ResourceId) == Graph.Resource);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryScenarioClosureTest,
	"LivingWorldSim.Definitions.Registry.ScenarioClosure",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryScenarioClosureTest::RunTest(const FString& Parameters)
{
	FCompleteGraph Graph;
	UWorldGeographyDefinition* Geography = MakeDefinition<UWorldGeographyDefinition>(Graph.Owner.Get(), TEXT("RegistryGeography"));
	Geography->Geography.WorldId = TEXT("World.Registry");
	UScenarioDefinition* Scenario = MakeDefinition<UScenarioDefinition>(Graph.Owner.Get(), TEXT("RegistryScenario"));
	Scenario->ScenarioId = TEXT("Scenario.Registry");
	Scenario->AuthoredGeography = Geography;
	FScenarioFactionStart Start;
	Start.FactionId = TEXT("Faction.Registry");
	FScenarioFactionResourceStart ResourceStart;
	ResourceStart.ResourceDefinition = Graph.Resource;
	Start.StartingResources.Add(ResourceStart);
	FScenarioUnitStart UnitStart;
	UnitStart.UnitDefinition = Graph.Unit;
	UnitStart.StartingCount = 1.0f;
	Start.StartingUnits.Add(UnitStart);
	Scenario->FactionStarts.Add(Start);
	Graph.Input.ActiveScenario = Scenario;
	Graph.Input.ActiveGeography = Geography;

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("A closed Scenario graph builds"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The Scenario root is retained"), Registry.GetActiveScenario() == Scenario);
	TestTrue(TEXT("The Geography root is retained"), Registry.GetActiveGeography() == Geography);

	UWorldGeographyDefinition* OtherGeography = MakeDefinition<UWorldGeographyDefinition>(Graph.Owner.Get(), TEXT("OtherGeography"));
	OtherGeography->Geography.WorldId = TEXT("World.Other");
	Graph.Input.ActiveGeography = OtherGeography;
	TestFalse(TEXT("A mismatched Scenario Geography fails"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The Scenario reference is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::InvalidScenarioReference));

	Graph.Input.ActiveGeography = Geography;
	UResourceDefinition* InactiveResource = MakeDefinition<UResourceDefinition>(Graph.Owner.Get(), TEXT("InactiveScenarioResource"));
	InactiveResource->ResourceId = TEXT("Resource.ScenarioInactive");
	Scenario->FactionStarts[0].StartingResources[0].ResourceDefinition = InactiveResource;
	TestFalse(TEXT("An inactive Scenario start Resource fails"), Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The inactive Scenario reference is diagnosed"), HasCode(Diagnostics, ELivingWorldDefinitionDiagnosticCode::InvalidScenarioReference));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDeterministicSemanticConflictTest,
	"LivingWorldSim.Definitions.Registry.DeterministicSemanticConflict",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDeterministicSemanticConflictTest::RunTest(
	const FString& Parameters
)
{
	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UResourceDefinition* Alpha = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("AlphaResource"));
	UResourceDefinition* Zulu = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("ZuluResource"));
	Alpha->ResourceId = TEXT("Resource.Conflict");
	Zulu->ResourceId = Alpha->ResourceId;

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.Resources = { Zulu, Alpha };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("The first conflict order fails"),
		Build(Input, Registry, FirstDiagnostics));

	Algo::Reverse(Input.Resources);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("The reversed conflict order fails"),
		Build(Input, Registry, SecondDiagnostics));
	TestEqual(
		TEXT("Structured conflict diagnostics are order independent"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics)
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDeterministicConflictedDependencyTest,
	"LivingWorldSim.Definitions.Registry.DeterministicConflictedDependency",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDeterministicConflictedDependencyTest::RunTest(
	const FString& Parameters
)
{
	FCompleteGraph Graph;
	UResourceDefinition* Duplicate = MakeDefinition<UResourceDefinition>(
		Graph.Owner.Get(), TEXT("ConflictedDependencyResource"));
	Duplicate->ResourceId = Graph.Resource->ResourceId;
	Graph.Input.Resources.Add(Duplicate);

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("The conflicted graph fails"),
		Build(Graph.Input, Registry, FirstDiagnostics));
	Algo::Reverse(Graph.Input.Resources);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("The reversed conflicted graph fails"),
		Build(Graph.Input, Registry, SecondDiagnostics));
	TestEqual(
		TEXT("Conflicted dependency diagnostics are stable"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics)
	);
	TestTrue(TEXT("No conflicted Resource satisfies dependency closure"),
		HasCode(FirstDiagnostics,
			ELivingWorldDefinitionDiagnosticCode::ConflictedDependency));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDeterministicPrimaryAssetConflictTest,
	"LivingWorldSim.Definitions.Registry.DeterministicPrimaryAssetConflict",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDeterministicPrimaryAssetConflictTest::RunTest(
	const FString& Parameters
)
{
	FStrictRoots Roots(TEXT("PrimaryAssetConflict"));
	UResourceDefinition* Alpha = MakeAssetDefinition<UResourceDefinition>(
		TEXT("/LivingWorldSimTests/Phase3A1/PrimaryAssetConflict/Alpha"),
		TEXT("SharedResource"));
	UResourceDefinition* Zulu = MakeAssetDefinition<UResourceDefinition>(
		TEXT("/LivingWorldSimTests/Phase3A1/PrimaryAssetConflict/Zulu"),
		TEXT("SharedResource"));
	Alpha->ResourceId = TEXT("Resource.Alpha");
	Zulu->ResourceId = TEXT("Resource.Zulu");
	Roots.Input.Resources = { Zulu, Alpha };

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("Duplicate Primary Asset identity fails"),
		Build(Roots.Input, Registry, FirstDiagnostics));
	Algo::Reverse(Roots.Input.Resources);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("Reversed duplicate Primary Asset identity fails"),
		Build(Roots.Input, Registry, SecondDiagnostics));
	TestEqual(
		TEXT("Primary Asset conflict diagnostics are order independent"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics)
	);
	TestTrue(TEXT("The Primary Asset collision is diagnosed"),
		HasCode(FirstDiagnostics,
			ELivingWorldDefinitionDiagnosticCode::ConflictingDefinition));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryDeterministicMultipleConflictTest,
	"LivingWorldSim.Definitions.Registry.DeterministicMultipleConflicts",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryDeterministicMultipleConflictTest::RunTest(
	const FString& Parameters
)
{
	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UResourceDefinition* ResourceA = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("MultiResourceA"));
	UResourceDefinition* ResourceB = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("MultiResourceB"));
	ResourceA->ResourceId = TEXT("Resource.MultiConflict");
	ResourceB->ResourceId = ResourceA->ResourceId;
	UGoalDefinition* GoalA = MakeDefinition<UGoalDefinition>(
		Owner.Get(), TEXT("MultiGoalA"));
	UGoalDefinition* GoalB = MakeDefinition<UGoalDefinition>(
		Owner.Get(), TEXT("MultiGoalB"));
	GoalA->GoalId = TEXT("Goal.MultiConflict");
	GoalB->GoalId = GoalA->GoalId;

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.Resources = { ResourceB, ResourceA };
	Input.Goals = { GoalA, GoalB };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("Multiple conflicts fail"),
		Build(Input, Registry, FirstDiagnostics));
	Algo::Reverse(Input.Resources);
	Algo::Reverse(Input.Goals);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("Shuffled multiple conflicts fail"),
		Build(Input, Registry, SecondDiagnostics));
	TestEqual(
		TEXT("Multiple conflict diagnostics have a stable fingerprint"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics)
	);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryStrictPersistedIdentityTest,
	"LivingWorldSim.Definitions.Registry.StrictPersistedIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryStrictPersistedIdentityTest::RunTest(
	const FString& Parameters
)
{
	FStrictRoots Roots(TEXT("StrictPersistedIdentity"));
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Correctly typed persisted roots build in strict mode"),
		Build(Roots.Input, Registry, Diagnostics));
	TestTrue(TEXT("The strict Scenario has usable identity"),
		Registry.GetActiveScenario()->GetPrimaryAssetId().IsValid());
	TestTrue(TEXT("The strict Geography has usable identity"),
		Registry.GetActiveGeography()->GetPrimaryAssetId().IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryStrictWrongDefinitionTypeTest,
	"LivingWorldSim.Definitions.Registry.StrictWrongDefinitionType",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryStrictWrongDefinitionTypeTest::RunTest(
	const FString& Parameters
)
{
	FStrictRoots Roots(TEXT("StrictWrongDefinitionType"));
	UWrongTypeResourceDefinition* Resource =
		MakeAssetDefinition<UWrongTypeResourceDefinition>(
			TEXT("/LivingWorldSimTests/Phase3A1/StrictWrongDefinitionType/Resource"),
			TEXT("WrongTypeResource"));
	Resource->ResourceId = TEXT("Resource.WrongType");
	Roots.Input.Resources.Add(Resource);
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("A wrong Resource Primary Asset type fails"),
		Build(Roots.Input, Registry, Diagnostics));
	TestTrue(TEXT("The wrong Resource type is structured"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryStrictMissingRootsTest,
	"LivingWorldSim.Definitions.Registry.StrictMissingRoots",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryStrictMissingRootsTest::RunTest(
	const FString& Parameters
)
{
	FStrictRoots Roots(TEXT("StrictMissingRoots"));
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> MissingScenarioDiagnostics;
	FLivingWorldDefinitionRegistryInput MissingScenario = Roots.Input;
	MissingScenario.ActiveScenario = nullptr;
	TestFalse(TEXT("Strict activation without Scenario fails"),
		Build(MissingScenario, Registry, MissingScenarioDiagnostics));
	TestTrue(TEXT("Missing Scenario is diagnosed"),
		HasCode(MissingScenarioDiagnostics,
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot));

	TArray<FLivingWorldDefinitionDiagnostic> MissingGeographyDiagnostics;
	FLivingWorldDefinitionRegistryInput MissingGeography = Roots.Input;
	MissingGeography.ActiveGeography = nullptr;
	TestFalse(TEXT("Strict activation without Geography fails"),
		Build(MissingGeography, Registry, MissingGeographyDiagnostics));
	TestTrue(TEXT("Missing Geography is diagnosed"),
		HasCode(MissingGeographyDiagnostics,
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryStrictWrongRootTypesTest,
	"LivingWorldSim.Definitions.Registry.StrictWrongRootTypes",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryStrictWrongRootTypesTest::RunTest(
	const FString& Parameters
)
{
	UWrongTypeGeographyDefinition* Geography =
		MakeAssetDefinition<UWrongTypeGeographyDefinition>(
			TEXT("/LivingWorldSimTests/Phase3A1/StrictWrongRootTypes/Geography"),
			TEXT("WrongTypeGeography"));
	Geography->Geography.WorldId = TEXT("World.WrongType");
	UWrongTypeScenarioDefinition* Scenario =
		MakeAssetDefinition<UWrongTypeScenarioDefinition>(
			TEXT("/LivingWorldSimTests/Phase3A1/StrictWrongRootTypes/Scenario"),
			TEXT("WrongTypeScenario"));
	Scenario->ScenarioId = TEXT("Scenario.WrongType");
	Scenario->AuthoredGeography = Geography;

	FLivingWorldDefinitionRegistryInput Input;
	Input.ActiveScenario = Scenario;
	Input.ActiveGeography = Geography;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestFalse(TEXT("Wrong Scenario and Geography Primary Asset types fail"),
		Build(Input, Registry, Diagnostics));
	TestTrue(TEXT("Wrong root types are diagnosed"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistrySameNamedTransientIdentityTest,
	"LivingWorldSim.Definitions.Registry.SameNamedTransientIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistrySameNamedTransientIdentityTest::RunTest(
	const FString& Parameters
)
{
	TStrongObjectPtr<UResourceDefinition> OwnerA(NewObject<UResourceDefinition>(
		GetTransientPackage(), TEXT("TransientOwnerA"), RF_Transient));
	TStrongObjectPtr<UResourceDefinition> OwnerB(NewObject<UResourceDefinition>(
		GetTransientPackage(), TEXT("TransientOwnerB"), RF_Transient));
	UResourceDefinition* ResourceA = MakeDefinition<UResourceDefinition>(
		OwnerA.Get(), TEXT("SameName"));
	UResourceDefinition* ResourceB = MakeDefinition<UResourceDefinition>(
		OwnerB.Get(), TEXT("SameName"));
	ResourceA->ResourceId = TEXT("Resource.TransientA");
	ResourceB->ResourceId = TEXT("Resource.TransientB");

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.Resources = { ResourceB, ResourceA };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Same-named transient definitions under different outers build"),
		Build(Input, Registry, Diagnostics));
	TestFalse(TEXT("No false Primary Asset conflict is emitted"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::ConflictingDefinition));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryFailSafeDefaultModeTest,
	"LivingWorldSim.Definitions.Registry.FailSafeDefaultMode",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryFailSafeDefaultModeTest::RunTest(
	const FString& Parameters
)
{
	const FLivingWorldDefinitionRegistryInput Input;
	TestEqual(TEXT("Registry input defaults to strict activation"),
		Input.BuildMode,
		ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryProvenanceTest,
	"LivingWorldSim.Definitions.Registry.Provenance",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryProvenanceTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UResourceDefinition* ResourceA = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("ProvenanceResourceA"));
	UResourceDefinition* ResourceB = MakeDefinition<UResourceDefinition>(
		Owner.Get(), TEXT("ProvenanceResourceB"));
	ResourceA->ResourceId = TEXT("Resource.ProvenanceA");
	ResourceB->ResourceId = TEXT("Resource.ProvenanceB");
	const FPrimaryAssetType ContentSetType(TEXT("LivingWorldContentSetDefinition"));
	const FPrimaryAssetId SetA(ContentSetType, TEXT("SetA"));
	const FPrimaryAssetId SetB(ContentSetType, TEXT("SetB"));
	const FPrimaryAssetId SetC(ContentSetType, TEXT("SetC"));

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.Resources = { ResourceA, ResourceA, ResourceB };
	Input.ActiveContentSetIds = { SetB, SetA, SetB };
	FLivingWorldDefinitionProvenanceInput FirstA;
	FirstA.Definition = ResourceA;
	FirstA.ContributingContentSetIds = { SetB, SetA, SetB };
	FLivingWorldDefinitionProvenanceInput SecondA;
	SecondA.Definition = ResourceA;
	SecondA.ContributingContentSetIds = { SetA };
	FLivingWorldDefinitionProvenanceInput SourceB;
	SourceB.Definition = ResourceB;
	SourceB.ContributingContentSetIds = { SetC };
	Input.DefinitionProvenance = { SourceB, FirstA, SecondA };

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Explicit provenance builds"),
		Build(Input, Registry, Diagnostics));
	TestEqual(TEXT("Repeated definitions deduplicate in the registry"),
		Registry.GetResourceDefinitions().Num(), 2);
	TestEqual(TEXT("Each active definition has one provenance record"),
		Registry.GetDefinitionProvenance().Num(), 2);

	const FLivingWorldDefinitionProvenance* ProvenanceA =
		Registry.FindDefinitionProvenance(ResourceA);
	const FLivingWorldDefinitionProvenance* ProvenanceB =
		Registry.FindDefinitionProvenance(ResourceB);
	TestNotNull(TEXT("Object lookup returns Resource A provenance"), ProvenanceA);
	TestNotNull(TEXT("Object lookup returns Resource B provenance"), ProvenanceB);
	if (ProvenanceA && ProvenanceB)
	{
		TestFalse(TEXT("Transient Resource A has no false load identity"),
			ProvenanceA->DefinitionAssetId.IsValid());
		TestEqual(TEXT("Resource A retains two unique sources"),
			ProvenanceA->ContributingContentSetIds.Num(), 2);
		TestEqual(TEXT("Resource A source IDs are canonically sorted"),
			ProvenanceA->ContributingContentSetIds[0], SetA);
		TestEqual(TEXT("Resource A retains its second source"),
			ProvenanceA->ContributingContentSetIds[1], SetB);
		TestEqual(TEXT("Resource B keeps independent provenance"),
			ProvenanceB->ContributingContentSetIds[0], SetC);
		TestEqual(TEXT("Transient provenance retains canonical path context"),
			ProvenanceA->DefinitionPath, FSoftObjectPath(ResourceA));
		TestTrue(TEXT("Path lookup returns the read-only record"),
			Registry.FindDefinitionProvenanceByPath(
				FSoftObjectPath(ResourceA)) == ProvenanceA);
		TestNull(TEXT("No transient Primary Asset ID lookup is synthesized"),
			Registry.FindDefinitionProvenanceByAssetId(
				ResourceA->GetPrimaryAssetId()));
	}
	TestEqual(TEXT("Active root Content Set IDs are sorted and deduplicated"),
		Registry.GetActiveContentSetIds().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryScenarioSemanticIdentityTest,
	"LivingWorldSim.Definitions.Registry.ScenarioSemanticIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryScenarioSemanticIdentityTest::RunTest(
	const FString& Parameters
)
{
	FStrictRoots StrictRoots(TEXT("ScenarioSemanticIdentity"));
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("A strict Scenario with ScenarioId succeeds"),
		Build(StrictRoots.Input, Registry, Diagnostics));

	StrictRoots.Scenario->ScenarioId = NAME_None;
	TestFalse(TEXT("A strict Scenario without ScenarioId fails"),
		Build(StrictRoots.Input, Registry, Diagnostics));
	TestTrue(TEXT("Missing ScenarioId uses structured semantic diagnostics"),
		Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Code
						== ELivingWorldDefinitionDiagnosticCode::MissingSemanticId
					&& Diagnostic.DefinitionCategory
						== ELivingWorldDefinitionCategory::Scenario
					&& Diagnostic.ReferringProperty == TEXT("ScenarioId");
			}
		));

	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UWorldGeographyDefinition* Geography =
		MakeDefinition<UWorldGeographyDefinition>(Owner.Get(), TEXT("ExplicitScenarioGeography"));
	Geography->Geography.WorldId = TEXT("World.ExplicitScenario");
	UScenarioDefinition* Scenario = MakeDefinition<UScenarioDefinition>(
		Owner.Get(), TEXT("ExplicitScenario"));
	Scenario->ScenarioId = TEXT("Scenario.Explicit");
	Scenario->AuthoredGeography = Geography;
	FLivingWorldDefinitionRegistryInput ExplicitInput;
	ExplicitInput.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	ExplicitInput.ActiveScenario = Scenario;
	ExplicitInput.ActiveGeography = Geography;
	TestTrue(TEXT("Explicit resolved Scenario validates its semantic ID"),
		Build(ExplicitInput, Registry, Diagnostics));
	Scenario->ScenarioId = NAME_None;
	TestFalse(TEXT("Explicit resolved Scenario also rejects a missing ID"),
		Build(ExplicitInput, Registry, Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryScenarioTerritorySelectionTest,
	"LivingWorldSim.Definitions.Registry.ScenarioTerritorySelection",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryScenarioTerritorySelectionTest::RunTest(
	const FString& Parameters
)
{
	FCompleteGraph Graph;
	UWorldGeographyDefinition* Geography =
		MakeDefinition<UWorldGeographyDefinition>(Graph.Owner.Get(), TEXT("TerritoryScenarioGeography"));
	Geography->Geography.WorldId = TEXT("World.TerritoryScenario");
	UScenarioDefinition* Scenario = MakeDefinition<UScenarioDefinition>(
		Graph.Owner.Get(), TEXT("TerritoryScenario"));
	Scenario->ScenarioId = TEXT("Scenario.Territory");
	Scenario->AuthoredGeography = Geography;
	Graph.Input.ActiveScenario = Scenario;
	Graph.Input.ActiveGeography = Geography;

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Null Scenario territory selection preserves fallback"),
		Build(Graph.Input, Registry, Diagnostics));
	TestNull(TEXT("The registry retains a null fallback selection"),
		Registry.GetSelectedTerritoryRules());

	Scenario->TerritoryControlRules = Graph.TerritoryRules;
	TestTrue(TEXT("An active Scenario territory profile succeeds"),
		Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("The Scenario profile becomes the registry selection"),
		Registry.GetSelectedTerritoryRules() == Graph.TerritoryRules);

	UTerritoryControlRulesDefinition* Inactive =
		MakeDefinition<UTerritoryControlRulesDefinition>(
			Graph.Owner.Get(), TEXT("InactiveScenarioTerritoryRules"));
	Inactive->TerritoryRulesId = TEXT("Territory.Inactive");
	Scenario->TerritoryControlRules = Inactive;
	TestFalse(TEXT("An inactive Scenario territory profile fails"),
		Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("Inactive Scenario territory selection is diagnosed"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::InvalidTerritoryRulesSelection));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTerritorySemanticIdentityTest,
	"LivingWorldSim.Definitions.Registry.TerritorySemanticIdentity",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTerritorySemanticIdentityTest::RunTest(
	const FString& Parameters
)
{
	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UTerritoryControlRulesDefinition* SemanticAlpha =
		MakeDefinition<UTerritoryControlRulesDefinition>(
			Owner.Get(), TEXT("ZuluAssetName"));
	SemanticAlpha->TerritoryRulesId = TEXT("Territory.Alpha");
	UTerritoryControlRulesDefinition* SemanticZulu =
		MakeDefinition<UTerritoryControlRulesDefinition>(
			Owner.Get(), TEXT("AlphaAssetName"));
	SemanticZulu->TerritoryRulesId = TEXT("Territory.Zulu");

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.TerritoryRules = { SemanticZulu, SemanticAlpha };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Territory rules with semantic IDs build"),
		Build(Input, Registry, Diagnostics));
	TestEqual(TEXT("Territory order uses semantic ID, not object name"),
		Registry.GetTerritoryRuleDefinitions()[0]->TerritoryRulesId,
		FName(TEXT("Territory.Alpha")));
	TestTrue(TEXT("Typed territory lookup returns the const object"),
		Registry.FindTerritoryRulesById(TEXT("Territory.Zulu"))
			== SemanticZulu);

	SemanticAlpha->TerritoryRulesId = NAME_None;
	Input.TerritoryRules = { SemanticAlpha };
	TestFalse(TEXT("Territory rules without semantic identity fail"),
		Build(Input, Registry, Diagnostics));
	TestTrue(TEXT("Missing TerritoryRulesId is diagnosed"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::MissingSemanticId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTerritoryConflictDeterminismTest,
	"LivingWorldSim.Definitions.Registry.TerritoryConflictDeterminism",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTerritoryConflictDeterminismTest::RunTest(
	const FString& Parameters
)
{
	TStrongObjectPtr<UResourceDefinition> Owner(NewObject<UResourceDefinition>(
		GetTransientPackage(), NAME_None, RF_Transient));
	UTerritoryControlRulesDefinition* Alpha =
		MakeDefinition<UTerritoryControlRulesDefinition>(
			Owner.Get(), TEXT("TerritoryConflictAlpha"));
	UTerritoryControlRulesDefinition* Zulu =
		MakeDefinition<UTerritoryControlRulesDefinition>(
			Owner.Get(), TEXT("TerritoryConflictZulu"));
	Alpha->TerritoryRulesId = TEXT("Territory.Conflict");
	Zulu->TerritoryRulesId = Alpha->TerritoryRulesId;

	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;
	Input.TerritoryRules = { Zulu, Alpha };
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("Duplicate territory semantic IDs fail"),
		Build(Input, Registry, FirstDiagnostics));
	Algo::Reverse(Input.TerritoryRules);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("Reversed duplicate territory IDs fail"),
		Build(Input, Registry, SecondDiagnostics));
	TestEqual(TEXT("Territory conflict diagnostics are order independent"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics));
	TestTrue(TEXT("The territory conflict has no winning member"),
		Registry.GetTerritoryRuleDefinitions().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistrySimulationRulePriorityTest,
	"LivingWorldSim.Definitions.Registry.SimulationRulePriority",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistrySimulationRulePriorityTest::RunTest(
	const FString& Parameters
)
{
	FCompleteGraph Graph;
	Graph.SimulationRule->RuleId = TEXT("Rule.Simulation.Bravo");
	Graph.SimulationRule->ExecutionPriority = 10;
	USimulationRuleDefinition* Second =
		MakeDefinition<USimulationRuleDefinition>(
			Graph.Owner.Get(), TEXT("PrioritySimulationRule"));
	Second->RuleId = TEXT("Rule.Simulation.Alpha");
	Second->ExecutionPriority = -5;
	Second->DriverResource = Graph.Resource;
	Second->AffectedResource = Graph.OutputResource;
	Graph.Input.SimulationRules.Add(Second);

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Different-priority Simulation Rules build"),
		Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("Lower numeric Simulation Rule priority sorts first"),
		Registry.GetSimulationRuleDefinitions()[0] == Second);

	Second->ExecutionPriority = Graph.SimulationRule->ExecutionPriority;
	TestTrue(TEXT("Same-priority Simulation Rules build independently"),
		Build(Graph.Input, Registry, Diagnostics));
	TestEqual(TEXT("Same-priority Simulation Rules sort by RuleId"),
		Registry.GetSimulationRuleDefinitions()[0]->RuleId,
		FName(TEXT("Rule.Simulation.Alpha")));
	Algo::Reverse(Graph.Input.SimulationRules);
	FLivingWorldDefinitionRegistry ShuffledRegistry;
	TestTrue(TEXT("Shuffled Simulation Rules build"),
		Build(Graph.Input, ShuffledRegistry, Diagnostics));
	for (int32 Index = 0;
		Index < Registry.GetSimulationRuleDefinitions().Num(); ++Index)
	{
		TestEqual(TEXT("Shuffling does not alter Simulation Rule order"),
			Registry.GetSimulationRuleDefinitions()[Index]->RuleId,
			ShuffledRegistry.GetSimulationRuleDefinitions()[Index]->RuleId);
	}

	Second->RuleId = Graph.SimulationRule->RuleId;
	Second->ExecutionPriority = -100;
	FLivingWorldDefinitionRegistry ConflictRegistry;
	TArray<FLivingWorldDefinitionDiagnostic> FirstDiagnostics;
	TestFalse(TEXT("Priority does not resolve Simulation Rule identity conflicts"),
		Build(Graph.Input, ConflictRegistry, FirstDiagnostics));
	TestTrue(TEXT("A Simulation Rule semantic conflict has no winner"),
		ConflictRegistry.GetSimulationRuleDefinitions().IsEmpty());
	Algo::Reverse(Graph.Input.SimulationRules);
	TArray<FLivingWorldDefinitionDiagnostic> SecondDiagnostics;
	TestFalse(TEXT("Reversed Simulation Rule conflict still fails"),
		Build(Graph.Input, ConflictRegistry, SecondDiagnostics));
	TestEqual(TEXT("Simulation Rule conflict diagnostics remain deterministic"),
		DiagnosticFingerprint(FirstDiagnostics),
		DiagnosticFingerprint(SecondDiagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryEvaluationRulePriorityTest,
	"LivingWorldSim.Definitions.Registry.EvaluationRulePriority",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryEvaluationRulePriorityTest::RunTest(
	const FString& Parameters
)
{
	FCompleteGraph Graph;
	Graph.EvaluationRule->RuleId = TEXT("Rule.Evaluation.Bravo");
	Graph.EvaluationRule->ExecutionPriority = 10;
	UResourceDefinition* SecondOutput = MakeDefinition<UResourceDefinition>(
		Graph.Owner.Get(), TEXT("SecondEvaluationOutput"));
	SecondOutput->ResourceId = TEXT("Resource.EvaluationOutput2");
	Graph.Input.Resources.Add(SecondOutput);
	UEvaluationRuleDefinition* Second =
		MakeDefinition<UEvaluationRuleDefinition>(
			Graph.Owner.Get(), TEXT("PriorityEvaluationRule"));
	Second->RuleId = TEXT("Rule.Evaluation.Alpha");
	Second->ExecutionPriority = -5;
	Second->OutputResource = SecondOutput;
	Second->MetricDefinition = Graph.Resource;
	Graph.Input.EvaluationRules.Add(Second);

	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	TestTrue(TEXT("Different-priority Evaluation Rules build"),
		Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("Lower numeric Evaluation Rule priority sorts first"),
		Registry.GetEvaluationRuleDefinitions()[0] == Second);

	Second->ExecutionPriority = Graph.EvaluationRule->ExecutionPriority;
	TestTrue(TEXT("Same-priority Evaluation Rules use identity independently"),
		Build(Graph.Input, Registry, Diagnostics));
	TestEqual(TEXT("Same-priority Evaluation Rules sort by RuleId"),
		Registry.GetEvaluationRuleDefinitions()[0]->RuleId,
		FName(TEXT("Rule.Evaluation.Alpha")));
	Algo::Reverse(Graph.Input.EvaluationRules);
	FLivingWorldDefinitionRegistry ShuffledRegistry;
	TestTrue(TEXT("Shuffled Evaluation Rules build"),
		Build(Graph.Input, ShuffledRegistry, Diagnostics));
	for (int32 Index = 0;
		Index < Registry.GetEvaluationRuleDefinitions().Num(); ++Index)
	{
		TestEqual(TEXT("Shuffling does not alter Evaluation Rule order"),
			Registry.GetEvaluationRuleDefinitions()[Index]->RuleId,
			ShuffledRegistry.GetEvaluationRuleDefinitions()[Index]->RuleId);
	}

	Second->OutputResource = Graph.OutputResource;
	Second->ExecutionPriority = -100;
	TestFalse(TEXT("Priority does not permit multiple Evaluation writers"),
		Build(Graph.Input, Registry, Diagnostics));
	TestTrue(TEXT("Multiple Evaluation writers remain fatal"),
		HasCode(Diagnostics,
			ELivingWorldDefinitionDiagnosticCode::MultipleEvaluationRuleWriters));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryTraitTest,
	"LivingWorldSim.Definitions.Registry.TraitsAndPackages",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryTraitTest::RunTest(const FString& Parameters)
{
	using ECode = ELivingWorldDefinitionDiagnosticCode;
	struct FTraitGraph : FCompleteGraph
	{
		UTraitDefinition* Bold = MakeDefinition<UTraitDefinition>(Owner.Get(), TEXT("RegistryBold"));
		UTraitDefinition* Calm = MakeDefinition<UTraitDefinition>(Owner.Get(), TEXT("RegistryCalm"));
		UTraitPackageDefinition* Oath = MakeDefinition<UTraitPackageDefinition>(Owner.Get(), TEXT("RegistryOath"));
		UTraitRuleDefinition* Hardship = MakeDefinition<UTraitRuleDefinition>(Owner.Get(), TEXT("RegistryHardship"));

		FTraitGraph()
		{
			Hardship->RuleId = TEXT("Rule.Hardship");
			Hardship->When.Need = Input.Needs[0];
			Hardship->Trait = Calm;
			Input.TraitRules = { Hardship };
			Bold->TraitId = TEXT("Trait.Bold");
			Calm->TraitId = TEXT("Trait.Calm");
			Oath->PackageId = TEXT("Package.Oath");
			FTraitEffect Effect;
			// Any existing tag will do, the registry does not know what targets mean.
			Effect.Target = FGameplayTag::RequestGameplayTag(TEXT("Unit.Labor"));
			Effect.Amount = -0.5f;
			Effect.Conditions.AddDefaulted_GetRef().Trait = Calm;
			Bold->Effects = { Effect };
			Oath->Traits.AddDefaulted_GetRef().Trait = Bold;
			Oath->Traits.AddDefaulted_GetRef().Trait = Calm;
			Input.Traits = { Calm, Bold };
			Input.TraitPackages = { Oath };
		}
	};

	{
		FTraitGraph Graph;
		FLivingWorldDefinitionRegistry Registry;
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		TestTrue(TEXT("Traits and packages build"), Build(Graph.Input, Registry, Diagnostics));
		TestTrue(TEXT("...and are found by ID"), Registry.FindTraitById(TEXT("Trait.Bold")) == Graph.Bold &&
			Registry.FindTraitPackageById(TEXT("Package.Oath")) == Graph.Oath &&
			Registry.FindTraitRuleById(TEXT("Rule.Hardship")) == Graph.Hardship);
		TestTrue(TEXT("...in canonical order"), Registry.GetTraitDefinitions().Num() == 2 &&
			Registry.GetTraitDefinitions()[0] == Graph.Bold);
	}

	struct FCase
	{
		const TCHAR* Label;
		ECode Code;
		TFunction<void(FTraitGraph&)> Break;
	};
	const FCase Cases[] = {
		{ TEXT("trait without an ID"), ECode::MissingSemanticId, [](FTraitGraph& G) { G.Bold->TraitId = NAME_None; } },
		{ TEXT("trait for fewer than 0 days"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Bold->DurationDays = -1; } },
		{ TEXT("trait of which none is kept"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Bold->MaxInstances = 0; } },
		{ TEXT("trait with a negative limit"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Bold->MaxStrength = -1.f; } },
		{ TEXT("package trait that fades without saying how"), ECode::InvalidAuthoredValue,
			[](FTraitGraph& G) { G.Oath->Traits[0].OnLeaving = ETraitOnLeaving::Fades; } },
		{ TEXT("trait that fades by nothing"), ECode::InvalidAuthoredValue, [](FTraitGraph& G)
			{
				G.Bold->OwnChange.Mode = ETraitChangeMode::Steady;
				G.Bold->OwnChange.PerDay = 0.f;
			} },
		{ TEXT("two traits with one ID"), ECode::DuplicateSemanticId, [](FTraitGraph& G) { G.Bold->TraitId = G.Calm->TraitId; } },
		{ TEXT("two packages with one ID"), ECode::DuplicateSemanticId, [](FTraitGraph& G)
			{
				UTraitPackageDefinition* Twin = MakeDefinition<UTraitPackageDefinition>(G.Owner.Get(), TEXT("RegistryTwin"));
				Twin->PackageId = G.Oath->PackageId;
				G.Input.TraitPackages.Add(Twin);
			} },
		{ TEXT("effect without a target"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Bold->Effects[0].Target = FGameplayTag(); } },
		{ TEXT("amount that is no number"), ECode::InvalidAuthoredValue,
			[](FTraitGraph& G) { G.Bold->Effects[0].Amount = std::numeric_limits<float>::quiet_NaN(); } },
		{ TEXT("empty condition"), ECode::MissingDependency, [](FTraitGraph& G) { G.Bold->Effects[0].Conditions[0].Trait = nullptr; } },
		{ TEXT("trait outside the active sets"), ECode::MissingDependency, [](FTraitGraph& G) { G.Input.Traits.Remove(G.Calm); } },
		{ TEXT("empty package row"), ECode::MissingDependency, [](FTraitGraph& G) { G.Oath->Traits[0].Trait = nullptr; } },
		{ TEXT("trait twice in a package"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Oath->Traits[1].Trait = G.Bold; } },
		{ TEXT("rule without an ID"), ECode::MissingSemanticId, [](FTraitGraph& G) { G.Hardship->RuleId = NAME_None; } },
		{ TEXT("rule that watches no need"), ECode::MissingDependency, [](FTraitGraph& G) { G.Hardship->When.Need = nullptr; } },
		{ TEXT("rule that watches no value"), ECode::InvalidAuthoredValue,
			[](FTraitGraph& G) { G.Hardship->When.Watches = ETraitCircumstance::BaseValue; } },
		{ TEXT("rule with a threshold that is no number"), ECode::InvalidAuthoredValue,
			[](FTraitGraph& G) { G.Hardship->When.Threshold = std::numeric_limits<float>::quiet_NaN(); } },
		{ TEXT("rule that gives nothing"), ECode::MissingDependency, [](FTraitGraph& G) { G.Hardship->Trait = nullptr; } },
		{ TEXT("rule that needs no day"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Hardship->DaysNeeded = 0; } },
		{ TEXT("condition on no need"), ECode::MissingDependency,
			[](FTraitGraph& G) { G.Bold->Effects[0].Conditions[0].Needs = ETraitConditionKind::Circumstance; } },
		{ TEXT("no strength"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Oath->Traits[0].Strength = 0.f; } },
		{ TEXT("negative strength"), ECode::InvalidAuthoredValue, [](FTraitGraph& G) { G.Oath->Traits[0].Strength = -1.f; } },
	};
	for (const FCase& Case : Cases)
	{
		FTraitGraph Graph;
		Case.Break(Graph);
		FLivingWorldDefinitionRegistry Registry;
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Case.Label), Build(Graph.Input, Registry, Diagnostics));
		TestTrue(*FString::Printf(TEXT("...with the right reason: %s"), Case.Label), HasCode(Diagnostics, Case.Code));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryActivationSchemaReflectionTest,
	"LivingWorldSim.Definitions.Registry.ActivationSchemaReflection",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryActivationSchemaReflectionTest::RunTest(
	const FString& Parameters
)
{
	TestNotNull(TEXT("ScenarioId is an FName property"),
		FindFProperty<FNameProperty>(
			UScenarioDefinition::StaticClass(), TEXT("ScenarioId")));
	TestNotNull(TEXT("TerritoryRulesId is an FName property"),
		FindFProperty<FNameProperty>(
			UTerritoryControlRulesDefinition::StaticClass(),
			TEXT("TerritoryRulesId")));
	TestNotNull(TEXT("Simulation ExecutionPriority is int32"),
		FindFProperty<FIntProperty>(
			USimulationRuleDefinition::StaticClass(),
			TEXT("ExecutionPriority")));
	TestNotNull(TEXT("Evaluation ExecutionPriority is int32"),
		FindFProperty<FIntProperty>(
			UEvaluationRuleDefinition::StaticClass(),
			TEXT("ExecutionPriority")));

	const FArrayProperty* ContentSets = FindFProperty<FArrayProperty>(
		UScenarioDefinition::StaticClass(), TEXT("ContentSets"));
	TestNotNull(TEXT("Scenario ContentSets is an array"), ContentSets);
	if (ContentSets)
	{
		const FSoftObjectProperty* Inner =
			CastField<FSoftObjectProperty>(ContentSets->Inner);
		TestNotNull(TEXT("Scenario ContentSets uses soft object references"), Inner);
		if (Inner)
		{
			TestTrue(TEXT("Scenario ContentSets is typed to Content Set definitions"),
				Inner->PropertyClass
					== ULivingWorldContentSetDefinition::StaticClass());
		}
	}

	const FObjectPropertyBase* TerritorySelection =
		FindFProperty<FObjectPropertyBase>(
			UScenarioDefinition::StaticClass(),
			TEXT("TerritoryControlRules"));
	TestNotNull(TEXT("Scenario territory selection is an object property"),
		TerritorySelection);
	if (TerritorySelection)
	{
		TestTrue(TEXT("Scenario territory selection has the intended type"),
			TerritorySelection->PropertyClass
				== UTerritoryControlRulesDefinition::StaticClass());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryConstAccessContractTest,
	"LivingWorldSim.Definitions.Registry.ConstAccessContract",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryConstAccessContractTest::RunTest(
	const FString& Parameters
)
{
	TestTrue(TEXT("Compile-time const-pointee assertions passed"), true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldRegistryBundleMetadataContractTest,
	"LivingWorldSim.Definitions.Registry.BundleMetadataContract",
	DefinitionRegistryTestFlags
)

bool FLivingWorldRegistryBundleMetadataContractTest::RunTest(
	const FString& Parameters
)
{
	const TArray<FName> BundledProperties = {
		TEXT("IncludedContentSets"),
		TEXT("Resources"),
		TEXT("Needs"),
		TEXT("Goals"),
		TEXT("Actions"),
		TEXT("Units"),
		TEXT("Stats"),
		TEXT("SimulationRules"),
		TEXT("EvaluationRules"),
		TEXT("TerritoryRules"),
		TEXT("Traits"),
		TEXT("TraitPackages"),
		TEXT("TraitRules")
	};
	for (const FName PropertyName : BundledProperties)
	{
		const FProperty* Property = FindFProperty<FProperty>(
			ULivingWorldContentSetDefinition::StaticClass(),
			PropertyName
		);
		TestNotNull(
			FString::Printf(TEXT("%s is reflected"), *PropertyName.ToString()),
			Property
		);
#if WITH_METADATA // Property metadata is editor-only; game targets compile tests without it.
		if (Property)
		{
			TestEqual(
				FString::Printf(TEXT("%s uses the shared Definitions bundle"),
					*PropertyName.ToString()),
				Property->GetMetaData(TEXT("AssetBundles")),
				LivingWorldDefinitionBundles::Definitions.ToString()
			);
		}
#endif
	}

	const FProperty* ScenarioContentSets = FindFProperty<FProperty>(
		UScenarioDefinition::StaticClass(),
		TEXT("ContentSets")
	);
	TestNotNull(TEXT("Scenario ContentSets is reflected"), ScenarioContentSets);
#if WITH_METADATA
	if (ScenarioContentSets)
	{
		TestEqual(TEXT("Scenario activation roots use the shared Definitions bundle"),
			ScenarioContentSets->GetMetaData(TEXT("AssetBundles")),
			LivingWorldDefinitionBundles::Definitions.ToString());
	}
#endif

	const FProperty* DefaultSets = FindFProperty<FProperty>(
		ULivingWorldDefinitionDiscoverySettings::StaticClass(),
		TEXT("ProjectDefaultContentSets")
	);
	TestNotNull(TEXT("ProjectDefaultContentSets is reflected"), DefaultSets);
#if WITH_METADATA
	if (DefaultSets)
	{
		TestFalse(TEXT("Developer Settings do not claim bundle metadata"),
			DefaultSets->HasMetaData(TEXT("AssetBundles")));
	}
#endif
	TestEqual(TEXT("The runtime bundle constant matches the UHT literal"),
		LivingWorldDefinitionBundles::Definitions,
		FName(TEXT("Definitions")));
	return true;
}

} // namespace LivingWorldDefinitionRegistryTests

#endif
