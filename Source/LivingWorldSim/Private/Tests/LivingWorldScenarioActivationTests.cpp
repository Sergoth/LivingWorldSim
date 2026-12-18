#if WITH_DEV_AUTOMATION_TESTS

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
#include "Simulation/ScenarioModel.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldTestFixtures.h"
#include "UObject/Package.h"
#include "Tests/LivingWorldPhase3BContent.h"
#include "UObject/StrongObjectPtr.h"

// Stage 4 transactional Scenario activation tests against the real Phase 3B
// content. ActivateScenario is asynchronous and awaited with latent commands.

namespace LivingWorldScenarioActivationTests
{
	constexpr EAutomationTestFlags ScenarioActivationTestFlags =
		EAutomationTestFlags::EditorContext
		| EAutomationTestFlags::EngineFilter;

	constexpr double TimeoutSeconds = 60.0;

	using ECode = ELivingWorldDefinitionDiagnosticCode;
	using EStatus = ELivingWorldDefinitionActivationStatus;

	FPrimaryAssetId FiveRegionScenarioId()
	{
		return FPrimaryAssetId(FPrimaryAssetType(TEXT("ScenarioDefinition")), FName(TEXT("DA_Scenario_FiveRegionTest")));
	}

	using namespace LivingWorldPhase3BContent;

	using FSubsystemRef = TSharedRef<TStrongObjectPtr<ULivingWorldSimSubsystem>>;

	FSubsystemRef MakeSubsystem()
	{
		return MakeShared<TStrongObjectPtr<ULivingWorldSimSubsystem>>(
			NewObject<ULivingWorldSimSubsystem>(GetTransientPackage(), NAME_None, RF_Transient));
	}

	FString ExactFingerprint(const ULivingWorldSimSubsystem& Subsystem)
	{
		return FLivingWorldPlannerTestFixture::FingerprintSimulationState(Subsystem.GetSimulationState());
	}

	bool HasCode(const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics, ECode Code)
	{
		return Diagnostics.ContainsByPredicate(
			[Code](const FLivingWorldDefinitionDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}

	void ReportErrors(FAutomationTestBase& Test, const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics)
	{
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error)
			{
				Test.AddError(FString::Printf(TEXT("Unexpected diagnostic %d: %s"), static_cast<int32>(Diagnostic.Code), *Diagnostic.Message));
			}
		}
	}

	void WaitForActivation(FAutomationTestBase& Test, FSubsystemRef Subsystem)
	{
		const double Start = FPlatformTime::Seconds();
		FAutomationTestBase* TestPtr = &Test;
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
			[TestPtr, Subsystem, Start]()
			{
				if ((*Subsystem)->GetScenarioActivationStatus() != EStatus::Loading)
				{
					return true;
				}
				if (FPlatformTime::Seconds() - Start > TimeoutSeconds)
				{
					TestPtr->AddError(TEXT("Timed out waiting for Scenario activation."));
					(*Subsystem)->CancelScenarioActivation();
					return true;
				}
				return false;
			}));
	}

	template <typename TDefinition>
	TArray<TObjectPtr<TDefinition>> ToObjectPtrs(const TArray<TDefinition*>& Source)
	{
		TArray<TObjectPtr<TDefinition>> Result;
		for (TDefinition* Definition : Source)
		{
			Result.Add(Definition);
		}
		return Result;
	}
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldScenarioActivationTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldScenarioActivationParityTest,
	"LivingWorldSim.Scenario.Activation.MatchesLegacyLoadAndReplacesCleanly", ScenarioActivationTestFlags)

bool FLivingWorldScenarioActivationParityTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Phase 3B content loads"), Arrays.Load()))
	{
		return false;
	}

	// Baseline: the legacy pointer path.
	FSubsystemRef Legacy = MakeSubsystem();
	Arrays.Register(**Legacy);
	TestTrue(TEXT("Legacy load succeeds"), (*Legacy)->LoadScenarioDefinition(Arrays.Scenario));
	const FString LegacyFingerprint = OrderInsensitiveFingerprint((*Legacy)->GetSimulationState());

	FSubsystemRef Activated = MakeSubsystem();
	Arrays.Register(**Activated);
	TestFalse(TEXT("No registry before activation"), (*Activated)->HasActiveScenarioRegistry());
	TestTrue(TEXT("Status starts Inactive"), (*Activated)->GetScenarioActivationStatus() == EStatus::Inactive);
	TestTrue(TEXT("Activation starts"), (*Activated)->ActivateScenario(FiveRegionScenarioId()));
	TestTrue(TEXT("Activation is asynchronous"), (*Activated)->GetScenarioActivationStatus() == EStatus::Loading);
	TestEqual(TEXT("State is untouched while loading"), (*Activated)->GetSimulationState().Factions.Num(), 0);

	WaitForActivation(*this, Activated);

	TSharedRef<FString> FirstExact = MakeShared<FString>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Activated, LegacyFingerprint, FirstExact]()
	{
		const ULivingWorldSimSubsystem& Sim = **Activated;
		TestTrue(TEXT("Activation succeeded"), Sim.GetScenarioActivationStatus() == EStatus::Succeeded);
		ReportErrors(*this, Sim.GetScenarioActivationDiagnostics());
		TestTrue(TEXT("Registry committed"), Sim.HasActiveScenarioRegistry());
		TestTrue(TEXT("Active Scenario ID"), Sim.GetActiveScenarioId() == FiveRegionScenarioId());
		TestEqual(TEXT("Registry has both Content Sets"), Sim.GetActiveDefinitionRegistry().GetActiveContentSetIds().Num(), 2);
		TestTrue(TEXT("Factions were created"), Sim.GetSimulationState().Factions.Num() > 0);
		TestEqual(TEXT("Activated state matches the legacy load (order-insensitive)"),
			OrderInsensitiveFingerprint(Sim.GetSimulationState()), LegacyFingerprint);
		*FirstExact = ExactFingerprint(Sim);

		// Repeated activation replaces registry and state without retaining anything.
		TestTrue(TEXT("Second activation starts"), (*Activated)->ActivateScenario(FiveRegionScenarioId()));
		return true;
	}));

	WaitForActivation(*this, Activated);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Activated, FirstExact]()
	{
		const ULivingWorldSimSubsystem& Sim = **Activated;
		TestTrue(TEXT("Second activation succeeded"), Sim.GetScenarioActivationStatus() == EStatus::Succeeded);
		TestEqual(TEXT("Second activation reproduces the first state exactly"), ExactFingerprint(Sim), *FirstExact);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldScenarioActivationWithoutManualArraysTest,
	"LivingWorldSim.Scenario.Activation.RunsWithoutManualArraysAndMatchesManualMode", ScenarioActivationTestFlags)

bool FLivingWorldScenarioActivationWithoutManualArraysTest::RunTest(const FString& Parameters)
{
	constexpr int32 Days = 30;

	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Phase 3B content loads"), Arrays.Load()))
	{
		return false;
	}

	// Manual mode reference run, recorded day by day.
	FSubsystemRef Manual = MakeSubsystem();
	Arrays.Register(**Manual);
	(*Manual)->SetSimulationLoggingSettings(false, false, false, false, false, false);
	TestTrue(TEXT("Manual mode is active"), (*Manual)->GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ManualArrays);
	TestTrue(TEXT("Manual load succeeds"), (*Manual)->LoadScenarioDefinition(Arrays.Scenario));
	TSharedRef<TArray<FString>> ManualDays = MakeShared<TArray<FString>>();
	ManualDays->Add(OrderInsensitiveFingerprint((*Manual)->GetSimulationState()));
	for (int32 Day = 1; Day <= Days; ++Day)
	{
		(*Manual)->RunDailySimulationTick();
		ManualDays->Add(OrderInsensitiveFingerprint((*Manual)->GetSimulationState()));
	}

	// Content Set activation with no manual arrays registered at all.
	FSubsystemRef Activated = MakeSubsystem();
	(*Activated)->SetSimulationLoggingSettings(false, false, false, false, false, false);
	TestTrue(TEXT("No definitions before activation"), (*Activated)->GetActiveDefinitionSource() == ELivingWorldDefinitionSource::None);
	(*Activated)->ActivateScenario(FiveRegionScenarioId());
	WaitForActivation(*this, Activated);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Activated, ManualDays, Arrays]()
	{
		ULivingWorldSimSubsystem& Sim = **Activated;
		TestTrue(TEXT("Activation succeeded without manual arrays"), Sim.GetScenarioActivationStatus() == EStatus::Succeeded);
		ReportErrors(*this, Sim.GetScenarioActivationDiagnostics());
		TestTrue(TEXT("Content Sets are the active source"), Sim.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ContentSets);
		TestEqual(TEXT("Day 0 matches manual mode"), OrderInsensitiveFingerprint(Sim.GetSimulationState()), (*ManualDays)[0]);
		for (int32 Day = 1; Day < ManualDays->Num(); ++Day)
		{
			Sim.RunDailySimulationTick();
			if (OrderInsensitiveFingerprint(Sim.GetSimulationState()) != (*ManualDays)[Day])
			{
				AddError(FString::Printf(TEXT("Content Set run diverges from manual mode on day %d."), Day));
				break;
			}
		}

		// The latest successful registration wins, in either direction.
		Arrays.Register(Sim);
		TestTrue(TEXT("Manual registration replaces the Content Set registry"),
			Sim.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ManualArrays);
		TestTrue(TEXT("Second activation starts"), Sim.ActivateScenario(FiveRegionScenarioId()));
		return true;
	}));

	WaitForActivation(*this, Activated);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Activated]()
	{
		TestTrue(TEXT("Activation replaces the manual registry"),
			(*Activated)->GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ContentSets);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldManualModeStrictTest,
	"LivingWorldSim.Definitions.ManualMode.StrictValidationKeepsPreviousDefinitions", ScenarioActivationTestFlags)

bool FLivingWorldManualModeStrictTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Phase 3B content loads"), Arrays.Load()))
	{
		return false;
	}

	FSubsystemRef Subsystem = MakeSubsystem();
	ULivingWorldSimSubsystem& Sim = **Subsystem;
	Arrays.Register(Sim);
	TestTrue(TEXT("Runner arrays are accepted"), Sim.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ManualArrays);
	ReportErrors(*this, Sim.GetManualDefinitionDiagnostics());
	TestEqual(TEXT("Trailing empty Resource slot is ignored"), Sim.GetActiveDefinitionRegistry().GetResourceDefinitions().Num(), 5);
	TestEqual(TEXT("All four actions are active"), Sim.GetActiveDefinitionRegistry().GetActionDefinitions().Num(), 4);
	TestTrue(TEXT("Legacy load succeeds"), Sim.LoadScenarioDefinition(Arrays.Scenario));
	const FString Before = ExactFingerprint(Sim);

	// Food is referenced by needs, actions, and rules. Leaving it out must be
	// rejected as a whole, not partly applied.
	FLegacyArrays Broken = Arrays;
	Broken.Resources.RemoveAt(0);
	AddExpectedError(TEXT("SetSimulationDefinitions rejected"), EAutomationExpectedErrorFlags::Contains, 1);
	Broken.Register(Sim);

	TestTrue(TEXT("Rejection is diagnosed with errors"),
		Sim.GetManualDefinitionDiagnostics().ContainsByPredicate([](const FLivingWorldDefinitionDiagnostic& D)
		{
			return D.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error;
		}));
	TestTrue(TEXT("Missing dependency is the reason"), HasCode(Sim.GetManualDefinitionDiagnostics(), ECode::MissingDependency));
	TestTrue(TEXT("Previous source stays active"), Sim.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ManualArrays);
	TestNotNull(TEXT("Previous definitions stay active"), Sim.GetActiveDefinitionRegistry().FindResourceById(TEXT("Food")));
	TestEqual(TEXT("Previous resource count kept"), Sim.GetActiveDefinitionRegistry().GetResourceDefinitions().Num(), 5);
	TestEqual(TEXT("Simulation state untouched"), ExactFingerprint(Sim), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldScenarioActivationCancelTest,
	"LivingWorldSim.Scenario.Activation.CancelAndSupersedeNeverInstallStale", ScenarioActivationTestFlags)

bool FLivingWorldScenarioActivationCancelTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Phase 3B content loads"), Arrays.Load()))
	{
		return false;
	}

	FSubsystemRef Subsystem = MakeSubsystem();
	Arrays.Register(**Subsystem);

	// Cancel before completion: synchronous Cancelled, nothing installed.
	TestTrue(TEXT("Activation starts"), (*Subsystem)->ActivateScenario(FiveRegionScenarioId()));
	(*Subsystem)->CancelScenarioActivation();
	TestTrue(TEXT("Cancel reports synchronously"), (*Subsystem)->GetScenarioActivationStatus() == EStatus::Cancelled);
	TestTrue(TEXT("Cancellation is diagnosed"),
		HasCode((*Subsystem)->GetScenarioActivationDiagnostics(), ECode::DefinitionLoadCancelled));
	TestFalse(TEXT("Cancelled request installs nothing"), (*Subsystem)->HasActiveScenarioRegistry());
	TestEqual(TEXT("Cancelled request leaves state empty"), (*Subsystem)->GetSimulationState().Factions.Num(), 0);
	(*Subsystem)->CancelScenarioActivation();
	TestTrue(TEXT("Second cancel is a no-op"), (*Subsystem)->GetScenarioActivationStatus() == EStatus::Cancelled);

	// Supersede: two back-to-back requests, only the newest may complete.
	TestTrue(TEXT("First of two requests starts"), (*Subsystem)->ActivateScenario(FiveRegionScenarioId()));
	TestTrue(TEXT("Second request supersedes"), (*Subsystem)->ActivateScenario(FiveRegionScenarioId()));
	WaitForActivation(*this, Subsystem);

	TSharedRef<FString> Installed = MakeShared<FString>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Subsystem, Installed]()
	{
		TestTrue(TEXT("Newest request succeeded"), (*Subsystem)->GetScenarioActivationStatus() == EStatus::Succeeded);
		ReportErrors(*this, (*Subsystem)->GetScenarioActivationDiagnostics());
		TestTrue(TEXT("Registry installed"), (*Subsystem)->HasActiveScenarioRegistry());
		*Installed = ExactFingerprint(**Subsystem);

		// Cancelling a later request keeps the installed registry and state.
		(*Subsystem)->ActivateScenario(FiveRegionScenarioId());
		(*Subsystem)->CancelScenarioActivation();
		TestTrue(TEXT("Later cancel reports Cancelled"), (*Subsystem)->GetScenarioActivationStatus() == EStatus::Cancelled);
		TestTrue(TEXT("Installed registry is kept after a cancel"), (*Subsystem)->HasActiveScenarioRegistry());
		TestEqual(TEXT("Installed state is kept after a cancel"), ExactFingerprint(**Subsystem), *Installed);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldScenarioStagingFailureTest,
	"LivingWorldSim.Scenario.Staging.LateFailuresLeaveStateUnchanged", ScenarioActivationTestFlags)

bool FLivingWorldScenarioStagingFailureTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Phase 3B content loads"), Arrays.Load()))
	{
		return false;
	}
	if (!TestTrue(TEXT("Five Region has at least two faction starts"), Arrays.Scenario->FactionStarts.Num() >= 2))
	{
		return false;
	}

	FSubsystemRef Subsystem = MakeSubsystem();
	Arrays.Register(**Subsystem);
	if (!TestTrue(TEXT("Baseline legacy load succeeds"), (*Subsystem)->LoadScenarioDefinition(Arrays.Scenario)))
	{
		return false;
	}
	const FLivingWorldSimulationState Baseline = (*Subsystem)->GetSimulationState();
	const FString BaselineFingerprint = ExactFingerprint(**Subsystem);

	const TArray<TObjectPtr<UResourceDefinition>> Resources = ToObjectPtrs(Arrays.Resources);
	const TArray<TObjectPtr<UNeedDefinition>> Needs = ToObjectPtrs(Arrays.Needs);
	const TArray<TObjectPtr<UGoalDefinition>> Goals = ToObjectPtrs(Arrays.Goals);
	const TArray<TObjectPtr<UActionDefinition>> Actions = ToObjectPtrs(Arrays.Actions);
	const TArray<TObjectPtr<UUnitDefinition>> Units = ToObjectPtrs(Arrays.Units);
	const TArray<TObjectPtr<UStatDefinition>> Stats = ToObjectPtrs(Arrays.Stats);
	FScenarioStagingDefinitions Definitions;
	Definitions.Resources = Resources;
	Definitions.Needs = Needs;
	Definitions.Goals = Goals;
	Definitions.Actions = Actions;
	Definitions.Units = Units;
	Definitions.Stats = Stats;
	Definitions.TerritoryRules = Arrays.Territory;

	// A valid but different geography, so a failure after the geography step
	// would visibly leak if staging were not transactional.
	TStrongObjectPtr<UWorldGeographyDefinition> AlteredGeography(DuplicateObject<UWorldGeographyDefinition>(
		Arrays.Scenario->AuthoredGeography.Get(), GetTransientPackage()));
	AlteredGeography->Geography.WorldId = TEXT("World.StagingAltered");

	TStrongObjectPtr<UUnitDefinition> GhostUnit(NewObject<UUnitDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
	GhostUnit->UnitTypeId = TEXT("GhostUnitNotActive");

	struct FCase
	{
		const TCHAR* Label;
		ECode ExpectedCode;
		TFunction<void(UScenarioDefinition&)> Break;
	};
	const FCase Cases[] = {
		{ TEXT("faction start with None FactionType"), ECode::InvalidScenarioFactionStart,
			[](UScenarioDefinition& S) { S.FactionStarts[0].FactionType = NAME_None; } },
		{ TEXT("starting unit that is not active"), ECode::InvalidScenarioReference,
			[&GhostUnit](UScenarioDefinition& S)
			{
				FScenarioUnitStart Ghost;
				Ghost.UnitDefinition = GhostUnit.Get();
				Ghost.StartingCount = 1.f;
				S.FactionStarts[0].StartingUnits.Add(Ghost);
			} },
		{ TEXT("altered geography with a missing starting site"), ECode::MissingStartingSite,
			[&AlteredGeography](UScenarioDefinition& S)
			{
				S.AuthoredGeography = AlteredGeography.Get();
				S.FactionStarts.Last().StartingSiteId = TEXT("Site.DoesNotExist");
			} },
		{ TEXT("altered geography with two starts claiming one site"), ECode::DuplicateStartingSiteClaim,
			[&AlteredGeography](UScenarioDefinition& S)
			{
				S.AuthoredGeography = AlteredGeography.Get();
				S.FactionStarts[0].bClaimsStartingSite = true;
				S.FactionStarts[0].StartingControlPercent = 100.f;
				S.FactionStarts[1].bClaimsStartingSite = true;
				S.FactionStarts[1].StartingControlPercent = 100.f;
				S.FactionStarts[1].StartingSiteId = S.FactionStarts[0].StartingSiteId;
			} },
	};

	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);

	for (const FCase& Case : Cases)
	{
		TStrongObjectPtr<UScenarioDefinition> Broken(DuplicateObject<UScenarioDefinition>(Arrays.Scenario, GetTransientPackage()));
		Broken->SetFlags(RF_Transient);
		Case.Break(*Broken);

		// Pure staging reports the expected code and never touches its input copy's caller.
		FLivingWorldSimulationState Staged = Baseline;
		int32 Claims = 0;
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		TestFalse(*FString::Printf(TEXT("Staging fails: %s"), Case.Label),
			FScenarioModel::StageScenarioState(*Broken, Definitions, Staged, Claims, Diagnostics));
		TestTrue(*FString::Printf(TEXT("Expected diagnostic: %s"), Case.Label), HasCode(Diagnostics, Case.ExpectedCode));

		// The legacy facade is transactional too.
		TestFalse(*FString::Printf(TEXT("Legacy load fails: %s"), Case.Label), (*Subsystem)->LoadScenarioDefinition(Broken.Get()));
		TestEqual(*FString::Printf(TEXT("State unchanged after: %s"), Case.Label), ExactFingerprint(**Subsystem), BaselineFingerprint);
	}

	TestTrue(TEXT("World ID never leaked from the altered geography"),
		(*Subsystem)->GetSimulationState().WorldState.WorldId != FName(TEXT("World.StagingAltered")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldScenarioAssetActivationTest,
	"LivingWorldSim.Scenario.Activation.AssetPickerFlowLikeBPSimRunner", ScenarioActivationTestFlags)

bool FLivingWorldScenarioAssetActivationTest::RunTest(const FString& Parameters)
{
	// Mirrors BP_SimRunner since Stage 6: no manual arrays, a Scenario picked
	// as an asset, then the completion status and first-error query.
	FSubsystemRef Subsystem = MakeSubsystem();
	ULivingWorldSimSubsystem& Sim = **Subsystem;
	Sim.SetSimulationLoggingSettings(false, false, false, false, false, false);

	// Nothing selected: fails synchronously with a readable error, nothing installed.
	TestFalse(TEXT("Empty selection is refused"), Sim.ActivateScenarioAsset(TSoftObjectPtr<UScenarioDefinition>()));
	TestTrue(TEXT("Empty selection: Failed"), Sim.GetScenarioActivationStatus() == EStatus::Failed);
	TestFalse(TEXT("Empty selection: first error is readable"), Sim.GetFirstScenarioActivationError().IsEmpty());
	TestTrue(TEXT("Empty selection: diagnosed"), HasCode(Sim.GetScenarioActivationDiagnostics(), ECode::PrimaryAssetNotDiscovered));
	TestTrue(TEXT("Empty selection: no definitions"), Sim.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::None);

	// The real Scenario asset, as the runner's dropdown supplies it.
	const TSoftObjectPtr<UScenarioDefinition> FiveRegion(FSoftObjectPath(TEXT("/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest.DA_Scenario_FiveRegionTest")));
	TestTrue(TEXT("Asset activation starts"), Sim.ActivateScenarioAsset(FiveRegion));
	WaitForActivation(*this, Subsystem);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Subsystem]()
	{
		const ULivingWorldSimSubsystem& Done = **Subsystem;
		TestTrue(TEXT("Asset activation succeeded"), Done.GetScenarioActivationStatus() == EStatus::Succeeded);
		ReportErrors(*this, Done.GetScenarioActivationDiagnostics());
		TestTrue(TEXT("No first error on success"), Done.GetFirstScenarioActivationError().IsEmpty());
		TestTrue(TEXT("Content Sets are the source"), Done.GetActiveDefinitionSource() == ELivingWorldDefinitionSource::ContentSets);
		TestTrue(TEXT("Active Scenario is Five Region"), Done.GetActiveScenarioId() == FiveRegionScenarioId());
		TestEqual(TEXT("Four factions"), Done.GetSimulationState().Factions.Num(), 4);
		TestTrue(TEXT("Geography is valid"), Done.ValidateWorldGeography());
		return true;
	}));
	return true;
}

} // namespace LivingWorldScenarioActivationTests

#endif
