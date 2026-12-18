#pragma once

#include "CoreMinimal.h"
#include "UnitTypes.generated.h"

USTRUCT(BlueprintType)
struct FWorldUnitGroupState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName GroupId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName OwningFactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName UnitTypeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Count = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName CurrentSiteId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bCanAttack = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float AttackStrength = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float DefenseStrength = 0.f;
};
