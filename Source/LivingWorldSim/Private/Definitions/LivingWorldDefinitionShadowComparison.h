#pragma once

#include "CoreMinimal.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"

class UActionDefinition;
class UEvaluationRuleDefinition;
class UGoalDefinition;
class UNeedDefinition;
class UResourceDefinition;
class UScenarioDefinition;
class USimulationRuleDefinition;
class UStatDefinition;
class UTerritoryControlRulesDefinition;
class UTraitDefinition;
class UTraitPackageDefinition;
class UTraitRuleDefinition;
class UUnitDefinition;
struct FLivingWorldDefinitionRegistry;

/** The authoritative manual-registration vocabulary, captured for comparison. */
struct FLivingWorldLegacyDefinitionSnapshot
{
	TArray<const UResourceDefinition*> Resources;
	TArray<const UNeedDefinition*> Needs;
	TArray<const UGoalDefinition*> Goals;
	TArray<const UActionDefinition*> Actions;
	TArray<const UUnitDefinition*> Units;
	TArray<const UStatDefinition*> Stats;
	TArray<const USimulationRuleDefinition*> SimulationRules;
	TArray<const UEvaluationRuleDefinition*> EvaluationRules;
	TArray<const UTraitDefinition*> Traits;
	TArray<const UTraitPackageDefinition*> TraitPackages;
	TArray<const UTraitRuleDefinition*> TraitRules;
	const UTerritoryControlRulesDefinition* TerritoryRules = nullptr;

	/** Optional. When set, must equal the registry's active Scenario. */
	const UScenarioDefinition* Scenario = nullptr;
};

/** Result of one shadow parity comparison. */
struct FLivingWorldDefinitionShadowReport
{
	/** True only when the registry is valid and no difference was found. */
	bool bMatches = false;

	/** Unique non-null legacy definitions compared. */
	int32 ComparedLegacyDefinitionCount = 0;

	/** Null legacy slots. These are baseline noise, not differences. */
	int32 IgnoredLegacyNullCount = 0;

	/** One ShadowParityMismatch diagnostic per unexplained difference, sorted. */
	TArray<FLivingWorldDefinitionDiagnostic> Differences;
};

/**
 * Compares a candidate Asset Manager registry against the manual arrays.
 *
 * Explained differences (not reported):
 * - null legacy slots;
 * - non-rule collection order, because the registry sorts by semantic ID while
 *   legacy order is authored array order and carries no behavior.
 *
 * Unexplained differences (reported):
 * - a definition present on only one side;
 * - a duplicated legacy entry;
 * - a different relative order of Simulation or Evaluation Rules, since rule
 *   order is execution order;
 * - a different territory profile or Scenario.
 */
class FLivingWorldDefinitionShadowComparison
{
public:
	static FLivingWorldDefinitionShadowReport Compare(
		const FLivingWorldDefinitionRegistry& Registry,
		const FLivingWorldLegacyDefinitionSnapshot& Legacy
	);
};
