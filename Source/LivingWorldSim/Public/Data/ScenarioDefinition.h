#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/BaseValueFormula.h"
#include "Data/TraitRuleDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/UnitDefinition.h"
#include "Types/KnowledgeTypes.h"
#include "Types/TraitTypes.h"
#include "ScenarioDefinition.generated.h"

class ULivingWorldContentSetDefinition;
class UTerritoryControlRulesDefinition;
class UTraitDefinition;
class UTraitPackageDefinition;

/**
 * Scenario-authored starting resource amount for a faction.
 *
 * This is initial scenario state only.
 *
 * Use a resource definition asset for editor safety. The scenario loader will
 * read ResourceDefinition->ResourceId and write runtime FResourceState data.
 *
 * Do not put derived resources here, such as MilitaryStrength or LaborCapacity.
 * Those should be calculated from units, faction rules, needs, and current
 * world conditions.
 */
USTRUCT(BlueprintType)
struct FScenarioFactionResourceStart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	TObjectPtr<UResourceDefinition> ResourceDefinition = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	float StartingAmount = 0.0f;
};

/**
 * Scenario-authored starting unit count for a faction/threat.
 *
 * Use a unit definition asset for editor safety. The scenario loader will
 * read UnitDefinition->UnitTypeId and create runtime unit groups.
 */
USTRUCT(BlueprintType)
struct FScenarioUnitStart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit")
	TObjectPtr<UUnitDefinition> UnitDefinition = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float StartingCount = 0.0f;
};

/** A trait somebody starts with. */
USTRUCT(BlueprintType)
struct FScenarioTraitStart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait")
	TObjectPtr<UTraitDefinition> Trait = nullptr;

	/** Multiplies the trait's amounts. Must be above 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait", meta = (ClampMin = "0"))
	float Strength = 1.f;

	/** For how many simulated days. 0 is as long as the trait itself says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait", meta = (ClampMin = "0", Units = "Days"))
	int32 Days = 0;
};

/** A trait package somebody starts with. */
USTRUCT(BlueprintType)
struct FScenarioTraitPackageStart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package")
	TObjectPtr<UTraitPackageDefinition> Package = nullptr;

	/**
	 * Who hands it out: a faction or one of the other actors. Everybody with the same issuer
	 * shares one package, so a later change reaches them all. Empty means the scenario.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package")
	FTraitActor Issuer;

	/** For how many simulated days it receives the package. 0 is without end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package", meta = (ClampMin = "0", Units = "Days"))
	int32 Days = 0;
};

/** An organization, a person or anything else that has traits or hands them out. */
USTRUCT(BlueprintType)
struct FScenarioTraitActorStart
{
	GENERATED_BODY()

	/** Any kind but Faction, which is for the faction starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actor")
	FTraitActor Actor;

	/** Numbers before traits. A value that is not listed starts at 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actor")
	TArray<FTraitBaseValue> BaseValues;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actor")
	TArray<FScenarioTraitStart> StartingTraits;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actor")
	TArray<FScenarioTraitPackageStart> StartingPackages;
};

/**
 * Defines one faction/threat that should exist when a scenario starts.
 *
 * This is scenario setup data, not geography data.
 */
USTRUCT(BlueprintType)
struct FScenarioFactionStart
{
	GENERATED_BODY()

	/**
	 * Stable runtime faction ID.
	 *
	 * Examples:
	 *   Human1
	 *   Orc1
	 *   Goblin1
	 *   Threat1
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Faction")
	FName FactionId = NAME_None;

	/**
	 * Generic faction type ID.
	 *
	 * Examples:
	 *   Human
	 *   Orc
	 *   Goblin
	 *   Threat
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Faction")
	FName FactionType = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Faction")
	FString FactionName;

	/**
	 * Site where this faction/threat begins the scenario.
	 *
	 * For normal factions, this is usually also the site they claim.
	 * For roaming threats like Smaug, this can be a spawn/home site without
	 * claiming territorial control.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start")
	FName StartingSiteId = NAME_None;

	/**
	 * Whether this start should apply ownership/control to StartingSiteId.
	 *
	 * Normal factions usually true.
	 * Ambient threats or boss entities may be false.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start")
	bool bClaimsStartingSite = true;

	/**
	 * Initial control percent applied to StartingSiteId when
	 * bClaimsStartingSite is true.
	 */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Start",
		meta = (ClampMin = "0.0", ClampMax = "100.0", UIMin = "0.0", UIMax = "100.0")
	)
	float StartingControlPercent = 100.0f;

	/**
	 * Initial non-derived resources.
	 *
	 * Example:
	 *   Food
	 *
	 * Avoid:
	 *   MilitaryStrength
	 *   LaborCapacity
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resources")
	TArray<FScenarioFactionResourceStart> StartingResources;

	/**
	 * Initial unit roster.
	 *
	 * Derived resources such as LaborCapacity and MilitaryStrength should
	 * come from these units, not from authored scenario resource values.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<FScenarioUnitStart> StartingUnits;

	/**
	 * What this faction already believes about others when the scenario starts.
	 * Private to this faction, and ignored unless the scenario enables knowledge.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FKnowledgeSeed> StartingReports;

	/**
	 * What kind of faction this is, in the designer's own tags. Others can filter
	 * by it only after observing it, and an empty set is observed as "no tags".
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FGameplayTagContainer EntityTags;

	/**
	 * Facts this faction guards more or less closely than the scenario's default.
	 * A higher level on Site.Presence means its units try to hide.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FInformationControlOverride> InformationControls;

	/**
	 * Amounts this faction announces, and factions that may be told about the
	 * guarded ones. An amount without a row is private and authorizes nobody.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FMetricDisclosure> Disclosure;

	/**
	 * How much more than others this faction wants to know, before traits. Only needs with
	 * a CuriosityWeight respond to it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (ClampMin = "0", ClampMax = "1"))
	float Curiosity = 0.f;

	/** Traits of its own. Each once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FScenarioTraitStart> StartingTraits;

	/** Traits it shares with everybody who has the same package from the same issuer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FScenarioTraitPackageStart> StartingPackages;
};

/**
 * Scenario setup asset.
 *
 * A scenario combines:
 *   - A geography source
 *   - Starting factions/threats
 *   - Starting site ownership/control
 *   - Starting resources
 *   - Starting units
 *
 * The same geography asset can be reused by many scenarios.
 *
 * Geography remains ownership-neutral.
 * Scenario data decides who exists and where they start.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UScenarioDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable simulation identity; distinct from the Primary Asset ID. */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Scenario|Identity",
		meta = (ToolTip = "Stable semantic ID used by LivingWorldSim. This is not the Primary Asset ID and is never inferred from the asset name.")
	)
	FName ScenarioId = NAME_None;

	/**
	 * Scenario-specific activation roots added to future project defaults.
	 * Array order establishes no precedence. This schema does not load or
	 * traverse the referenced Content Sets.
	 *
	 * UHT requires the AssetBundles value to remain a literal. Reflection tests
	 * guard it against LivingWorldDefinitionBundles::Definitions.
	 */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Scenario|Activation",
		meta = (
			AssetBundles = "Definitions",
			ToolTip = "Content Sets added to future project-default activation roots. Array order establishes no precedence."
		)
	)
	TArray<TSoftObjectPtr<ULivingWorldContentSetDefinition>> ContentSets;

	/**
	 * Authored geography asset used by this scenario.
	 *
	 * For the current test scenario, this should point to:
	 *
	 *   DA_Geography_FiveRegionTest
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Geography")
	TObjectPtr<UWorldGeographyDefinition> AuthoredGeography = nullptr;

	/**
	 * Optional active territory-control profile.
	 * Null preserves the existing native FTerritoryLayerControlRules fallback.
	 */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Scenario|Territory",
		meta = (ToolTip = "Optional territory-control profile. It must be available in the activated definition set; null uses the native fallback rules.")
	)
	TObjectPtr<UTerritoryControlRulesDefinition> TerritoryControlRules = nullptr;

	/**
	 * Factions and threats that should exist when the scenario begins.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Starts")
	TArray<FScenarioFactionStart> FactionStarts;

	/**
	 * When true, factions evaluate each other from the reports they hold instead
	 * of reading every faction's real amounts. Off keeps the original behaviour.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Knowledge")
	bool bEnableKnowledge = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Knowledge",
		meta = (EditCondition = "bEnableKnowledge"))
	FKnowledgeSettings Knowledge;

	/** Holders and issuers of traits that are no factions. Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Traits")
	TArray<FScenarioTraitActorStart> OtherActors;

	/**
	 * Works out base values instead of using the authored numbers. A row for one kind of actor
	 * wins over a row for all kinds. Optional.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Traits")
	TArray<FBaseValueRule> BaseValueFormulas;

	/** Gives actors traits because of what they go through. A rule that no row names does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario|Traits")
	TArray<FTraitRuleRow> TraitRules;
};
