#pragma once

#include "CoreMinimal.h"
#include "Types/KnowledgeTypes.h"
#include "Types/ResourceTypes.h"
#include "FactionTypes.generated.h"

USTRUCT(BlueprintType)
struct FFactionNeedState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName NeedId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Value = 0.f;

	/** Tracked resource amount sampled once per simulated day at planning time, oldest first. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TArray<float> TrackedAmountHistory;

	/** Whether the tracked resource's income has been stable over the need's stability window. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	bool bTrackedIncomeStable = false;

	/** Cost of spending one day in the current shortfall (see UNeedDefinition::DeficitExposureWeight). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	float DeficitExposure = 0.f;

	/**
	 * Factor on UNeedDefinition::NeedScoreScale for this faction. 1 unless the need
	 * is a knowledge need and the faction is curious.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	float ScoreScaleMultiplier = 1.f;

	/** How much was missing when the faction last judged it: 0 is met, 1 is nothing there. Below 0 it never has. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	float Shortfall = -1.f;
};

USTRUCT(BlueprintType)
struct FFactionGoalState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName GoalId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float UtilityScore = 0.f;
};

USTRUCT(BlueprintType)
struct FFactionActionGoalInfluenceState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName GoalId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Weight = 1.f;
};

USTRUCT(BlueprintType)
struct FFactionActionState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ActionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName LinkedGoalId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionActionGoalInfluenceState> GoalInfluences;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Score = 0.f;
};

USTRUCT(BlueprintType)
struct FAssignedUnitAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName GroupId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName UnitTypeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName SiteId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Count = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName RequiredStatId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ContributedAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bConvertOnCompletion = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ConversionTargetUnitTypeId = NAME_None;
};

USTRUCT(BlueprintType)
struct FActiveFactionAction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGuid ActionInstanceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ActionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 RemainingDays = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FResourceState> ReservedResources;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FAssignedUnitAmount> AssignedUnits;

	/** What the action is finding out. Empty for ordinary actions. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeJob KnowledgeJob;

	FActiveFactionAction()
	{
		ActionInstanceId = FGuid::NewGuid();
	}
};

USTRUCT(BlueprintType)
struct FFactionInstanceState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName FactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName FactionType;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString FactionName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FResourceState> Resources;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionNeedState> Needs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionGoalState> Goals;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionActionState> Actions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FActiveFactionAction> ActiveActions;

	/** What this faction believes. Empty unless the scenario enables knowledge. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeBook Knowledge;

	/**
	 * What kind of faction this really is. Others only know it once they have
	 * observed it. Empty unless the scenario enables knowledge.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FGameplayTagContainer EntityTags;

	/** Facts this faction guards differently from the scenario's default. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FInformationControlOverride> InformationControls;

	/**
	 * Decides in which order others number several unknown groups they first see on one
	 * morning. Made from how the faction starts, never from its ID or its place in a list,
	 * and hidden, because it is nobody's business. 0 unless the scenario enables knowledge.
	 */
	UPROPERTY()
	uint64 BannerKey = 0;

	/** What this faction announces about itself, and who may be told the rest. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FMetricDisclosure> Disclosure;

	/**
	 * How much more than others this faction wants to know, from 0 to 1, before traits.
	 * The authored number: neither traits nor formulas ever write it. Decisions use
	 * FActorTraits::Explain, which starts from it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	float Curiosity = 0.f;
};
