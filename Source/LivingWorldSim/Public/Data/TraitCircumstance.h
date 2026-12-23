#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Types/TraitTypes.h"
#include "TraitCircumstance.generated.h"

class UNeedDefinition;

/** A question about an actor's own situation, answered by what was recorded this morning. */
USTRUCT(BlueprintType)
struct LIVINGWORLDSIM_API FTraitCircumstanceTest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Circumstance")
	ETraitCircumstance Watches = ETraitCircumstance::NeedShortfall;

	/** Only factions have needs. For anybody else this is never true. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Circumstance",
		meta = (EditCondition = "Watches == ETraitCircumstance::NeedShortfall", EditConditionHides))
	TObjectPtr<UNeedDefinition> Need = nullptr;

	/** Read before traits, so a trait can never keep itself alive. A formula can supply it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Circumstance",
		meta = (EditCondition = "Watches == ETraitCircumstance::BaseValue", EditConditionHides))
	FGameplayTag BaseValue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Circumstance")
	ETraitComparison Comparison = ETraitComparison::AtLeast;

	/** A shortfall goes from 0, which is met, to 1, which is nothing there. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Circumstance")
	float Threshold = 0.5f;

	/** What to look up. Its Id is None if nothing is chosen. */
	FTraitCircumstanceKey GetKey() const;

	/** Null is not known, and then it does not hold. */
	bool Holds(const float* Measured) const;

	/** For example "Supply shortfall". */
	FString DescribeWatched() const;

	/** For example "at least 0.80". */
	FString DescribeNeeded() const;
};
