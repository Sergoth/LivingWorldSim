#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TraitDefinition.generated.h"

class UTraitDefinition;

/** Something that must be true of an actor before an effect counts. */
USTRUCT(BlueprintType)
struct FTraitCondition
{
	GENERATED_BODY()

	/** The actor must have this trait, of its own or from a package. The trait's own effects need not be active. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition")
	TObjectPtr<UTraitDefinition> Trait = nullptr;
};

/** One change a trait makes to one value. */
USTRUCT(BlueprintType)
struct FTraitEffect
{
	GENERATED_BODY()

	/**
	 * The value this changes, for example LivingWorld.Modifier.Curiosity. Add tags of your own
	 * for values that only your game reads.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	FGameplayTag Target;

	/** Added to the value, times the strength the trait was granted with. Negative lowers it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	float Amount = 0.f;

	/** All of them must hold. Empty means always. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	TArray<FTraitCondition> Conditions;
};

/**
 * What a trait means. Who has it is runtime state (FTraitWorldState), and no simulation ever
 * changes this asset.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UTraitDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable ID that saves and running games use. Not inferred from the asset name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait|Identity")
	FName TraitId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait|Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait|Identity", meta = (MultiLine = true))
	FText Description;

	/**
	 * For how many simulated days an actor has it, unless whoever gives it says otherwise. 0 is
	 * without end. Decided when it is given: changing this later concerns new ones only. While it
	 * comes from a package, it lasts as long as the membership instead.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait|Time", meta = (ClampMin = "0", Units = "Days"))
	int32 DurationDays = 0;

	/** May be empty: other traits can still test for this one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait|Effects")
	TArray<FTraitEffect> Effects;
};
