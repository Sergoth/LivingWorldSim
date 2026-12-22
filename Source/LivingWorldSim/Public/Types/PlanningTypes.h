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

	/** What the action is to find out. Empty for ordinary actions. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeJob KnowledgeJob;
};

/** Effort a plan expects to have spent on one site that is not surveyed yet. */
USTRUCT(BlueprintType)
struct FProjectedSurvey
{
	GENERATED_BODY()

	/** Position in the frontier the faction started planning with. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 FrontierIndex = INDEX_NONE;

	/** Beyond what was already spent when planning started. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 AddedEffort = 0;
};

/** Investigations a plan expects to have finished about one subject. */
USTRUCT(BlueprintType)
struct FProjectedReading
{
	GENERATED_BODY()

	/** Position in the targets the faction started planning with. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 TargetIndex = INDEX_NONE;

	/** Work towards the next report, beyond what was already spent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 AddedEffort = 0;

	/** Day ahead on which a report is expected, or INDEX_NONE. Never what it will say. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	int32 ReportDay = INDEX_NONE;

	/** How far that report will be trusted when it arrives. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	float Reliability = 0.f;
};

/** Work an imagined future expects to have done. It says so, never what was found. */
USTRUCT(BlueprintType)
struct FProjectedKnowledge
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	TArray<FProjectedSurvey> Surveys;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	TArray<FProjectedReading> Readings;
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

	/** Surveys and investigations this future expects to be finished. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planning")
	FProjectedKnowledge KnowledgeProgress;
};
