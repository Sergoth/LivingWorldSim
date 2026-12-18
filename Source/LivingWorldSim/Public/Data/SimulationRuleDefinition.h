#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ActionDefinition.h"
#include "SimulationRuleDefinition.generated.h"

class UResourceDefinition;

UENUM(BlueprintType)
enum class ESimulationRuleTiming : uint8
{
	StartOfDay UMETA(DisplayName = "Start Of Day"),
	EndOfDay UMETA(DisplayName = "End Of Day")
};

UENUM(BlueprintType)
enum class ESimulationRuleType : uint8
{
	ResourceUpkeep UMETA(DisplayName = "Resource Upkeep")
};

UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API USimulationRuleDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	FName RuleId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	FText DisplayName;

	/** Lower numeric priority executes first once registry ordering is authoritative. */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Rule|Ordering",
		meta = (ToolTip = "Lower numeric priority executes first. Priority controls ordering and is not rule identity.")
	)
	int32 ExecutionPriority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	ESimulationRuleTiming Timing = ESimulationRuleTiming::StartOfDay;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	ESimulationRuleType RuleType = ESimulationRuleType::ResourceUpkeep;

	// Example: MilitaryStrength
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Resource Upkeep")
	TObjectPtr<UResourceDefinition> DriverResource = nullptr;

	// Example: 10 military strength
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Resource Upkeep")
	float DriverAmount = 10.f;

	// Example: Food
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Resource Upkeep")
	TObjectPtr<UResourceDefinition> AffectedResource = nullptr;

	// Example: -1 food per 10 military strength
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule|Resource Upkeep")
	float AffectedAmountPerDriverUnit = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	bool bUseFloor = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rule")
	FGameplayTagContainer RuleTags;
};
