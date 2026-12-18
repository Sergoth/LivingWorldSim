#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ResourceDefinition.generated.h"

UENUM(BlueprintType)
enum class EResourceBehaviorType : uint8
{
	Stored UMETA(DisplayName = "Stored"),
	RenewableCapacity UMETA(DisplayName = "Renewable Capacity"),
	Population UMETA(DisplayName = "Population")
};

UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API UResourceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	// Unique internal identifier
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	FName ResourceId;

	// Designer-friendly display name
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	FText DisplayName;

	// Minimum allowed value
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	float MinValue = 0.f;

	// Maximum allowed value
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	float MaxValue = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	EResourceBehaviorType BehaviorType = EResourceBehaviorType::Stored;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource|Capacity")
	bool bRefreshesEachDay = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource|Capacity", meta = (EditCondition = "bRefreshesEachDay"))
	float DailyRefreshAmount = 0.f;

	// Whether this resource naturally decays over time
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	bool bCanDecay = false;

	// Amount lost per day if decay is enabled
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource", meta = (EditCondition = "bCanDecay"))
	float DailyDecayAmount = 0.f;
};
