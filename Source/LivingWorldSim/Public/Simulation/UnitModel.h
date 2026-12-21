#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Data/ActionDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Types/FactionTypes.h"
#include "Types/UnitTypes.h"

/** Stateless unit rules shared by planning and authoritative execution. */
class LIVINGWORLDSIM_API FUnitModel
{
public:
	static const UUnitDefinition* FindUnitDefinition(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Definitions,
		const FName& UnitTypeId
	);

	static const UStatDefinition* FindStatDefinition(
		TConstArrayView<TObjectPtr<UStatDefinition>> Definitions,
		const FName& StatId
	);

	static float GetUnitStatValue(
		const UUnitDefinition* UnitDef,
		const UStatDefinition* StatDef
	);

	static float GetUnitStatValueById(
		TConstArrayView<TObjectPtr<UStatDefinition>> Definitions,
		const UUnitDefinition* UnitDef,
		const FName& StatId
	);

	static bool UnitDefinitionHasTag(
		const UUnitDefinition* UnitDef,
		const FGameplayTag& UnitTag
	);

	static float EvaluateDerivedStatFromUnits(
		TConstArrayView<FWorldUnitGroupState> UnitGroups,
		TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
		const FName& FactionId,
		const FDerivedStatRule& Rule
	);

	static float GetFactionUnitCountByTag(
		TConstArrayView<FWorldUnitGroupState> UnitGroups,
		TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
		const FName& FactionId,
		const FGameplayTag& UnitTag,
		const FName& SiteId = NAME_None
	);

	static float GetFactionAttackStrength(
		TConstArrayView<FWorldUnitGroupState> UnitGroups,
		const FName& FactionId,
		const FName& SiteId = NAME_None
	);

	static float GetFactionDefenseStrength(
		TConstArrayView<FWorldUnitGroupState> UnitGroups,
		const FName& FactionId,
		const FName& SiteId = NAME_None
	);

	static FWorldUnitGroupState* FindCompatibleUnitGroup(
		TArrayView<FWorldUnitGroupState> UnitGroups,
		const FName& FactionId,
		const FName& UnitTypeId,
		const FName& SiteId
	);

	/**
	 * Site where units an action produces should appear: the site of the
	 * first unit assigned to the action, or else the site holding most of the
	 * faction's units. NAME_None when the faction has no units anywhere.
	 */
	static FName ChooseUnitOutputSite(
		const FName& FactionId,
		const TArray<FAssignedUnitAmount>& AssignedUnits,
		TConstArrayView<FWorldUnitGroupState> UnitGroups
	);

	static void RecalculateUnitGroupStats(
		FWorldUnitGroupState& Group,
		TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
		TConstArrayView<TObjectPtr<UStatDefinition>> StatDefinitions
	);

	static bool AssignUnitsToGroups(
		const FName& FactionId,
		TArray<FWorldUnitGroupState>& AvailableGroups,
		const UActionDefinition* ActionDef,
		TArray<FAssignedUnitAmount>& OutAssignedUnits,
		TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
		TConstArrayView<TObjectPtr<UStatDefinition>> StatDefinitions
	);
};
