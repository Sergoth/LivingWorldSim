#include "Simulation/GeographyModel.h"

TArray<FName> FGeographyModel::GetAdjacentSiteIds(
	const FLivingWorldSimulationState& State,
	FName SiteId
)
{
	TSet<FName> Unique;
	if (SiteId.IsNone())
	{
		return {};
	}

	for (const FSiteConnectionState& Connection : State.SiteConnections)
	{
		if (!Connection.bEnabled)
		{
			continue;
		}
		if (Connection.FromSiteId == SiteId)
		{
			Unique.Add(Connection.ToSiteId);
		}
		else if (Connection.bBidirectional && Connection.ToSiteId == SiteId)
		{
			Unique.Add(Connection.FromSiteId);
		}
	}

	return Unique.Array();
}

bool FGeographyModel::AreSitesAdjacent(
	const FLivingWorldSimulationState& State,
	FName FirstSiteId,
	FName SecondSiteId
)
{
	return !FirstSiteId.IsNone() &&
		!SecondSiteId.IsNone() &&
		FirstSiteId != SecondSiteId &&
		GetAdjacentSiteIds(State, FirstSiteId).Contains(SecondSiteId);
}

int32 FGeographyModel::GetSiteHopDistance(
	const FLivingWorldSimulationState& State,
	FName StartSiteId,
	FName GoalSiteId
)
{
	if (StartSiteId.IsNone() || GoalSiteId.IsNone())
	{
		return INDEX_NONE;
	}
	if (StartSiteId == GoalSiteId)
	{
		return 0;
	}

	auto Exists = [&State](FName SiteId)
	{
		return State.Sites.ContainsByPredicate(
			[SiteId](const FSiteState& Site) { return Site.SiteId == SiteId; }
		);
	};
	if (!Exists(StartSiteId) || !Exists(GoalSiteId))
	{
		return INDEX_NONE;
	}

	TArray<FName> Queue = { StartSiteId };
	TMap<FName, int32> Distances;
	Distances.Add(StartSiteId, 0);

	for (int32 QueueIndex = 0; QueueIndex < Queue.Num(); ++QueueIndex)
	{
		const FName Current = Queue[QueueIndex];
		const int32 CurrentDistance = Distances[Current];
		for (FName Adjacent : GetAdjacentSiteIds(State, Current))
		{
			if (Distances.Contains(Adjacent))
			{
				continue;
			}
			const int32 Distance = CurrentDistance + 1;
			if (Adjacent == GoalSiteId)
			{
				return Distance;
			}
			Distances.Add(Adjacent, Distance);
			Queue.Add(Adjacent);
		}
	}
	return INDEX_NONE;
}

bool FGeographyModel::FindShortestSitePath(
	const FLivingWorldSimulationState& State,
	FName StartSiteId,
	FName GoalSiteId,
	TArray<FName>& OutPath,
	float& OutTotalCost
)
{
	OutPath.Reset();
	OutTotalCost = 0.f;
	if (StartSiteId.IsNone() || GoalSiteId.IsNone())
	{
		return false;
	}

	TSet<FName> ExistingSites;
	for (const FSiteState& Site : State.Sites)
	{
		if (!Site.SiteId.IsNone())
		{
			ExistingSites.Add(Site.SiteId);
		}
	}
	if (!ExistingSites.Contains(StartSiteId) ||
		!ExistingSites.Contains(GoalSiteId))
	{
		return false;
	}
	if (StartSiteId == GoalSiteId)
	{
		OutPath.Add(StartSiteId);
		return true;
	}

	TMap<FName, float> Distances;
	TMap<FName, FName> Previous;
	TSet<FName> Visited;
	Distances.Add(StartSiteId, 0.f);

	while (true)
	{
		FName Current = NAME_None;
		float BestDistance = TNumericLimits<float>::Max();
		for (const TPair<FName, float>& Pair : Distances)
		{
			if (!Visited.Contains(Pair.Key) && Pair.Value < BestDistance)
			{
				Current = Pair.Key;
				BestDistance = Pair.Value;
			}
		}
		if (Current.IsNone())
		{
			return false;
		}
		if (Current == GoalSiteId)
		{
			break;
		}
		Visited.Add(Current);

		for (const FSiteConnectionState& Connection : State.SiteConnections)
		{
			if (!Connection.bEnabled)
			{
				continue;
			}

			FName Adjacent = NAME_None;
			if (Connection.FromSiteId == Current)
			{
				Adjacent = Connection.ToSiteId;
			}
			else if (Connection.bBidirectional && Connection.ToSiteId == Current)
			{
				Adjacent = Connection.FromSiteId;
			}
			if (Adjacent.IsNone() || Visited.Contains(Adjacent) ||
				!ExistingSites.Contains(Adjacent))
			{
				continue;
			}

			const float Candidate = BestDistance + Connection.TravelCost;
			const float* Existing = Distances.Find(Adjacent);
			if (!Existing || Candidate < *Existing)
			{
				Distances.Add(Adjacent, Candidate);
				Previous.Add(Adjacent, Current);
			}
		}
	}

	OutTotalCost = Distances[GoalSiteId];
	for (FName SiteId = GoalSiteId; !SiteId.IsNone();)
	{
		OutPath.Insert(SiteId, 0);
		if (SiteId == StartSiteId)
		{
			break;
		}
		const FName* Prior = Previous.Find(SiteId);
		if (!Prior)
		{
			OutPath.Reset();
			OutTotalCost = 0.f;
			return false;
		}
		SiteId = *Prior;
	}
	return !OutPath.IsEmpty() && OutPath[0] == StartSiteId;
}
