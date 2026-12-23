#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Definitions/LivingWorldDefinitionLoader.h"
#include "Definitions/LivingWorldDefinitionLog.h"
#include "Engine/AssetManager.h"
#include "Settings/LivingWorldDefinitionDiscoverySettings.h"
#include "Simulation/ScenarioModel.h"

// Stages 4 and 5 of the Primary Asset migration.
//
// The simulation reads one active registry. ActivateScenario builds it from
// Content Sets; deprecated SetSimulationDefinitions builds it from manual
// arrays through the same strict validation. Either way it is installed only
// when valid, and the typed definition arrays are refreshed from it in
// canonical order, so registration order never affects the simulation.
//
// ActivateScenario also stages the complete Scenario start in a copy of the
// state and commits registry and state together. Nothing is committed on any
// failure.

namespace LivingWorldScenarioActivation
{
	template <typename TDefinition>
	TArray<TObjectPtr<TDefinition>> ToObjectArray(
		TLivingWorldConstDefinitionView<TDefinition> View
	)
	{
		TArray<TObjectPtr<TDefinition>> Result;
		Result.Reserve(View.Num());
		for (const TDefinition* Definition : View)
		{
			Result.Add(const_cast<TDefinition*>(Definition));
		}
		return Result;
	}

	FLivingWorldDefinitionDiagnostic MakeActivationError(
		ELivingWorldDefinitionDiagnosticCode Code,
		FPrimaryAssetId ScenarioId,
		const FString& Message
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = ELivingWorldDefinitionDiagnosticSeverity::Error;
		Diagnostic.Code = Code;
		Diagnostic.SubjectPrimaryAssetId = ScenarioId;
		Diagnostic.Message = Message;
		return Diagnostic;
	}
}

void ULivingWorldSimSubsystem::InstallDefinitionRegistry(
	const FLivingWorldDefinitionRegistry& Registry,
	ELivingWorldDefinitionSource Source
)
{
	using namespace LivingWorldScenarioActivation;

	check(Registry.IsValid());
	ActiveDefinitionRegistry = Registry;
	ClearPlanCommitments();
	ActiveDefinitionSource = Source;

	// Read cache for the existing service interfaces, always canonical order.
	ResourceDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetResourceDefinitions());
	NeedDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetNeedDefinitions());
	GoalDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetGoalDefinitions());
	ActionDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetActionDefinitions());
	UnitDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetUnitDefinitions());
	StatDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetStatDefinitions());
	SimulationRuleDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetSimulationRuleDefinitions());
	EvaluationRuleDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetEvaluationRuleDefinitions());
	TraitDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetTraitDefinitions());
	TraitPackageDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetTraitPackageDefinitions());
	TraitRuleDefinitions = ToObjectArray(ActiveDefinitionRegistry.GetTraitRuleDefinitions());
	TerritoryControlRules = const_cast<UTerritoryControlRulesDefinition*>(
		ActiveDefinitionRegistry.GetSelectedTerritoryRules());
}

void ULivingWorldSimSubsystem::RegisterManualDefinitions(
	const TArray<UResourceDefinition*>& InResources,
	const TArray<UNeedDefinition*>& InNeeds,
	const TArray<UGoalDefinition*>& InGoals,
	const TArray<UActionDefinition*>& InActions,
	const TArray<UUnitDefinition*>& InUnits,
	const TArray<UStatDefinition*>& InStats,
	const TArray<USimulationRuleDefinition*>& InRules,
	UTerritoryControlRulesDefinition* InTerritoryControlRules,
	const TArray<UEvaluationRuleDefinition*>& InEvaluationRules,
	const TArray<UTraitDefinition*>& InTraits,
	const TArray<UTraitPackageDefinition*>& InTraitPackages,
	const TArray<UTraitRuleDefinition*>& InTraitRules
)
{
	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode = ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects;

	// Empty slots are an authoring artifact of Blueprint arrays and carry no
	// meaning, so they are skipped rather than rejected.
	int32 IgnoredEmptySlots = 0;
	auto Copy = [&IgnoredEmptySlots](const auto& Source, auto& Target)
	{
		for (auto* Definition : Source)
		{
			if (Definition)
			{
				Target.Add(Definition);
			}
			else
			{
				++IgnoredEmptySlots;
			}
		}
	};
	Copy(InResources, Input.Resources);
	Copy(InNeeds, Input.Needs);
	Copy(InGoals, Input.Goals);
	Copy(InActions, Input.Actions);
	Copy(InUnits, Input.Units);
	Copy(InStats, Input.Stats);
	Copy(InRules, Input.SimulationRules);
	Copy(InEvaluationRules, Input.EvaluationRules);
	Copy(InTraits, Input.Traits);
	Copy(InTraitPackages, Input.TraitPackages);
	Copy(InTraitRules, Input.TraitRules);
	if (InTerritoryControlRules)
	{
		Input.TerritoryRules.Add(InTerritoryControlRules);
		Input.SelectedTerritoryRules = InTerritoryControlRules;
	}

	// Registering nothing at all is an explicit clear, as it always was. It is
	// not invalid content, so it is not an error.
	if (Input.Resources.IsEmpty() && Input.Needs.IsEmpty() && Input.Goals.IsEmpty()
		&& Input.Actions.IsEmpty() && Input.Units.IsEmpty() && Input.Stats.IsEmpty()
		&& Input.SimulationRules.IsEmpty() && Input.EvaluationRules.IsEmpty()
		&& Input.TerritoryRules.IsEmpty() && Input.Traits.IsEmpty() && Input.TraitPackages.IsEmpty()
		&& Input.TraitRules.IsEmpty())
	{
		ManualDefinitionDiagnostics.Reset();
		ActiveDefinitionRegistry = FLivingWorldDefinitionRegistry();
		ActiveDefinitionSource = ELivingWorldDefinitionSource::None;
		ResourceDefinitions.Reset();
		NeedDefinitions.Reset();
		GoalDefinitions.Reset();
		ActionDefinitions.Reset();
		UnitDefinitions.Reset();
		StatDefinitions.Reset();
		SimulationRuleDefinitions.Reset();
		EvaluationRuleDefinitions.Reset();
		TraitDefinitions.Reset();
		TraitPackageDefinitions.Reset();
		TraitRuleDefinitions.Reset();
		TerritoryControlRules = nullptr;
		UE_LOG(LogLivingWorldDefinitions, Log,
			TEXT("SetSimulationDefinitions received no definitions: active definitions cleared."));
		return;
	}

	FLivingWorldDefinitionRegistry Candidate;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
	const bool bBuilt = FLivingWorldDefinitionRegistry::Build(Input, Candidate, Diagnostics);
	Diagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
	ManualDefinitionDiagnostics = Diagnostics;

	if (!bBuilt || !Candidate.IsValid())
	{
		UE_LOG(LogLivingWorldDefinitions, Error,
			TEXT("SetSimulationDefinitions rejected: the definitions failed validation with %d diagnostic(s). The previous definitions are still active."),
			Diagnostics.Num());
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : Diagnostics)
		{
			// Details at Warning; the single summary line above is the error.
			UE_LOG(LogLivingWorldDefinitions, Warning, TEXT("  [%s] %s"),
				*StaticEnum<ELivingWorldDefinitionDiagnosticCode>()->GetNameStringByValue(static_cast<int64>(Diagnostic.Code)),
				*Diagnostic.Message);
		}
		return;
	}

	InstallDefinitionRegistry(Candidate, ELivingWorldDefinitionSource::ManualArrays);

	UE_LOG(LogTemp, Warning,
		TEXT("LivingWorldSim: Loaded Definitions | Resources: %d | Needs: %d | Goals: %d | Actions: %d | Units: %d | Stats: %d | Rules: %d | TerritoryRules: %s | EvaluationRules: %d | PlanningHorizonTicks: %d | IgnoredEmptySlots: %d"),
		ResourceDefinitions.Num(), NeedDefinitions.Num(), GoalDefinitions.Num(),
		ActionDefinitions.Num(), UnitDefinitions.Num(), StatDefinitions.Num(),
		SimulationRuleDefinitions.Num(),
		TerritoryControlRules ? *TerritoryControlRules->GetName() : TEXT("None"),
		EvaluationRuleDefinitions.Num(), PlanningHorizonTicks, IgnoredEmptySlots);
}

ELivingWorldDefinitionSource ULivingWorldSimSubsystem::GetActiveDefinitionSource() const
{
	return ActiveDefinitionSource;
}

TArray<FLivingWorldDefinitionDiagnostic>
ULivingWorldSimSubsystem::GetManualDefinitionDiagnostics() const
{
	return ManualDefinitionDiagnostics;
}

void ULivingWorldSimSubsystem::Deinitialize()
{
	if (ActiveScenarioLoader.IsValid())
	{
		// Invalidate the token first so the cancellation result is ignored.
		ActiveScenarioActivationToken = 0;
		TSharedPtr<FLivingWorldDefinitionLoader> Loader = MoveTemp(ActiveScenarioLoader);
		Loader->Cancel();
	}

	Super::Deinitialize();
}

FScenarioStagingDefinitions ULivingWorldSimSubsystem::MakeLegacyStagingDefinitions() const
{
	FScenarioStagingDefinitions Definitions;
	Definitions.Resources = ResourceDefinitions;
	Definitions.Needs = NeedDefinitions;
	Definitions.Goals = GoalDefinitions;
	Definitions.Actions = ActionDefinitions;
	Definitions.Units = UnitDefinitions;
	Definitions.Stats = StatDefinitions;
	Definitions.EvaluationRules = EvaluationRuleDefinitions;
	Definitions.SimulationRules = SimulationRuleDefinitions;
	Definitions.Traits = TraitDefinitions;
	Definitions.TraitPackages = TraitPackageDefinitions;
	Definitions.TraitRules = TraitRuleDefinitions;
	Definitions.TerritoryRules = TerritoryControlRules;
	return Definitions;
}

bool ULivingWorldSimSubsystem::ActivateScenario(FPrimaryAssetId ScenarioId)
{
	using namespace LivingWorldScenarioActivation;

	const uint64 Token = ++LastScenarioActivationToken;
	ActiveScenarioActivationToken = Token;

	// Supersede any unfinished request. The token changed first, so the old
	// loader's synchronous Cancelled result is ignored as stale.
	if (TSharedPtr<FLivingWorldDefinitionLoader> Previous = MoveTemp(ActiveScenarioLoader))
	{
		Previous->Cancel();
	}

	if (!UAssetManager::IsInitialized())
	{
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		Diagnostics.Add(MakeActivationError(
			ELivingWorldDefinitionDiagnosticCode::DefinitionLoadFailed, ScenarioId,
			FString::Printf(TEXT("Scenario activation for %s not started: Asset Manager is not initialized."),
				*ScenarioId.ToString())));
		FinishScenarioActivation(ScenarioId, ELivingWorldDefinitionActivationStatus::Failed, MoveTemp(Diagnostics));
		return false;
	}

	FLivingWorldDefinitionLoadRequest Request;
	Request.ScenarioId = ScenarioId;
	Request.RequestToken = Token;

	UAssetManager& AssetManager = UAssetManager::Get();
	for (const TSoftObjectPtr<ULivingWorldContentSetDefinition>& DefaultSet :
		GetDefault<ULivingWorldDefinitionDiscoverySettings>()->ProjectDefaultContentSets)
	{
		const FSoftObjectPath Path = DefaultSet.ToSoftObjectPath();
		// An unresolved default stays as an invalid ID so the loader reports it.
		Request.ProjectDefaultContentSetIds.Add(
			Path.IsNull() ? FPrimaryAssetId() : AssetManager.GetPrimaryAssetIdForPath(Path));
	}

	ScenarioActivationStatus = ELivingWorldDefinitionActivationStatus::Loading;

	TSharedRef<FLivingWorldDefinitionLoader> Loader = FLivingWorldDefinitionLoader::Create();
	ActiveScenarioLoader = Loader;

	TWeakObjectPtr<ULivingWorldSimSubsystem> WeakThis(this);
	Loader->Start(
		Request,
		FLivingWorldDefinitionLoadComplete::CreateLambda(
			[WeakThis](const FLivingWorldDefinitionLoadResult& Result)
			{
				if (ULivingWorldSimSubsystem* Subsystem = WeakThis.Get())
				{
					Subsystem->HandleScenarioActivationLoadComplete(Result);
				}
			}
		)
	);
	return true;
}

bool ULivingWorldSimSubsystem::ActivateScenarioAsset(TSoftObjectPtr<UScenarioDefinition> Scenario)
{
	using namespace LivingWorldScenarioActivation;

	const FSoftObjectPath Path = Scenario.ToSoftObjectPath();
	const FPrimaryAssetId ScenarioId = (!Path.IsNull() && UAssetManager::IsInitialized())
		? UAssetManager::Get().GetPrimaryAssetIdForPath(Path)
		: FPrimaryAssetId();

	if (!ScenarioId.IsValid())
	{
		// Supersede anything in flight so a stale result cannot land later.
		ActiveScenarioActivationToken = ++LastScenarioActivationToken;
		if (TSharedPtr<FLivingWorldDefinitionLoader> Previous = MoveTemp(ActiveScenarioLoader))
		{
			Previous->Cancel();
		}

		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		Diagnostics.Add(MakeActivationError(ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered, ScenarioId,
			Path.IsNull()
				? FString(TEXT("Activate Scenario: no Scenario asset was selected."))
				: FString::Printf(TEXT("Activate Scenario: '%s' is not a discovered Scenario. Scenario assets must be in a folder scanned for ScenarioDefinition (see Project Settings > Asset Manager)."),
					*Path.ToString())));
		FinishScenarioActivation(ScenarioId, ELivingWorldDefinitionActivationStatus::Failed, MoveTemp(Diagnostics));
		return false;
	}

	return ActivateScenario(ScenarioId);
}

FString ULivingWorldSimSubsystem::GetFirstScenarioActivationError() const
{
	for (const FLivingWorldDefinitionDiagnostic& Diagnostic : ScenarioActivationDiagnostics)
	{
		if (Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error)
		{
			return Diagnostic.Message;
		}
	}
	return FString();
}

void ULivingWorldSimSubsystem::CancelScenarioActivation()
{
	if (!ActiveScenarioLoader.IsValid())
	{
		return;
	}

	// The loader reports Cancelled synchronously with the current token, so it
	// flows through the normal completion path and fires the event once.
	TSharedPtr<FLivingWorldDefinitionLoader> Loader = ActiveScenarioLoader;
	Loader->Cancel();
}

void ULivingWorldSimSubsystem::HandleScenarioActivationLoadComplete(
	const FLivingWorldDefinitionLoadResult& Result
)
{
	using namespace LivingWorldScenarioActivation;
	using ECode = ELivingWorldDefinitionDiagnosticCode;

	if (Result.RequestToken != ActiveScenarioActivationToken)
	{
		UE_LOG(LogLivingWorldDefinitions, Verbose,
			TEXT("Ignoring superseded Scenario activation result for %s (request %llu)."),
			*Result.ScenarioId.ToString(), Result.RequestToken);
		return;
	}

	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics = Result.Diagnostics;

	if (!Result.IsSuccess())
	{
		FinishScenarioActivation(Result.ScenarioId, Result.Status, MoveTemp(Diagnostics));
		return;
	}

	// Copy into a local while the loader still holds its handles. Every object
	// it references is also held by the Scenario/registry objects until commit.
	const FLivingWorldDefinitionRegistry& Candidate = Result.Registry;
	const UScenarioDefinition* Scenario = Candidate.GetActiveScenario();
	if (!Scenario)
	{
		Diagnostics.Add(MakeActivationError(ECode::RegistryConstructionFailure, Result.ScenarioId,
			TEXT("Scenario activation produced a registry without an active Scenario.")));
		FinishScenarioActivation(Result.ScenarioId, ELivingWorldDefinitionActivationStatus::Failed, MoveTemp(Diagnostics));
		return;
	}

	// Stage the whole Scenario start from registry views in a copy of state.
	const TArray<TObjectPtr<UResourceDefinition>> Resources = ToObjectArray(Candidate.GetResourceDefinitions());
	const TArray<TObjectPtr<UNeedDefinition>> Needs = ToObjectArray(Candidate.GetNeedDefinitions());
	const TArray<TObjectPtr<UGoalDefinition>> Goals = ToObjectArray(Candidate.GetGoalDefinitions());
	const TArray<TObjectPtr<UActionDefinition>> Actions = ToObjectArray(Candidate.GetActionDefinitions());
	const TArray<TObjectPtr<UUnitDefinition>> Units = ToObjectArray(Candidate.GetUnitDefinitions());
	const TArray<TObjectPtr<UStatDefinition>> Stats = ToObjectArray(Candidate.GetStatDefinitions());
	const TArray<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules =
		ToObjectArray(Candidate.GetEvaluationRuleDefinitions());
	const TArray<TObjectPtr<USimulationRuleDefinition>> SimulationRules =
		ToObjectArray(Candidate.GetSimulationRuleDefinitions());
	const TArray<TObjectPtr<UTraitDefinition>> Traits = ToObjectArray(Candidate.GetTraitDefinitions());
	const TArray<TObjectPtr<UTraitPackageDefinition>> TraitPackages = ToObjectArray(Candidate.GetTraitPackageDefinitions());
	const TArray<TObjectPtr<UTraitRuleDefinition>> ActiveTraitRules = ToObjectArray(Candidate.GetTraitRuleDefinitions());

	FScenarioStagingDefinitions StagingDefinitions;
	StagingDefinitions.Resources = Resources;
	StagingDefinitions.Needs = Needs;
	StagingDefinitions.Goals = Goals;
	StagingDefinitions.Actions = Actions;
	StagingDefinitions.Units = Units;
	StagingDefinitions.Stats = Stats;
	StagingDefinitions.EvaluationRules = EvaluationRules;
	StagingDefinitions.SimulationRules = SimulationRules;
	StagingDefinitions.Traits = Traits;
	StagingDefinitions.TraitPackages = TraitPackages;
	StagingDefinitions.TraitRules = ActiveTraitRules;
	StagingDefinitions.TerritoryRules = Candidate.GetSelectedTerritoryRules();

	FLivingWorldSimulationState StagedState = SimulationState;
	int32 AppliedClaims = 0;
	if (!FScenarioModel::StageScenarioState(*Scenario, StagingDefinitions, StagedState, AppliedClaims, Diagnostics))
	{
		FinishScenarioActivation(Result.ScenarioId, ELivingWorldDefinitionActivationStatus::Failed, MoveTemp(Diagnostics));
		return;
	}

	// Commit registry and state together. The registry becomes the active definitions.
	InstallDefinitionRegistry(Candidate, ELivingWorldDefinitionSource::ContentSets);
	SimulationState = MoveTemp(StagedState);
	RememberScenario(*ActiveDefinitionRegistry.GetActiveScenario());
	ClearPlanCommitments();
	StartScenarioTraits(*ActiveDefinitionRegistry.GetActiveScenario());

	UE_LOG(LogLivingWorldDefinitions, Display,
		TEXT("Scenario activation for %s committed: %d faction(s), %d unit group(s), %d starting claim(s), %d Content Set(s)."),
		*Result.ScenarioId.ToString(), SimulationState.Factions.Num(),
		SimulationState.UnitGroups.Num(), AppliedClaims,
		ActiveDefinitionRegistry.GetActiveContentSetIds().Num());

	FinishScenarioActivation(Result.ScenarioId, ELivingWorldDefinitionActivationStatus::Succeeded, MoveTemp(Diagnostics));
}

void ULivingWorldSimSubsystem::FinishScenarioActivation(
	FPrimaryAssetId ScenarioId,
	ELivingWorldDefinitionActivationStatus Status,
	TArray<FLivingWorldDefinitionDiagnostic>&& Diagnostics
)
{
	Diagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
	ScenarioActivationDiagnostics = MoveTemp(Diagnostics);
	ScenarioActivationStatus = Status;

	// Handles are released after the event, which matches the loader's
	// contract that consumers copy what they keep inside the callback.
	TSharedPtr<FLivingWorldDefinitionLoader> FinishedLoader = MoveTemp(ActiveScenarioLoader);

	if (Status != ELivingWorldDefinitionActivationStatus::Succeeded)
	{
		UE_LOG(LogLivingWorldDefinitions, Warning,
			TEXT("Scenario activation for %s %s with %d diagnostic(s). The previously installed registry and simulation state are unchanged."),
			*ScenarioId.ToString(),
			Status == ELivingWorldDefinitionActivationStatus::Cancelled ? TEXT("was cancelled") : TEXT("failed"),
			ScenarioActivationDiagnostics.Num());
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : ScenarioActivationDiagnostics)
		{
			UE_LOG(LogLivingWorldDefinitions, Warning, TEXT("  [%s] %s"),
				*StaticEnum<ELivingWorldDefinitionDiagnosticCode>()->GetNameStringByValue(static_cast<int64>(Diagnostic.Code)),
				*Diagnostic.Message);
		}
	}

	OnScenarioActivationCompleted.Broadcast(ScenarioId, Status);
}

ELivingWorldDefinitionActivationStatus
ULivingWorldSimSubsystem::GetScenarioActivationStatus() const
{
	return ScenarioActivationStatus;
}

TArray<FLivingWorldDefinitionDiagnostic>
ULivingWorldSimSubsystem::GetScenarioActivationDiagnostics() const
{
	return ScenarioActivationDiagnostics;
}

bool ULivingWorldSimSubsystem::HasActiveScenarioRegistry() const
{
	return ActiveDefinitionRegistry.IsValid()
		&& ActiveDefinitionRegistry.GetActiveScenario() != nullptr;
}

FPrimaryAssetId ULivingWorldSimSubsystem::GetActiveScenarioId() const
{
	const UScenarioDefinition* Scenario = ActiveDefinitionRegistry.GetActiveScenario();
	return Scenario ? Scenario->GetPrimaryAssetId() : FPrimaryAssetId();
}

const FLivingWorldDefinitionRegistry&
ULivingWorldSimSubsystem::GetActiveDefinitionRegistry() const
{
	return ActiveDefinitionRegistry;
}
