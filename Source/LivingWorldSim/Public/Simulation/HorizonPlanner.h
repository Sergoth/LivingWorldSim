#pragma once

#include "CoreMinimal.h"
#include "Simulation/PlanningModel.h"

/** Search limits used by the horizon planner. */
struct LIVINGWORLDSIM_API FHorizonPlannerSettings
{
	/** Number of days the planner may schedule actions on (today plus HorizonTicks - 1 future days). */
	int32 HorizonTicks = 3;

	/** Total number of candidate plans (search nodes, including the empty plan) the planner may score. */
	int32 MaxCandidatePlans = 64;

	/** Highest-scoring candidate actions considered from each search node. */
	int32 MaxBranchingActions = 4;

	/** Maximum number of actions the planner may start on any single day. */
	int32 MaxActionsPerPlan = 3;

	/**
	 * When true, plans are scored over the decision horizon plus enough extra
	 * days for an action started on the last planned day to complete, so
	 * multi-day actions are valued by their completion rather than cut off.
	 */
	bool bExtendEvaluationToActionCompletion = true;

	/**
	 * When true, a plan may not reverse a unit conversion that the same plan,
	 * or an action already in progress, performs (for example converting a
	 * unit type A into B and then B back into A within the horizon).
	 */
	bool bPreventConversionReversal = true;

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
 * The planner searches over day-by-day schedules: on each day of the horizon
 * it may start actions and then advance the forecast to the next day, so
 * multi-day actions occupy their units and deliver outputs on the day they
 * actually complete, and an action may be deferred to a later day. Only the
 * actions scheduled for the current day are returned; the faction replans
 * every day.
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
