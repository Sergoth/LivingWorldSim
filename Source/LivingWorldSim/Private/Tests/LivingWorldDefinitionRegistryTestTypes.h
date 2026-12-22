#pragma once

#include "Data/BaseValueFormula.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "GameFramework/SaveGame.h"
#include "Types/SimulationSave.h"
#include "LivingWorldDefinitionRegistryTestTypes.generated.h"

/** Native subclasses used to prove strict Primary Asset type rejection. */
UCLASS()
class UWrongTypeResourceDefinition final : public UResourceDefinition
{
	GENERATED_BODY()
};

UCLASS()
class UWrongTypeScenarioDefinition final : public UScenarioDefinition
{
	GENERATED_BODY()
};

UCLASS()
class UWrongTypeGeographyDefinition final : public UWorldGeographyDefinition
{
	GENERATED_BODY()
};

/** What a game would do: a formula that looks up an attribute somewhere else. */
UCLASS()
class ULivingWorldTestFormula : public UBaseValueFormula
{
	GENERATED_BODY()

public:
	/** Intelligence by actor ID. Who is missing keeps the authored value. */
	static inline TMap<FName, float> Intelligence;
	static inline int32 Runs = 0;

	/** Called on every run, to try what a formula must not do. */
	static inline TFunction<void()> Meanwhile;

	virtual float CalculateBaseValue_Implementation(
		const FTraitActor& Actor, FGameplayTag Target, float AuthoredValue) const override
	{
		++Runs;
		if (Meanwhile)
		{
			Meanwhile();
		}
		const float* Found = Intelligence.Find(Actor.Id);
		return Found ? *Found / 20.f : AuthoredValue;
	}
};

/** Always the same, to see which of two rows wins. */
UCLASS()
class ULivingWorldTestConstantFormula final : public UBaseValueFormula
{
	GENERATED_BODY()

public:
	virtual float CalculateBaseValue_Implementation(
		const FTraitActor& Actor, FGameplayTag Target, float AuthoredValue) const override
	{
		return 0.75f;
	}
};

/** What a game would do: a SaveGame class with one variable for the simulation. */
UCLASS()
class ULivingWorldTestSaveGame final : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FLivingWorldSimulationSave Simulation;
};
