#include "Simulation/TerritoryModel.h"

namespace LivingWorldTerritoryModel
{
	template<typename TState>
	TState* FindById(TArray<TState>& States, FName Id)
	{
		return States.FindByPredicate(
			[Id](const TState& State)
			{
				if constexpr (std::is_same_v<TState, FRegionState>)
				{
					return State.RegionId == Id;
				}
				else if constexpr (std::is_same_v<TState, FDistrictState>)
				{
					return State.DistrictId == Id;
				}
				else
				{
					return State.SiteId == Id;
				}
			}
		);
	}

	void ApplyControl(
		int32 TotalSubsections,
		const TMap<FName, int32>& OwnershipCounts,
		const FTerritoryLayerControlRules& Rules,
		FName& OutOwner,
		ETerritoryControlStatus& OutStatus,
		TArray<FFactionTerritoryStake>& OutStakes
	)
	{
		int32 HighestControl = 0;
		FName HighestFactionId = NAME_None;
		for (const TPair<FName, int32>& Pair : OwnershipCounts)
		{
			FFactionTerritoryStake Stake;
			Stake.FactionId = Pair.Key;
			Stake.ControlledSubsections = Pair.Value;
			OutStakes.Add(Stake);
			if (Pair.Value > HighestControl)
			{
				HighestControl = Pair.Value;
				HighestFactionId = Pair.Key;
			}
		}

		if (TotalSubsections <= 0 || OwnershipCounts.IsEmpty())
		{
			OutOwner = NAME_None;
			OutStatus = ETerritoryControlStatus::Unowned;
			return;
		}

		const float HighestPercent =
			static_cast<float>(HighestControl) / TotalSubsections;
		int32 MeaningfulStakeCount = 0;
		for (const TPair<FName, int32>& Pair : OwnershipCounts)
		{
			if (static_cast<float>(Pair.Value) / TotalSubsections >=
				Rules.MinimumStakeToContest)
			{
				++MeaningfulStakeCount;
			}
		}

		if (MeaningfulStakeCount <= 1)
		{
			if (HighestPercent >= Rules.UnopposedControlThreshold)
			{
				OutOwner = HighestFactionId;
				OutStatus = ETerritoryControlStatus::Controlled;
			}
			else
			{
				OutOwner = NAME_None;
				OutStatus = ETerritoryControlStatus::Unowned;
			}
			return;
		}

		if (HighestPercent >= Rules.ContestedControlThreshold)
		{
			OutOwner = HighestFactionId;
			OutStatus = ETerritoryControlStatus::Controlled;
		}
		else
		{
			OutOwner = NAME_None;
			OutStatus = ETerritoryControlStatus::Contested;
		}
	}
}

FRegionState* FTerritoryModel::FindRegion(
	FLivingWorldSimulationState& State,
	FName RegionId
)
{
	return LivingWorldTerritoryModel::FindById(State.Regions, RegionId);
}

FDistrictState* FTerritoryModel::FindDistrict(
	FLivingWorldSimulationState& State,
	FName DistrictId
)
{
	return LivingWorldTerritoryModel::FindById(State.Districts, DistrictId);
}

FSiteState* FTerritoryModel::FindSite(
	FLivingWorldSimulationState& State,
	FName SiteId
)
{
	return LivingWorldTerritoryModel::FindById(State.Sites, SiteId);
}

const FSiteState* FTerritoryModel::FindSite(
	const FLivingWorldSimulationState& State,
	FName SiteId
)
{
	return State.Sites.FindByPredicate(
		[SiteId](const FSiteState& Site) { return Site.SiteId == SiteId; }
	);
}

void FTerritoryModel::RegenerateSiteResources(
	FLivingWorldSimulationState& State
)
{
	for (FSiteState& Site : State.Sites)
	{
		for (FSiteResourceState& Resource : Site.LocalResources)
		{
			if (Resource.ResourceType != ESiteResourceType::Renewable ||
				Resource.RenewalRateInTicks <= 0.f ||
				Resource.RenewalAmount <= 0.f)
			{
				continue;
			}
			const float OldAmount = Resource.Amount;
			Resource.Amount = FMath::Clamp(
				Resource.Amount + Resource.RenewalAmount,
				0.f,
				Resource.MaxAmount
			);
			if (!FMath::IsNearlyEqual(OldAmount, Resource.Amount))
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Site resource regenerated | Site: %s | Resource: %s | %.1f -> %.1f"),
					*Site.DisplayName.ToString(),
					*Resource.ResourceId.ToString(),
					OldAmount,
					Resource.Amount
				);
			}
		}
	}
}

FSiteResourceState* FTerritoryModel::FindSiteResource(
	FLivingWorldSimulationState& State,
	FName SiteId,
	FName ResourceId
)
{
	FSiteState* Site = FindSite(State, SiteId);
	return Site
		? Site->LocalResources.FindByPredicate(
			[ResourceId](const FSiteResourceState& Resource)
			{
				return Resource.ResourceId == ResourceId;
			}
		)
		: nullptr;
}

const FSiteResourceState* FTerritoryModel::FindSiteResource(
	const FLivingWorldSimulationState& State,
	FName SiteId,
	FName ResourceId
)
{
	const FSiteState* Site = FindSite(State, SiteId);
	return Site
		? Site->LocalResources.FindByPredicate(
			[ResourceId](const FSiteResourceState& Resource)
			{
				return Resource.ResourceId == ResourceId;
			}
		)
		: nullptr;
}

bool FTerritoryModel::ModifySiteResource(
	FLivingWorldSimulationState& State,
	FName SiteId,
	FName ResourceId,
	float DeltaAmount
)
{
	FSiteResourceState* Resource =
		FindSiteResource(State, SiteId, ResourceId);
	if (!Resource)
	{
		return false;
	}
	Resource->Amount =
		FMath::Clamp(Resource->Amount + DeltaAmount, 0.f, Resource->MaxAmount);
	return true;
}

bool FTerritoryModel::IsSiteClaimable(const FSiteState& Site)
{
	return Site.OwningFactionId.IsNone() &&
		Site.bIsCleared &&
		Site.ThreatLevel <= 0.f;
}

bool FTerritoryModel::CanFactionUseSite(
	const FLivingWorldSimulationState& State,
	FName FactionId,
	FName SiteId
)
{
	if (FactionId.IsNone() || SiteId.IsNone())
	{
		return false;
	}
	const FSiteState* Site = FindSite(State, SiteId);
	return Site &&
		(Site->OwningFactionId.IsNone() || Site->OwningFactionId == FactionId);
}

void FTerritoryModel::RecalculateDistrictControl(
	FLivingWorldSimulationState& State,
	FDistrictState& District,
	const FTerritoryLayerControlRules& Rules
)
{
	District.FactionStakes.Reset();
	TMap<FName, int32> Counts;
	for (FName SiteId : District.SiteIds)
	{
		const FSiteState* Site = FindSite(State, SiteId);
		if (Site && !Site->OwningFactionId.IsNone())
		{
			++Counts.FindOrAdd(Site->OwningFactionId);
		}
	}
	District.TotalSubsections = District.SiteIds.Num();
	LivingWorldTerritoryModel::ApplyControl(
		District.TotalSubsections,
		Counts,
		Rules,
		District.OwningFactionId,
		District.ControlStatus,
		District.FactionStakes
	);
}

void FTerritoryModel::RecalculateRegionControl(
	FLivingWorldSimulationState& State,
	FRegionState& Region,
	const FTerritoryLayerControlRules& Rules
)
{
	Region.FactionStakes.Reset();
	TMap<FName, int32> Counts;
	for (FName DistrictId : Region.DistrictIds)
	{
		const FDistrictState* District =
			LivingWorldTerritoryModel::FindById(State.Districts, DistrictId);
		if (District && !District->OwningFactionId.IsNone())
		{
			++Counts.FindOrAdd(District->OwningFactionId);
		}
	}
	Region.TotalSubsections = Region.DistrictIds.Num();
	LivingWorldTerritoryModel::ApplyControl(
		Region.TotalSubsections,
		Counts,
		Rules,
		Region.OwningFactionId,
		Region.ControlStatus,
		Region.FactionStakes
	);
}
