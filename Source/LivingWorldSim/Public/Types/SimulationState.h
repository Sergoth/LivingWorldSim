#pragma once

#include "CoreMinimal.h"
#include "Types/FactionTypes.h"
#include "Types/GeographyTypes.h"
#include "Types/KnowledgeTypes.h"
#include "Types/TraitTypes.h"
#include "Types/UnitTypes.h"
#include "SimulationState.generated.h"

/**
 * Authoritative mutable state for one LivingWorldSim world simulation.
 *
 * Definitions, rules, planner settings, and logging settings are configuration
 * and remain owned separately by the subsystem.
 */
USTRUCT(BlueprintType)
struct FLivingWorldSimulationState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Geography")
	FWorldState WorldState;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FRegionState> Regions;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FDistrictState> Districts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FSiteState> Sites;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FSiteConnectionState> SiteConnections;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Actors")
	TArray<FFactionInstanceState> Factions;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Actors")
	TArray<FWorldUnitGroupState> UnitGroups;

	/** Days simulated since the scenario started. The first simulated day is 1. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Time")
	int32 SimulatedDayCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeWorldState Knowledge;

	/** Who has which traits. Private to each actor: never show one faction another's. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitWorldState Traits;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ids")
	TMap<FName, int32> FactionTypeCounters;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ids")
	int32 NextRegionIdNumber = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ids")
	int32 NextDistrictIdNumber = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ids")
	int32 NextSiteIdNumber = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ids")
	int32 NextUnitGroupIdNumber = 1;
};
