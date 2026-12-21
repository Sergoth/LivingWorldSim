#if WITH_DEV_AUTOMATION_TESTS

#include "Definitions/LivingWorldDefinitionLoader.h"
#include "Definitions/LivingWorldDefinitionShadowComparison.h"

#include "Algo/Reverse.h"
#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldTestFixtures.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// Stage 3 loader and shadow-mode tests against the real Phase 3B content.
// Loads are genuinely asynchronous and are awaited with latent commands.

namespace LivingWorldDefinitionLoaderTests
{
	constexpr EAutomationTestFlags DefinitionLoaderTestFlags =
		EAutomationTestFlags::EditorContext
		| EAutomationTestFlags::EngineFilter;

	constexpr double TimeoutSeconds = 60.0;

	FPrimaryAssetId Id(const TCHAR* Type, const TCHAR* Name)
	{
		return FPrimaryAssetId(FPrimaryAssetType(Type), FName(Name));
	}

	FPrimaryAssetId ScenarioId()
	{
		return Id(TEXT("ScenarioDefinition"), TEXT("DA_Scenario_FiveRegionTest"));
	}

	FPrimaryAssetId CoreSetId()
	{
		return Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_CoreSimulation"));
	}

	FPrimaryAssetId FiveRegionSetId()
	{
		return Id(TEXT("LivingWorldContentSetDefinition"), TEXT("DA_ContentSet_FiveRegionTest"));
	}

	FSoftObjectPath Path(const TCHAR* PackagePath)
	{
		const FString Package(PackagePath);
		return FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package));
	}

	bool HasErrors(const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics)
	{
		return Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error;
			});
	}

	void ReportDiagnostics(FAutomationTestBase& Test, const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics)
	{
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error)
			{
				Test.AddError(FString::Printf(TEXT("Unexpected diagnostic %d: %s"), static_cast<int32>(Diagnostic.Code), *Diagnostic.Message));
			}
		}
	}

	bool HasCode(const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics, ELivingWorldDefinitionDiagnosticCode Code)
	{
		return Diagnostics.ContainsByPredicate(
			[Code](const FLivingWorldDefinitionDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}

	/**
	 * Expected canonical order from Phase3B_EditorMigrationBaseline.md section 5,
	 * after the 2026-11-24 corrections (StatId LaborOutput, asset
	 * DA_Stat_MilitaryStrength). The registry comparator is case-insensitive.
	 */
	struct FExpectedEntry
	{
		const TCHAR* SemanticId;
		const TCHAR* AssetName;
	};

	template <typename TDefinition, typename TGetId>
	void ExpectOrder(
		FAutomationTestBase& Test,
		const TCHAR* Label,
		TLivingWorldConstDefinitionView<TDefinition> View,
		TConstArrayView<FExpectedEntry> Expected,
		TGetId GetId
	)
	{
		TArray<FString> Actual;
		for (const TDefinition* Definition : View)
		{
			Actual.Add(FString::Printf(TEXT("%s=%s"), *GetId(Definition).ToString(), *Definition->GetName()));
		}
		TArray<FString> Wanted;
		for (const FExpectedEntry& Entry : Expected)
		{
			Wanted.Add(FString::Printf(TEXT("%s=%s"), Entry.SemanticId, Entry.AssetName));
		}
		Test.TestEqual(*FString::Printf(TEXT("%s canonical order"), Label),
			FString::Join(Actual, TEXT(", ")), FString::Join(Wanted, TEXT(", ")));
	}

	void VerifyPhase3BBaseline(FAutomationTestBase& Test, const FLivingWorldDefinitionRegistry& Registry)
	{
		const FExpectedEntry Resources[] = { { TEXT("Food"), TEXT("DA_Resource_Food") }, { TEXT("FoodUpkeep"), TEXT("DA_Resource_FoodUpkeep") }, { TEXT("LaborCapacity"), TEXT("DA_Resource_LaborCapacity") }, { TEXT("LargestPerceivedThreatLevel"), TEXT("DA_Resource_LargestPerceivedThreatLevel") }, { TEXT("MilitaryStrength"), TEXT("DA_Resource_MilitaryStrength") } };
		const FExpectedEntry Needs[] = { { TEXT("FoodSecurity"), TEXT("DA_Need_FoodSecurity") }, { TEXT("Security"), TEXT("DA_Need_Security") } };
		const FExpectedEntry Goals[] = { { TEXT("ImproveSecurity"), TEXT("DA_Goal_ImproveSecurity") }, { TEXT("IncreaseFoodSupply"), TEXT("DA_Goal_IncreaseFoodSupply") } };
		const FExpectedEntry Actions[] = { { TEXT("BasicDemoteWarrior"), TEXT("DA_Action_BasicDemoteWarrior") }, { TEXT("BasicGatherFoodMission"), TEXT("DA_Action_BasicGatherFoodMission") }, { TEXT("BasicRecruitWorker"), TEXT("DA_Action_BasicRecruitWorker") }, { TEXT("BasicScavengeFood"), TEXT("DA_Action_BasicScavengeFood") }, { TEXT("BasicTrainWarriors"), TEXT("DA_Action_BasicTrainWarrior") } };
		const FExpectedEntry Units[] = { { TEXT("Drake"), TEXT("DA_Unit_Drake") }, { TEXT("Scout"), TEXT("DA_Unit_Scout") }, { TEXT("Warrior"), TEXT("DA_Unit_Warrior") }, { TEXT("Worker"), TEXT("DA_Unit_Worker") } };
		const FExpectedEntry Stats[] = { { TEXT("Attack"), TEXT("DA_Stat_Attack") }, { TEXT("Defense"), TEXT("DA_Stat_Defense") }, { TEXT("FoodConsumption"), TEXT("DA_Stat_FoodConsumption") }, { TEXT("FoodUpkeep"), TEXT("DA_Stat_FoodUpkeep") }, { TEXT("LaborCapacity"), TEXT("DA_Stat_LaborCapacity") }, { TEXT("LaborOutput"), TEXT("DA_Stat_LaborOutput") }, { TEXT("MilitaryStrength"), TEXT("DA_Stat_MilitaryStrength") } };
		const FExpectedEntry SimRules[] = { { TEXT("FactionFoodUpkeep"), TEXT("DA_Rule_FactionFoodUpkeep") } };
		const FExpectedEntry EvalRules[] = { { TEXT("LargestPerceivedThreatLevel"), TEXT("DA_Eval_LargestPerceivedThreatLevel") } };
		const FExpectedEntry Territory[] = { { TEXT("Territory.Default"), TEXT("DA_TerritoryControlRules_Default") } };

		ExpectOrder(Test, TEXT("Resources"), Registry.GetResourceDefinitions(), Resources, [](const UResourceDefinition* D) { return D->ResourceId; });
		ExpectOrder(Test, TEXT("Needs"), Registry.GetNeedDefinitions(), Needs, [](const UNeedDefinition* D) { return D->NeedId; });
		ExpectOrder(Test, TEXT("Goals"), Registry.GetGoalDefinitions(), Goals, [](const UGoalDefinition* D) { return D->GoalId; });
		ExpectOrder(Test, TEXT("Actions"), Registry.GetActionDefinitions(), Actions, [](const UActionDefinition* D) { return D->ActionId; });
		ExpectOrder(Test, TEXT("Units"), Registry.GetUnitDefinitions(), Units, [](const UUnitDefinition* D) { return D->UnitTypeId; });
		ExpectOrder(Test, TEXT("Stats"), Registry.GetStatDefinitions(), Stats, [](const UStatDefinition* D) { return D->StatId; });
		ExpectOrder(Test, TEXT("Simulation Rules"), Registry.GetSimulationRuleDefinitions(), SimRules, [](const USimulationRuleDefinition* D) { return D->RuleId; });
		ExpectOrder(Test, TEXT("Evaluation Rules"), Registry.GetEvaluationRuleDefinitions(), EvalRules, [](const UEvaluationRuleDefinition* D) { return D->RuleId; });
		ExpectOrder(Test, TEXT("Territory Rules"), Registry.GetTerritoryRuleDefinitions(), Territory, [](const UTerritoryControlRulesDefinition* D) { return D->TerritoryRulesId; });

		if (Registry.GetSimulationRuleDefinitions().Num() == 1)
		{
			Test.TestEqual(TEXT("Simulation Rule priority"), Registry.GetSimulationRuleDefinitions()[0]->ExecutionPriority, 100);
		}
		if (Registry.GetEvaluationRuleDefinitions().Num() == 1)
		{
			Test.TestEqual(TEXT("Evaluation Rule priority"), Registry.GetEvaluationRuleDefinitions()[0]->ExecutionPriority, 100);
		}

		const UScenarioDefinition* Scenario = Registry.GetActiveScenario();
		Test.TestTrue(TEXT("Scenario is the requested asset"), Scenario && Scenario->GetPrimaryAssetId() == ScenarioId());
		Test.TestEqual(TEXT("Scenario semantic ID"), Scenario ? Scenario->ScenarioId : NAME_None, FName(TEXT("Scenario.FiveRegionTest")));

		const UWorldGeographyDefinition* Geography = Registry.GetActiveGeography();
		Test.TestTrue(TEXT("Active geography is Five Region"),
			Geography && Geography->GetPrimaryAssetId() == Id(TEXT("WorldGeographyDefinition"), TEXT("DA_Geography_FiveRegionTest")));
		Test.TestEqual(TEXT("Geography world ID"), Geography ? Geography->Geography.WorldId : NAME_None, FName(TEXT("World.FiveRegionTest")));

		const UTerritoryControlRulesDefinition* Selected = Registry.GetSelectedTerritoryRules();
		Test.TestTrue(TEXT("Selected territory profile"),
			Selected && Selected->GetPrimaryAssetId() == Id(TEXT("TerritoryControlRulesDefinition"), TEXT("DA_TerritoryControlRules_Default")));

		const TArray<FPrimaryAssetId> ExpectedSets = { CoreSetId(), FiveRegionSetId() };
		Test.TestTrue(TEXT("Active Content Sets are Core and Five Region, sorted"),
			TArray<FPrimaryAssetId>(Registry.GetActiveContentSetIds()) == ExpectedSets);

		// Every one of the 28 definitions is contributed by Core alone.
		int32 DefinitionCount = 0;
		auto CheckProvenance = [&Test, &Registry, &DefinitionCount](const UObject* Definition)
		{
			++DefinitionCount;
			const FLivingWorldDefinitionProvenance* Provenance = Registry.FindDefinitionProvenance(Definition);
			Test.TestTrue(*FString::Printf(TEXT("%s is contributed by Core"), *Definition->GetName()),
				Provenance && Provenance->ContributingContentSetIds == TArray<FPrimaryAssetId>{ CoreSetId() });
		};
		for (const UObject* D : Registry.GetResourceDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetNeedDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetGoalDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetActionDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetUnitDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetStatDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetSimulationRuleDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetEvaluationRuleDefinitions()) { CheckProvenance(D); }
		for (const UObject* D : Registry.GetTerritoryRuleDefinitions()) { CheckProvenance(D); }
		Test.TestEqual(TEXT("Exactly the 28 core definitions are active"), DefinitionCount, 28);

		Test.TestNull(TEXT("Discovered Smoke Test geography is not activated"),
			Registry.FindDefinitionProvenanceByAssetId(Id(TEXT("WorldGeographyDefinition"), TEXT("DA_Geography_SmokeTest"))));
		Test.TestNull(TEXT("Action redirector path is not an active definition"),
			Registry.FindDefinitionProvenanceByPath(Path(TEXT("/Game/DataAssets/Actions/DA_Action_BasicGatherFood"))));
		Test.TestNull(TEXT("Rule redirector path is not an active definition"),
			Registry.FindDefinitionProvenanceByPath(Path(TEXT("/Game/DataAssets/Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep"))));
	}

	/** The exact legacy BP_SimRunner registration from Phase 3B section 1.3. */
	FLivingWorldLegacyDefinitionSnapshot MakePhase3BLegacySnapshot(const FLivingWorldDefinitionRegistry& Registry)
	{
		FLivingWorldLegacyDefinitionSnapshot Legacy;
		Legacy.Resources = { Registry.FindResourceById(TEXT("Food")), Registry.FindResourceById(TEXT("MilitaryStrength")), Registry.FindResourceById(TEXT("LaborCapacity")), Registry.FindResourceById(TEXT("FoodUpkeep")), Registry.FindResourceById(TEXT("LargestPerceivedThreatLevel")), nullptr };
		Legacy.Needs = { Registry.FindNeedById(TEXT("FoodSecurity")), Registry.FindNeedById(TEXT("Security")) };
		Legacy.Goals = { Registry.FindGoalById(TEXT("IncreaseFoodSupply")), Registry.FindGoalById(TEXT("ImproveSecurity")) };
		Legacy.Actions = { Registry.FindActionById(TEXT("BasicGatherFoodMission")), Registry.FindActionById(TEXT("BasicTrainWarriors")), Registry.FindActionById(TEXT("BasicDemoteWarrior")), Registry.FindActionById(TEXT("BasicScavengeFood")), Registry.FindActionById(TEXT("BasicRecruitWorker")) };
		Legacy.Units = { Registry.FindUnitById(TEXT("Worker")), Registry.FindUnitById(TEXT("Scout")), Registry.FindUnitById(TEXT("Warrior")), Registry.FindUnitById(TEXT("Drake")) };
		Legacy.Stats = { Registry.FindStatById(TEXT("Attack")), Registry.FindStatById(TEXT("Defense")), Registry.FindStatById(TEXT("LaborCapacity")), Registry.FindStatById(TEXT("MilitaryStrength")), Registry.FindStatById(TEXT("LaborOutput")), Registry.FindStatById(TEXT("FoodUpkeep")), Registry.FindStatById(TEXT("FoodConsumption")) };
		Legacy.SimulationRules = { Registry.FindSimulationRuleById(TEXT("FactionFoodUpkeep")) };
		Legacy.EvaluationRules = { Registry.FindEvaluationRuleById(TEXT("LargestPerceivedThreatLevel")) };
		Legacy.TerritoryRules = Registry.FindTerritoryRulesById(TEXT("Territory.Default"));
		Legacy.Scenario = Registry.GetActiveScenario();
		return Legacy;
	}

	/** Shared state between a RunTest body, the loader callback, and its latent wait. */
	struct FLoaderRun
	{
		TSharedPtr<FLivingWorldDefinitionLoader> Loader;
		int32 Completions = 0;
		ELivingWorldDefinitionActivationStatus LastStatus = ELivingWorldDefinitionActivationStatus::Inactive;
		double StartSeconds = FPlatformTime::Seconds();
	};

	/**
	 * Starts a loader. Verify runs inside the completion callback, while the
	 * loader still holds its handles, so no assertion touches assets after
	 * they may have been released.
	 */
	TSharedRef<FLoaderRun> StartLoader(
		const FLivingWorldDefinitionLoadRequest& Request,
		TFunction<void(const FLivingWorldDefinitionLoadResult&)> Verify
	)
	{
		TSharedRef<FLoaderRun> Run = MakeShared<FLoaderRun>();
		Run->Loader = FLivingWorldDefinitionLoader::Create();
		TWeakPtr<FLoaderRun> WeakRun = Run;
		Run->Loader->Start(Request, FLivingWorldDefinitionLoadComplete::CreateLambda(
			[WeakRun, Verify](const FLivingWorldDefinitionLoadResult& Result)
			{
				if (TSharedPtr<FLoaderRun> Pinned = WeakRun.Pin())
				{
					++Pinned->Completions;
					Pinned->LastStatus = Result.Status;
				}
				if (Verify)
				{
					Verify(Result);
				}
			}));
		return Run;
	}

	void WaitFor(FAutomationTestBase& Test, TFunction<bool()> IsDone, TFunction<void()> OnTimeout)
	{
		const double Start = FPlatformTime::Seconds();
		FAutomationTestBase* TestPtr = &Test;
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
			[TestPtr, IsDone, OnTimeout, Start]()
			{
				if (IsDone())
				{
					return true;
				}
				if (FPlatformTime::Seconds() - Start > TimeoutSeconds)
				{
					TestPtr->AddError(TEXT("Timed out waiting for asynchronous definition activation."));
					if (OnTimeout)
					{
						OnTimeout();
					}
					return true;
				}
				return false;
			}));
	}
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldDefinitionLoaderTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldLoaderFiveRegionBaselineTest,
	"LivingWorldSim.Definitions.Loader.FiveRegionMatchesPhase3BBaseline", DefinitionLoaderTestFlags)

bool FLivingWorldLoaderFiveRegionBaselineTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionLoadRequest Request;
	Request.ScenarioId = ScenarioId();
	Request.RequestToken = 7;

	TSharedRef<FLoaderRun> Run = StartLoader(Request,
		[this](const FLivingWorldDefinitionLoadResult& Result)
		{
			TestTrue(TEXT("Activation succeeded"), Result.IsSuccess());
			TestTrue(TEXT("Request token is echoed"), Result.RequestToken == 7);
			TestFalse(TEXT("No error diagnostics"), HasErrors(Result.Diagnostics));
			ReportDiagnostics(*this, Result.Diagnostics);
			TestTrue(TEXT("Strict registry is valid"), Result.Registry.IsValid());
			VerifyPhase3BBaseline(*this, Result.Registry);
		});

	WaitFor(*this,
		[Run]() { return Run->Completions > 0; },
		[Run]() { Run->Loader->Cancel(); });
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		TestEqual(TEXT("Completion fires exactly once"), Run->Completions, 1);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldLoaderShadowParityTest,
	"LivingWorldSim.Definitions.Loader.ShadowParityAgainstLegacyArrays", DefinitionLoaderTestFlags)

bool FLivingWorldLoaderShadowParityTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionLoadRequest Request;
	Request.ScenarioId = ScenarioId();

	TSharedRef<FLoaderRun> Run = StartLoader(Request,
		[this](const FLivingWorldDefinitionLoadResult& Result)
		{
			if (!TestTrue(TEXT("Activation succeeded"), Result.IsSuccess()))
			{
				ReportDiagnostics(*this, Result.Diagnostics);
				return;
			}
			const FLivingWorldDefinitionRegistry& Registry = Result.Registry;
			const FLivingWorldLegacyDefinitionSnapshot Baseline = MakePhase3BLegacySnapshot(Registry);

			const FLivingWorldDefinitionShadowReport Match = FLivingWorldDefinitionShadowComparison::Compare(Registry, Baseline);
			TestTrue(TEXT("Registry matches the exact BP_SimRunner registration"), Match.bMatches);
			for (const FLivingWorldDefinitionDiagnostic& Difference : Match.Differences)
			{
				AddError(Difference.Message);
			}
			TestEqual(TEXT("All 28 legacy definitions compared"), Match.ComparedLegacyDefinitionCount, 28);
			TestEqual(TEXT("Trailing null Resource slot is ignored baseline noise"), Match.IgnoredLegacyNullCount, 1);

			FLivingWorldLegacyDefinitionSnapshot Reordered = Baseline;
			Algo::Reverse(Reordered.Resources);
			Algo::Reverse(Reordered.Stats);
			TestTrue(TEXT("Non-rule authored order is not a difference"),
				FLivingWorldDefinitionShadowComparison::Compare(Registry, Reordered).bMatches);

			FLivingWorldLegacyDefinitionSnapshot MissingAction = Baseline;
			MissingAction.Actions.RemoveAt(3);
			const FLivingWorldDefinitionShadowReport Extra = FLivingWorldDefinitionShadowComparison::Compare(Registry, MissingAction);
			TestFalse(TEXT("A registry-only definition is a difference"), Extra.bMatches);
			TestEqual(TEXT("One difference"), Extra.Differences.Num(), 1);
			TestTrue(TEXT("Difference uses the parity code"), HasCode(Extra.Differences, ELivingWorldDefinitionDiagnosticCode::ShadowParityMismatch));

			FLivingWorldLegacyDefinitionSnapshot Duplicate = Baseline;
			const UResourceDefinition* FirstResource = Duplicate.Resources[0];
			Duplicate.Resources.Add(FirstResource);
			TestEqual(TEXT("A duplicated legacy entry is a difference"),
				FLivingWorldDefinitionShadowComparison::Compare(Registry, Duplicate).Differences.Num(), 1);

			FLivingWorldLegacyDefinitionSnapshot NoTerritory = Baseline;
			NoTerritory.TerritoryRules = nullptr;
			TestEqual(TEXT("A different territory profile is a difference"),
				FLivingWorldDefinitionShadowComparison::Compare(Registry, NoTerritory).Differences.Num(), 1);

			TestFalse(TEXT("An invalid registry never matches"),
				FLivingWorldDefinitionShadowComparison::Compare(FLivingWorldDefinitionRegistry(), Baseline).bMatches);
		});

	WaitFor(*this, [Run]() { return Run->Completions > 0; }, [Run]() { Run->Loader->Cancel(); });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldLoaderCancellationTest,
	"LivingWorldSim.Definitions.Loader.CancelledRequestNeverCompletesLater", DefinitionLoaderTestFlags)

bool FLivingWorldLoaderCancellationTest::RunTest(const FString& Parameters)
{
	FLivingWorldDefinitionLoadRequest Request;
	Request.ScenarioId = ScenarioId();
	Request.RequestToken = 1;

	TSharedRef<FLoaderRun> Cancelled = StartLoader(Request,
		[this](const FLivingWorldDefinitionLoadResult& Result)
		{
			TestFalse(TEXT("A cancelled result carries no registry"), Result.Registry.IsValid());
			TestTrue(TEXT("Cancellation is diagnosed"), HasCode(Result.Diagnostics, ELivingWorldDefinitionDiagnosticCode::DefinitionLoadCancelled));
		});
	Cancelled->Loader->Cancel();
	TestEqual(TEXT("Cancel reports synchronously"), Cancelled->Completions, 1);
	TestTrue(TEXT("Status is Cancelled"), Cancelled->LastStatus == ELivingWorldDefinitionActivationStatus::Cancelled);
	Cancelled->Loader->Cancel();
	TestEqual(TEXT("A second Cancel is a no-op"), Cancelled->Completions, 1);

	Request.RequestToken = 2;
	TSharedRef<FLoaderRun> Replacement = StartLoader(Request, nullptr);

	WaitFor(*this, [Replacement]() { return Replacement->Completions > 0; }, [Replacement]() { Replacement->Loader->Cancel(); });
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Cancelled, Replacement]()
	{
		TestTrue(TEXT("Replacement request succeeds"), Replacement->LastStatus == ELivingWorldDefinitionActivationStatus::Succeeded);
		TestEqual(TEXT("Cancelled request never completes again"), Cancelled->Completions, 1);
		TestTrue(TEXT("Cancelled request stays Cancelled"), Cancelled->LastStatus == ELivingWorldDefinitionActivationStatus::Cancelled);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldLoaderPreflightTest,
	"LivingWorldSim.Definitions.Loader.PreflightRejectsInvalidScenarioIds", DefinitionLoaderTestFlags)

bool FLivingWorldLoaderPreflightTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		FPrimaryAssetId ScenarioId;
		ELivingWorldDefinitionDiagnosticCode ExpectedCode;
	};
	const FCase Cases[] = {
		{ FPrimaryAssetId(), ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot },
		{ Id(TEXT("ActionDefinition"), TEXT("DA_Action_BasicScavengeFood")), ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType },
		{ Id(TEXT("ScenarioDefinition"), TEXT("DA_Scenario_DoesNotExist")), ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered }
	};

	for (const FCase& Case : Cases)
	{
		FLivingWorldDefinitionLoadRequest Request;
		Request.ScenarioId = Case.ScenarioId;
		bool bSawExpectedCode = false;
		TSharedRef<FLoaderRun> Run = StartLoader(Request,
			[&bSawExpectedCode, &Case](const FLivingWorldDefinitionLoadResult& Result)
			{
				bSawExpectedCode = HasCode(Result.Diagnostics, Case.ExpectedCode);
			});
		const FString Label = Case.ScenarioId.ToString();
		TestEqual(*FString::Printf(TEXT("%s fails synchronously"), *Label), Run->Completions, 1);
		TestTrue(*FString::Printf(TEXT("%s status is Failed"), *Label), Run->LastStatus == ELivingWorldDefinitionActivationStatus::Failed);
		TestTrue(*FString::Printf(TEXT("%s uses the expected diagnostic"), *Label), bSawExpectedCode);
	}
	return true;
}

} // namespace LivingWorldDefinitionLoaderTests

#endif
