#pragma once

#include "CoreMinimal.h"
#include "Data/SimulationRuleDefinition.h"
#include "Types/PlanningTypes.h"
#include "Types/SimulationState.h"

/**
 * Operations invoked by the daily simulation pipeline.
 *
 * The runner owns ordering; domain services own each operation. Keeping this
 * boundary free of a subsystem or world pointer makes the schedule directly
 * testable.
 */
struct LIVINGWORLDSIM_API FDailySimulationOperations
{
	TFunction<void()> RegenerateSiteResources;
	TFunction<void(FFactionInstanceState&)> SyncDerivedStats;

	/** Everybody's base values, once a day before anyone observes or acts. Optional. */
	TFunction<void()> AdvanceTraits;
	TFunction<void()> RefreshBaseValues;
	TFunction<void()> RunTraitRules;

	/** All factions observe at once. Called only when knowledge is enabled. */
	TFunction<void()> ObserveWorld;
	TFunction<void(const FFactionInstanceState&)> LogFactionUnitSummary;
	TFunction<void(FFactionInstanceState&, ESimulationRuleTiming)> ApplyRules;
	TFunction<void(FFactionInstanceState&)> RefreshDailyCapacity;
	TFunction<void(FFactionInstanceState&)> EvaluateWorldRules;
	TFunction<void(FFactionInstanceState&)> EvaluatePlanningInputs;
	TFunction<void(const FFactionInstanceState&)> LogPrePlanningDiagnostic;
	TFunction<FFactionActionPlan(const FFactionInstanceState&)> GeneratePlan;
	TFunction<void(FFactionInstanceState&, const FFactionActionPlan&)> ExecutePlan;
	TFunction<void(FFactionInstanceState&)> ProgressActions;
	TFunction<void()> LogSiteResourceSummary;
	TFunction<void()> LogUnitGroupSummary;
};

struct LIVINGWORLDSIM_API FDailySimulationLogging
{
	bool bSimulationSummary = false;
	bool bPlanningSummary = false;
	bool bWorldStateSummaries = false;
};

/** Plain C++ orchestrator for one or more daily simulation ticks. */
class LIVINGWORLDSIM_API FDailySimulationRunner
{
public:
	FDailySimulationRunner(
		FLivingWorldSimulationState& InState,
		const FDailySimulationOperations& InOperations,
		const FDailySimulationLogging& InLogging
	);

	void RunDay() const;
	void RunDays(int32 NumberOfDays) const;

private:
	FLivingWorldSimulationState& State;
	const FDailySimulationOperations& Operations;
	const FDailySimulationLogging& Logging;

	static void ResetPlanningScores(FFactionInstanceState& Faction);
	void LogFactionRecap(
		const FFactionInstanceState& Faction,
		const FFactionActionPlan& Plan
	) const;
};
