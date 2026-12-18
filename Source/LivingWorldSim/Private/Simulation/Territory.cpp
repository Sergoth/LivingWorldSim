#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/TerritoryModel.h"

// Initializes some test locations and ownership states for testing and demonstration purposes.
void ULivingWorldSimSubsystem::InitializeTestWorldState()
{
	SimulationState.Regions.Empty();
	SimulationState.Districts.Empty();
	SimulationState.Sites.Empty();

	SimulationState.NextRegionIdNumber = 1;
	SimulationState.NextDistrictIdNumber = 1;
	SimulationState.NextSiteIdNumber = 1;

	FName Orc1Id = NAME_None;
	FName Orc2Id = NAME_None;
	FName Human1Id = NAME_None;

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		if (Faction.FactionId == "Orc1")
		{
			Orc1Id = Faction.FactionId;
		}
		else if (Faction.FactionId == "Orc2")
		{
			Orc2Id = Faction.FactionId;
		}
		else if (Faction.FactionId == "Human1")
		{
			Human1Id = Faction.FactionId;
		}
	}

	auto MakeSiteResource = [](
		const FName& ResourceId,
		ESiteResourceType ResourceType,
		float Amount,
		float MaxAmount,
		float RenewalRateInTicks,
		float RenewalAmount,
		const TArray<FName>& AvailableActionIds
		)
		{
			FSiteResourceState Resource;
			Resource.ResourceId = ResourceId;
			Resource.ResourceType = ResourceType;
			Resource.Amount = Amount;
			Resource.MaxAmount = MaxAmount;
			Resource.RenewalRateInTicks = RenewalRateInTicks;
			Resource.RenewalAmount = RenewalAmount;
			Resource.AvailableActionIds = AvailableActionIds;

			return Resource;
		};

	auto AddSite = [this](
		const FString& DisplayName,
		const FName& ParentDistrictId,
		const FName& OwningFactionId,
		float ControlPercent,
		float ThreatLevel,
		bool bIsCleared,
		const TArray<FSiteResourceState>& LocalResources
		)
		{
			FSiteState Site;
			Site.SiteId = GenerateSiteId();
			Site.DisplayName = FText::FromString(DisplayName);
			Site.ParentDistrictId = ParentDistrictId;
			Site.OwningFactionId = OwningFactionId;
			Site.ControlPercent = ControlPercent;
			Site.ThreatLevel = ThreatLevel;
			Site.bIsCleared = bIsCleared;
			Site.LocalResources = LocalResources;

			SimulationState.Sites.Add(Site);

			return Site.SiteId;
		};

	auto AddStake = [](
		TArray<FFactionTerritoryStake>& Stakes,
		const FName& FactionId,
		int32 ControlledSubsections
		)
		{
			if (FactionId == NAME_None || ControlledSubsections <= 0)
			{
				return;
			}

			FFactionTerritoryStake Stake;
			Stake.FactionId = FactionId;
			Stake.ControlledSubsections = ControlledSubsections;

			Stakes.Add(Stake);
		};

	// =========================
	// REGION 1: Central Core
	// =========================

	FRegionState CentralCore;
	CentralCore.RegionId = GenerateRegionId();
	CentralCore.DisplayName = FText::FromString("Central Core");

	FDistrictState MarketDistrict;
	MarketDistrict.DistrictId = GenerateDistrictId();
	MarketDistrict.DisplayName = FText::FromString("Market District");
	MarketDistrict.ParentRegionId = CentralCore.RegionId;

	MarketDistrict.SiteIds.Add(AddSite("Market Square", MarketDistrict.DistrictId, Orc1Id, 100.f, 0.f, true, {}));
	MarketDistrict.SiteIds.Add(AddSite("Corner Store", MarketDistrict.DistrictId, Orc1Id, 100.f, 0.f, true, {}));
	MarketDistrict.SiteIds.Add(AddSite("Old Arcade", MarketDistrict.DistrictId, Orc1Id, 100.f, 0.f, true, {}));

	SimulationState.Districts.Add(MarketDistrict);
	CentralCore.DistrictIds.Add(MarketDistrict.DistrictId);

	FDistrictState CivicDistrict;
	CivicDistrict.DistrictId = GenerateDistrictId();
	CivicDistrict.DisplayName = FText::FromString("Civic District");
	CivicDistrict.ParentRegionId = CentralCore.RegionId;

	CivicDistrict.SiteIds.Add(AddSite("City Hall", CivicDistrict.DistrictId, Human1Id, 100.f, 0.f, true, {}));
	CivicDistrict.SiteIds.Add(AddSite("Public Library", CivicDistrict.DistrictId, Human1Id, 100.f, 0.f, true, {}));
	CivicDistrict.SiteIds.Add(AddSite("Transit Station", CivicDistrict.DistrictId, Orc1Id, 100.f, 0.f, true, {}));

	SimulationState.Districts.Add(CivicDistrict);
	CentralCore.DistrictIds.Add(CivicDistrict.DistrictId);

	SimulationState.Regions.Add(CentralCore);

	// =========================
	// REGION 2: Riverside Fringe
	// =========================

	FRegionState RiversideFringe;
	RiversideFringe.RegionId = GenerateRegionId();
	RiversideFringe.DisplayName = FText::FromString("Riverside Fringe");

	FDistrictState WarehouseDistrict;
	WarehouseDistrict.DistrictId = GenerateDistrictId();
	WarehouseDistrict.DisplayName = FText::FromString("Warehouse District");
	WarehouseDistrict.ParentRegionId = RiversideFringe.RegionId;

	WarehouseDistrict.SiteIds.Add(AddSite("Cold Storage", WarehouseDistrict.DistrictId, Orc2Id, 100.f, 0.f, true, {}));
	WarehouseDistrict.SiteIds.Add(AddSite("Loading Yard", WarehouseDistrict.DistrictId, Orc2Id, 100.f, 0.f, true, {}));
	WarehouseDistrict.SiteIds.Add(AddSite("Abandoned Depot", WarehouseDistrict.DistrictId, Orc2Id, 100.f, 0.f, true, {}));

	SimulationState.Districts.Add(WarehouseDistrict);
	RiversideFringe.DistrictIds.Add(WarehouseDistrict.DistrictId);

	FDistrictState RiverfrontDistrict;
	RiverfrontDistrict.DistrictId = GenerateDistrictId();
	RiverfrontDistrict.DisplayName = FText::FromString("Riverfront District");
	RiverfrontDistrict.ParentRegionId = RiversideFringe.RegionId;

	RiverfrontDistrict.SiteIds.Add(AddSite(
		"Fishing Dock",
		RiverfrontDistrict.DistrictId,
		NAME_None,
		0.f,
		0.f,
		true,
		{
			MakeSiteResource(
				"Food",
				ESiteResourceType::Renewable,
				0.f,
				20.f,
				1.f,
				4.f,
				{ "FishAtSite" }
			)
		}
	));
	RiverfrontDistrict.SiteIds.Add(AddSite(
		"Flooded Underpass",
		RiverfrontDistrict.DistrictId,
		NAME_None,
		0.f,
		25.f,
		false,
		{
			MakeSiteResource(
				"Metal",
				ESiteResourceType::Finite,
				20.f,
				20.f,
				0.f,
				0.f,
				{ "SalvageMetal" }
			)
		}
	));
	RiverfrontDistrict.SiteIds.Add(AddSite("Riverside Clinic", RiverfrontDistrict.DistrictId, Human1Id, 100.f, 0.f, true, {}));

	SimulationState.Districts.Add(RiverfrontDistrict);
	RiversideFringe.DistrictIds.Add(RiverfrontDistrict.DistrictId);

	SimulationState.Regions.Add(RiversideFringe);

	RecalculateAllTerritoryControl();

	UE_LOG(LogTemp, Warning, TEXT("LivingWorldSim: Initialized Test World State."));
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Regions: %d | Districts: %d | Sites: %d"),
		SimulationState.Regions.Num(),
		SimulationState.Districts.Num(),
		SimulationState.Sites.Num()
	);
}

// Helper functions to find region/district/site by ID. In a real implementation, consider using maps or other data structures for more efficient lookups.
FRegionState* ULivingWorldSimSubsystem::GetRegionById(const FName& RegionId)
{
	return FTerritoryModel::FindRegion(SimulationState, RegionId);
}

FDistrictState* ULivingWorldSimSubsystem::GetDistrictById(const FName& DistrictId)
{
	return FTerritoryModel::FindDistrict(SimulationState, DistrictId);
}

FSiteState* ULivingWorldSimSubsystem::GetSiteById(const FName& SiteId)
{
	return FTerritoryModel::FindSite(SimulationState, SiteId);
}

FSiteState* ULivingWorldSimSubsystem::FindSite(const FName& SiteId)
{
	return FTerritoryModel::FindSite(SimulationState, SiteId);
}

const FSiteState* ULivingWorldSimSubsystem::FindSite(const FName& SiteId) const
{
	return FTerritoryModel::FindSite(SimulationState, SiteId);
}

void ULivingWorldSimSubsystem::RegenerateSiteResources()
{
	FTerritoryModel::RegenerateSiteResources(SimulationState);
}

FSiteResourceState* ULivingWorldSimSubsystem::FindSiteResource(
	const FName& SiteId,
	const FName& ResourceId
)
{
	return FTerritoryModel::FindSiteResource(SimulationState, SiteId, ResourceId);
}

const FSiteResourceState* ULivingWorldSimSubsystem::FindSiteResource(
	const FName& SiteId,
	const FName& ResourceId
) const
{
	return FTerritoryModel::FindSiteResource(SimulationState, SiteId, ResourceId);
}

bool ULivingWorldSimSubsystem::ModifySiteResource(
	const FName& SiteId,
	const FName& ResourceId,
	float DeltaAmount
)
{
	FSiteResourceState* Resource =
		FindSiteResource(SiteId, ResourceId);

	if (!Resource)
	{
		return false;
	}

	const float OldAmount = Resource->Amount;
	FTerritoryModel::ModifySiteResource(
		SimulationState,
		SiteId,
		ResourceId,
		DeltaAmount
	);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Site resource modified | Site: %s | Resource: %s | %.1f -> %.1f"),
		*SiteId.ToString(),
		*ResourceId.ToString(),
		OldAmount,
		Resource->Amount
	);

	return true;
}

bool ULivingWorldSimSubsystem::HarvestSiteResource(
	const FName& FactionId,
	const FName& SiteId,
	const FName& ResourceId,
	float Amount
)
{
	if (Amount <= 0.f)
	{
		return false;
	}

	if (!CanFactionUseSite(FactionId, SiteId))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Harvest failed | %s cannot access site %s"),
			*FactionId.ToString(),
			*SiteId.ToString()
		);

		return false;
	}

	FSiteResourceState* SiteResource =
		FindSiteResource(SiteId, ResourceId);

	if (!SiteResource)
	{
		return false;
	}

	const float HarvestAmount =
		FMath::Min(Amount, SiteResource->Amount);

	if (HarvestAmount <= 0.f)
	{
		return false;
	}

	ModifySiteResource(
		SiteId,
		ResourceId,
		-HarvestAmount
	);

	ModifyFactionResource(
		FactionId,
		ResourceId,
		HarvestAmount
	);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Harvested %.1f %s from %s for %s"),
		HarvestAmount,
		*ResourceId.ToString(),
		*SiteId.ToString(),
		*FactionId.ToString()
	);

	return true;
}

void ULivingWorldSimSubsystem::LogSiteResourceSummary() const
{
	if (!bLogWorldStateSummaries)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("----- Site Resource Summary -----"));

	for (const FSiteState& Site : SimulationState.Sites)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Site %s | Owner: %s | Threat: %.1f | Cleared: %s"),
			*Site.DisplayName.ToString(),
			*Site.OwningFactionId.ToString(),
			Site.ThreatLevel,
			Site.bIsCleared ? TEXT("true") : TEXT("false")
		);

		for (const FSiteResourceState& Resource : Site.LocalResources)
		{
			const FString ResourceTypeString = UEnum::GetValueAsString(Resource.ResourceType);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Resource | %s | %s | %.1f / %.1f | Renews %.1f every %.1f ticks"),
				*Resource.ResourceId.ToString(),
				*ResourceTypeString,
				Resource.Amount,
				Resource.MaxAmount,
				Resource.RenewalAmount,
				Resource.RenewalRateInTicks
			);

			for (const FName& ActionId : Resource.AvailableActionIds)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("        Available Action: %s"),
					*ActionId.ToString()
				);
			}
		}
	}
}

//Logic for determining if a site is claimable by a faction.
bool ULivingWorldSimSubsystem::IsSiteClaimable(const FSiteState& Site) const
{
	return FTerritoryModel::IsSiteClaimable(Site);
}

//Function to claim a site for a faction. Validates that the site exists and is claimable, then updates ownership and recalculates territory control.
bool ULivingWorldSimSubsystem::ClaimSiteForFaction(
	const FName& SiteId,
	const FName& FactionId
)
{
	if (SiteId == NAME_None || FactionId == NAME_None)
	{
		return false;
	}

	FSiteState* Site = GetSiteById(SiteId);

	if (!Site)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ClaimSiteForFaction failed: Site %s was not found."),
			*SiteId.ToString()
		);

		return false;
	}

	if (!IsSiteClaimable(*Site))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ClaimSiteForFaction failed: Site %s is not claimable."),
			*SiteId.ToString()
		);

		return false;
	}

	const FName PreviousOwner = Site->OwningFactionId;

	Site->OwningFactionId = FactionId;
	Site->ControlPercent = 100.f;

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Site %s claimed by %s. Previous owner: %s"),
		*Site->DisplayName.ToString(),
		*FactionId.ToString(),
		*PreviousOwner.ToString()
	);

	RecalculateAllTerritoryControl();

	return true;
}

bool ULivingWorldSimSubsystem::CanFactionUseSite(
	const FName& FactionId,
	const FName& SiteId
) const
{
	return FTerritoryModel::CanFactionUseSite(
		SimulationState,
		FactionId,
		SiteId
	);
}

//Recalculates district control based on the ownership of its sites. Also updates faction stakes and control status accordingly.
void ULivingWorldSimSubsystem::RecalculateDistrictControl(FDistrictState& District)
{
	const FTerritoryLayerControlRules Rules = TerritoryControlRules
		? TerritoryControlRules->DistrictRules
		: FTerritoryLayerControlRules();
	FTerritoryModel::RecalculateDistrictControl(
		SimulationState,
		District,
		Rules
	);
}

//Recalculates region control based on the ownership of its districts. Also updates faction stakes and control status accordingly.
void ULivingWorldSimSubsystem::RecalculateRegionControl(FRegionState& Region)
{
	const FTerritoryLayerControlRules Rules = TerritoryControlRules
		? TerritoryControlRules->RegionRules
		: FTerritoryLayerControlRules();
	FTerritoryModel::RecalculateRegionControl(
		SimulationState,
		Region,
		Rules
	);
}

// Recalculates control for all districts and regions. In a real implementation, consider more efficient ways to track and update control state when changes occur, rather than recalculating everything.
void ULivingWorldSimSubsystem::RecalculateAllTerritoryControl()
{
	for (FDistrictState& District : SimulationState.Districts)
	{
		RecalculateDistrictControl(District);
	}

	for (FRegionState& Region : SimulationState.Regions)
	{
		RecalculateRegionControl(Region);
	}

	if (!bLogWorldStateSummaries)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("Recalculated all territory control."));

	UE_LOG(LogTemp, Warning, TEXT("----- Territory Control Summary -----"));

	for (const FRegionState& Region : SimulationState.Regions)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Region %s | Owner: %s | Status: %s"),
			*Region.DisplayName.ToString(),
			*Region.OwningFactionId.ToString(),
			*UEnum::GetValueAsString(Region.ControlStatus)
		);

		for (const FFactionTerritoryStake& Stake : Region.FactionStakes)
		{
			const float Percent =
				Region.TotalSubsections > 0
				? (static_cast<float>(Stake.ControlledSubsections) / Region.TotalSubsections) * 100.f
				: 0.f;

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Stake | %s | %d / %d | %.1f%%"),
				*Stake.FactionId.ToString(),
				Stake.ControlledSubsections,
				Region.TotalSubsections,
				Percent
			);
		}
	}

	for (const FDistrictState& District : SimulationState.Districts)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("District %s | Owner: %s | Status: %s"),
			*District.DisplayName.ToString(),
			*District.OwningFactionId.ToString(),
			*UEnum::GetValueAsString(District.ControlStatus)
		);

		for (const FFactionTerritoryStake& Stake : District.FactionStakes)
		{
			const float Percent =
				District.TotalSubsections > 0
				? (static_cast<float>(Stake.ControlledSubsections) / District.TotalSubsections) * 100.f
				: 0.f;

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("    Stake | %s | %d / %d | %.1f%%"),
				*Stake.FactionId.ToString(),
				Stake.ControlledSubsections,
				District.TotalSubsections,
				Percent
			);
		}
	}

	LogSiteResourceSummary();
}

//Test function to claim the first unowned, cleared site for the first faction in the list. Useful for quick testing of claim logic and territory control recalculations.
void ULivingWorldSimSubsystem::TestClaimFirstUnownedClearedSite()
{
	FName HumanFactionId = NAME_None;

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		if (Faction.FactionId == "Human1")
		{
			HumanFactionId = Faction.FactionId;
			break;
		}
	}

	if (HumanFactionId == NAME_None)
	{
		UE_LOG(LogTemp, Warning, TEXT("Test claim failed: Human1 faction not found."));
		return;
	}

	for (FSiteState& Site : SimulationState.Sites)
	{
		if (IsSiteClaimable(Site))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Test claiming site %s for %s"),
				*Site.DisplayName.ToString(),
				*HumanFactionId.ToString()
			);

			ClaimSiteForFaction(Site.SiteId, HumanFactionId);

			//Temp testing

			//end temp testing

			return;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("Test claim failed: no claimable site found."));
}
