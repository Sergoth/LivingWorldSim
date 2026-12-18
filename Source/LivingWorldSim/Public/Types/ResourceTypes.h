#pragma once

#include "CoreMinimal.h"
#include "ResourceTypes.generated.h"

class UResourceDefinition;

USTRUCT(BlueprintType)
struct FResourceState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UResourceDefinition> Resource = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ResourceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float CurrentAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float DesiredAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Trend = 0.f;

	float GetPressure() const
	{
		if (DesiredAmount <= 0.f)
		{
			return 0.f;
		}

		return (DesiredAmount - CurrentAmount) / DesiredAmount;
	}
};
