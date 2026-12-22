#pragma once

#include "CoreMinimal.h"
#include "Types/KnowledgeTypes.h"
#include "KnowledgeQueryTypes.generated.h"

// Answers to questions about one faction's knowledge. They are copies, in a fixed
// order, and hold only what that faction could know itself.

/** How a question about a faction's knowledge was answered. Append, never reorder. */
UENUM(BlueprintType)
enum class EKnowledgeAnswer : uint8
{
	/** The answer is filled in. */
	Found = 0,

	/** The faction knows nothing about this. That is not the same as zero or "no". */
	NoEvidence = 1,

	/** The scenario runs without knowledge, so no faction keeps a book. */
	KnowledgeOff = 2,

	/** No faction with that ID takes part. */
	UnknownFaction = 3,

	/** No such fact, need or evaluation rule, or one of another kind than was asked for. */
	UnknownDefinition = 4,

	/**
	 * The question has no answer for this fact, whatever is going on in the world.
	 * Asked for progress on finding units, for example: even "some" would say that
	 * somebody is hiding there.
	 */
	NotTold = 5
};

/** One report a faction holds, and how far it trusts it today. */
USTRUCT(BlueprintType)
struct FKnowledgeBelief
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeReport Report;

	/** From 0 to 1, with age and retelling taken into account. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float Confidence = 0.f;

	/** What a faction says about itself. Never independent evidence. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bAnnouncement = false;
};

/** Both sources about one amount, side by side. */
USTRUCT(BlueprintType)
struct FMetricEvidence
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bHasIndependent = false;

	/** Measured or observed, by this faction or by whoever told it. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeBelief Independent;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bHasAnnouncement = false;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeBelief Announcement;
};

/** How much of what a knowledge need counts is known. */
USTRUCT(BlueprintType)
struct FKnowledgeCoverage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float Known = 0.f;

	/**
	 * How much the faction has heard of and could find out. 0 when it lacks the means.
	 * It never says how much more there is in the world.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float Reachable = 0.f;

	/** Known / Reachable, or 0 when nothing is reachable. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float Share = 0.f;

	/** The share that satisfies the need. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float DesiredShare = 1.f;
};

/** One report that an evaluation rule counted. */
USTRUCT(BlueprintType)
struct FCountedReading
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeBelief Belief;

	/** The amount after moving towards the rule's prior, the more the less it is trusted. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float CountedAs = 0.f;
};

/** Why an evaluation rule concludes what it does for one faction. */
USTRUCT(BlueprintType)
struct FKnowledgeEvaluation
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FEvaluationEvidence Evidence;

	/** By subject. At most one per subject. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FCountedReading> Readings;
};

/** A site the faction knows a way to. */
USTRUCT(BlueprintType)
struct FKnownFrontierSite
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FName SiteId = NAME_None;

	/** Both the ways out and the owner are known, so there is nothing left to survey. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bSurveyed = false;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bExitsKnown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bOwnerKnown = false;

	/** False when no way there is known any more, but a survey is still on its way. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bReachable = true;

	/** Believed travel cost from the nearest own presence. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float RouteCost = 0.f;

	/** The believed way, from an own presence to the site. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FName> Route;
};

/** The part of the map a faction can survey from. */
USTRUCT(BlueprintType)
struct FKnownFrontier
{
	GENERATED_BODY()

	/** NoEvidence when the faction has no way to survey anything at the moment. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	/** Nearest first, then by ID. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FKnownFrontierSite> Sites;
};

/** A place where the faction would look for somebody. */
USTRUCT(BlueprintType)
struct FKnownWhereabouts
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FName SiteId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bHasRoute = false;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float RouteCost = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FName> Route;
};

/** Somebody the faction could investigate for one amount, or contact to find out who it is. */
USTRUCT(BlueprintType)
struct FInvestigationTarget
{
	GENERATED_BODY()

	/**
	 * What the faction calls the group. None for units it only knows to be at one place,
	 * because that was all it was told.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FName SubjectId = NAME_None;

	/** The faction knows who the group is. Otherwise SubjectId is a stand-in such as Unknown.1. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bIdentified = false;

	/** What there is to find out: Metric.<ResourceId>, or Faction.Identity for who it is. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	/** Nearest first. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FKnownWhereabouts> Whereabouts;

	/**
	 * An independent report is held. An announcement does not count as one. For
	 * Faction.Identity the same as bIdentified.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	bool bHasReading = false;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	float Confidence = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	int32 AgeDays = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	int32 EffortSpent = 0;

	/** What the next report is expected to take. The real amount may be higher. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	int32 EffortExpected = 1;
};

/** Whom a faction could investigate or contact. */
USTRUCT(BlueprintType)
struct FInvestigationTargets
{
	GENERATED_BODY()

	/** NoEvidence when it knows nobody to investigate, or has no means to do it. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	/** By subject, then place, then what there is to find out. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	TArray<FInvestigationTarget> Targets;
};

/** Unfinished work on one fact. */
USTRUCT(BlueprintType)
struct FDiscoveryProgress
{
	GENERATED_BODY()

	/**
	 * NoEvidence when the faction has not heard of the subject. NotTold for everything
	 * about where units are, and for facts nobody discovers by effort.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeAnswer Answer = EKnowledgeAnswer::NoEvidence;

	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	int32 EffortSpent = 0;

	/** An estimate from what the faction knows. How guarded a fact really is stays hidden. */
	UPROPERTY(BlueprintReadOnly, Category = "Knowledge")
	int32 EffortExpected = 0;
};
