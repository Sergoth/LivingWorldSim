#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "EvaluationRuleDefinition.generated.h"

class UResourceDefinition;

UENUM(BlueprintType)
enum class EEvaluationAggregationMode : uint8
{
	Max,
	Min,
	Sum,
	Average
};

UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UEvaluationRuleDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Identity")
	FName RuleId;

	/** Lower numeric priority executes first once registry ordering is authoritative. */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Rule|Ordering",
		meta = (ToolTip = "Lower numeric priority executes first. Priority controls ordering and is not rule identity.")
	)
	int32 ExecutionPriority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UResourceDefinition> OutputResource;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UResourceDefinition> MetricDefinition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EEvaluationAggregationMode AggregationMode =
		EEvaluationAggregationMode::Max;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTagContainer RequiredEntityTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTagContainer ExcludedEntityTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTagContainer RequiredRelationshipTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTagContainer ExcludedRelationshipTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bOnlyKnownEntities = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MinimumOutputValue = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float EvaluationScalar = 1.f;
};
