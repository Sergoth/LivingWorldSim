#include "Simulation/ActionEffects.h"

bool FActionEffects::CanAfford(
	const UActionDefinition* ActionDef,
	const TArray<FResourceState>& Resources
)
{
	if (!ActionDef)
	{
		return false;
	}

	auto CanAffordResourceList =
		[&Resources](const TArray<FResourceAmount>& RequiredResources)
		{
			for (const FResourceAmount& Required : RequiredResources)
			{
				if (!Required.Resource)
				{
					continue;
				}

				bool bFoundResource = false;

				for (const FResourceState& Resource : Resources)
				{
					if (Resource.ResourceId == Required.Resource->ResourceId)
					{
						bFoundResource = true;

						if (Resource.CurrentAmount < Required.Amount)
						{
							return false;
						}

						break;
					}
				}

				if (!bFoundResource)
				{
					return false;
				}
			}

			return true;
		};

	return CanAffordResourceList(ActionDef->ResourceCosts) &&
		CanAffordResourceList(ActionDef->ResourceReservations);
}

void FActionEffects::ApplyCosts(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges,
	bool bLogResourceDetails
)
{
	if (!ActionDef)
	{
		return;
	}

	for (const FResourceAmount& Cost : ActionDef->ResourceCosts)
	{
		if (!Cost.Resource)
		{
			continue;
		}

		for (FResourceState& Resource : Resources)
		{
			if (Resource.ResourceId != Cost.Resource->ResourceId)
			{
				continue;
			}

			const float OldAmount = Resource.CurrentAmount;
			Resource.CurrentAmount = FMath::Clamp(
				Resource.CurrentAmount - Cost.Amount,
				Cost.Resource->MinValue,
				Cost.Resource->MaxValue
			);

			if (bLogChanges && bLogResourceDetails)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Paid cost for %s: %s %.1f -> %.1f"),
					*ActionDef->ActionId.ToString(),
					*Cost.Resource->ResourceId.ToString(),
					OldAmount,
					Resource.CurrentAmount
				);
			}

			break;
		}
	}
}

void FActionEffects::ApplyReservations(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges,
	bool bLogResourceDetails
)
{
	if (!ActionDef)
	{
		return;
	}

	for (const FResourceAmount& Reservation : ActionDef->ResourceReservations)
	{
		if (!Reservation.Resource)
		{
			continue;
		}

		for (FResourceState& Resource : Resources)
		{
			if (Resource.ResourceId != Reservation.Resource->ResourceId)
			{
				continue;
			}

			const float OldAmount = Resource.CurrentAmount;
			Resource.CurrentAmount = FMath::Clamp(
				Resource.CurrentAmount - Reservation.Amount,
				Reservation.Resource->MinValue,
				Reservation.Resource->MaxValue
			);

			if (bLogChanges && bLogResourceDetails)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Reserved %s for %s: %.1f -> %.1f"),
					*Reservation.Resource->ResourceId.ToString(),
					*ActionDef->ActionId.ToString(),
					OldAmount,
					Resource.CurrentAmount
				);
			}

			break;
		}
	}
}

void FActionEffects::ApplyOutputs(
	const UActionDefinition* ActionDef,
	TArray<FResourceState>& Resources,
	bool bLogChanges,
	bool bLogResourceDetails
)
{
	if (!ActionDef)
	{
		return;
	}

	for (const FResourceAmount& Output : ActionDef->ResourceOutputs)
	{
		if (!Output.Resource)
		{
			continue;
		}

		for (FResourceState& Resource : Resources)
		{
			if (Resource.ResourceId != Output.Resource->ResourceId)
			{
				continue;
			}

			const float OldAmount = Resource.CurrentAmount;
			Resource.CurrentAmount = FMath::Clamp(
				Resource.CurrentAmount + Output.Amount,
				Output.Resource->MinValue,
				Output.Resource->MaxValue
			);

			if (bLogChanges && bLogResourceDetails)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Applied output from %s: %s %.1f -> %.1f"),
					*ActionDef->ActionId.ToString(),
					*Output.Resource->ResourceId.ToString(),
					OldAmount,
					Resource.CurrentAmount
				);
			}

			break;
		}
	}
}
