#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "GoalDefinition.generated.h"

class UNeedDefinition;

UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API UGoalDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	// Unique internal identifier
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	FName GoalId;

	// Designer-friendly display name
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	FText DisplayName;

	// Needs that contribute to this goal's utility score
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	TArray<TObjectPtr<UNeedDefinition>> RelevantNeeds;

	// Multiplier applied to the final utility score
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	float UtilityWeight = 1.f;

	// Minimum score required before this goal is considered valid
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	float MinimumActivationScore = 0.f;

	// Optional tags for later filtering, faction preferences, or action matching
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	FGameplayTagContainer GoalTags;
};
