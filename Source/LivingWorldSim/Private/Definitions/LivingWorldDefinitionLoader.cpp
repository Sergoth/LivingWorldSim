#include "Definitions/LivingWorldDefinitionLoader.h"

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
#include "Definitions/LivingWorldDefinitionDiscovery.h"
#include "Definitions/LivingWorldDefinitionLog.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

DEFINE_LOG_CATEGORY(LogLivingWorldDefinitions);

namespace LivingWorldDefinitionLoader
{
	using namespace LivingWorldDefinitionIdentity;

	FLivingWorldDefinitionDiagnostic MakeDiagnostic(
		ELivingWorldDefinitionDiagnosticCode Code,
		ELivingWorldDefinitionCategory Category,
		const FString& Message,
		const FPrimaryAssetId& SubjectId = FPrimaryAssetId(),
		const FSoftObjectPath& SubjectPath = FSoftObjectPath(),
		ELivingWorldDefinitionDiagnosticSeverity Severity =
			ELivingWorldDefinitionDiagnosticSeverity::Error
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = Severity;
		Diagnostic.Code = Code;
		Diagnostic.DefinitionCategory = Category;
		Diagnostic.ExpectedPrimaryAssetType = GetExpectedPrimaryAssetType(Category);
		Diagnostic.SubjectPrimaryAssetId = SubjectId;
		Diagnostic.SubjectPath = SubjectPath;
		Diagnostic.Message = Message;
		return Diagnostic;
	}

	bool HasErrors(const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics)
	{
		return Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Severity
					== ELivingWorldDefinitionDiagnosticSeverity::Error;
			}
		);
	}

	template <typename TDefinition>
	bool AddTyped(UObject* Object, TArray<TObjectPtr<TDefinition>>& OutDefinitions)
	{
		if (TDefinition* Typed = Cast<TDefinition>(Object))
		{
			OutDefinitions.Add(Typed);
			return true;
		}
		return false;
	}

	bool AddToInput(
		ELivingWorldDefinitionCategory Category,
		UObject* Object,
		FLivingWorldDefinitionRegistryInput& Input
	)
	{
		using ECategory = ELivingWorldDefinitionCategory;
		switch (Category)
		{
		case ECategory::Resource: return AddTyped(Object, Input.Resources);
		case ECategory::Need: return AddTyped(Object, Input.Needs);
		case ECategory::Goal: return AddTyped(Object, Input.Goals);
		case ECategory::Action: return AddTyped(Object, Input.Actions);
		case ECategory::Unit: return AddTyped(Object, Input.Units);
		case ECategory::Stat: return AddTyped(Object, Input.Stats);
		case ECategory::SimulationRule: return AddTyped(Object, Input.SimulationRules);
		case ECategory::EvaluationRule: return AddTyped(Object, Input.EvaluationRules);
		case ECategory::TerritoryRules: return AddTyped(Object, Input.TerritoryRules);
		case ECategory::Trait: return AddTyped(Object, Input.Traits);
		case ECategory::TraitPackage: return AddTyped(Object, Input.TraitPackages);
		case ECategory::TraitRule: return AddTyped(Object, Input.TraitRules);
		default: return false;
		}
	}
}

TSharedRef<FLivingWorldDefinitionLoader> FLivingWorldDefinitionLoader::Create()
{
	return MakeShareable(new FLivingWorldDefinitionLoader());
}

FLivingWorldDefinitionLoader::~FLivingWorldDefinitionLoader()
{
	ReleaseHandles();
}

void FLivingWorldDefinitionLoader::Start(
	const FLivingWorldDefinitionLoadRequest& InRequest,
	FLivingWorldDefinitionLoadComplete InOnComplete
)
{
	check(IsInGameThread());
	check(CurrentWave == INDEX_NONE && !bFinished);

	Request = InRequest;
	OnComplete = MoveTemp(InOnComplete);

	if (!UAssetManager::IsInitialized())
	{
		Result.Diagnostics.Add(LivingWorldDefinitionLoader::MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::InvalidRegistryInput,
			ELivingWorldDefinitionCategory::None,
			TEXT("Asset Manager is not initialized; definition activation cannot start.")
		));
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	if (!Preflight(AssetManager))
	{
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	TArray<FSoftObjectPath> Paths;
	Paths.Add(ScenarioPath);
	for (const FTopLevelAssetPath& BundlePath : AssetManager.GetAssetBundleEntry(
		Request.ScenarioId, LivingWorldDefinitionBundles::Definitions).AssetPaths)
	{
		Paths.Add(FSoftObjectPath(BundlePath));
	}

	for (int32 Index = 0; Index < Request.ProjectDefaultContentSetIds.Num(); ++Index)
	{
		const FPrimaryAssetId& SetId = Request.ProjectDefaultContentSetIds[Index];
		FLivingWorldContentSetRoot& Root = GraphInput.Roots.AddDefaulted_GetRef();
		Root.Id = SetId;
		Root.Path = SetId.IsValid() ? AssetManager.GetPrimaryAssetPath(SetId) : FSoftObjectPath();
		Root.Source = ELivingWorldContentSetRootSource::ProjectDefault;
		Root.ElementIndex = Index;

		// Invalid, wrong-type, or undiscovered roots are reported by the graph.
		if (LivingWorldDefinitionIdentity::HasExpectedPrimaryAssetType(
				SetId, ELivingWorldDefinitionCategory::ContentSet)
			&& !Root.Path.IsNull()
			&& !RequestedSetIds.Contains(SetId))
		{
			RequestedSetIds.Add(SetId);
			SetsInFlight.Add(SetId);
			AppendSetLoadPaths(AssetManager, SetId, Paths);
		}
	}

	RequestWave(MoveTemp(Paths));
}

bool FLivingWorldDefinitionLoader::Preflight(UAssetManager& AssetManager)
{
	using namespace LivingWorldDefinitionLoader;

	for (const FLivingWorldPrimaryAssetTypeContract& Contract :
		FLivingWorldDefinitionDiscovery::GetContracts())
	{
		FPrimaryAssetTypeInfo Info;
		if (!AssetManager.GetPrimaryAssetTypeInfo(Contract.PrimaryAssetType, Info))
		{
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::MissingPrimaryAssetTypeConfiguration,
				Contract.Category,
				FString::Printf(TEXT("Primary Asset type %s is not configured in Asset Manager settings."), *Contract.PrimaryAssetType.ToString())
			));
		}
	}

	const ELivingWorldDefinitionCategory ScenarioCategory =
		ELivingWorldDefinitionCategory::Scenario;
	if (!Request.ScenarioId.IsValid())
	{
		Result.Diagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot,
			ScenarioCategory,
			TEXT("Definition activation requires a Scenario Primary Asset ID.")
		));
	}
	else if (!HasExpectedPrimaryAssetType(Request.ScenarioId, ScenarioCategory))
	{
		Result.Diagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType,
			ScenarioCategory,
			FString::Printf(TEXT("Requested Scenario %s does not have type ScenarioDefinition."), *Request.ScenarioId.ToString()),
			Request.ScenarioId
		));
	}
	else
	{
		ScenarioPath = AssetManager.GetPrimaryAssetPath(Request.ScenarioId);
		if (ScenarioPath.IsNull())
		{
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered,
				ScenarioCategory,
				FString::Printf(TEXT("Requested Scenario %s was not discovered by Asset Manager."), *Request.ScenarioId.ToString()),
				Request.ScenarioId
			));
		}
	}

	return !HasErrors(Result.Diagnostics);
}

void FLivingWorldDefinitionLoader::AppendSetLoadPaths(
	UAssetManager& AssetManager,
	const FPrimaryAssetId& SetId,
	TArray<FSoftObjectPath>& OutPaths
) const
{
	const FSoftObjectPath SetPath = AssetManager.GetPrimaryAssetPath(SetId);
	if (!SetPath.IsNull())
	{
		OutPaths.Add(SetPath);
	}
	for (const FTopLevelAssetPath& BundlePath : AssetManager.GetAssetBundleEntry(
		SetId, LivingWorldDefinitionBundles::Definitions).AssetPaths)
	{
		OutPaths.Add(FSoftObjectPath(BundlePath));
	}
}

void FLivingWorldDefinitionLoader::RequestWave(TArray<FSoftObjectPath> Paths)
{
	const int32 Wave = ++CurrentWave;

	Paths.RemoveAll([](const FSoftObjectPath& Path) { return Path.IsNull(); });
	Paths.Sort(
		[](const FSoftObjectPath& Left, const FSoftObjectPath& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);
	for (int32 Index = Paths.Num() - 1; Index > 0; --Index)
	{
		if (Paths[Index] == Paths[Index - 1])
		{
			Paths.RemoveAt(Index);
		}
	}

	if (Paths.IsEmpty())
	{
		OnWaveLoaded(Wave);
		return;
	}

	TWeakPtr<FLivingWorldDefinitionLoader> WeakThis = AsShared();
	TSharedPtr<FStreamableHandle> Handle =
		UAssetManager::GetStreamableManager().RequestAsyncLoad(
			MoveTemp(Paths),
			FStreamableDelegate::CreateLambda(
				[WeakThis, Wave]()
				{
					if (TSharedPtr<FLivingWorldDefinitionLoader> Loader = WeakThis.Pin())
					{
						Loader->OnWaveLoaded(Wave);
					}
				}
			),
			FStreamableManager::DefaultAsyncLoadPriority,
			false,
			false,
			TEXT("LivingWorldDefinitionLoader")
		);

	if (Handle.IsValid())
	{
		Handles.Add(Handle);
	}
	else if (!bFinished && CurrentWave == Wave)
	{
		// The streamable manager had nothing to track. Continue directly; the
		// wave guard in OnWaveLoaded ignores a later duplicate callback.
		OnWaveLoaded(Wave);
	}
}

void FLivingWorldDefinitionLoader::OnWaveLoaded(int32 Wave)
{
	// Stale or duplicate callbacks (superseded wave, cancelled or finished
	// request) are ignored. Every accepted callback advances CurrentWave or
	// finishes, so each wave is processed at most once.
	if (bFinished || Wave != CurrentWave || Wave <= LastProcessedWave)
	{
		return;
	}
	LastProcessedWave = Wave;

	UAssetManager& AssetManager = UAssetManager::Get();
	if (bMemberWaveRequested)
	{
		BuildRegistry();
		return;
	}

	TArray<FPrimaryAssetId> NewSetIds;
	if (Wave == 0)
	{
		ProcessScenario(AssetManager);
		if (bFinished)
		{
			return;
		}
		for (const FLivingWorldContentSetRoot& Root : GraphInput.Roots)
		{
			if (Root.Source == ELivingWorldContentSetRootSource::Scenario
				&& LivingWorldDefinitionIdentity::HasExpectedPrimaryAssetType(
					Root.Id, ELivingWorldDefinitionCategory::ContentSet)
				&& !RequestedSetIds.Contains(Root.Id))
			{
				RequestedSetIds.Add(Root.Id);
				NewSetIds.Add(Root.Id);
			}
		}
	}

	ProcessLoadedSets(AssetManager, SetsInFlight, NewSetIds);

	if (!NewSetIds.IsEmpty())
	{
		NewSetIds.Sort(
			[](const FPrimaryAssetId& Left, const FPrimaryAssetId& Right)
			{
				return Left.ToString() < Right.ToString();
			}
		);
		SetsInFlight = NewSetIds;
		TArray<FSoftObjectPath> Paths;
		for (const FPrimaryAssetId& SetId : SetsInFlight)
		{
			AppendSetLoadPaths(AssetManager, SetId, Paths);
		}
		RequestWave(MoveTemp(Paths));
		return;
	}

	SetsInFlight.Reset();
	ResolveGraph();
}

void FLivingWorldDefinitionLoader::ProcessScenario(UAssetManager& AssetManager)
{
	using namespace LivingWorldDefinitionLoader;

	UScenarioDefinition* LoadedScenario =
		Cast<UScenarioDefinition>(ScenarioPath.ResolveObject());
	if (!LoadedScenario)
	{
		Result.Diagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::DefinitionLoadFailed,
			ELivingWorldDefinitionCategory::Scenario,
			FString::Printf(TEXT("Scenario %s at %s failed to load or is not a ScenarioDefinition."), *Request.ScenarioId.ToString(), *ScenarioPath.ToString()),
			Request.ScenarioId,
			ScenarioPath
		));
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	if (LoadedScenario->GetPrimaryAssetId() != Request.ScenarioId)
	{
		Result.Diagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType,
			ELivingWorldDefinitionCategory::Scenario,
			FString::Printf(TEXT("Requested Scenario %s loaded an object reporting %s."), *Request.ScenarioId.ToString(), *LoadedScenario->GetPrimaryAssetId().ToString()),
			Request.ScenarioId,
			ScenarioPath
		));
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	Scenario = LoadedScenario;
	for (int32 Index = 0; Index < LoadedScenario->ContentSets.Num(); ++Index)
	{
		FLivingWorldContentSetRoot& Root = GraphInput.Roots.AddDefaulted_GetRef();
		Root.Path = LoadedScenario->ContentSets[Index].ToSoftObjectPath();
		Root.Id = Root.Path.IsNull()
			? FPrimaryAssetId()
			: AssetManager.GetPrimaryAssetIdForPath(Root.Path);
		Root.Source = ELivingWorldContentSetRootSource::Scenario;
		Root.ReferringId = Request.ScenarioId;
		Root.ReferringPath = ScenarioPath;
		Root.ElementIndex = Index;
	}
}

void FLivingWorldDefinitionLoader::ProcessLoadedSets(
	UAssetManager& AssetManager,
	const TArray<FPrimaryAssetId>& SetIds,
	TArray<FPrimaryAssetId>& OutNewSetIds
)
{
	using namespace LivingWorldDefinitionLoader;

	for (const FPrimaryAssetId& SetId : SetIds)
	{
		const FSoftObjectPath SetPath = AssetManager.GetPrimaryAssetPath(SetId);
		const ULivingWorldContentSetDefinition* ContentSet =
			Cast<ULivingWorldContentSetDefinition>(SetPath.ResolveObject());
		if (!ContentSet)
		{
			// Left out of the node map; the graph also reports the reference.
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::DefinitionLoadFailed,
				ELivingWorldDefinitionCategory::ContentSet,
				FString::Printf(TEXT("Content Set %s at %s failed to load."), *SetId.ToString(), *SetPath.ToString()),
				SetId,
				SetPath
			));
			continue;
		}

		FLivingWorldContentSetNode Node = FLivingWorldContentSetGraph::MakeNode(
			*ContentSet,
			SetId,
			[&AssetManager](const FSoftObjectPath& Path)
			{
				return AssetManager.GetPrimaryAssetIdForPath(Path);
			}
		);

		for (const FLivingWorldContentSetReference& Child : Node.IncludedSets)
		{
			if (LivingWorldDefinitionIdentity::HasExpectedPrimaryAssetType(
					Child.TargetId, ELivingWorldDefinitionCategory::ContentSet)
				&& !RequestedSetIds.Contains(Child.TargetId))
			{
				RequestedSetIds.Add(Child.TargetId);
				OutNewSetIds.Add(Child.TargetId);
			}
		}

		GraphInput.Nodes.Add(SetId, MoveTemp(Node));
	}
}

void FLivingWorldDefinitionLoader::ResolveGraph()
{
	using namespace LivingWorldDefinitionLoader;

	if (GraphInput.Roots.IsEmpty())
	{
		Result.Diagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot,
			ELivingWorldDefinitionCategory::ContentSet,
			FString::Printf(TEXT("Scenario %s has no Content Set roots and no project-default Content Sets are configured."), *Request.ScenarioId.ToString()),
			Request.ScenarioId,
			ScenarioPath
		));
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	FLivingWorldContentSetGraph::Resolve(GraphInput, GraphResult);
	Result.Diagnostics.Append(GraphResult.Diagnostics);
	if (HasErrors(Result.Diagnostics))
	{
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	// Bundle metadata should already have loaded every member. Anything still
	// unresolved (for example stale bundle data) gets one explicit final wave.
	TArray<FSoftObjectPath> MissingPaths;
	for (const FLivingWorldActiveDefinitionMember& Member : GraphResult.Members)
	{
		if (!Member.DefinitionPath.ResolveObject())
		{
			MissingPaths.Add(Member.DefinitionPath);
		}
	}

	if (!MissingPaths.IsEmpty())
	{
		bMemberWaveRequested = true;
		RequestWave(MoveTemp(MissingPaths));
		return;
	}

	BuildRegistry();
}

void FLivingWorldDefinitionLoader::BuildRegistry()
{
	using namespace LivingWorldDefinitionLoader;

	UScenarioDefinition* ActiveScenario = Scenario.Get();
	FLivingWorldDefinitionRegistryInput Input;
	Input.BuildMode = ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation;
	Input.ActiveScenario = ActiveScenario;
	Input.ActiveGeography = ActiveScenario ? ActiveScenario->AuthoredGeography : nullptr;
	Input.ActiveContentSetIds = GraphResult.ActiveContentSetIds;

	for (const FLivingWorldActiveDefinitionMember& Member : GraphResult.Members)
	{
		UObject* Object = Member.DefinitionPath.ResolveObject();
		if (!Object)
		{
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::DefinitionLoadFailed,
				Member.Category,
				FString::Printf(TEXT("Definition %s at %s failed to load."), *Member.DefinitionId.ToString(), *Member.DefinitionPath.ToString()),
				Member.DefinitionId,
				Member.DefinitionPath
			));
			continue;
		}

		if (Object->GetPrimaryAssetId() != Member.DefinitionId)
		{
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType,
				Member.Category,
				FString::Printf(TEXT("%s resolved to %s, which reports Primary Asset ID %s."), *Member.DefinitionId.ToString(), *Object->GetPathName(), *Object->GetPrimaryAssetId().ToString()),
				Member.DefinitionId,
				Member.DefinitionPath
			));
			continue;
		}

		if (!AddToInput(Member.Category, Object, Input))
		{
			Result.Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::UnexpectedContentSetMemberType,
				Member.Category,
				FString::Printf(TEXT("%s loaded as class %s, which does not match its Content Set category."), *Member.DefinitionId.ToString(), *Object->GetClass()->GetPathName()),
				Member.DefinitionId,
				Member.DefinitionPath
			));
			continue;
		}

		FLivingWorldDefinitionProvenanceInput& Provenance =
			Input.DefinitionProvenance.AddDefaulted_GetRef();
		Provenance.Definition = Object;
		Provenance.ContributingContentSetIds = Member.ContributingContentSetIds;
	}

	if (HasErrors(Result.Diagnostics))
	{
		Finish(ELivingWorldDefinitionActivationStatus::Failed);
		return;
	}

	TArray<FLivingWorldDefinitionDiagnostic> BuildDiagnostics;
	const bool bBuilt = FLivingWorldDefinitionRegistry::Build(
		Input,
		Result.Registry,
		BuildDiagnostics
	);
	Result.Diagnostics.Append(BuildDiagnostics);
	Finish(bBuilt && !HasErrors(Result.Diagnostics)
		? ELivingWorldDefinitionActivationStatus::Succeeded
		: ELivingWorldDefinitionActivationStatus::Failed);
}

void FLivingWorldDefinitionLoader::Cancel()
{
	if (bFinished)
	{
		return;
	}

	for (const TSharedPtr<FStreamableHandle>& Handle : Handles)
	{
		if (Handle.IsValid() && Handle->IsActive())
		{
			Handle->CancelHandle();
		}
	}

	Result.Registry = FLivingWorldDefinitionRegistry();
	Result.Diagnostics.Add(LivingWorldDefinitionLoader::MakeDiagnostic(
		ELivingWorldDefinitionDiagnosticCode::DefinitionLoadCancelled,
		ELivingWorldDefinitionCategory::Scenario,
		FString::Printf(TEXT("Definition activation for %s was cancelled or superseded."), *Request.ScenarioId.ToString()),
		Request.ScenarioId,
		ScenarioPath,
		ELivingWorldDefinitionDiagnosticSeverity::Warning
	));
	Finish(ELivingWorldDefinitionActivationStatus::Cancelled);
}

void FLivingWorldDefinitionLoader::Finish(
	ELivingWorldDefinitionActivationStatus Status
)
{
	if (bFinished)
	{
		return;
	}

	// The completion delegate may drop the owner's last reference.
	TSharedRef<FLivingWorldDefinitionLoader> KeepAlive = AsShared();
	bFinished = true;

	Result.Status = Status;
	Result.RequestToken = Request.RequestToken;
	Result.ScenarioId = Request.ScenarioId;
	if (Status != ELivingWorldDefinitionActivationStatus::Succeeded)
	{
		Result.Registry = FLivingWorldDefinitionRegistry();
	}
	Result.Diagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);

	// Handles stay alive while the consumer copies the registry.
	FLivingWorldDefinitionLoadComplete Callback = MoveTemp(OnComplete);
	Callback.ExecuteIfBound(Result);

	ReleaseHandles();
	Result.Registry = FLivingWorldDefinitionRegistry();
	GraphInput = FLivingWorldContentSetGraphInput();
}

void FLivingWorldDefinitionLoader::ReleaseHandles()
{
	for (const TSharedPtr<FStreamableHandle>& Handle : Handles)
	{
		if (Handle.IsValid() && Handle->IsActive())
		{
			Handle->ReleaseHandle();
		}
	}
	Handles.Reset();
}
