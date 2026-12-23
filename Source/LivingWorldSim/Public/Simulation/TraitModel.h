#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/TraitTypes.h"

class UTraitDefinition;
class UTraitPackageDefinition;
class UTraitRuleDefinition;
struct FTraitRuleRow;

/** What changes to traits are checked against. Views must outlive the call. */
struct LIVINGWORLDSIM_API FTraitContext
{
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits;

	/** The rules that apply, and to whom. */
	TConstArrayView<FTraitRuleRow> Rules;

	/** Actors that exist outside the trait state. */
	TArray<FTraitActor> ExternalActors;

	/** The first simulated day on which something given now counts. */
	int32 Day = 1;
};

/**
 * Who has which traits, and what they add up to for a value.
 *
 * Knows nothing about what a value is for, who reads it or how it is limited, and depends on
 * neither the world nor the subsystem. Every change is checked in full before anything is
 * written: a refused one returns false, says why, and leaves the state as it was.
 */
class LIVINGWORLDSIM_API FTraitModel
{
public:
	static bool AddActor(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		TConstArrayView<FTraitBaseValue> BaseValues,
		FString& OutError
	);

	/**
	 * Removes the actor with everything it has and everything it issues. Whoever received one
	 * of its packages leaves it. OutLostAttachments is how many others that concerned.
	 */
	static bool RemoveActor(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		int32& OutLostAttachments,
		FString& OutError
	);

	/**
	 * A new day, Context.Day, begins: what ended on an earlier one is removed, what packages
	 * leave behind becomes the actor's own, and then strengths
	 * fade or grow. The real morning, every forecast and the preview go through here, so that
	 * they can never disagree.
	 */
	static void AdvanceDay(FTraitWorldState& State, const FTraitContext& Context);

	/**
	 * The second half of a morning, once State.Circumstances is up to date: every rule counts,
	 * and those that have counted enough give their trait. All are judged before any of them
	 * writes. The real morning and every forecast go through here as well.
	 */
	static void RunRules(FTraitWorldState& State, const FTraitContext& Context);

	/** Everything the conditions of Traits and the Rules ask about, by name and once each. */
	static TArray<FTraitCircumstanceKey> FindWatched(
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits, TConstArrayView<FTraitRuleRow> Rules);

	/** What concerns one actor, with the packages it receives. Forecasts run on such a copy. */
	static FTraitWorldState CopyActor(const FTraitWorldState& State, const FTraitActor& Actor);

	/** The strength on each day that somebody given Trait has it, up to Days of them. */
	static TArray<float> PreviewStrengths(const UTraitDefinition& Trait, float Strength, int32 Days, FString& OutError);

	/** Why a change cannot be used, or empty. */
	static FString FindProblem(const FTraitChange& Change);

	/** Gives the actor a trait afresh, in place of what that source gave before. */
	static bool SetPersonalTrait(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		FName TraitId,
		FName SourceId,
		float Strength,
		FString& OutError
	);

	/**
	 * Gives the actor a trait for a number of days. 0 is as long as the trait itself says. If that
	 * source gave it before, the trait's WhenGivenAgain decides what becomes of both.
	 */
	static bool GrantTrait(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		FName TraitId,
		FName SourceId,
		float Strength,
		int32 Days,
		FString& OutError
	);

	/** Takes back all that a source gave, or all that was kept from a package of that ID. */
	static bool RemovePersonalTrait(
		FTraitWorldState& State,
		const FTraitActor& Actor,
		FName TraitId,
		FName SourceId,
		FString& OutError
	);

	/**
	 * Creates the live package, or replaces its contents for everybody who receives it.
	 * The same contents again are no new revision. DefinitionId None keeps the known one.
	 */
	static bool PublishPackage(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Issuer,
		FName PackageId,
		FName DefinitionId,
		TConstArrayView<FTraitGrant> Traits,
		FString& OutError
	);

	/** The contents of a package asset, by ID. */
	static TArray<FTraitGrant> MakeGrants(const UTraitPackageDefinition& Package);

	/**
	 * Lets the actor receive a live package without end. Doing it twice changes nothing. Whatever
	 * the actor kept from an earlier membership goes, so nobody gains by leaving and returning.
	 */
	static bool AttachPackage(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		const FTraitActor& Issuer,
		FName PackageId,
		FString& OutError
	);

	/** The same for a number of days, counted from now on even if it is a member already. 0 is no end. */
	static bool AttachPackageForDays(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		const FTraitActor& Issuer,
		FName PackageId,
		int32 Days,
		FString& OutError
	);

	/** Ends that. What the package leaves behind becomes the actor's own. */
	static bool DetachPackage(
		FTraitWorldState& State,
		const FTraitContext& Context,
		const FTraitActor& Actor,
		const FTraitActor& Issuer,
		FName PackageId,
		FString& OutError
	);

	/** Checks a state that came from outside, such as a save. Packages and Rules are the active assets. */
	static bool Validate(
		const FTraitWorldState& State,
		const FTraitContext& Context,
		TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
		TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
		FString& OutError
	);

	static bool Exists(const FTraitWorldState& State, const FTraitContext& Context, const FTraitActor& Actor);
	static const FTraitActorRecord* FindActor(const FTraitWorldState& State, const FTraitActor& Actor);
	static const FLiveTraitPackage* FindPackage(const FTraitWorldState& State, const FTraitActor& Issuer, FName PackageId);
	static const FTraitBaseValue* FindAuthoredBase(const FTraitWorldState& State, const FTraitActor& Actor, const FGameplayTag& Target);
	static const FRecordedBaseValue* FindRecordedBase(const FTraitWorldState& State, const FTraitActor& Actor, const FGameplayTag& Target);

	/**
	 * Base plus everything the actor's traits add to Target, with each contribution. The sum is
	 * always made in the same order, whatever the order things were granted in. No limit is
	 * applied: that is up to whoever reads the value.
	 */
	static FTraitBreakdown Explain(
		const FTraitWorldState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		const FTraitActor& Actor,
		const FGameplayTag& Target,
		float Base
	);

	/** Every value the actor's traits could change, by name. */
	static TArray<FGameplayTag> FindTargets(
		const FTraitWorldState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		const FTraitActor& Actor
	);

	/** A table of the breakdown, one line per contribution. */
	static TArray<FString> Describe(const FTraitBreakdown& Breakdown);
};
