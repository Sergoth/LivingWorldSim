#pragma once

#include "CoreMinimal.h"
#include "TerritoryTypes.generated.h"

UENUM(BlueprintType)
enum class ETerritoryControlStatus : uint8
{
	Unowned UMETA(DisplayName = "Unowned"),
	Controlled UMETA(DisplayName = "Controlled"),
	Contested UMETA(DisplayName = "Contested"),
	Shared UMETA(DisplayName = "Shared"),
	NeutralZone UMETA(DisplayName = "Neutral Zone")
};

USTRUCT(BlueprintType)
struct FFactionTerritoryStake
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName FactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 ControlledSubsections = 0;
};
