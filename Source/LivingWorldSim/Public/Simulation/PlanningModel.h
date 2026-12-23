#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Simulation/KnowledgeExploration.h"
#include "Types/PlanningTypes.h"

/** What a faction's evaluation rules are expected to conclude on one day. */
struct LIVINGWORLDSIM_API FBeliefForecastDay
{
	TMap<FName, float> AmountByResource;
};

/**
 * Read-only definition and world-state views required to simulate a faction's
 * possible futures.
 *
 * The model never owns these objects. Callers must keep every view alive for
 * the duration of a planning call.
 */
struct LIVINGWORLDSIM_API FPlanningData
{
	TArray<TObjectPtr<UNeedDefinition>> NeedDefinitions;
	TArray<TObjectPtr<UGoalDefinition>> GoalDefinitions;
	TArray<TObjectPtr<UActionDefinition>> ActionDefinitions;
	TArray<TObjectPtr<UUnitDefinition>> UnitDefinitions;
	TArray<TObjectPtr<UStatDefinition>> StatDefinitions;
	TArray<TObjectPtr<USimulationRuleDefinition>> SimulationRuleDefinitions;
	TConstArrayView<FWorldUnitGroupState> UnitGroups;

	/**
	 * Belief outputs by days ahead (0 = today), so a plan expects its reports to
	 * age. Empty when knowledge is off, which leaves those resources frozen at
	 * today's amounts. Holds conclusions only: a planner never sees the reports
	 * or the factions behind them.
	 */
	TArray<FBeliefForecastDay> BeliefForecast;

	/**
	 * What the faction could survey and investigate, from its own book. Empty when knowledge is off.
	 * Plans add the work they expect to complete, never what it will find.
	 */
	FExplorationView Exploration;

	bool bLogPlanningDetails = false;
	bool bLogEvaluationDetails = false;
	bool bLogResourceDetails = false;
};

/**
 * Plain C++ model used by planners to construct and advance hypothetical
 * faction states.
 *
 * All mutations are applied to caller-owned planning-state copies. The model
 * has no access to the authoritative simulation aggregate.
 */
class LIVINGWORLDSIM_API FPlanningModel
{
public:
	explicit FPlanningModel(const FPlanningData& InData);

	FFactionPlanningState CreateState(
		const FFactionInstanceState& Faction
	) const;

	void EvaluateInputs(FFactionPlanningState& PlanningState) const;

	float EvaluateUtility(
		const FFactionPlanningState& PlanningState
	) const;

	/** Total cost of spending one day in the state's current need shortfalls. */
	float EvaluateDeficitExposure(
		const FFactionPlanningState& PlanningState
	) const;

	/** Job is what a survey is to find out. Ordinary actions need none. */
	void ApplyAction(
		FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		const FKnowledgeJob& Job = FKnowledgeJob()
	) const;

	/**
	 * Picks what a survey or investigation started in this state looks at. True with an
	 * empty job for an ordinary action, false for one that would teach nothing.
	 */
	bool ChooseKnowledgeJob(
		const FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		FKnowledgeJob& OutJob
	) const;

	/** Whether the job chosen for an action earlier still makes sense. */
	bool IsKnowledgeJobUseful(
		const FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		const FKnowledgeJob& Job,
		FString& OutReason
	) const;

	/**
	 * Surveys and investigations the faction has the means for once its people are free. Being busy is
	 * not being unable: a crew away for two days must not make the faction lose
	 * interest in exploring and find it again.
	 */
	TArray<const UActionDefinition*> FindUsableKnowledgeActions(const FFactionInstanceState& Faction) const;

	void ProgressOneTick(FFactionPlanningState& PlanningState) const;

	void AdvanceForecastOneTick(
		FFactionPlanningState& PlanningState
	) const;

	float EvaluateHorizonUtility(
		FFactionPlanningState PlanningState,
		int32 HorizonTicks
	) const;

	const UActionDefinition* FindActionDefinition(
		const FName& ActionId
	) const;

	bool MeetsUnitRequirements(
		const FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef
	) const;

	bool CanApplyUnitConversions(
		const FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef
	) const;

	bool AssignUnits(
		FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		TArray<FAssignedUnitAmount>& OutAssignedUnits
	) const;

	bool CanAffordAction(
		const UActionDefinition* ActionDef,
		const TArray<FResourceState>& Resources
	) const;

	/**
	 * Notes this morning's tracked amounts and decides whether each need's income is
	 * stable. Once per day, after upkeep and before EvaluateNeeds. Real and imagined
	 * days both call this: with a rule of their own, plans expected a value of a
	 * surplus that the real day then did not give it.
	 */
	static void UpdateIncomeHistory(
		TArray<FFactionNeedState>& Needs,
		const TArray<FResourceState>& Resources,
		TConstArrayView<TObjectPtr<UNeedDefinition>> Definitions
	);

	static void EvaluateNeeds(
		TArray<FFactionNeedState>& Needs,
		TArray<FResourceState>& Resources,
		TConstArrayView<TObjectPtr<UNeedDefinition>> Definitions,
		bool bLogDetails
	);

	static void EvaluateGoals(
		TArray<FFactionGoalState>& Goals,
		const TArray<FFactionNeedState>& Needs,
		TConstArrayView<TObjectPtr<UGoalDefinition>> Definitions
	);

	static void EvaluateActions(
		TArray<FFactionActionState>& Actions,
		const TArray<FFactionGoalState>& Goals
	);

private:
	const FPlanningData& Data;

	float EvaluateDerivedStatFromUnits(
		const FFactionPlanningState& PlanningState,
		const FDerivedStatRule& Rule
	) const;

	float EvaluateDerivedStat(
		const FFactionPlanningState& PlanningState,
		const UStatDefinition* StatDef
	) const;

	void SyncDerivedStats(FFactionPlanningState& PlanningState) const;

	float GetReservedResourceAmount(
		const FFactionPlanningState& PlanningState,
		const FName& ResourceId
	) const;

	void ReleaseAssignedUnits(
		FFactionPlanningState& PlanningState,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;

	void ApplyAssignedUnitConversions(
		FFactionPlanningState& PlanningState,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;

	void ApplySimulationRules(FFactionPlanningState& PlanningState) const;

	/** Lets knowledge needs count as much as the faction's curiosity will make them on that day. */
	void ApplyScoreScales(FFactionPlanningState& PlanningState) const;

	void ApplyBeliefForecast(FFactionPlanningState& PlanningState) const;

	void ApplyUnitOutputs(
		FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;
};
