#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ActionEffects.h"

bool ULivingWorldSimSubsystem::CanAffordActionWithResources(
	const UActionDefinition* ActionDef,
	const TArray<FResourceState>& Resources
) const
{
	return FActionEffects::CanAfford(
		ActionDef,
		Resources
	);
}

void ULivingWorldSimSubsystem::ApplyActionCostsToResources(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges
) const
{
	FActionEffects::ApplyCosts(
		ActionDef,
		Resources,
		bLogChanges,
		bLogResourceDetails
	);
}

void ULivingWorldSimSubsystem::ApplyActionReservationsToResources(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges
) const
{
	FActionEffects::ApplyReservations(
		ActionDef,
		Resources,
		bLogChanges,
		bLogResourceDetails
	);
}

void ULivingWorldSimSubsystem::ApplyActionOutputsToResources(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges
) const
{
	FActionEffects::ApplyOutputs(
		ActionDef,
		Resources,
		bLogChanges,
		bLogResourceDetails
	);
}

void ULivingWorldSimSubsystem::ApplyActionToResourceSnapshot(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& SimulatedResources
) const
{
	FActionEffects::ApplyCosts(
		ActionDef,
		SimulatedResources,
		false,
		false
	);
	FActionEffects::ApplyReservations(
		ActionDef,
		SimulatedResources,
		false,
		false
	);
	FActionEffects::ApplyOutputs(
		ActionDef,
		SimulatedResources,
		false,
		false
	);
}

void ULivingWorldSimSubsystem::ApplyActionUnitConversions(
	const UActionDefinition* ActionDef,
	FFactionInstanceState& Faction
)
{
	if (!ActionDef)
	{
		return;
	}

	for (const FUnitConversionAmount& Conversion : ActionDef->UnitConversions)
	{
		if (!Conversion.FromUnit || !Conversion.ToUnit || Conversion.Count <= 0.f)
		{
			continue;
		}

		const bool bConverted = ConvertFactionUnits(
			Faction.FactionId,
			Conversion.FromUnit->UnitTypeId,
			Conversion.ToUnit->UnitTypeId,
			Conversion.Count
		);

		if (bConverted)
		{
			if (bLogResourceDetails)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Applied unit conversion from %s: %s %.1f -> %s"),
					*ActionDef->ActionId.ToString(),
					*Conversion.FromUnit->UnitTypeId.ToString(),
					Conversion.Count,
					*Conversion.ToUnit->UnitTypeId.ToString()
				);
			}
		}
		else
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Failed unit conversion from %s: %s %.1f -> %s"),
				*ActionDef->ActionId.ToString(),
				*Conversion.FromUnit->UnitTypeId.ToString(),
				Conversion.Count,
				*Conversion.ToUnit->UnitTypeId.ToString()
			);
		}
	}
}