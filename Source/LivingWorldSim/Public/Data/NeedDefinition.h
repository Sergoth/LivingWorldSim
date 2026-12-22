#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/KnowledgeTypes.h"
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

	// Urgency multiplier on the need score when the tracked resource is empty (coverage 0). Between empty and the
	// desired coverage the multiplier eases from this value down to 1, so the need grows more urgent the lower the
	// resource runs. Higher values mark more critical resources (running out of food can be weighted far above
	// running out of wood). 1 disables escalation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Urgency", meta = (ClampMin = "1"))
	float MaxUrgencyMultiplier = 1.f;

	// Shape of the escalation between the desired coverage and empty. 1 is linear, above 1 stays calm until the
	// resource is nearly gone and then spikes, below 1 escalates early.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Urgency", meta = (ClampMin = "0.01"))
	float UrgencyCurveExponent = 1.f;

	// Above the desired coverage the need is weighted by (DesiredCoverage / Coverage) ^ this exponent, a multiplier
	// below 1 that shrinks as the surplus grows. 0 disables surplus damping.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Urgency", meta = (ClampMin = "0"))
	float SurplusWeightExponent = 0.f;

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

	// Deficit exposure: every planned day spent below the desired coverage costs a plan
	//   DeficitExposureWeight * NeedScoreScale * Shortfall ^ DeficitExposureExponent * RiskMultiplier,
	// where Shortfall is 0 at the desired coverage and 1 when nothing is covered. The cost is added up over the
	// days a shortfall lasts, so a dip that lasts one day costs one day's exposure and a long one costs more. The
	// need's value describes how bad a moment is; exposure adds how long it lasts. 0 disables exposure.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Exposure", meta = (ClampMin = "0"))
	float DeficitExposureWeight = 1.f;

	// Curve of the per-day cost against the shortfall. Above 1 small shortfalls are cheap and deep ones expensive
	// (convex); 1 is linear.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Exposure", meta = (ClampMin = "1"))
	float DeficitExposureExponent = 2.f;

	// Optional resource that measures how risky a shortfall currently is (for example the strength of nearby
	// threats). When set, exposure is multiplied by max(0, 1 + DeficitExposureRiskScale * its amount).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Exposure")
	TObjectPtr<UResourceDefinition> DeficitExposureRiskResource;

	// How much each unit of DeficitExposureRiskResource adds to the exposure multiplier.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Exposure")
	float DeficitExposureRiskScale = 0.f;

	// Makes this a need to know things. Every morning TrackedResource receives how much is known and
	// BaselineResource how much there is to know, counted only from what the faction itself has heard of.
	// Both resources must belong to this need alone, and DesiredCoverageRatio may be at most 1. The need is
	// ignored when the scenario has knowledge off.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Knowledge")
	TArray<FCoverageTerm> KnowledgeTerms;

	// How much a faction's curiosity adds: NeedScoreScale is multiplied by 1 + CuriosityWeight * Curiosity.
	// With 0 every faction cares the same.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need|Knowledge", meta = (ClampMin = "0"))
	float CuriosityWeight = 0.f;

	// Whether this need should always be active
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Need")
	bool bAlwaysRelevant = true;
};
