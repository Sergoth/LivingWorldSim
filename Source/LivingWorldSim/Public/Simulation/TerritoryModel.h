#pragma once

#include "CoreMinimal.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Types/SimulationState.h"

/** Stateless territory, site ownership, and site-resource rules. */
class LIVINGWORLDSIM_API FTerritoryModel
{
public:
	static FRegionState* FindRegion(
		FLivingWorldSimulationState& State,
		FName RegionId
	);
	static FDistrictState* FindDistrict(
		FLivingWorldSimulationState& State,
		FName DistrictId
	);
	static FSiteState* FindSite(
		FLivingWorldSimulationState& State,
		FName SiteId
	);
	static const FSiteState* FindSite(
		const FLivingWorldSimulationState& State,
		FName SiteId
	);
	static void RegenerateSiteResources(FLivingWorldSimulationState& State);
	static FSiteResourceState* FindSiteResource(
		FLivingWorldSimulationState& State,
		FName SiteId,
		FName ResourceId
	);
	static const FSiteResourceState* FindSiteResource(
		const FLivingWorldSimulationState& State,
		FName SiteId,
		FName ResourceId
	);
	static bool ModifySiteResource(
		FLivingWorldSimulationState& State,
		FName SiteId,
		FName ResourceId,
		float DeltaAmount
	);
	static bool IsSiteClaimable(const FSiteState& Site);
	static bool CanFactionUseSite(
		const FLivingWorldSimulationState& State,
		FName FactionId,
		FName SiteId
	);
	static void RecalculateDistrictControl(
		FLivingWorldSimulationState& State,
		FDistrictState& District,
		const FTerritoryLayerControlRules& Rules
	);
	static void RecalculateRegionControl(
		FLivingWorldSimulationState& State,
		FRegionState& Region,
		const FTerritoryLayerControlRules& Rules
	);
};
