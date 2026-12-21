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
#include "Types/PlanningTypes.h"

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

	void ApplyAction(
		FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef
	) const;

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

	void ApplyUnitOutputs(
		FFactionPlanningState& PlanningState,
		const UActionDefinition* ActionDef,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;
};
