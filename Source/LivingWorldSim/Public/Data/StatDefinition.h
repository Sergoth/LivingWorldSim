#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "StatDefinition.generated.h"

class UStatDefinition;

UENUM(BlueprintType)
enum class EDerivedStatSourceScope : uint8
{
	None UMETA(DisplayName = "None"),
	Units UMETA(DisplayName = "Units")
};

USTRUCT(BlueprintType)
struct FDerivedStatRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Derived Stat")
	EDerivedStatSourceScope SourceScope = EDerivedStatSourceScope::Units;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Derived Stat")
	FGameplayTagContainer RequiredUnitTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Derived Stat")
	TObjectPtr<UStatDefinition> SourceStat = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Derived Stat")
	float Weight = 1.f;
};

UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UStatDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stat")
	FName StatId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stat")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Derived Stat")
	TArray<FDerivedStatRule> DerivedRules;
};

USTRUCT(BlueprintType)
struct FStatValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stat")
	TObjectPtr<UStatDefinition> Stat = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stat")
	float Value = 0.f;
};