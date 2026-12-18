#include "Simulation/ResourceModel.h"

FResourceState* FResourceModel::Find(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	if (!Resource)
	{
		return nullptr;
	}

	for (FResourceState& State : Faction.Resources)
	{
		if (State.Resource == Resource || State.ResourceId == Resource->ResourceId)
		{
			return &State;
		}
	}
	return nullptr;
}

const FResourceState* FResourceModel::Find(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	if (!Resource)
	{
		return nullptr;
	}

	for (const FResourceState& State : Faction.Resources)
	{
		if (State.Resource == Resource || State.ResourceId == Resource->ResourceId)
		{
			return &State;
		}
	}
	return nullptr;
}

FResourceState* FResourceModel::FindOrAdd(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	if (!Resource)
	{
		return nullptr;
	}
	if (FResourceState* Existing = Find(Faction, Resource))
	{
		return Existing;
	}

	FResourceState& Added = Faction.Resources.AddDefaulted_GetRef();
	Added.Resource = const_cast<UResourceDefinition*>(Resource);
	Added.ResourceId = Resource->ResourceId;
	return &Added;
}

float FResourceModel::GetAmount(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	const FResourceState* State = Find(Faction, Resource);
	return State ? State->CurrentAmount : 0.f;
}

float FResourceModel::GetDesiredAmount(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	const FResourceState* State = Find(Faction, Resource);
	return State ? State->DesiredAmount : 0.f;
}

float FResourceModel::GetPressure(
	const FFactionInstanceState& Faction,
	const UResourceDefinition* Resource
)
{
	const FResourceState* State = Find(Faction, Resource);
	return State ? State->GetPressure() : 0.f;
}

void FResourceModel::SetAmount(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource,
	float NewAmount
)
{
	FResourceState* State = FindOrAdd(Faction, Resource);
	if (State)
	{
		State->CurrentAmount =
			FMath::Clamp(NewAmount, Resource->MinValue, Resource->MaxValue);
	}
}

void FResourceModel::ModifyAmount(
	FFactionInstanceState& Faction,
	const UResourceDefinition* Resource,
	float Delta
)
{
	FResourceState* State = FindOrAdd(Faction, Resource);
	if (State)
	{
		SetAmount(Faction, Resource, State->CurrentAmount + Delta);
	}
}

FResourceState* FResourceModel::FindById(
	FLivingWorldSimulationState& State,
	const FName& FactionId,
	const FName& ResourceId
)
{
	for (FFactionInstanceState& Faction : State.Factions)
	{
		if (Faction.FactionId == FactionId)
		{
			for (FResourceState& Resource : Faction.Resources)
			{
				if (Resource.ResourceId == ResourceId)
				{
					return &Resource;
				}
			}
			break;
		}
	}
	return nullptr;
}

const FResourceState* FResourceModel::FindById(
	const FLivingWorldSimulationState& State,
	const FName& FactionId,
	const FName& ResourceId
)
{
	for (const FFactionInstanceState& Faction : State.Factions)
	{
		if (Faction.FactionId == FactionId)
		{
			for (const FResourceState& Resource : Faction.Resources)
			{
				if (Resource.ResourceId == ResourceId)
				{
					return &Resource;
				}
			}
			break;
		}
	}
	return nullptr;
}

bool FResourceModel::ModifyById(
	FLivingWorldSimulationState& State,
	const FName& FactionId,
	const FName& ResourceId,
	float DeltaAmount
)
{
	FResourceState* Resource = FindById(State, FactionId, ResourceId);
	if (!Resource)
	{
		return false;
	}
	Resource->CurrentAmount =
		FMath::Max(0.f, Resource->CurrentAmount + DeltaAmount);
	return true;
}
