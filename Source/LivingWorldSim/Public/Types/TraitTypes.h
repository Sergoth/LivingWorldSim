#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TraitTypes.generated.h"

/**
 * Anybody or anything that can hold traits or hand them out: a faction, an organization, a
 * person. As the issuer of a package, an empty one means the scenario itself.
 */
USTRUCT(BlueprintType)
struct FTraitActor
{
	GENERATED_BODY()

	/** What it is, for example Faction or Person. The same ID under another kind is somebody else. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait Actor")
	FName Kind = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait Actor")
	FName Id = NAME_None;

	FTraitActor() = default;
	FTraitActor(const FName InKind, const FName InId) : Kind(InKind), Id(InId) {}

	bool IsSet() const { return !Kind.IsNone() && !Id.IsNone(); }
	bool IsScenario() const { return Kind.IsNone() && Id.IsNone(); }

	bool operator==(const FTraitActor& Other) const { return Kind == Other.Kind && Id == Other.Id; }
	bool operator!=(const FTraitActor& Other) const { return !(*this == Other); }

	/** By name, so that an order never depends on what was created first. */
	bool operator<(const FTraitActor& Other) const
	{
		return Kind == Other.Kind ? Id.LexicalLess(Other.Id) : Kind.LexicalLess(Other.Kind);
	}

	friend uint32 GetTypeHash(const FTraitActor& Actor)
	{
		return HashCombine(GetTypeHash(Actor.Kind), GetTypeHash(Actor.Id));
	}

	FString ToString() const
	{
		return IsScenario() ? FString(TEXT("Scenario")) : Kind.ToString() + TEXT(" ") + Id.ToString();
	}
};

/** How a trait's strength moves from day to day. Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitChangeMode : uint8
{
	/** It stays as it was given. */
	None = 0,
	/** By the same amount every day, until it reaches the goal. */
	Steady = 1 UMETA(DisplayName = "Steadily"),
	/** Half of what is left to the goal, every so many days. It comes close but never quite arrives. */
	Halves = 2 UMETA(DisplayName = "By halves")
};

/**
 * A daily change of strength. The first day has the full strength. Fading below 0.01 ends the
 * trait.
 */
USTRUCT(BlueprintType)
struct FTraitChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Change")
	ETraitChangeMode Mode = ETraitChangeMode::None;

	/** The strength it moves to, from above or below. 0 fades it away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Change",
		meta = (ClampMin = "0", EditCondition = "Mode != ETraitChangeMode::None", EditConditionHides))
	float Goal = 0.f;

	/** How far it moves each day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Change",
		meta = (ClampMin = "0.001", EditCondition = "Mode == ETraitChangeMode::Steady", EditConditionHides))
	float PerDay = 0.1f;

	/** After this many days, half of the distance to the goal is left. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Change",
		meta = (ClampMin = "0.1", Units = "Days", EditCondition = "Mode == ETraitChangeMode::Halves", EditConditionHides))
	float HalvingDays = 3.f;

	bool IsSet() const { return Mode != ETraitChangeMode::None; }

	bool operator==(const FTraitChange& Other) const
	{
		return Mode == Other.Mode && Goal == Other.Goal && PerDay == Other.PerDay && HalvingDays == Other.HalvingDays;
	}
};

/** What a member keeps of a package's trait on leaving. Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitOnLeaving : uint8
{
	Gone = 0,
	/** Becomes the actor's own, for as long as the trait itself says. */
	Stays = 1,
	/** The same, and it fades as said below. */
	Fades = 2
};

/** Where a trait of an actor's own comes from. Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitOrigin : uint8
{
	/** The scenario or the game gave it. */
	Given = 0,
	/** Kept from a package the actor has left. */
	KeptFromPackage = 1,
	/** A rule of the scenario gave it. */
	Rule = 2
};

/** What a condition or a rule can watch about an actor. Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitCircumstance : uint8
{
	/** How much of a faction's need was missing when it last judged it. */
	NeedShortfall = 0,
	/** One of the actor's values before traits. */
	BaseValue = 1
};

/** Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitComparison : uint8
{
	AtLeast = 0,
	AtMost = 1
};

/** Which circumstance: the ID of a need or the tag of a value. */
USTRUCT(BlueprintType)
struct FTraitCircumstanceKey
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	ETraitCircumstance Kind = ETraitCircumstance::NeedShortfall;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName Id = NAME_None;

	bool operator==(const FTraitCircumstanceKey& Other) const { return Kind == Other.Kind && Id == Other.Id; }
	bool operator<(const FTraitCircumstanceKey& Other) const
	{
		return Kind == Other.Kind ? Id.LexicalLess(Other.Id) : Kind < Other.Kind;
	}

	friend uint32 GetTypeHash(const FTraitCircumstanceKey& Key)
	{
		return HashCombine(GetTypeHash(Key.Kind), GetTypeHash(Key.Id));
	}
};

/** A trait by its ID, and how strongly it is granted. */
USTRUCT(BlueprintType)
struct FTraitGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait")
	FName TraitId = NAME_None;

	/** Multiplies the trait's amounts. Must be above 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait")
	float Strength = 1.f;

	/** What whoever leaves the package keeps of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait")
	ETraitOnLeaving OnLeaving = ETraitOnLeaving::Gone;

	/** How it changes from then on, if it fades. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trait")
	FTraitChange ChangeOnLeaving;

	FTraitGrant() = default;
	FTraitGrant(const FName InTraitId, const float InStrength) : TraitId(InTraitId), Strength(InStrength) {}

	bool operator==(const FTraitGrant& Other) const
	{
		return TraitId == Other.TraitId && Strength == Other.Strength && OnLeaving == Other.OnLeaving &&
			ChangeOnLeaving == Other.ChangeOnLeaving;
	}
};

/** An actor's starting number for one value, before any trait. */
USTRUCT(BlueprintType)
struct FTraitBaseValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Base Value")
	FGameplayTag Target;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Base Value")
	float Value = 0.f;
};

/** An actor that exists for traits only. Factions are not listed here, they exist anyway. */
USTRUCT(BlueprintType)
struct FTraitActorRecord
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	/** As authored. A formula's results are in FTraitWorldState::RecordedBases. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FTraitBaseValue> BaseValues;
};

/** A trait an actor has of its own. Identified by actor, trait, origin, source, issuer and instance. */
USTRUCT(BlueprintType)
struct FPersonalTrait
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName TraitId = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	ETraitOrigin Origin = ETraitOrigin::Given;

	/**
	 * Where it comes from. Two sources can give the same trait, and each is removed alone. The
	 * package's ID if it was kept from one, and the rule's if a rule gave it.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName SourceId = NAME_None;

	/** Whose package it was. Only for what was kept. The issuer may be gone. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Issuer;

	/** Used instead of the asset's when set: how the package said it fades. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitChange Change;

	/** Tells apart what the same source gave several times. 0 unless the trait keeps them separate. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 Instance = 0;

	/** Today's. A trait that changes over time is stepped once a day. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	float Strength = 1.f;

	/** The first simulated day it counts on. 0 if it was given before traits had days. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 FirstDay = 0;

	/** The last one, set when it is given and gone the morning after. 0 is no end. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 LastDay = 0;
};

/**
 * What an issuer hands out right now. Recipients point to it and hold no copy, so a revision
 * reaches all of them at once. Identified by issuer and package ID.
 */
USTRUCT(BlueprintType)
struct FLiveTraitPackage
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Issuer;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName PackageId = NAME_None;

	/** The package asset it was made from, or None if the game made it up. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName DefinitionId = NAME_None;

	/** 1 at first, and one more with every change of the contents. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 Revision = 1;

	/** Each trait once, by name. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FTraitGrant> Traits;
};

/** That an actor receives a live package. All three fields identify it. */
USTRUCT(BlueprintType)
struct FTraitAttachment
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Issuer;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName PackageId = NAME_None;

	/** The last simulated day of the membership. 0 is no end. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 LastDay = 0;
};

/** What a formula last returned for an actor. Decisions read this and never the formula. */
USTRUCT(BlueprintType)
struct FRecordedBaseValue
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FGameplayTag Target;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	float Value = 0.f;
};

/** What was measured about an actor this morning. It stands for the whole day. */
USTRUCT(BlueprintType)
struct FRecordedCircumstance
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitCircumstanceKey Key;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	float Value = 0.f;
};

/** How far a rule has counted for an actor. There is none while the count is 0. */
USTRUCT(BlueprintType)
struct FTraitExposure
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	FName RuleId = NAME_None;

	/** Never more than the rule needs. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	int32 Days = 0;

	/** The rule has given its trait since the count last left 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	bool bHasGiven = false;
};

/**
 * Who has which traits, from whom and how strongly. IDs only: what a trait means is in its
 * asset. Kept apart from the factions, so that others can have traits too and so that code
 * given a faction is never given its traits. Changed by FTraitModel only.
 */
USTRUCT(BlueprintType)
struct FTraitWorldState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FTraitActorRecord> OtherActors;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FPersonalTrait> PersonalTraits;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FLiveTraitPackage> Packages;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FTraitAttachment> Attachments;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FRecordedBaseValue> RecordedBases;

	/** Only what a trait or a rule watches. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FRecordedCircumstance> Circumstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Traits")
	TArray<FTraitExposure> Exposure;
};

/** One effect of one trait the actor has, and why it counts or does not. */
USTRUCT(BlueprintType)
struct FTraitContribution
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FName TraitId = NAME_None;

	/** From a package. Otherwise it is the actor's own, and Origin and SourceId say from where. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bFromPackage = false;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	ETraitOrigin Origin = ETraitOrigin::Given;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FName SourceId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FTraitActor Issuer;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FName PackageId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	int32 Revision = 0;

	/** The effect's amount times the strength of the grant. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	double Amount = 0.0;

	/** The last day it counts on, as far as is known. 0 is no end. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	int32 LastDay = 0;

	/** Another source gives the same trait more strongly, and only the strongest counts. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bWaiting = false;

	/** False when a condition does not hold or it is waiting. It then adds nothing. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bActive = true;

	/** The traits it needs and the actor lacks. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	TArray<FName> MissingTraits;

	/** The circumstances it needs and that were not so this morning, in words. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	TArray<FString> MissingCircumstances;
};

/** Where a base value comes from. Append, never reorder. */
UENUM(BlueprintType)
enum class ETraitBaseSource : uint8
{
	/** Nobody set one, so it is 0. */
	None = 0,
	/** Authored in the scenario or given when the actor was added. */
	Authored = 1,
	/** The last result of a formula. */
	Formula = 2,
	/** Passed in by the caller. */
	Caller = 3
};

/** Where an actor stands with one rule that applies to it, for designers. */
USTRUCT(BlueprintType)
struct FTraitRuleProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FName RuleId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	int32 DaysCounted = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	int32 DaysNeeded = 1;

	/** It has given its trait since the count last left 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bHasGiven = false;

	/** For example "Supply shortfall". */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FString Watches;

	/** For example "at least 0.80". */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FString Needs;

	/** Whether anything was measured this morning. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bMeasured = false;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	float Measured = 0.f;
};

/** How a value came about, for designers. Never an input to an actor's decision. */
USTRUCT(BlueprintType)
struct FTraitBreakdown
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FTraitActor Actor;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	FGameplayTag Target;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	float BaseValue = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	ETraitBaseSource BaseSource = ETraitBaseSource::None;

	/** In the order they are added. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	TArray<FTraitContribution> Contributions;

	/** Base plus active contributions, before any limit. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	double Sum = 0.0;

	/** Whether the system that reads the value limits it. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	bool bLimited = false;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	float Minimum = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	float Maximum = 0.f;

	/** What decisions use. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	float EffectiveValue = 0.f;

	/** The day it was asked on. 0 is before the first one. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	int32 Day = 0;

	/** The rules that apply to the actor and whose trait changes this value. */
	UPROPERTY(BlueprintReadOnly, Category = "Traits")
	TArray<FTraitRuleProgress> Rules;
};
