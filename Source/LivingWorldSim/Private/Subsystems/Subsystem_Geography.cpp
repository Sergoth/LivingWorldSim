#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/GeographyModel.h"

//Gets the current world state of the simulation
FWorldState ULivingWorldSimSubsystem::GetSimulationWorldState() const
{
	return SimulationState.WorldState;
}

//Gets the current regions of the simulation world
TArray<FRegionState> ULivingWorldSimSubsystem::GetWorldRegions() const
{
	return SimulationState.Regions;
}

//Gets the current districts of the simulation world
TArray<FDistrictState> ULivingWorldSimSubsystem::GetWorldDistricts() const
{
	return SimulationState.Districts;
}

//Gets the current sites of the simulation world
TArray<FSiteState> ULivingWorldSimSubsystem::GetWorldSites() const
{
	return SimulationState.Sites;
}

//Gets the current site connections of the simulation world
TArray<FSiteConnectionState> ULivingWorldSimSubsystem::GetSiteConnections() const
{
	return SimulationState.SiteConnections;
}

// Loads geography data into the simulation world state
bool ULivingWorldSimSubsystem::LoadGeographyData(const FWorldGeographyData& GeographyData)
{
	// The import builds into temporaries and commits into SimulationState only
	// after the authored payload converts cleanly. As before, the full runtime
	// validation pass runs after that commit.
	if (!FGeographyModel::ImportGeography(GeographyData, SimulationState))
	{
		return false;
	}

	const bool bLoadedGeographyIsValid = ValidateWorldGeography();

	if (!bLoadedGeographyIsValid)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("LoadGeographyData completed import, but the resulting runtime geography failed validation.")
		);
	}

	return bLoadedGeographyIsValid;
}

// Loads a geography definition asset into the simulation world state
bool ULivingWorldSimSubsystem::LoadGeographyDefinition(const UWorldGeographyDefinition* GeographyDefinition)
{
	if (!IsValid(GeographyDefinition))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("LoadGeographyDefinition failed: GeographyDefinition is invalid.")
		);

		return false;
	}

	return LoadGeographyData(GeographyDefinition->Geography);
}

// Gets the IDs of all sites that are adjacent to the given site in the graph.
TArray<FName> ULivingWorldSimSubsystem::GetAdjacentSiteIds(FName SiteId) const
{
	return FGeographyModel::GetAdjacentSiteIds(SimulationState, SiteId);
}

// Determines whether two sites are adjacent in the graph.
bool ULivingWorldSimSubsystem::AreSitesAdjacent(
	FName FirstSiteId,
	FName SecondSiteId
) const
{
	return FGeographyModel::AreSitesAdjacent(
		SimulationState,
		FirstSiteId,
		SecondSiteId
	);
}

// Determines the minimum number of hops between two sites in the graph. Useful for figuring things like border pressure, trade routes, threat propagation, 
// and other gameplay systems that care about distance in terms of graph edges rather than physical distance or travel cost.
int32 ULivingWorldSimSubsystem::GetSiteHopDistance(
	FName StartSiteId,
	FName GoalSiteId
) const
{
	return FGeographyModel::GetSiteHopDistance(
		SimulationState,
		StartSiteId,
		GoalSiteId
	);
}

// Determines the shortest path between two sites in the graph, using TravelCost from FSiteConnectionState. Returns the path and total cost if a route exists.
bool ULivingWorldSimSubsystem::FindShortestSitePath(
	FName StartSiteId,
	FName GoalSiteId,
	TArray<FName>& OutPath,
	float& OutTotalCost
) const
{
	return FGeographyModel::FindShortestSitePath(
		SimulationState,
		StartSiteId,
		GoalSiteId,
		OutPath,
		OutTotalCost
	);
}


// Logs a summary of the current world geography state to the console. Useful for debugging and verifying that the geography data has been loaded correctly.
void ULivingWorldSimSubsystem::LogSiteGraphSummary() const
{
	UE_LOG(
		LogTemp,
		Log,
		TEXT("========== Living World Geography Summary ==========")
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("WorldId: '%s'"),
		*SimulationState.WorldState.WorldId.ToString()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("World DisplayName: '%s'"),
		*SimulationState.WorldState.DisplayName.ToString()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Regions: %d | Districts: %d | Sites: %d | Connections: %d"),
		SimulationState.Regions.Num(),
		SimulationState.Districts.Num(),
		SimulationState.Sites.Num(),
		SimulationState.SiteConnections.Num()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("World RegionIds: %d"),
		SimulationState.WorldState.RegionIds.Num()
	);

	for (const FRegionState& Region : SimulationState.Regions)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("Region '%s' | DisplayName='%s' | ParentWorld='%s' | Districts=%d"),
			*Region.RegionId.ToString(),
			*Region.DisplayName.ToString(),
			*Region.ParentWorldId.ToString(),
			Region.DistrictIds.Num()
		);

		for (const FName& DistrictId : Region.DistrictIds)
		{
			const FDistrictState* MatchingDistrict = SimulationState.Districts.FindByPredicate(
				[&DistrictId](const FDistrictState& District)
				{
					return District.DistrictId == DistrictId;
				}
			);

			if (MatchingDistrict == nullptr)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("  Missing District referenced by Region '%s': '%s'"),
					*Region.RegionId.ToString(),
					*DistrictId.ToString()
				);

				continue;
			}

			UE_LOG(
				LogTemp,
				Log,
				TEXT("  District '%s' | DisplayName='%s' | Sites=%d"),
				*MatchingDistrict->DistrictId.ToString(),
				*MatchingDistrict->DisplayName.ToString(),
				MatchingDistrict->SiteIds.Num()
			);
		}
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Connections:")
	);

	for (const FSiteConnectionState& Connection : SimulationState.SiteConnections)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("  %s %s %s | Type=%d | Cost=%.2f | Enabled=%s"),
			*Connection.FromSiteId.ToString(),
			Connection.bBidirectional ? TEXT("<->") : TEXT("->"),
			*Connection.ToSiteId.ToString(),
			static_cast<int32>(Connection.ConnectionType),
			Connection.TravelCost,
			Connection.bEnabled ? TEXT("true") : TEXT("false")
		);
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("====================================================")
	);
}

// Validates the current world geography state for consistency and correctness. Returns true if valid, false otherwise.
bool ULivingWorldSimSubsystem::ValidateWorldGeography() const
{
	return FGeographyModel::ValidateGeographyState(SimulationState);
}

// Logs the shortest path between two sites in the graph, including total cost and hop distance. Useful for debugging and verifying pathfinding behavior.
void ULivingWorldSimSubsystem::LogShortestSitePath(
	FName StartSiteId,
	FName GoalSiteId
) const
{
	TArray<FName> Path;
	float TotalCost = 0.0f;

	const bool bFoundPath = FindShortestSitePath(
		StartSiteId,
		GoalSiteId,
		Path,
		TotalCost
	);

	if (!bFoundPath)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("No shortest site path found from '%s' to '%s'."),
			*StartSiteId.ToString(),
			*GoalSiteId.ToString()
		);

		return;
	}

	const int32 HopDistance = GetSiteHopDistance(StartSiteId, GoalSiteId);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("========== Shortest Site Path ==========")
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("From: '%s'"),
		*StartSiteId.ToString()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("To: '%s'"),
		*GoalSiteId.ToString()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("TotalCost: %.2f | HopDistance: %d | PathLength: %d"),
		TotalCost,
		HopDistance,
		Path.Num()
	);

	for (int32 PathIndex = 0; PathIndex < Path.Num(); ++PathIndex)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("  [%d] %s"),
			PathIndex,
			*Path[PathIndex].ToString()
		);
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("========================================")
	);
}
