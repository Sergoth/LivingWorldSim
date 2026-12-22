#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TraitPackageDefinition.generated.h"

class UTraitDefinition;

/** One trait in a package, and how strongly the package grants it. */
USTRUCT(BlueprintType)
struct FTraitPackageEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait")
	TObjectPtr<UTraitDefinition> Trait = nullptr;

	/** Multiplies the trait's amounts. Must be above 0: a trait lowers a value through a negative amount. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trait", meta = (ClampMin = "0"))
	float Strength = 1.f;
};

/**
 * Traits that are handed out together. This is only the template: an issuer publishes a live
 * package from it, and revising the live package never changes this asset.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UTraitPackageDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable ID that saves and running games use. Not inferred from the asset name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package|Identity")
	FName PackageId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package|Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package|Identity", meta = (MultiLine = true))
	FText Description;

	/** Each trait at most once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Package|Traits")
	TArray<FTraitPackageEntry> Traits;
};
