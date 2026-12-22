#pragma once

#include "CoreMinimal.h"
#include "Types/SimulationSave.h"

struct FScenarioStagingDefinitions;

/** Plain C++ rules for taking definitions out of a saved state and putting them back. */
class LIVINGWORLDSIM_API FSimulationSaveModel
{
public:
	/** Replaces every pointer to a definition by its ID. */
	static void DetachDefinitions(FLivingWorldSimulationSave& InOutSave);

	/**
	 * Points the state at the active definitions again. Fails if the save uses an ID that
	 * is no longer active, naming it. InOutSave must then be thrown away.
	 *
	 * New definitions are no reason to fail: nothing in the save uses them, so factions of
	 * the old game simply do not have them. Changed numbers are not noticed at all.
	 */
	static bool AttachDefinitions(
		const FScenarioStagingDefinitions& Definitions,
		FLivingWorldSimulationSave& InOutSave,
		FString& OutError
	);
};
