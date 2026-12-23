#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ActorTraits.h"
#include "Simulation/ScenarioModel.h"
#include "Simulation/SimulationSaveModel.h"

void ULivingWorldSimSubsystem::RememberScenario(const UScenarioDefinition& Scenario)
{
	// An unnamed test scenario still needs a name to come back to.
	LoadedScenarioId = Scenario.ScenarioId.IsNone() ? Scenario.GetFName() : Scenario.ScenarioId;
	LoadedScenarioAssetId = Scenario.GetPrimaryAssetId();
}

bool ULivingWorldSimSubsystem::SaveSimulation(FLivingWorldSimulationSave& OutSave) const
{
	OutSave = FLivingWorldSimulationSave();

	if (LoadedScenarioId.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("SaveSimulation: no scenario is running, so there is nothing to save."));
		return false;
	}

	OutSave.SchemaVersion = FLivingWorldSimulationSave::CurrentSchemaVersion;
	OutSave.ScenarioId = LoadedScenarioId;
	OutSave.ScenarioAssetId = LoadedScenarioAssetId;
	OutSave.SimulatedDay = SimulationState.SimulatedDayCount;
	OutSave.State = SimulationState;
	OutSave.PlanCommitments = PlanCommitments;

	for (const TPair<FName, TArray<FLivingWorldRecordedConversion>>& Memory : ConversionMemory)
	{
		OutSave.ConversionMemory.Add(Memory.Key).Entries = Memory.Value;
	}

	FSimulationSaveModel::DetachDefinitions(OutSave);
	return true;
}

bool ULivingWorldSimSubsystem::RestoreSimulation(const FLivingWorldSimulationSave& Save, FString& OutError)
{
	OutError.Reset();

	if (Save.SchemaVersion != FLivingWorldSimulationSave::CurrentSchemaVersion)
	{
		OutError = Save.SchemaVersion == 0
			? FString(TEXT("The save is empty."))
			: FString::Printf(TEXT("The save has version %d, and this build reads version %d."),
				Save.SchemaVersion, FLivingWorldSimulationSave::CurrentSchemaVersion);
	}
	else if (Save.ScenarioId != LoadedScenarioId)
	{
		// Its definitions have to be loaded first, and that takes time only the caller can wait.
		OutError = FString::Printf(
			TEXT("The save belongs to scenario '%s' (%s), but '%s' is running. Activate that scenario first."),
			*Save.ScenarioId.ToString(), *Save.ScenarioAssetId.ToString(), *LoadedScenarioId.ToString());
	}

	// Everything happens in a copy, so a save that does not fit changes nothing.
	FLivingWorldSimulationSave Staged;

	if (OutError.IsEmpty())
	{
		Staged = Save;
		FSimulationSaveModel::AttachDefinitions(MakeLegacyStagingDefinitions(), Staged, OutError);
	}

	if (!OutError.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RestoreSimulation refused, nothing has changed: %s"), *OutError);
		return false;
	}

	if (const int32 Dropped = FActorTraits::DropUnusedExposure(Staged.State.Traits, TraitRules))
	{
		UE_LOG(LogTemp, Log,
			TEXT("RestoreSimulation: dropped what %d trait rules had counted, because the scenario no longer uses them there."),
			Dropped);
	}

	SimulationState = MoveTemp(Staged.State);
	PlanCommitments = MoveTemp(Staged.PlanCommitments);
	ConversionMemory.Reset();

	for (TPair<FName, FSavedConversions>& Memory : Staged.ConversionMemory)
	{
		ConversionMemory.Add(Memory.Key, MoveTemp(Memory.Value.Entries));
	}

	return true;
}
