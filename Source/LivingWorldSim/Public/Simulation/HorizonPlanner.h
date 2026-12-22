#pragma once

#include "CoreMinimal.h"
#include "Simulation/PlanningModel.h"
#include "HorizonPlanner.generated.h"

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
	 * When true, a partial schedule is scored as "this schedule, then keep
	 * acting greedily" instead of "this schedule, then do nothing". For each
	 * remaining decision day the continuation repeatedly takes the single
	 * feasible action that most improves the score, until nothing helps or the
	 * day is full. Without it, every schedule is judged against a future in
	 * which the faction stops acting, which rewards cutting ongoing costs (for
	 * example disbanding units that need upkeep) over planning the next step.
	 * The continuation is part of the chosen plan, so the score stays
	 * achievable.
	 */
	bool bContinueWithGreedyRollout = true;

	/**
	 * When true, undoing a unit conversion (converting B back into A after
	 * converting A into B) costs the plan the value the faction credited the
	 * original conversion with (before any reversal cost of its own; never
	 * below zero), discounted by DayDiscountFactor for every day since it was
	 * decided. Each conversion undoes one earlier decision, which is then
	 * spent. Conversions remembered from earlier days (see
	 * FHorizonPlannerInput::ConversionMemory) and those earlier in the same
	 * plan both count. Nothing is forbidden: a reversal still happens when it
	 * is worth more than the decision it undoes, so a faction whose situation
	 * genuinely changes can change course, but it does not flip-flop on small
	 * swings in its forecast.
	 */
	bool bPenalizeConversionReversal = true;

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

	/**
	 * How far the factor curiosity puts on a knowledge need may differ from the one the plan
	 * was made with before the faction replans, as a fraction of the latter. Checked apart
	 * from the drift above, which can miss it: when most is known already, the need is small
	 * at any curiosity, but what a survey is worth compared to other work has still changed.
	 */
	float ReplanScoreScaleChangeThreshold = 0.01f;

	bool bLogPlanningSummary = false;
};

/** A unit conversion a faction decided on an earlier day. */
struct LIVINGWORLDSIM_API FHorizonConversionMemory
{
	FName FromUnitTypeId = NAME_None;
	FName ToUnitTypeId = NAME_None;

	/**
	 * Value the planner credited the deciding action with: its plan delta plus
	 * any reversal cost it paid itself.
	 */
	float Value = 0.f;

	/** Days since the conversion was decided (1 = yesterday). */
	int32 DaysAgo = 1;
};

/** A unit conversion a faction decided, stamped with the simulated day. */
USTRUCT()
struct FLivingWorldRecordedConversion
{
	GENERATED_BODY()

	UPROPERTY()
	FName FromUnitTypeId = NAME_None;

	UPROPERTY()
	FName ToUnitTypeId = NAME_None;

	UPROPERTY()
	float Value = 0.f;

	UPROPERTY()
	int32 DecidedOnDay = 0;
};

/** One day of a committed horizon plan. Reflected, so that a save can carry it. */
USTRUCT()
struct FHorizonPlanCommitmentDay
{
	GENERATED_BODY()

	/** Actions the plan starts on this day, in schedule order. */
	UPROPERTY()
	TArray<FName> ActionIds;

	/** Plan delta the planner credited each action with, parallel to ActionIds. */
	UPROPERTY()
	TArray<float> ActionScores;

	/** Reversal cost of each action, parallel to ActionIds. */
	UPROPERTY()
	TArray<float> ActionReversalCosts;

	/** What each action is to find out, parallel to ActionIds. Empty for ordinary actions. */
	UPROPERTY()
	TArray<FKnowledgeJob> KnowledgeJobs;

	/** Need values the plan forecast for the start of this day, before its actions. */
	UPROPERTY()
	TArray<FFactionNeedState> ExpectedNeeds;
};

/**
 * A faction's committed multi-day plan, owned by the caller between planning
 * calls. Each call to GeneratePlan with a commitment is treated as the next
 * simulated day.
 */
USTRUCT()
struct FHorizonPlanCommitment
{
	GENERATED_BODY()

	/** Day 0 is the day the plan was made. */
	UPROPERTY()
	TArray<FHorizonPlanCommitmentDay> Days;

	/** Index into Days of the day the next planning call executes. */
	UPROPERTY()
	int32 NextDayIndex = 0;

	/** Score of the plan when it was chosen. */
	UPROPERTY()
	float PlanScore = 0.f;

	/** Whether the most recent planning call followed the commitment instead of searching. */
	UPROPERTY()
	bool bLastCallFollowedCommitment = false;

	/** Why the most recent planning call searched again (empty when it followed the plan). */
	UPROPERTY()
	FString LastReplanReason;

	/** Need drift measured on the most recent call that had a commitment to check. */
	UPROPERTY()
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

	/** The faction's recent unit-conversion decisions, used to price reversals. */
	TArray<FHorizonConversionMemory> ConversionMemory;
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

	/**
	 * Days every candidate plan is scored over: the decision days and, when
	 * enabled, long enough for an action started on the last one to complete.
	 */
	static int32 CalculateEvaluationDays(
		const FHorizonPlannerSettings& Settings,
		TConstArrayView<TObjectPtr<UActionDefinition>> ActionDefinitions
	);

	/** Distinct (From, To) unit type conversions an action performs. */
	static void GetActionConversions(
		const UActionDefinition* ActionDef,
		TArray<TPair<FName, FName>>& OutConversions
	);
};
