#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Data/StatDefinition.h"
#include "Types/KnowledgeTypes.h"
#include "ActionDefinition.generated.h"

class UGoalDefinition;
class UResourceDefinition;
class UUnitDefinition;

USTRUCT(BlueprintType)
struct FActionGoalInfluence
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal Influence")
	TObjectPtr<UGoalDefinition> Goal = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal Influence")
	float Weight = 1.f;
};

USTRUCT(BlueprintType)
struct FResourceAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	TObjectPtr<UResourceDefinition> Resource = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	float Amount = 0.f;
};

USTRUCT(BlueprintType)
struct FUnitConversionAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Conversion")
	TObjectPtr<UUnitDefinition> FromUnit = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Conversion")
	TObjectPtr<UUnitDefinition> ToUnit = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Conversion")
	float Count = 0.f;
};

/** Units an action adds to the acting faction when it resolves. */
USTRUCT(BlueprintType)
struct FUnitOutputAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Output")
	TObjectPtr<UUnitDefinition> Unit = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Output")
	float Count = 0.f;
};

USTRUCT(BlueprintType)
struct FUnitStatRequirement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat Requirement")
	TObjectPtr<UStatDefinition> RequiredStat = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat Requirement")
	float RequiredAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat Requirement")
	FGameplayTagContainer RequiredUnitTags;
};

UENUM(BlueprintType)
enum class EActionTargetMode : uint8
{
	None UMETA(DisplayName = "None"),

	Site UMETA(DisplayName = "Site"),

	SiteResource UMETA(DisplayName = "Site Resource"),

	Faction UMETA(DisplayName = "Faction"),

	FactionSite UMETA(DisplayName = "Faction Site")
};

UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API UActionDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	FName ActionId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action", meta = (DeprecatedProperty, DeprecationMessage = "Use GoalInfluences instead. Existing assets fall back to LinkedGoal when GoalInfluences is empty."))
	TObjectPtr<UGoalDefinition> LinkedGoal = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	TArray<FActionGoalInfluence> GoalInfluences;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targeting")
	EActionTargetMode TargetMode = EActionTargetMode::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	float BaseUtilityWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	float MinimumPlanScore = 1.f;

	// Resources consumed immediately when the action starts.
	// Example: Food spent to train warriors.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Resources")
	TArray<FResourceAmount> ResourceCosts;

	// Resources reserved while the action is active.
	// Example: WorkerCapacity assigned to a 2-day gathering trip.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Resources")
	TArray<FResourceAmount> ResourceReservations;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Requirements")
	FGameplayTagContainer RequiredUnitTags;

	// Resources produced when the action resolves.
	// Instant actions resolve immediately. Multi-day actions resolve on completion.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Resources")
	TArray<FResourceAmount> ResourceOutputs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	float SuccessChance = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	int32 DurationDays = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action")
	FGameplayTagContainer ActionTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Units")
	TArray<FUnitConversionAmount> UnitConversions;

	// Units added to the faction when the action resolves (instant actions
	// immediately, multi-day actions on completion). They appear at the site of
	// the units assigned to the action, or else where the faction has the most units.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Units")
	TArray<FUnitOutputAmount> UnitOutputs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Units")
	TArray<FUnitStatRequirement> UnitStatRequirements;

	// What completing the action finds out. A survey or investigation needs DurationDays
	// of at least 1, and the planner chooses the site and the faction. Ignored, with the
	// whole action, when the scenario has knowledge off. Lower MinimumPlanScore to 0 for
	// these actions: somebody who knows nearly everything gives them small scores.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action|Knowledge")
	FKnowledgeEffect KnowledgeEffect;
};
