#include "Simulation/IdGenerator.h"

FName FSimulationIdGenerator::GenerateFactionId(
	FLivingWorldSimulationState& State,
	const FName& FactionType
)
{
	int32& Counter = State.FactionTypeCounters.FindOrAdd(FactionType);
	return FName(*FString::Printf(TEXT("%s%d"), *FactionType.ToString(), ++Counter));
}

FName FSimulationIdGenerator::GenerateRegionId(FLivingWorldSimulationState& State)
{
	return FName(*FString::Printf(TEXT("Reg%d"), State.NextRegionIdNumber++));
}

FName FSimulationIdGenerator::GenerateDistrictId(FLivingWorldSimulationState& State)
{
	return FName(*FString::Printf(TEXT("Dis%d"), State.NextDistrictIdNumber++));
}

FName FSimulationIdGenerator::GenerateSiteId(FLivingWorldSimulationState& State)
{
	return FName(*FString::Printf(TEXT("Site%d"), State.NextSiteIdNumber++));
}

FName FSimulationIdGenerator::GenerateUnitGroupId(FLivingWorldSimulationState& State)
{
	return FName(*FString::Printf(TEXT("Group%d"), State.NextUnitGroupIdNumber++));
}
