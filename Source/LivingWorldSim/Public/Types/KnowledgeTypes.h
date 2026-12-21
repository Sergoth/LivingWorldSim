#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "KnowledgeTypes.generated.h"

/** Which payload of an FFactValue is meaningful. Append new kinds, never reorder. */
UENUM(BlueprintType)
enum class EFactValue : uint8
{
	Number = 0,
	Bool = 1,
	Tags = 2
};

/** How the original observer learned a fact. Append new methods, never reorder. */
UENUM(BlueprintType)
enum class EObservationMethod : uint8
{
	/** Authored in the scenario start. */
	Seed = 0,
	/** Seen by the faction's own presence. */
	Local = 1,
	/** Reported by the faction's own survey of a site. */
	Survey = 2,
	/** Measured by the faction's own investigation. */
	Investigation = 3
};

/**
 * What a fact is about. Holds semantic IDs only, never a pointer to the live
 * object, so remembering something gives no access to its current state.
 */
USTRUCT(BlueprintType)
struct FSubjectRef
{
	GENERATED_BODY()

	/** Subject vocabulary, for example Faction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName Kind = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName Id = NAME_None;

	bool operator==(const FSubjectRef& Other) const
	{
		return Kind == Other.Kind && Id == Other.Id;
	}

	friend uint32 GetTypeHash(const FSubjectRef& Subject)
	{
		return HashCombine(GetTypeHash(Subject.Kind), GetTypeHash(Subject.Id));
	}
};

/** One thing that can be known: a fact about a subject. */
USTRUCT(BlueprintType)
struct FFactKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FSubjectRef Subject;

	/** Built-in IDs are Faction.Exists, Faction.Tags and Metric.<ResourceId>. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	bool operator==(const FFactKey& Other) const
	{
		return Subject == Other.Subject && FactId == Other.FactId;
	}

	friend uint32 GetTypeHash(const FFactKey& Key)
	{
		return HashCombine(GetTypeHash(Key.Subject), GetTypeHash(Key.FactId));
	}
};

/** A claimed value. Only the payload selected by Kind is ever read. */
USTRUCT(BlueprintType)
struct FFactValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EFactValue Kind = EFactValue::Number;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Number", EditConditionHides))
	float Number = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Bool", EditConditionHides))
	bool bValue = false;

	/** A complete classification. An empty set means "known to have no tags". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Tags", EditConditionHides))
	FGameplayTagContainer Tags;
};

/**
 * A dated claim as one faction holds it. It records what was observed and how
 * far to trust it, and is never refreshed from the real value.
 */
USTRUCT(BlueprintType)
struct FKnowledgeReport
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactKey Key;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactValue Value;

	/** Who made the original observation. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName OriginId = NAME_None;

	/** Simulated day of the observation. Negative for reports older than the scenario. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ObservedDay = 0;

	/** Trust in the original observation, in (0, 1]. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float SourceReliability = 1.f;

	/** Trust left after being passed on, in [0, 1]. 1 for a first-hand report. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float PathReliability = 1.f;

	/** Times the report was passed on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 Hops = 0;

	/** Who passed it on last, or None. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName ViaId = NAME_None;

	/** Simulated day this faction received it. Never used for aging. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ReceivedDay = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EObservationMethod Method = EObservationMethod::Seed;
};

/** Everything one faction believes: at most one winning report per fact. */
USTRUCT(BlueprintType)
struct FKnowledgeBook
{
	GENERATED_BODY()

	/** A missing key means "no evidence", which is different from a zero or false value. */
	UPROPERTY(VisibleAnywhere, Category = "Knowledge")
	TMap<FFactKey, FKnowledgeReport> Claims;
};

/** Declares a designer fact, or overrides the half-life of a built-in one. */
USTRUCT(BlueprintType)
struct FFactDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	/** Must match the built-in kind when overriding a built-in fact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName SubjectKind = NAME_None;

	/** Must match the built-in kind when overriding a built-in fact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EFactValue ValueKind = EFactValue::Number;

	/** Days until a report counts half as much. 0 means it never ages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0"))
	float HalfLifeDays = 0.f;
};

/** Scenario-wide knowledge configuration. */
USTRUCT(BlueprintType)
struct FKnowledgeSettings
{
	GENERATED_BODY()

	/**
	 * Extra facts and half-life overrides. Metric facts (half-life 4 days) and
	 * the identity facts exist without a row here.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FFactDefinition> Facts;
};

/**
 * A report a faction starts the scenario with. It states a claim and is never
 * checked against the real value, so it may be stale or wrong on purpose.
 */
USTRUCT(BlueprintType)
struct FKnowledgeSeed
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactKey Key;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactValue Value;

	/** Age of the report when the scenario starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0"))
	int32 AgeDays = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", ClampMax = "1"))
	float Reliability = 1.f;

	/** Who observed it. None means the faction that holds it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName SourceId = NAME_None;
};

/** Knowledge configuration of the running world, fixed when its scenario starts. */
USTRUCT(BlueprintType)
struct FKnowledgeWorldState
{
	GENERATED_BODY()

	/** False keeps the original evaluation, which reads every faction directly. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bEnabled = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeSettings Settings;
};

/** Why an evaluation rule produced its value for one observer. Rebuilt on demand. */
USTRUCT(BlueprintType)
struct FEvaluationEvidence
{
	GENERATED_BODY()

	/** Subjects that contributed a reading, including readings of zero. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ReadingCount = 0;

	/** Subjects that passed the rule's filters, with or without a reading. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 EligibleCount = 0;

	/** No reading contributed, so the value is the rule's fallback. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bUsedFallback = false;

	/** The rule's minimum output was higher than the evidence. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bFloorRaisedResult = false;

	/** Aggregate before the minimum and the scalar. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float Raw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float Output = 0.f;
};
