#pragma once

#include "CoreMinimal.h"
#include "Data/ActionDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Types/ResourceTypes.h"

/**
 * Stateless resource rules shared by planning forecasts and authoritative
 * action execution.
 */
class LIVINGWORLDSIM_API FActionEffects
{
public:
	static bool CanAfford(
		const UActionDefinition* ActionDef,
		const TArray<FResourceState>& Resources
	);

	static void ApplyCosts(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges,
		bool bLogResourceDetails
	);

	static void ApplyReservations(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges,
		bool bLogResourceDetails
	);

	static void ApplyOutputs(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges,
		bool bLogResourceDetails
	);
};
