#pragma once

#include "CoreMinimal.h"
#include "Simulation/PlanningModel.h"

/** Search limits used by the horizon planner. */
struct LIVINGWORLDSIM_API FHorizonPlannerSettings
{
	int32 HorizonTicks = 3;
	int32 MaxCandidatePlans = 64;
	int32 MaxBranchingActions = 4;
	int32 MaxActionsPerPlan = 3;
	bool bLogPlanningSummary = false;
};

/**
 * Complete, read-only input for one horizon-planning request.
 *
 * Faction and PlanningData.UnitGroups must remain valid for the duration of
 * GeneratePlan. Definition handles are copied into the request but remain
 * read-only and are never lifetime-managed by the planner.
 */
struct LIVINGWORLDSIM_API FHorizonPlannerInput
{
	const FFactionInstanceState* Faction = nullptr;
	FPlanningData PlanningData;
	FHorizonPlannerSettings Settings;
};

/**
 * Plain C++ horizon-search service.
 *
 * The planner operates only on copied planning state and returns a value
 * result. It does not own UObjects, access a world, or mutate simulation state.
 */
class LIVINGWORLDSIM_API FHorizonPlanner
{
public:
	FFactionActionPlan GeneratePlan(
		const FHorizonPlannerInput& Input
	) const;
};
