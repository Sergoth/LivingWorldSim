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

	/**
	 * Time discount applied when scoring a plan. The utility forecast for the
	 * Nth evaluated day is weighted DayDiscountFactor^(N-1), and the end-of-window
	 * utility is weighted by the discount of the last evaluated day, so outcomes
	 * that are further away (and less certain) count for less. 1 disables the
	 * discount; values are clamped to (0, 1].
	 */
	float DayDiscountFactor = 0.9f;

	/**
	 * When true and the caller passes a plan commitment, a faction keeps
	 * following the schedule it chose on an earlier day instead of searching
	 * again, until the plan runs out, one of its actions for today is no longer
	 * feasible, or the world has changed meaningfully (see
	 * ReplanNeedChangeThreshold).
	 */
	bool bEnablePlanCommitment = true;

	/**
	 * How far today's need values may drift from the values the committed plan
	 * forecast for today before the faction replans, as a fraction of the
	 * forecast's total need magnitude: sum(|actual - expected|) / sum(|expected|).
	 * Scale-free, so it does not depend on how a game sizes its needs.
	 */
	float ReplanNeedChangeThreshold = 0.25f;

	bool bLogPlanningSummary = false;
};

/** One day of a committed horizon plan. */
struct LIVINGWORLDSIM_API FHorizonPlanCommitmentDay
{
	/** Actions the plan starts on this day, in schedule order. */
	TArray<FName> ActionIds;

	/** Need values the plan forecast for the start of this day, before its actions. */
	TArray<FFactionNeedState> ExpectedNeeds;
};

/**
 * A faction's committed multi-day plan, owned by the caller between planning
 * calls. Each call to GeneratePlan with a commitment is treated as the next
 * simulated day.
 */
struct LIVINGWORLDSIM_API FHorizonPlanCommitment
{
	/** Day 0 is the day the plan was made. */
	TArray<FHorizonPlanCommitmentDay> Days;

	/** Index into Days of the day the next planning call executes. */
	int32 NextDayIndex = 0;

	/** Score of the plan when it was chosen. */
	float PlanScore = 0.f;

	/** Whether the most recent planning call followed the commitment instead of searching. */
	bool bLastCallFollowedCommitment = false;

	/** Why the most recent planning call searched again (empty when it followed the plan). */
	FString LastReplanReason;

	/** Need drift measured on the most recent call that had a commitment to check. */
	float LastNeedChange = 0.f;

	bool HasRemainingDays() const
	{
		return Days.IsValidIndex(NextDayIndex);
	}

	void Reset()
	{
		*this = FHorizonPlanCommitment();
	}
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
 * actions scheduled for the current day are returned.
 *
 * Without a commitment the faction replans every day. With one, the chosen
 * schedule is stored and later calls follow it day by day until it runs out,
 * becomes infeasible, or the world drifts meaningfully from its forecast.
 *
 * The planner operates only on copied planning state and returns a value
 * result. It does not own UObjects, access a world, or mutate simulation state.
 */
class LIVINGWORLDSIM_API FHorizonPlanner
{
public:
	/**
	 * Plans today's actions. When Commitment is given (and
	 * Settings.bEnablePlanCommitment is true), the call counts as the next day
	 * of that commitment: it follows it if it is still valid, and otherwise
	 * searches and replaces it with the new plan.
	 */
	FFactionActionPlan GeneratePlan(
		const FHorizonPlannerInput& Input,
		FHorizonPlanCommitment* Commitment = nullptr
	) const;
};
