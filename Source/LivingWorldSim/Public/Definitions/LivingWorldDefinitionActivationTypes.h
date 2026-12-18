#pragma once

#include "CoreMinimal.h"
#include "LivingWorldDefinitionActivationTypes.generated.h"

/**
 * Lifecycle of one Asset Manager definition activation request.
 *
 * In Stage 3 this only describes the shadow pipeline. The manual definition
 * arrays remain authoritative regardless of this status.
 */
UENUM(BlueprintType)
enum class ELivingWorldDefinitionActivationStatus : uint8
{
	/** No request has been made. */
	Inactive = 0,

	/** Asynchronous loading is in progress. */
	Loading = 1,

	/** A candidate registry was built and validated. */
	Succeeded = 2,

	/** Loading or validation produced error diagnostics. */
	Failed = 3,

	/** The request was cancelled or superseded before completion. */
	Cancelled = 4
};

/**
 * Where the simulation's active definition registry came from (Stage 5).
 *
 * The simulation always reads the active registry. The latest successful
 * SetSimulationDefinitions or ActivateScenario call replaces it.
 */
UENUM(BlueprintType)
enum class ELivingWorldDefinitionSource : uint8
{
	/** No definitions are installed yet. */
	None = 0,

	/** Deprecated manual mode: SetSimulationDefinitions arrays. */
	ManualArrays = 1,

	/** ActivateScenario through Asset Manager Content Sets. */
	ContentSets = 2
};
