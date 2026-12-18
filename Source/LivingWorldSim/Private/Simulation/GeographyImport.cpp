#include "Simulation/GeographyModel.h"

#include "Data/WorldGeographyDefinition.h"

// Geography import and validation as plain functions over an explicit state.
// Extracted from Subsystem_Geography.cpp (Primary Asset migration Stage 4) so
// Scenario activation can stage geography into a temporary aggregate. Logic and
// log text are unchanged.

bool FGeographyModel::ImportGeography(
	const FWorldGeographyData& GeographyData,
	FLivingWorldSimulationState& TargetState
)
{
	// Geography data must always identify the world it describes.
	// This ID becomes the runtime FWorldState::WorldId.
	if (GeographyData.WorldId.IsNone())
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("LoadGeographyData failed: GeographyData.WorldId is None.")
		);

		return false;
	}

	// Build into temporary state first.
	//
	// This keeps the existing runtime world intact if the incoming geography
	// asset is invalid partway through import.
	FWorldState NewWorldState;
	TArray<FRegionState> NewRegions;
	TArray<FDistrictState> NewDistricts;
	TArray<FSiteState> NewSites;
	TArray<FSiteConnectionState> NewSiteConnections;

	NewWorldState.WorldId = GeographyData.WorldId;
	NewWorldState.DisplayName = GeographyData.DisplayName;

	// These sets track IDs that have already been imported from this geography
	// payload. They are only loader-validation helpers.
	//
	// They are not fog-of-war, faction knowledge, scouting, visibility, or
	// player-discovery state.
	TSet<FName> ImportedRegionIds;
	TSet<FName> ImportedDistrictIds;
	TSet<FName> ImportedSiteIds;

	// Convert the authored nested structure:
	//
	// FWorldGeographyData
	//   Regions
	//     Districts
	//       Sites
	//
	// into the subsystem's flattened runtime arrays:
	//
	// FWorldState
	// TArray<FRegionState>
	// TArray<FDistrictState>
	// TArray<FSiteState>
	//
	// Parent/child relationships are preserved through ID arrays.
	for (const FRegionDefinition& RegionDef : GeographyData.Regions)
	{
		if (RegionDef.RegionId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: encountered Region with None RegionId in World '%s'."),
				*GeographyData.WorldId.ToString()
			);

			return false;
		}

		if (ImportedRegionIds.Contains(RegionDef.RegionId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: duplicate RegionId '%s' in World '%s'."),
				*RegionDef.RegionId.ToString(),
				*GeographyData.WorldId.ToString()
			);

			return false;
		}

		ImportedRegionIds.Add(RegionDef.RegionId);

		FRegionState RegionState;
		RegionState.RegionId = RegionDef.RegionId;
		RegionState.DisplayName = RegionDef.DisplayName;
		RegionState.ParentWorldId = GeographyData.WorldId;

		// Runtime territory defaults.
		//
		// Geography data says where the region exists. It does not decide
		// ownership, control, exploration, or conflict state.
		RegionState.OwningFactionId = NAME_None;
		RegionState.ControlStatus = ETerritoryControlStatus::Unowned;

		for (const FDistrictDefinition& DistrictDef : RegionDef.Districts)
		{
			if (DistrictDef.DistrictId.IsNone())
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("LoadGeographyData failed: encountered District with None DistrictId in Region '%s'."),
					*RegionDef.RegionId.ToString()
				);

				return false;
			}

			if (ImportedDistrictIds.Contains(DistrictDef.DistrictId))
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("LoadGeographyData failed: duplicate DistrictId '%s' in World '%s'."),
					*DistrictDef.DistrictId.ToString(),
					*GeographyData.WorldId.ToString()
				);

				return false;
			}

			ImportedDistrictIds.Add(DistrictDef.DistrictId);

			FDistrictState DistrictState;
			DistrictState.DistrictId = DistrictDef.DistrictId;
			DistrictState.DisplayName = DistrictDef.DisplayName;
			DistrictState.ParentRegionId = RegionDef.RegionId;

			// Runtime territory defaults.
			DistrictState.OwningFactionId = NAME_None;
			DistrictState.ControlStatus = ETerritoryControlStatus::Unowned;

			for (const FSiteDefinition& SiteDef : DistrictDef.Sites)
			{
				if (SiteDef.SiteId.IsNone())
				{
					UE_LOG(
						LogTemp,
						Error,
						TEXT("LoadGeographyData failed: encountered Site with None SiteId in District '%s'."),
						*DistrictDef.DistrictId.ToString()
					);

					return false;
				}

				if (ImportedSiteIds.Contains(SiteDef.SiteId))
				{
					UE_LOG(
						LogTemp,
						Error,
						TEXT("LoadGeographyData failed: duplicate SiteId '%s' in World '%s'."),
						*SiteDef.SiteId.ToString(),
						*GeographyData.WorldId.ToString()
					);

					return false;
				}

				ImportedSiteIds.Add(SiteDef.SiteId);

				FSiteState SiteState;
				SiteState.SiteId = SiteDef.SiteId;
				SiteState.DisplayName = SiteDef.DisplayName;
				SiteState.ParentDistrictId = DistrictDef.DistrictId;
				SiteState.GraphPosition = SiteDef.GraphPosition;

				// Runtime site defaults.
				//
				// Ownership and control will later come from scenario setup,
				// expansion, conquest, exploration, or save-game loading.
				SiteState.OwningFactionId = NAME_None;
				SiteState.ControlPercent = 0.0f;
				SiteState.ThreatLevel = 0.0f;
				SiteState.bIsCleared = true;

				NewSites.Add(SiteState);

				// Maintain the district -> sites hierarchy link.
				DistrictState.SiteIds.Add(SiteDef.SiteId);
			}

			// Existing territory-control code uses TotalSubsections as the
			// number of child units under this territory object.
			DistrictState.TotalSubsections = DistrictState.SiteIds.Num();

			NewDistricts.Add(DistrictState);

			// Maintain the region -> districts hierarchy link.
			RegionState.DistrictIds.Add(DistrictDef.DistrictId);
		}

		// Existing territory-control code uses TotalSubsections as the number
		// of child units under this territory object.
		RegionState.TotalSubsections = RegionState.DistrictIds.Num();

		NewRegions.Add(RegionState);

		// Maintain the world -> regions hierarchy link.
		NewWorldState.RegionIds.Add(RegionDef.RegionId);
	}

	// Helper keys for detecting duplicate edges.
	//
	// Directed key:
	//   A->B is different from B->A.
	//
	// Undirected key:
	//   A<->B is treated as the same edge as B<->A.
	auto MakeDirectedConnectionKey = [](const FName& FromSiteId, const FName& ToSiteId) -> FString
		{
			return FString::Printf(
				TEXT("%s->%s"),
				*FromSiteId.ToString(),
				*ToSiteId.ToString()
			);
		};

	auto MakeUndirectedConnectionKey = [](const FName& FirstSiteId, const FName& SecondSiteId) -> FString
		{
			const FString First = FirstSiteId.ToString();
			const FString Second = SecondSiteId.ToString();

			if (First <= Second)
			{
				return FString::Printf(TEXT("%s<->%s"), *First, *Second);
			}

			return FString::Printf(TEXT("%s<->%s"), *Second, *First);
		};

	// These sets track imported graph edges during this loader pass.
	// They prevent duplicate or contradictory connection definitions.
	TSet<FString> ImportedDirectedConnectionKeys;
	TSet<FString> ImportedUndirectedConnectionKeys;

	for (const FSiteConnectionDefinition& ConnectionDef : GeographyData.SiteConnections)
	{
		if (ConnectionDef.FromSiteId.IsNone() || ConnectionDef.ToSiteId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: encountered connection with None endpoint. From='%s', To='%s'."),
				*ConnectionDef.FromSiteId.ToString(),
				*ConnectionDef.ToSiteId.ToString()
			);

			return false;
		}

		if (ConnectionDef.FromSiteId == ConnectionDef.ToSiteId)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: site connection links site '%s' to itself."),
				*ConnectionDef.FromSiteId.ToString()
			);

			return false;
		}

		// Every connection endpoint must reference a site that was imported
		// from the region/district/site hierarchy above.
		if (!ImportedSiteIds.Contains(ConnectionDef.FromSiteId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: connection FromSiteId '%s' does not exist."),
				*ConnectionDef.FromSiteId.ToString()
			);

			return false;
		}

		if (!ImportedSiteIds.Contains(ConnectionDef.ToSiteId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: connection ToSiteId '%s' does not exist."),
				*ConnectionDef.ToSiteId.ToString()
			);

			return false;
		}

		if (ConnectionDef.TravelCost <= 0.0f)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: connection '%s' -> '%s' has nonpositive TravelCost %.3f."),
				*ConnectionDef.FromSiteId.ToString(),
				*ConnectionDef.ToSiteId.ToString(),
				ConnectionDef.TravelCost
			);

			return false;
		}

		const FString DirectedKey = MakeDirectedConnectionKey(
			ConnectionDef.FromSiteId,
			ConnectionDef.ToSiteId
		);

		const FString ReverseDirectedKey = MakeDirectedConnectionKey(
			ConnectionDef.ToSiteId,
			ConnectionDef.FromSiteId
		);

		const FString UndirectedKey = MakeUndirectedConnectionKey(
			ConnectionDef.FromSiteId,
			ConnectionDef.ToSiteId
		);

		// Exact same directed edge was already imported.
		if (ImportedDirectedConnectionKeys.Contains(DirectedKey))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: duplicate directed connection '%s'."),
				*DirectedKey
			);

			return false;
		}

		if (ConnectionDef.bBidirectional)
		{
			// A bidirectional edge conflicts with:
			//
			// 1. Any previous bidirectional edge between the same two sites.
			// 2. Any previous directed edge in the reverse direction.
			//
			// This prevents ambiguous graph definitions like:
			//   A <-> B
			//   B <-> A
			// or:
			//   B -> A
			//   A <-> B
			if (
				ImportedUndirectedConnectionKeys.Contains(UndirectedKey)
				|| ImportedDirectedConnectionKeys.Contains(ReverseDirectedKey)
				)
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("LoadGeographyData failed: duplicate or conflicting bidirectional connection '%s'."),
					*UndirectedKey
				);

				return false;
			}

			ImportedUndirectedConnectionKeys.Add(UndirectedKey);
		}
		else if (ImportedUndirectedConnectionKeys.Contains(UndirectedKey))
		{
			// A directed edge conflicts with a previous bidirectional edge
			// between the same two sites.
			//
			// Example:
			//   A <-> B
			//   A -> B
			UE_LOG(
				LogTemp,
				Error,
				TEXT("LoadGeographyData failed: directed connection '%s' conflicts with existing bidirectional connection '%s'."),
				*DirectedKey,
				*UndirectedKey
			);

			return false;
		}

		ImportedDirectedConnectionKeys.Add(DirectedKey);

		FSiteConnectionState ConnectionState;
		ConnectionState.FromSiteId = ConnectionDef.FromSiteId;
		ConnectionState.ToSiteId = ConnectionDef.ToSiteId;
		ConnectionState.ConnectionType = ConnectionDef.ConnectionType;
		ConnectionState.TravelCost = ConnectionDef.TravelCost;
		ConnectionState.bBidirectional = ConnectionDef.bBidirectional;

		// Runtime-only state. Authored geography defines that the connection
		// exists; runtime simulation can later disable it because of collapse,
		// blockade, faction control, weather, etc.
		ConnectionState.bEnabled = true;

		NewSiteConnections.Add(ConnectionState);
	}

	// Commit only after successful validation/import.
    //
    // This is the point where the currently active runtime geography is
    // replaced by the newly imported geography.
	TargetState.WorldState = NewWorldState;
	TargetState.Regions = NewRegions;
	TargetState.Districts = NewDistricts;
	TargetState.Sites = NewSites;
	TargetState.SiteConnections = NewSiteConnections;

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Loaded geography: WorldId='%s', Regions=%d, Districts=%d, Sites=%d, Connections=%d."),
		*TargetState.WorldState.WorldId.ToString(),
		TargetState.Regions.Num(),
		TargetState.Districts.Num(),
		TargetState.Sites.Num(),
		TargetState.SiteConnections.Num()
	);

	return true;
}

bool FGeographyModel::ValidateGeographyState(const FLivingWorldSimulationState& State)
{
	bool bIsValid = true;

	UE_LOG(
		LogTemp,
		Log,
		TEXT("========== Validating Living World Geography ==========")
	);

	// ---------------------------------------------------------------------
	// World validation
	// ---------------------------------------------------------------------

	if (State.WorldState.WorldId.IsNone())
	{
		UE_LOG(LogTemp, Error, TEXT("Geography validation failed: WorldState.WorldId is None."));
		bIsValid = false;
	}

	if (State.WorldState.RegionIds.Num() != State.Regions.Num())
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Geography validation failed: WorldState.RegionIds.Num()=%d but Regions.Num()=%d."),
			State.WorldState.RegionIds.Num(),
			State.Regions.Num()
		);

		bIsValid = false;
	}

	// ---------------------------------------------------------------------
	// Build lookup sets for uniqueness checks and cross-reference validation.
	// ---------------------------------------------------------------------

	TSet<FName> RuntimeRegionIds;
	TSet<FName> RuntimeDistrictIds;
	TSet<FName> RuntimeSiteIds;

	for (const FRegionState& Region : State.Regions)
	{
		if (Region.RegionId.IsNone())
		{
			UE_LOG(LogTemp, Error, TEXT("Geography validation failed: found Region with None RegionId."));
			bIsValid = false;
			continue;
		}

		if (RuntimeRegionIds.Contains(Region.RegionId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: duplicate runtime RegionId '%s'."),
				*Region.RegionId.ToString()
			);

			bIsValid = false;
		}

		RuntimeRegionIds.Add(Region.RegionId);
	}

	for (const FDistrictState& District : State.Districts)
	{
		if (District.DistrictId.IsNone())
		{
			UE_LOG(LogTemp, Error, TEXT("Geography validation failed: found District with None DistrictId."));
			bIsValid = false;
			continue;
		}

		if (RuntimeDistrictIds.Contains(District.DistrictId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: duplicate runtime DistrictId '%s'."),
				*District.DistrictId.ToString()
			);

			bIsValid = false;
		}

		RuntimeDistrictIds.Add(District.DistrictId);
	}

	for (const FSiteState& Site : State.Sites)
	{
		if (Site.SiteId.IsNone())
		{
			UE_LOG(LogTemp, Error, TEXT("Geography validation failed: found Site with None SiteId."));
			bIsValid = false;
			continue;
		}

		if (RuntimeSiteIds.Contains(Site.SiteId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: duplicate runtime SiteId '%s'."),
				*Site.SiteId.ToString()
			);

			bIsValid = false;
		}

		RuntimeSiteIds.Add(Site.SiteId);
	}

	// ---------------------------------------------------------------------
	// World -> Region hierarchy validation
	// ---------------------------------------------------------------------

	for (const FName& RegionId : State.WorldState.RegionIds)
	{
		if (RegionId.IsNone())
		{
			UE_LOG(LogTemp, Error, TEXT("Geography validation failed: WorldState.RegionIds contains None."));
			bIsValid = false;
			continue;
		}

		if (!RuntimeRegionIds.Contains(RegionId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: WorldState references missing RegionId '%s'."),
				*RegionId.ToString()
			);

			bIsValid = false;
		}
	}

	for (const FRegionState& Region : State.Regions)
	{
		if (Region.ParentWorldId != State.WorldState.WorldId)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: Region '%s' has ParentWorldId '%s', expected '%s'."),
				*Region.RegionId.ToString(),
				*Region.ParentWorldId.ToString(),
				*State.WorldState.WorldId.ToString()
			);

			bIsValid = false;
		}
	}

	// ---------------------------------------------------------------------
	// Region -> District hierarchy validation
	// ---------------------------------------------------------------------

	for (const FRegionState& Region : State.Regions)
	{
		if (Region.TotalSubsections != Region.DistrictIds.Num())
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Geography validation warning: Region '%s' TotalSubsections=%d but DistrictIds.Num()=%d."),
				*Region.RegionId.ToString(),
				Region.TotalSubsections,
				Region.DistrictIds.Num()
			);
		}

		for (const FName& DistrictId : Region.DistrictIds)
		{
			if (DistrictId.IsNone())
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("Geography validation failed: Region '%s' contains None DistrictId."),
					*Region.RegionId.ToString()
				);

				bIsValid = false;
				continue;
			}

			if (!RuntimeDistrictIds.Contains(DistrictId))
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("Geography validation failed: Region '%s' references missing DistrictId '%s'."),
					*Region.RegionId.ToString(),
					*DistrictId.ToString()
				);

				bIsValid = false;
			}
		}
	}

	for (const FDistrictState& District : State.Districts)
	{
		if (!RuntimeRegionIds.Contains(District.ParentRegionId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: District '%s' has missing ParentRegionId '%s'."),
				*District.DistrictId.ToString(),
				*District.ParentRegionId.ToString()
			);

			bIsValid = false;
		}
	}

	// ---------------------------------------------------------------------
	// District -> Site hierarchy validation
	// ---------------------------------------------------------------------

	for (const FDistrictState& District : State.Districts)
	{
		if (District.TotalSubsections != District.SiteIds.Num())
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Geography validation warning: District '%s' TotalSubsections=%d but SiteIds.Num()=%d."),
				*District.DistrictId.ToString(),
				District.TotalSubsections,
				District.SiteIds.Num()
			);
		}

		for (const FName& SiteId : District.SiteIds)
		{
			if (SiteId.IsNone())
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("Geography validation failed: District '%s' contains None SiteId."),
					*District.DistrictId.ToString()
				);

				bIsValid = false;
				continue;
			}

			if (!RuntimeSiteIds.Contains(SiteId))
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("Geography validation failed: District '%s' references missing SiteId '%s'."),
					*District.DistrictId.ToString(),
					*SiteId.ToString()
				);

				bIsValid = false;
			}
		}
	}

	for (const FSiteState& Site : State.Sites)
	{
		if (!RuntimeDistrictIds.Contains(Site.ParentDistrictId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: Site '%s' has missing ParentDistrictId '%s'."),
				*Site.SiteId.ToString(),
				*Site.ParentDistrictId.ToString()
			);

			bIsValid = false;
		}
	}

	// ---------------------------------------------------------------------
	// Connection validation
	// ---------------------------------------------------------------------

	TSet<FString> RuntimeDirectedConnectionKeys;
	TSet<FString> RuntimeUndirectedConnectionKeys;

	auto MakeDirectedConnectionKey = [](const FName& FromSiteId, const FName& ToSiteId) -> FString
		{
			return FString::Printf(
				TEXT("%s->%s"),
				*FromSiteId.ToString(),
				*ToSiteId.ToString()
			);
		};

	auto MakeUndirectedConnectionKey = [](const FName& FirstSiteId, const FName& SecondSiteId) -> FString
		{
			const FString First = FirstSiteId.ToString();
			const FString Second = SecondSiteId.ToString();

			if (First <= Second)
			{
				return FString::Printf(TEXT("%s<->%s"), *First, *Second);
			}

			return FString::Printf(TEXT("%s<->%s"), *Second, *First);
		};

	for (const FSiteConnectionState& Connection : State.SiteConnections)
	{
		if (Connection.FromSiteId.IsNone() || Connection.ToSiteId.IsNone())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: connection has None endpoint. From='%s', To='%s'."),
				*Connection.FromSiteId.ToString(),
				*Connection.ToSiteId.ToString()
			);

			bIsValid = false;
			continue;
		}

		if (Connection.FromSiteId == Connection.ToSiteId)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: connection links Site '%s' to itself."),
				*Connection.FromSiteId.ToString()
			);

			bIsValid = false;
		}

		if (!RuntimeSiteIds.Contains(Connection.FromSiteId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: connection FromSiteId '%s' does not exist."),
				*Connection.FromSiteId.ToString()
			);

			bIsValid = false;
		}

		if (!RuntimeSiteIds.Contains(Connection.ToSiteId))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: connection ToSiteId '%s' does not exist."),
				*Connection.ToSiteId.ToString()
			);

			bIsValid = false;
		}

		if (Connection.TravelCost <= 0.0f)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: connection '%s' -> '%s' has nonpositive TravelCost %.3f."),
				*Connection.FromSiteId.ToString(),
				*Connection.ToSiteId.ToString(),
				Connection.TravelCost
			);

			bIsValid = false;
		}

		const FString DirectedKey = MakeDirectedConnectionKey(Connection.FromSiteId, Connection.ToSiteId);
		const FString ReverseDirectedKey = MakeDirectedConnectionKey(Connection.ToSiteId, Connection.FromSiteId);
		const FString UndirectedKey = MakeUndirectedConnectionKey(Connection.FromSiteId, Connection.ToSiteId);

		if (RuntimeDirectedConnectionKeys.Contains(DirectedKey))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: duplicate directed connection '%s'."),
				*DirectedKey
			);

			bIsValid = false;
		}

		if (Connection.bBidirectional)
		{
			if (
				RuntimeUndirectedConnectionKeys.Contains(UndirectedKey)
				|| RuntimeDirectedConnectionKeys.Contains(ReverseDirectedKey)
				)
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("Geography validation failed: duplicate/conflicting bidirectional connection '%s'."),
					*UndirectedKey
				);

				bIsValid = false;
			}

			RuntimeUndirectedConnectionKeys.Add(UndirectedKey);
		}
		else if (RuntimeUndirectedConnectionKeys.Contains(UndirectedKey))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: directed connection '%s' conflicts with existing bidirectional connection '%s'."),
				*DirectedKey,
				*UndirectedKey
			);

			bIsValid = false;
		}

		RuntimeDirectedConnectionKeys.Add(DirectedKey);
	}

	// ---------------------------------------------------------------------
	// Connectivity validation
	// ---------------------------------------------------------------------
	//
	// For now, the base map should be fully connected when following enabled
	// connections. This prevents isolated site islands unless we intentionally
	// support them later.

	if (State.Sites.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("Geography validation failed: there are no Sites."));
		bIsValid = false;
	}
	else
	{
		TSet<FName> ReachableSiteIds;
		TArray<FName> SearchQueue;

		const FName StartSiteId = State.Sites[0].SiteId;

		ReachableSiteIds.Add(StartSiteId);
		SearchQueue.Add(StartSiteId);

		int32 QueueIndex = 0;

		while (QueueIndex < SearchQueue.Num())
		{
			const FName CurrentSiteId = SearchQueue[QueueIndex];
			QueueIndex++;

			for (const FName& AdjacentSiteId : GetAdjacentSiteIds(State, CurrentSiteId))
			{
				if (ReachableSiteIds.Contains(AdjacentSiteId))
				{
					continue;
				}

				ReachableSiteIds.Add(AdjacentSiteId);
				SearchQueue.Add(AdjacentSiteId);
			}
		}

		if (ReachableSiteIds.Num() != RuntimeSiteIds.Num())
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Geography validation failed: graph is disconnected. ReachableSites=%d, TotalSites=%d."),
				ReachableSiteIds.Num(),
				RuntimeSiteIds.Num()
			);

			for (const FSiteState& Site : State.Sites)
			{
				if (!ReachableSiteIds.Contains(Site.SiteId))
				{
					UE_LOG(
						LogTemp,
						Error,
						TEXT("  Unreachable Site: '%s'"),
						*Site.SiteId.ToString()
					);
				}
			}

			bIsValid = false;
		}
	}

	if (bIsValid)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("Geography validation complete. Result=Valid | Regions=%d | Districts=%d | Sites=%d | Connections=%d"),
			State.Regions.Num(),
			State.Districts.Num(),
			State.Sites.Num(),
			State.SiteConnections.Num()
		);
	}
	else
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Geography validation complete. Result=Invalid | Regions=%d | Districts=%d | Sites=%d | Connections=%d"),
			State.Regions.Num(),
			State.Districts.Num(),
			State.Sites.Num(),
			State.SiteConnections.Num()
		);
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("======================================================")
	);

	return bIsValid;
}
