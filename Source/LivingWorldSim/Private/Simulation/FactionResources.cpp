#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ResourceModel.h"

FResourceState* ULivingWorldSimSubsystem::FindResourceState(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::Find(Faction, Resource);
}

const FResourceState* ULivingWorldSimSubsystem::FindResourceState(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::Find(Faction, Resource);
}

FResourceState* ULivingWorldSimSubsystem::FindOrAddResourceState(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::FindOrAdd(Faction, Resource);
}

float ULivingWorldSimSubsystem::GetResourceAmount(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::GetAmount(Faction, Resource);
}

float ULivingWorldSimSubsystem::GetDesiredResourceAmount(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::GetDesiredAmount(Faction, Resource);
}

float ULivingWorldSimSubsystem::GetResourcePressure(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
) const
{
	return FResourceModel::GetPressure(Faction, Resource);
}

void ULivingWorldSimSubsystem::SetResourceAmount(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource,
	float NewAmount
) const
{
	FResourceModel::SetAmount(Faction, Resource, NewAmount);
}

void ULivingWorldSimSubsystem::ModifyResourceAmount(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource,
	float Delta
) const
{
	FResourceModel::ModifyAmount(Faction, Resource, Delta);
}

FResourceState* ULivingWorldSimSubsystem::FindFactionResource(
	const FName& FactionId,
	const FName& ResourceId
)
{
	return FResourceModel::FindById(
		SimulationState,
		FactionId,
		ResourceId
	);
}

const FResourceState* ULivingWorldSimSubsystem::FindFactionResource(
	const FName& FactionId,
	const FName& ResourceId
) const
{
	return FResourceModel::FindById(
		SimulationState,
		FactionId,
		ResourceId
	);
}

bool ULivingWorldSimSubsystem::ModifyFactionResource(
	const FName& FactionId,
	const FName& ResourceId,
	float DeltaAmount
)
{
	FResourceState* Resource =
		FResourceModel::FindById(SimulationState, FactionId, ResourceId);

	if (!Resource)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ModifyFactionResource failed | Faction: %s | Resource: %s"),
			*FactionId.ToString(),
			*ResourceId.ToString()
		);
		return false;
	}

	const float OldAmount = Resource->CurrentAmount;
	FResourceModel::ModifyById(
		SimulationState,
		FactionId,
		ResourceId,
		DeltaAmount
	);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Faction resource modified | Faction: %s | Resource: %s | %.1f -> %.1f"),
		*FactionId.ToString(),
		*ResourceId.ToString(),
		OldAmount,
		Resource->CurrentAmount
	);
	return true;
}
