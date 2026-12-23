#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "LivingWorldDefinitionRegistry.generated.h"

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
class UWorldGeographyDefinition;

/** Immutable iteration facade over GC-visible mutable TObjectPtr storage. */
template <typename TDefinition>
class TLivingWorldConstDefinitionView
{
public:
	class FConstIterator
	{
	public:
		explicit FConstIterator(const TObjectPtr<TDefinition>* InCurrent)
			: Current(InCurrent)
		{
		}

		const TDefinition* operator*() const
		{
			return Current->Get();
		}

		FConstIterator& operator++()
		{
			++Current;
			return *this;
		}

		bool operator!=(const FConstIterator& Other) const
		{
			return Current != Other.Current;
		}

	private:
		const TObjectPtr<TDefinition>* Current = nullptr;
	};

	explicit TLivingWorldConstDefinitionView(
		TConstArrayView<TObjectPtr<TDefinition>> InDefinitions
	)
		: Definitions(InDefinitions)
	{
	}

	int32 Num() const
	{
		return Definitions.Num();
	}

	bool IsEmpty() const
	{
		return Definitions.IsEmpty();
	}

	bool IsValidIndex(int32 Index) const
	{
		return Definitions.IsValidIndex(Index);
	}

	const TDefinition* operator[](int32 Index) const
	{
		return Definitions[Index].Get();
	}

	FConstIterator begin() const
	{
		return FConstIterator(Definitions.GetData());
	}

	FConstIterator end() const
	{
		return FConstIterator(
			Definitions.IsEmpty()
				? Definitions.GetData()
				: Definitions.GetData() + Definitions.Num()
		);
	}

private:
	TConstArrayView<TObjectPtr<TDefinition>> Definitions;
};

/** Source policy applied while validating already-resolved objects. */
UENUM()
enum class ELivingWorldDefinitionRegistryBuildMode : uint8
{
	/** Production candidates must be real assets with valid Primary Asset IDs. */
	AssetManagerActivation,

	/** Legacy and transient tests may supply objects without asset identity. */
	ExplicitResolvedObjects
};

/** Source attribution supplied by a future loader or resolved-object caller. */
USTRUCT()
struct LIVINGWORLDSIM_API FLivingWorldDefinitionProvenanceInput
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UObject> Definition = nullptr;

	UPROPERTY()
	TArray<FPrimaryAssetId> ContributingContentSetIds;
};

/** Canonical immutable provenance retained for one active definition/root. */
USTRUCT(BlueprintType)
struct LIVINGWORLDSIM_API FLivingWorldDefinitionProvenance
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Provenance")
	ELivingWorldDefinitionCategory DefinitionCategory =
		ELivingWorldDefinitionCategory::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Provenance")
	FPrimaryAssetId DefinitionAssetId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Provenance")
	FSoftObjectPath DefinitionPath;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Provenance")
	TArray<FPrimaryAssetId> ContributingContentSetIds;
};

/**
 * Already-resolved input used to construct a definition registry.
 *
 * This value performs no asset lookup or loading. The future loader, current
 * compatibility path, and focused tests can all use the same validation seam.
 */
USTRUCT()
struct LIVINGWORLDSIM_API FLivingWorldDefinitionRegistryInput
{
	GENERATED_BODY()

	UPROPERTY()
	ELivingWorldDefinitionRegistryBuildMode BuildMode =
		ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation;

	UPROPERTY()
	TArray<TObjectPtr<UResourceDefinition>> Resources;

	UPROPERTY()
	TArray<TObjectPtr<UNeedDefinition>> Needs;

	UPROPERTY()
	TArray<TObjectPtr<UGoalDefinition>> Goals;

	UPROPERTY()
	TArray<TObjectPtr<UActionDefinition>> Actions;

	UPROPERTY()
	TArray<TObjectPtr<UUnitDefinition>> Units;

	UPROPERTY()
	TArray<TObjectPtr<UStatDefinition>> Stats;

	UPROPERTY()
	TArray<TObjectPtr<USimulationRuleDefinition>> SimulationRules;

	UPROPERTY()
	TArray<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules;

	UPROPERTY()
	TArray<TObjectPtr<UTerritoryControlRulesDefinition>> TerritoryRules;

	UPROPERTY()
	TArray<TObjectPtr<UTraitDefinition>> Traits;

	UPROPERTY()
	TArray<TObjectPtr<UTraitPackageDefinition>> TraitPackages;
	TArray<TObjectPtr<UTraitRuleDefinition>> TraitRules;

	UPROPERTY()
	TObjectPtr<UScenarioDefinition> ActiveScenario = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldGeographyDefinition> ActiveGeography = nullptr;

	/**
	 * Resolved compatibility selection. When ActiveScenario supplies its native
	 * TerritoryControlRules field, that Scenario-owned value is authoritative.
	 */
	UPROPERTY()
	TObjectPtr<UTerritoryControlRulesDefinition> SelectedTerritoryRules = nullptr;

	UPROPERTY()
	TArray<FPrimaryAssetId> ActiveContentSetIds;

	UPROPERTY()
	TArray<FLivingWorldDefinitionProvenanceInput> DefinitionProvenance;
};

/**
 * Immutable, resolved definition snapshot.
 *
 * The registry retains reflected strong references, provides typed semantic
 * lookup, and never performs loading. Build() is transactional: OutRegistry is
 * replaced only after the complete candidate validates successfully.
 */
USTRUCT()
struct LIVINGWORLDSIM_API FLivingWorldDefinitionRegistry
{
	GENERATED_BODY()

public:
	bool IsValid() const;
	bool IsEmpty() const;

	TLivingWorldConstDefinitionView<UResourceDefinition> GetResourceDefinitions() const;
	TLivingWorldConstDefinitionView<UNeedDefinition> GetNeedDefinitions() const;
	TLivingWorldConstDefinitionView<UGoalDefinition> GetGoalDefinitions() const;
	TLivingWorldConstDefinitionView<UActionDefinition> GetActionDefinitions() const;
	TLivingWorldConstDefinitionView<UUnitDefinition> GetUnitDefinitions() const;
	TLivingWorldConstDefinitionView<UStatDefinition> GetStatDefinitions() const;
	TLivingWorldConstDefinitionView<USimulationRuleDefinition> GetSimulationRuleDefinitions() const;
	TLivingWorldConstDefinitionView<UEvaluationRuleDefinition> GetEvaluationRuleDefinitions() const;
	TLivingWorldConstDefinitionView<UTerritoryControlRulesDefinition> GetTerritoryRuleDefinitions() const;
	TLivingWorldConstDefinitionView<UTraitDefinition> GetTraitDefinitions() const;
	TLivingWorldConstDefinitionView<UTraitPackageDefinition> GetTraitPackageDefinitions() const;
	TLivingWorldConstDefinitionView<UTraitRuleDefinition> GetTraitRuleDefinitions() const;

	const UResourceDefinition* FindResourceById(FName ResourceId) const;
	const UNeedDefinition* FindNeedById(FName NeedId) const;
	const UGoalDefinition* FindGoalById(FName GoalId) const;
	const UActionDefinition* FindActionById(FName ActionId) const;
	const UUnitDefinition* FindUnitById(FName UnitTypeId) const;
	const UStatDefinition* FindStatById(FName StatId) const;
	const USimulationRuleDefinition* FindSimulationRuleById(FName RuleId) const;
	const UEvaluationRuleDefinition* FindEvaluationRuleById(FName RuleId) const;
	const UTerritoryControlRulesDefinition* FindTerritoryRulesById(FName TerritoryRulesId) const;
	const UTraitDefinition* FindTraitById(FName TraitId) const;
	const UTraitPackageDefinition* FindTraitPackageById(FName PackageId) const;
	const UTraitRuleDefinition* FindTraitRuleById(FName RuleId) const;

	const UScenarioDefinition* GetActiveScenario() const;
	const UWorldGeographyDefinition* GetActiveGeography() const;
	const UTerritoryControlRulesDefinition* GetSelectedTerritoryRules() const;
	TConstArrayView<FPrimaryAssetId> GetActiveContentSetIds() const;
	TConstArrayView<FLivingWorldDefinitionProvenance> GetDefinitionProvenance() const;
	const FLivingWorldDefinitionProvenance* FindDefinitionProvenance(
		const UObject* Definition
	) const;
	const FLivingWorldDefinitionProvenance* FindDefinitionProvenanceByPath(
		const FSoftObjectPath& DefinitionPath
	) const;
	const FLivingWorldDefinitionProvenance* FindDefinitionProvenanceByAssetId(
		const FPrimaryAssetId& DefinitionAssetId
	) const;

	/**
	 * Builds and validates a complete candidate registry.
	 *
	 * On failure, OutRegistry is unchanged and OutDiagnostics contains sorted
	 * structured errors. Low-level validation does not log.
	 */
	static bool Build(
		const FLivingWorldDefinitionRegistryInput& Input,
		FLivingWorldDefinitionRegistry& OutRegistry,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UResourceDefinition>> ResourceDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNeedDefinition>> NeedDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UGoalDefinition>> GoalDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActionDefinition>> ActionDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UUnitDefinition>> UnitDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStatDefinition>> StatDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USimulationRuleDefinition>> SimulationRuleDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRuleDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryControlRulesDefinition>> TerritoryRuleDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTraitDefinition>> TraitDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTraitPackageDefinition>> TraitPackageDefinitions;
	TArray<TObjectPtr<UTraitRuleDefinition>> TraitRuleDefinitions;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UResourceDefinition>> ResourcesById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UNeedDefinition>> NeedsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UGoalDefinition>> GoalsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UActionDefinition>> ActionsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UUnitDefinition>> UnitsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStatDefinition>> StatsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USimulationRuleDefinition>> SimulationRulesById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UEvaluationRuleDefinition>> EvaluationRulesById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTerritoryControlRulesDefinition>> TerritoryRulesById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTraitDefinition>> TraitsById;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTraitPackageDefinition>> TraitPackagesById;
	TMap<FName, TObjectPtr<UTraitRuleDefinition>> TraitRulesById;

	UPROPERTY(Transient)
	TObjectPtr<UScenarioDefinition> ActiveScenario = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UWorldGeographyDefinition> ActiveGeography = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTerritoryControlRulesDefinition> SelectedTerritoryRules = nullptr;

	UPROPERTY(Transient)
	TArray<FPrimaryAssetId> ActiveContentSetIds;

	UPROPERTY(Transient)
	TArray<FLivingWorldDefinitionProvenance> DefinitionProvenance;

	TMap<FSoftObjectPath, int32> ProvenanceIndexByPath;
	TMap<FPrimaryAssetId, int32> ProvenanceIndexByAssetId;

	UPROPERTY(Transient)
	bool bIsValid = false;
};
