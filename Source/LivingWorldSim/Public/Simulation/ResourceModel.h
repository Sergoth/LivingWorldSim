#pragma once

#include "CoreMinimal.h"
#include "Data/ResourceDefinition.h"
#include "Types/SimulationState.h"

/** Stateless faction-resource access and mutation rules. */
class LIVINGWORLDSIM_API FResourceModel
{
public:
	static FResourceState* Find(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static const FResourceState* Find(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static FResourceState* FindOrAdd(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static float GetAmount(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static float GetDesiredAmount(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static float GetPressure(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	);
	static void SetAmount(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource,
		float NewAmount
	);
	static void ModifyAmount(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource,
		float Delta
	);
	static FResourceState* FindById(
		FLivingWorldSimulationState& State,
		const FName& FactionId,
		const FName& ResourceId
	);
	static const FResourceState* FindById(
		const FLivingWorldSimulationState& State,
		const FName& FactionId,
		const FName& ResourceId
	);
	static bool ModifyById(
		FLivingWorldSimulationState& State,
		const FName& FactionId,
		const FName& ResourceId,
		float DeltaAmount
	);
};
