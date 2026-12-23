#pragma once

#include "CoreMinimal.h"
#include "Data/TraitCircumstance.h"
#include "Engine/DataAsset.h"
#include "TraitRuleDefinition.generated.h"

class UTraitDefinition;

/**
 * When something has been true of an actor for so many days, it gets a trait. The trait is its
 * own, with the rule as the source. A rule does nothing until a scenario lists it.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UTraitRuleDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable ID that saves use. Not inferred from the asset name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Identity")
	FName RuleId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Identity", meta = (MultiLine = true))
	FText Description;

	/** Looked at once every morning. A need is as the faction last judged it, the day before. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|When", meta = (ShowOnlyInnerProperties))
	FTraitCircumstanceTest When;

	/** On how many days it must have been true. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|When", meta = (ClampMin = "1", Units = "Days"))
	int32 DaysNeeded = 1;

	/** How many days each day without it takes back. 0 never forgets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|When", meta = (ClampMin = "0", Units = "Days"))
	int32 RecoveryPerGoodDay = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Gives")
	TObjectPtr<UTraitDefinition> Trait = nullptr;

	/** Multiplies the trait's amounts. Must be above 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Gives", meta = (ClampMin = "0"))
	float Strength = 1.f;

	/** For how many days, starting with the same one. 0 is as long as the trait itself says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Gives", meta = (ClampMin = "0", Units = "Days"))
	int32 Days = 0;

	/**
	 * Gives it once, and not again before the count has gone back to 0. Otherwise it is given
	 * again every morning while this is true, and the trait's WhenGivenAgain says what that does.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Gives")
	bool bOncePerEpisode = false;
};

/** A rule, and whom it applies to. */
USTRUCT(BlueprintType)
struct FTraitRuleRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	TObjectPtr<UTraitRuleDefinition> Rule = nullptr;

	/** Faction, Person or any other kind. None means everybody. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	FName ActorKind = NAME_None;

	/** One actor of that kind. None means all of them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	FName ActorId = NAME_None;

	bool AppliesTo(const FTraitActor& Actor) const
	{
		return (ActorKind.IsNone() || ActorKind == Actor.Kind) && (ActorId.IsNone() || ActorId == Actor.Id);
	}
};
