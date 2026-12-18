#pragma once

#include "CoreMinimal.h"
#include "Types/SimulationState.h"

/** Authoritative deterministic ID allocation for simulation aggregates. */
class LIVINGWORLDSIM_API FSimulationIdGenerator
{
public:
	static FName GenerateFactionId(
		FLivingWorldSimulationState& State,
		const FName& FactionType
	);
	static FName GenerateRegionId(FLivingWorldSimulationState& State);
	static FName GenerateDistrictId(FLivingWorldSimulationState& State);
	static FName GenerateSiteId(FLivingWorldSimulationState& State);
	static FName GenerateUnitGroupId(FLivingWorldSimulationState& State);
};
