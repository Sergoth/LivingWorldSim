#pragma once

#include "CoreMinimal.h"
#include "Types/FactionTypes.h"
#include "Types/UnitTypes.h"
#include "PlanningTypes.generated.h"

USTRUCT(BlueprintType)
struct FPlannedFactionAction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ActionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Score = 0.f;

	/**
	 * The part of the plan's cost for this action that comes from undoing an
	 * earlier decision. Score + ReversalCost is what the action itself is worth.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ReversalCost = 0.f;
};

USTRUCT(BlueprintType)
struct FFactionActionPlan
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FPlannedFactionAction> Actions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float PlanScore = 0.f;
};

USTRUCT(BlueprintType)
struct FFactionPlanningState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName FactionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FResourceState> Resources;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionNeedState> Needs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionGoalState> Goals;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionActionState> Actions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FWorldUnitGroupState> UnitGroups;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planning")
	TArray<FResourceState> ReservedResources;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planning")
	TArray<FActiveFactionAction> ActiveActions;

	/** Days this state lies in the future (0 = the day being planned). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 ForecastDay = 0;
};
