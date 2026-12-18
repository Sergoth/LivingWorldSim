#pragma once

#include "CoreMinimal.h"
#include "Definitions/LivingWorldContentSetGraph.h"
#include "Definitions/LivingWorldDefinitionActivationTypes.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "Definitions/LivingWorldDefinitionRegistry.h"
#include "Templates/SharedPointer.h"
#include "UObject/PrimaryAssetId.h"

class UAssetManager;
class UScenarioDefinition;
struct FStreamableHandle;

/** One activation request: a Scenario plus project-default Content Sets. */
struct FLivingWorldDefinitionLoadRequest
{
	FPrimaryAssetId ScenarioId;

	/**
	 * Project-default roots resolved by the caller from
	 * ULivingWorldDefinitionDiscoverySettings. Scenario roots are not listed
	 * here; the loader reads them from the loaded Scenario.
	 */
	TArray<FPrimaryAssetId> ProjectDefaultContentSetIds;

	/** Caller-owned monotonic token echoed in the result. */
	uint64 RequestToken = 0;
};

/**
 * Outcome of one load request.
 *
 * The registry holds UObject pointers but this struct is not GC-visible. The
 * loader keeps every loaded package alive until the completion delegate
 * returns, so a consumer must copy the registry into a UPROPERTY before then.
 */
struct FLivingWorldDefinitionLoadResult
{
	ELivingWorldDefinitionActivationStatus Status =
		ELivingWorldDefinitionActivationStatus::Failed;
	uint64 RequestToken = 0;
	FPrimaryAssetId ScenarioId;
	FLivingWorldDefinitionRegistry Registry;
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;

	bool IsSuccess() const
	{
		return Status == ELivingWorldDefinitionActivationStatus::Succeeded;
	}
};

DECLARE_DELEGATE_OneParam(
	FLivingWorldDefinitionLoadComplete,
	const FLivingWorldDefinitionLoadResult&
);

/**
 * Unreal-facing asynchronous definition loader for one activation request.
 *
 * Sequence:
 * 1. Preflight: required Primary Asset types are configured; requested IDs
 *    have the expected type and are discovered.
 * 2. Wave 0 loads the Scenario, its Definitions bundle (its Content Set
 *    roots), and every project-default set with its Definitions bundle.
 * 3. Each later wave loads newly reached nested Content Sets with their
 *    Definitions bundles, until no unvisited set remains.
 * 4. FLivingWorldContentSetGraph resolves membership, cycles, and broken refs.
 * 5. Any member a stale bundle missed is loaded in one final wave.
 * 6. Resolved objects go through FLivingWorldDefinitionRegistry::Build in
 *    strict AssetManagerActivation mode: the single validation path.
 *
 * The loader uses private streamable handles, so it never changes Asset
 * Manager primary-asset load state, and it releases them after completion.
 * It never touches simulation state and never enumerates the inventory to
 * decide membership. Game thread only.
 */
class FLivingWorldDefinitionLoader
	: public TSharedFromThis<FLivingWorldDefinitionLoader>
{
public:
	static TSharedRef<FLivingWorldDefinitionLoader> Create();
	~FLivingWorldDefinitionLoader();

	/**
	 * Starts the request. OnComplete fires exactly once: possibly before Start
	 * returns (preflight failure), otherwise on a later tick.
	 */
	void Start(
		const FLivingWorldDefinitionLoadRequest& InRequest,
		FLivingWorldDefinitionLoadComplete InOnComplete
	);

	/** Cancels an unfinished request and reports a Cancelled result. */
	void Cancel();

	bool IsFinished() const
	{
		return bFinished;
	}

	uint64 GetRequestToken() const
	{
		return Request.RequestToken;
	}

private:
	FLivingWorldDefinitionLoader() = default;

	bool Preflight(UAssetManager& AssetManager);
	void RequestWave(TArray<FSoftObjectPath> Paths);
	void OnWaveLoaded(int32 Wave);
	void ProcessScenario(UAssetManager& AssetManager);
	void ProcessLoadedSets(
		UAssetManager& AssetManager,
		const TArray<FPrimaryAssetId>& SetIds,
		TArray<FPrimaryAssetId>& OutNewSetIds
	);
	void AppendSetLoadPaths(
		UAssetManager& AssetManager,
		const FPrimaryAssetId& SetId,
		TArray<FSoftObjectPath>& OutPaths
	) const;
	void ResolveGraph();
	void BuildRegistry();
	void Finish(ELivingWorldDefinitionActivationStatus Status);
	void ReleaseHandles();

	FLivingWorldDefinitionLoadRequest Request;
	FLivingWorldDefinitionLoadComplete OnComplete;
	TArray<TSharedPtr<FStreamableHandle>> Handles;

	/** Current wave; callbacks for any other wave are ignored. */
	int32 CurrentWave = INDEX_NONE;
	int32 LastProcessedWave = INDEX_NONE;
	bool bFinished = false;
	bool bMemberWaveRequested = false;

	TWeakObjectPtr<UScenarioDefinition> Scenario;
	FSoftObjectPath ScenarioPath;
	TSet<FPrimaryAssetId> RequestedSetIds;
	TArray<FPrimaryAssetId> SetsInFlight;
	FLivingWorldContentSetGraphInput GraphInput;
	FLivingWorldContentSetGraphResult GraphResult;

	FLivingWorldDefinitionLoadResult Result;
};
