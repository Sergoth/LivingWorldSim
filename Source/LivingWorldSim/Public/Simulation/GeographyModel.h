#pragma once

#include "CoreMinimal.h"
#include "Types/SimulationState.h"

struct FWorldGeographyData;

/** Geography import/validation and read-only graph queries over explicit state. */
class LIVINGWORLDSIM_API FGeographyModel
{
public:
	/**
	 * Converts authored geography into runtime geography in TargetState.
	 *
	 * Builds into temporaries and writes WorldState, Regions, Districts, Sites,
	 * and SiteConnections only when the whole payload converts. Other state is
	 * untouched. Does not run ValidateGeographyState.
	 */
	static bool ImportGeography(
		const FWorldGeographyData& GeographyData,
		FLivingWorldSimulationState& TargetState
	);

	/** Full runtime geography validation (hierarchy, connections, connectivity). */
	static bool ValidateGeographyState(const FLivingWorldSimulationState& State);

	static TArray<FName> GetAdjacentSiteIds(
		const FLivingWorldSimulationState& State,
		FName SiteId
	);
	static bool AreSitesAdjacent(
		const FLivingWorldSimulationState& State,
		FName FirstSiteId,
		FName SecondSiteId
	);
	static int32 GetSiteHopDistance(
		const FLivingWorldSimulationState& State,
		FName StartSiteId,
		FName GoalSiteId
	);
	static bool FindShortestSitePath(
		const FLivingWorldSimulationState& State,
		FName StartSiteId,
		FName GoalSiteId,
		TArray<FName>& OutPath,
		float& OutTotalCost
	);
};
