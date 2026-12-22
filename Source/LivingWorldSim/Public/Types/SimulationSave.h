#pragma once

#include "CoreMinimal.h"
#include "Simulation/HorizonPlanner.h"
#include "Types/SimulationState.h"
#include "UObject/PrimaryAssetId.h"
#include "SimulationSave.generated.h"

/** One faction's remembered unit conversions. */
USTRUCT()
struct FSavedConversions
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FLivingWorldRecordedConversion> Entries;
};

/**
 * A whole running simulation at the end of a day, for a game to put into its own save.
 *
 * Add a variable of this type to a SaveGame class, fill it with SaveSimulation and store
 * the object with the engine's own nodes. Definitions are saved by ID and never by
 * pointer. The contents are deliberately not readable from Blueprints: they hold what
 * factions must not find out about each other.
 */
USTRUCT(BlueprintType)
struct FLivingWorldSimulationSave
{
	GENERATED_BODY()

	/** Raised when older saves can no longer be read as they are. */
	static constexpr int32 CurrentSchemaVersion = 1;

	/** 0 in a save nobody has filled in. */
	UPROPERTY(BlueprintReadOnly, Category = "Living World Sim|Save")
	int32 SchemaVersion = 0;

	/** UScenarioDefinition::ScenarioId, which survives renaming the asset. */
	UPROPERTY(BlueprintReadOnly, Category = "Living World Sim|Save")
	FName ScenarioId = NAME_None;

	/** What to pass to ActivateScenario before restoring. */
	UPROPERTY(BlueprintReadOnly, Category = "Living World Sim|Save")
	FPrimaryAssetId ScenarioAssetId;

	/** Days that had been simulated. For a load menu. */
	UPROPERTY(BlueprintReadOnly, Category = "Living World Sim|Save")
	int32 SimulatedDay = 0;

	/** Everything but the pointers to definitions, which are looked up again on loading. */
	UPROPERTY()
	FLivingWorldSimulationState State;

	UPROPERTY()
	FName SightStatId = NAME_None;

	/** Without these a faction would plan afresh on the first day, and could decide otherwise. */
	UPROPERTY()
	TMap<FName, FHorizonPlanCommitment> PlanCommitments;

	UPROPERTY()
	TMap<FName, FSavedConversions> ConversionMemory;
};
