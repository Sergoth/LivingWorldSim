#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NeedDefinition.generated.h"

class UResourceDefinition;

UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API UNeedDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	// Unique internal identifier
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need")
	FName NeedId;

	// Designer-friendly display name
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need")
	FText DisplayName;

	// The resource that this need is tracking - the need value will be derived from the current amount of this resource that the faction has
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UResourceDefinition> TrackedResource;

	// The resource that this need is trying to maintain - the need value will be derived from the current amount of this resource that the faction has, compared to the baseline resource
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UResourceDefinition> BaselineResource;

	//Ratio of tracked resource to baseline resource that represents the point at which the need is considered "satisfied". 
	// For example, a value of 1 means the need is satisfied when the faction has an equal amount of the tracked resource as the baseline resource, 
	// while a value of 0.5 means the need is satisfied when the faction has half as much of the tracked resource as the baseline resource.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DesiredCoverageRatio = 3.f;

	//Scalar to increase the weight of needs in goal scoring calculations. A fully unmet need is worth exactly this much.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float NeedScoreScale = 100.f;

	// Largest reward, as a fraction of NeedScoreScale, for holding more than the desired coverage.
	// Keeps a stockpile from outweighing every other need. 0 means a surplus is worth nothing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus", meta = (ClampMin = "0"))
	float MaxSurplusValue = 0.25f;

	// When the tracked resource's income has been stable, coverage beyond SurplusDiminishingCoverageRatio
	// counts for progressively less (diminishing returns). While income is unstable, coverage counts in full.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus")
	bool bDiminishSurplusWhenIncomeStable = false;

	// Coverage (in multiples of the baseline, e.g. days of food upkeep) after which returns diminish.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus", meta = (EditCondition = "bDiminishSurplusWhenIncomeStable", ClampMin = "0"))
	float SurplusDiminishingCoverageRatio = 2.f;

	// Extra coverage past the diminishing point that is worth half of its face value. The most extra coverage
	// can ever count for is this amount, so smaller values flatten returns faster.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus", meta = (EditCondition = "bDiminishSurplusWhenIncomeStable", ClampMin = "0.01"))
	float SurplusHalfValueCoverage = 1.f;

	// Income is stable when the tracked amount has not fallen over this many days (sampled once per day at planning time).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus", meta = (EditCondition = "bDiminishSurplusWhenIncomeStable", ClampMin = "1"))
	int32 IncomeStabilityWindowDays = 2;

	// How far the tracked amount may fall across the window and still count as stable.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Surplus", meta = (EditCondition = "bDiminishSurplusWhenIncomeStable", ClampMin = "0"))
	float IncomeStabilityTolerance = 0.f;

	// Whether this need should always be active
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need")
	bool bAlwaysRelevant = true;
};
