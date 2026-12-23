#pragma once

#include "CoreMinimal.h"
#include "Data/ScenarioDefinition.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "Types/SimulationState.h"

class UActionDefinition;
class UEvaluationRuleDefinition;
class UGoalDefinition;
class UNeedDefinition;
class UResourceDefinition;
class USimulationRuleDefinition;
class UStatDefinition;
class UTerritoryControlRulesDefinition;
class UTraitDefinition;
class UTraitPackageDefinition;
class UTraitRuleDefinition;
class UUnitDefinition;

/**
 * The definition views a Scenario is staged against.
 *
 * The legacy path passes the subsystem's manual arrays. The Stage 4 activation
 * path passes registry views. Staging never reads anything else.
 */
struct FScenarioStagingDefinitions
{
	TConstArrayView<TObjectPtr<UResourceDefinition>> Resources;
	TConstArrayView<TObjectPtr<UNeedDefinition>> Needs;
	TConstArrayView<TObjectPtr<UGoalDefinition>> Goals;
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions;
	TConstArrayView<TObjectPtr<UUnitDefinition>> Units;
	TConstArrayView<TObjectPtr<UStatDefinition>> Stats;
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules;
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits;
	TConstArrayView<TObjectPtr<UTraitPackageDefinition>> TraitPackages;
	TConstArrayView<TObjectPtr<UTraitRuleDefinition>> TraitRules;

	/** Read only to check that nothing else changes a knowledge need's amounts. */
	TConstArrayView<TObjectPtr<USimulationRuleDefinition>> SimulationRules;

	/** Null keeps the built-in FTerritoryLayerControlRules fallback. */
	const UTerritoryControlRulesDefinition* TerritoryRules = nullptr;
};

/** Pure conversion of authored scenario starts into authoritative state. */
class LIVINGWORLDSIM_API FScenarioModel
{
public:
	static bool BuildFactions(
		const UScenarioDefinition& Scenario,
		TConstArrayView<TObjectPtr<UResourceDefinition>> ResourceDefinitions,
		TConstArrayView<TObjectPtr<UNeedDefinition>> NeedDefinitions,
		TConstArrayView<TObjectPtr<UGoalDefinition>> GoalDefinitions,
		TConstArrayView<TObjectPtr<UActionDefinition>> ActionDefinitions,
		TArray<FFactionInstanceState>& OutFactions,
		FString& OutError
	);

	static bool ApplyStartingSiteClaims(
		const UScenarioDefinition& Scenario,
		FLivingWorldSimulationState& State,
		int32& OutAppliedClaims,
		FString& OutError
	);

	/**
	 * Builds the complete Scenario start into InOutStagedState.
	 *
	 * InOutStagedState should be a copy of the current authoritative state. On
	 * success it holds the new geography, factions, unit groups, derived-stat
	 * resources, starting claims, territory control, starting knowledge and traits,
	 * with the day count back at zero and the same fields reset as the legacy
	 * LoadScenarioDefinition. Other fields are kept.
	 *
	 * On failure InOutStagedState may be partially written and must be
	 * discarded. The caller commits only on success, which is what makes
	 * activation transactional. Every failure adds at least one Error
	 * diagnostic.
	 */
	static bool StageScenarioState(
		const UScenarioDefinition& Scenario,
		const FScenarioStagingDefinitions& Definitions,
		FLivingWorldSimulationState& InOutStagedState,
		int32& OutAppliedClaims,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);
};
