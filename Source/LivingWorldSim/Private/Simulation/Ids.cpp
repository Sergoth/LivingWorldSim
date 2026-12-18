#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/IdGenerator.h"

FName ULivingWorldSimSubsystem::GenerateFactionId(const FName& FactionType)
{
	return FSimulationIdGenerator::GenerateFactionId(
		SimulationState,
		FactionType
	);
}

FName ULivingWorldSimSubsystem::GenerateRegionId()
{
	return FSimulationIdGenerator::GenerateRegionId(SimulationState);
}

FName ULivingWorldSimSubsystem::GenerateDistrictId()
{
	return FSimulationIdGenerator::GenerateDistrictId(SimulationState);
}

FName ULivingWorldSimSubsystem::GenerateSiteId()
{
	return FSimulationIdGenerator::GenerateSiteId(SimulationState);
}

FName ULivingWorldSimSubsystem::GenerateUnitGroupId()
{
	return FSimulationIdGenerator::GenerateUnitGroupId(SimulationState);
}
