#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Definitions/LivingWorldDefinitionBundles.h"
#include "LivingWorldContentSetDefinition.generated.h"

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
 * Reusable activation vocabulary for LivingWorldSim definitions.
 *
 * A Content Set says which definitions are available to a future activation.
 * It does not initialize a world, and discovery of this asset does not make it
 * active. Included sets compose vocabulary without override or precedence.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API ULivingWorldContentSetDefinition
	: public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Identity")
	FText DisplayName;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Content Set|Identity",
		meta = (MultiLine = true)
	)
	FText Description;

	/** Optional search/classification metadata. Tags never activate content. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Identity")
	FGameplayTagContainer ContentTags;

	/**
	 * Other vocabulary sets included transitively by this set.
	 * Array order establishes no precedence.
	 *
	 * UHT requires the AssetBundles metadata value to remain a literal. The
	 * reflection test guards every literal against
	 * LivingWorldDefinitionBundles::Definitions.
	 */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Content Set|Composition",
		meta = (
			AssetBundles = "Definitions",
			ToolTip = "Additional Content Sets composed into this vocabulary. Inclusion does not activate the set by itself, and array order establishes no precedence."
		)
	)
	TArray<TSoftObjectPtr<ULivingWorldContentSetDefinition>> IncludedContentSets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Resources available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UResourceDefinition>> Resources;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Needs available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UNeedDefinition>> Needs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Goals available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UGoalDefinition>> Goals;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Actions available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UActionDefinition>> Actions;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Units available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UUnitDefinition>> Units;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Stats available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UStatDefinition>> Stats;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Simulation Rules available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<USimulationRuleDefinition>> SimulationRules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Evaluation Rules available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UEvaluationRuleDefinition>> EvaluationRules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Territory Rule profiles available for Scenario selection. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UTerritoryControlRulesDefinition>> TerritoryRules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Traits available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UTraitDefinition>> Traits;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Trait packages available when this Content Set is activated. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UTraitPackageDefinition>> TraitPackages;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Content Set|Definitions", meta = (AssetBundles = "Definitions", ToolTip = "Trait rules available when this Content Set is activated. A Scenario chooses which of them apply. Array order establishes no precedence."))
	TArray<TSoftObjectPtr<UTraitRuleDefinition>> TraitRules;
};
