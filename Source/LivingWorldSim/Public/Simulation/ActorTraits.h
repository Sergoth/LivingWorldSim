#pragma once

#include "CoreMinimal.h"
#include "Data/BaseValueFormula.h"
#include "Data/TraitRuleDefinition.h"
#include "Simulation/TraitModel.h"
#include "Types/SimulationState.h"

class UScenarioDefinition;

/**
 * Where traits meet this simulation: factions as actors, a scenario's starting traits, whose
 * base value applies, and the limits of the values this simulation reads. FTraitModel knows
 * none of that.
 */
class LIVINGWORLDSIM_API FActorTraits
{
public:
	/** Reserved. A faction exists by being in the state and is never added as an actor. */
	static const FName FactionKind;

	static FTraitActor MakeFaction(FName FactionId);

	/**
	 * The factions of State are the actors that exist without being added. What is given now
	 * counts from the next simulated day on.
	 */
	static FTraitContext MakeContext(
		const FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits
	);

	static bool AddActor(
		FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		const FTraitActor& Actor,
		TConstArrayView<FTraitBaseValue> BaseValues,
		FString& OutError
	);

	/** Replaces everything about traits with the scenario's start. State must hold its factions. */
	static bool StageStart(
		const UScenarioDefinition& Scenario,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
		TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
		FLivingWorldSimulationState& State,
		FString& OutError
	);

	/** The morning of the day State has just reached: what has ended is gone. */
	static void BeginDay(FLivingWorldSimulationState& State, TConstArrayView<TObjectPtr<UTraitDefinition>> Traits);

	/**
	 * Later the same morning, once base values are known: records each actor's circumstances for
	 * the whole day, and then lets the rules count and give.
	 */
	static void RunRules(
		FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		TConstArrayView<FTraitRuleRow> Rules
	);

	/** Forgets what was counted for rules that no longer apply. Returns how many that were. */
	static int32 DropUnusedExposure(FTraitWorldState& Traits, TConstArrayView<FTraitRuleRow> Rules);

	/** Whether State.Traits fits its factions and the active content. */
	static bool Validate(
		const FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
		TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
		FString& OutError
	);

	/** The number a designer set, or 0. */
	static float GetAuthoredBase(
		const FLivingWorldSimulationState& State,
		const FTraitActor& Actor,
		const FGameplayTag& Target,
		ETraitBaseSource& OutSource
	);

	/** What a formula last returned, otherwise the authored number. Never runs a formula. */
	static float GetBase(
		const FLivingWorldSimulationState& State,
		const FTraitActor& Actor,
		const FGameplayTag& Target,
		ETraitBaseSource& OutSource
	);

	/** The value decisions use and how it came about. Base replaces the actor's own when set. */
	static FTraitBreakdown Explain(
		const FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		const FTraitActor& Actor,
		const FGameplayTag& Target,
		TOptional<float> Base = {}
	);

	/**
	 * The value today, and what the actor expects it to be on each of the coming DaysAhead days if
	 * nothing unexpected happens. Runs the real morning on a copy. The base and the circumstances
	 * stay as they are, so a shortage goes on and its rules keep counting.
	 */
	static TArray<float> Forecast(
		const FLivingWorldSimulationState& State,
		TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
		TConstArrayView<FTraitRuleRow> Rules,
		const FTraitActor& Actor,
		const FGameplayTag& Target,
		int32 DaysAhead
	);

	/** Every rule that applies to the actor, by name. With a target, only those whose trait changes it. */
	static TArray<FTraitRuleProgress> GetRuleProgress(
		const FTraitWorldState& Traits,
		TConstArrayView<FTraitRuleRow> Rules,
		const FTraitActor& Actor,
		const FGameplayTag& Target = FGameplayTag()
	);

	/** The formula for an actor's value: the row of its kind, otherwise the row for all. */
	static const FBaseValueRule* FindFormula(
		TConstArrayView<FBaseValueRule> Rules,
		const FTraitActor& Actor,
		const FGameplayTag& Target
	);

	/** Whether anything in this simulation reads the value. Others are for the game to read. */
	static bool IsReadBySimulation(const FGameplayTag& Target);
};
