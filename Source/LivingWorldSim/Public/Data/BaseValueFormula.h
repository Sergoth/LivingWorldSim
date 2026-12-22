#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Types/TraitTypes.h"
#include "UObject/Object.h"
#include "BaseValueFormula.generated.h"

/**
 * Works out an actor's base value from whatever the game knows about it, for example its
 * intelligence. How it finds that is up to the game: the simulation only takes the number.
 *
 * It runs at the start, when an actor is added, every morning and when the game asks for it.
 * The result is recorded, and decisions only ever read the record. A new object is made for
 * each run, so it cannot remember anything, and it must not change the simulation.
 */
UCLASS(Abstract, Blueprintable)
class LIVINGWORLDSIM_API UBaseValueFormula : public UObject
{
	GENERATED_BODY()

public:
	/** AuthoredValue is what the actor would have without a formula, 0 if nobody set one. */
	UFUNCTION(BlueprintNativeEvent, Category = "Base Value")
	float CalculateBaseValue(const FTraitActor& Actor, FGameplayTag Target, float AuthoredValue) const;

	/** Lets a Blueprint formula look into the running world. */
	virtual UWorld* GetWorld() const override;
};

/** Which formula sets which value for whom. */
USTRUCT(BlueprintType)
struct FBaseValueRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base Value")
	FGameplayTag Target;

	/** Faction, Person or any other kind. None means everybody who has no row of their own kind. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base Value")
	FName ActorKind = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base Value")
	TSubclassOf<UBaseValueFormula> Formula;
};
