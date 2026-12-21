#include "Simulation/KnowledgeObservation.h"

#include "Data/ScenarioDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/UnitModel.h"

namespace LivingWorldObservation
{
	/** Being there supplies this much per fact and day, however many units look. */
	constexpr int32 PassiveEffortPerDay = 1;

	struct FFrozenSite
	{
		FName OwnerId = NAME_None;

		/** Ways out that can be used today, one per destination, sorted by ID. */
		TArray<FKnownRoute> Exits;

		/** Factions with units here. */
		TSet<FName> UnitOwnerIds;
	};

	struct FFrozenFaction
	{
		FGameplayTagContainer EntityTags;
		EInformationControl PresenceControl = EInformationControl::Public;

		/** Every site the faction is present at, with how many steps it sees from there. */
		TMap<FName, int32> SightByPresence;
	};

	/** The part of the world that can be observed, copied before anybody learns anything. */
	struct FWorldSnapshot
	{
		TMap<FName, FFrozenSite> Sites;
		TMap<FName, FFrozenFaction> Factions;

		/**
		 * For each occupied site, the occupied sites close enough to meet. A one-way
		 * link in either direction is enough, because a meeting has two sides.
		 */
		TMap<FName, TSet<FName>> ContactSites;
	};

	static void AddExit(FWorldSnapshot& Snapshot, const FName From, const FName To, const float Cost)
	{
		FFrozenSite* Site = Snapshot.Sites.Find(From);

		if (!Site || From == To || !Snapshot.Sites.Contains(To) || !FMath::IsFinite(Cost) || Cost <= 0.f)
		{
			return;
		}

		FKnownRoute* Existing = Site->Exits.FindByPredicate(
			[To](const FKnownRoute& Route) { return Route.ToSiteId == To; });

		if (Existing)
		{
			Existing->Cost = FMath::Min(Existing->Cost, Cost);
			return;
		}

		FKnownRoute& Route = Site->Exits.AddDefaulted_GetRef();
		Route.ToSiteId = To;
		Route.Cost = Cost;
	}

	static int32 GetSightRange(
		const UUnitDefinition* Unit,
		const UStatDefinition* SightStat,
		const int32 SiteCount
	)
	{
		const float Sight = SightStat ? FUnitModel::GetUnitStatValue(Unit, SightStat) : 0.f;

		// No path is longer than the number of sites. Written so that a value
		// that is not a number means no sight.
		return Sight >= 1.f
			? FMath::FloorToInt32(FMath::Min(Sight, static_cast<float>(SiteCount)))
			: 0;
	}

	/** Occupied sites reachable from Start within the contact cost. */
	static void FindContacts(FWorldSnapshot& Snapshot, const FName Start, const double MaxCost)
	{
		TMap<FName, double> Costs;
		TArray<TPair<double, FName>> Open;
		auto Cheaper = [](const TPair<double, FName>& Left, const TPair<double, FName>& Right)
		{
			return Left.Key < Right.Key;
		};
		Costs.Add(Start, 0.0);
		Open.HeapPush(TPair<double, FName>(0.0, Start), Cheaper);

		while (!Open.IsEmpty())
		{
			TPair<double, FName> Current;
			Open.HeapPop(Current, Cheaper);

			if (Current.Key > Costs[Current.Value])
			{
				continue;
			}

			for (const FKnownRoute& Exit : Snapshot.Sites[Current.Value].Exits)
			{
				const double Cost = Current.Key + Exit.Cost;
				const double* Known = Costs.Find(Exit.ToSiteId);

				if (Cost <= MaxCost && (!Known || Cost < *Known))
				{
					Costs.Add(Exit.ToSiteId, Cost);
					Open.HeapPush(TPair<double, FName>(Cost, Exit.ToSiteId), Cheaper);
				}
			}
		}

		for (const TPair<FName, double>& Reached : Costs)
		{
			if (TSet<FName>* Others = Snapshot.ContactSites.Find(Reached.Key))
			{
				Others->Add(Start);
				Snapshot.ContactSites[Start].Add(Reached.Key);
			}
		}
	}

	static FWorldSnapshot FreezeWorld(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		const FLivingWorldSimulationState& State
	)
	{
		const FKnowledgeSettings& Settings = State.Knowledge.Settings;
		FWorldSnapshot Snapshot;

		for (const FFactionInstanceState& Faction : State.Factions)
		{
			FFrozenFaction& Frozen = Snapshot.Factions.Add(Faction.FactionId);
			Frozen.EntityTags = Faction.EntityTags;
			Frozen.PresenceControl = FKnowledgeModel::ResolveControl(
				Settings, FKnowledgeModel::SitePresenceFactId, Faction.InformationControls);
		}

		for (const FSiteState& Site : State.Sites)
		{
			Snapshot.Sites.Add(Site.SiteId).OwnerId = Site.OwningFactionId;

			if (FFrozenFaction* Owner = Snapshot.Factions.Find(Site.OwningFactionId))
			{
				Owner->SightByPresence.FindOrAdd(Site.SiteId);
			}
		}

		for (const FSiteConnectionState& Connection : State.SiteConnections)
		{
			if (!Connection.bEnabled)
			{
				continue;
			}

			AddExit(Snapshot, Connection.FromSiteId, Connection.ToSiteId, Connection.TravelCost);

			if (Connection.bBidirectional)
			{
				AddExit(Snapshot, Connection.ToSiteId, Connection.FromSiteId, Connection.TravelCost);
			}
		}

		for (TPair<FName, FFrozenSite>& Site : Snapshot.Sites)
		{
			Site.Value.Exits.Sort([](const FKnownRoute& Left, const FKnownRoute& Right)
			{
				return Left.ToSiteId.ToString() < Right.ToSiteId.ToString();
			});
		}

		// Resolved by ID, like every other stat lookup, in case the scenario and
		// the active definitions hold different copies of the same stat.
		const UStatDefinition* SightStat = Settings.SightStat
			? FUnitModel::FindStatDefinition(Stats, Settings.SightStat->StatId)
			: nullptr;

		auto AddUnits = [&](const FName FactionId, const FName UnitTypeId, const FName SiteId, const float Count)
		{
			FFrozenSite* Site = Snapshot.Sites.Find(SiteId);

			if (!Site || Count <= 0.f)
			{
				return;
			}

			Site->UnitOwnerIds.Add(FactionId);

			if (FFrozenFaction* Faction = Snapshot.Factions.Find(FactionId))
			{
				int32& Sight = Faction->SightByPresence.FindOrAdd(SiteId);
				Sight = FMath::Max(Sight, GetSightRange(
					FUnitModel::FindUnitDefinition(Units, UnitTypeId), SightStat, Snapshot.Sites.Num()));
			}
		};

		for (const FWorldUnitGroupState& Group : State.UnitGroups)
		{
			AddUnits(Group.OwningFactionId, Group.UnitTypeId, Group.CurrentSiteId, Group.Count);
		}

		// Units at work leave their group until the action ends, but they are
		// still at the site: they see and are seen as before.
		for (const FFactionInstanceState& Faction : State.Factions)
		{
			for (const FActiveFactionAction& Action : Faction.ActiveActions)
			{
				for (const FAssignedUnitAmount& Assigned : Action.AssignedUnits)
				{
					AddUnits(Faction.FactionId, Assigned.UnitTypeId, Assigned.SiteId, Assigned.Count);
				}
			}
		}

		for (const TPair<FName, FFrozenFaction>& Faction : Snapshot.Factions)
		{
			for (const TPair<FName, int32>& Presence : Faction.Value.SightByPresence)
			{
				Snapshot.ContactSites.FindOrAdd(Presence.Key);
			}
		}

		TArray<FName> OccupiedSiteIds;
		Snapshot.ContactSites.GetKeys(OccupiedSiteIds);

		// A path whose costs add up to exactly the limit must count, whatever the
		// rounding. Relative, so that a limit of 0 still means the same site.
		const double MaxCost = static_cast<double>(Settings.ContactCost) * (1.0 + 1.e-6);

		for (const FName& SiteId : OccupiedSiteIds)
		{
			FindContacts(Snapshot, SiteId, MaxCost);
		}

		return Snapshot;
	}

	/** Everything in view, including the sites the observer stands on. */
	static TSet<FName> FindSitesInView(
		const FWorldSnapshot& Snapshot,
		const FFrozenFaction& Observer,
		const FName StartingSiteId
	)
	{
		TMap<FName, int32> StepsLeft = Observer.SightByPresence;

		if (Snapshot.Sites.Contains(StartingSiteId))
		{
			StepsLeft.FindOrAdd(StartingSiteId);
		}

		TArray<TPair<FName, int32>> Open = StepsLeft.Array();

		for (int32 Index = 0; Index < Open.Num(); ++Index)
		{
			// Copied, because the array may move when it grows.
			const TPair<FName, int32> Current = Open[Index];

			// A site can be found again with more steps left. Only the best counts.
			if (Current.Value <= 0 || Current.Value < StepsLeft[Current.Key])
			{
				continue;
			}

			for (const FKnownRoute& Exit : Snapshot.Sites[Current.Key].Exits)
			{
				const int32 Left = Current.Value - 1;
				const int32* Known = StepsLeft.Find(Exit.ToSiteId);

				if (!Known || *Known < Left)
				{
					StepsLeft.Add(Exit.ToSiteId, Left);
					Open.Emplace(Exit.ToSiteId, Left);
				}
			}
		}

		TSet<FName> InView;
		StepsLeft.GetKeys(InView);
		return InView;
	}

	/** One faction's observation. Knows the snapshot and its unfinished work, not the world. */
	class FObserver
	{
	public:
		FObserver(
			const FWorldSnapshot& InSnapshot,
			const FKnowledgeSettings& InSettings,
			const FName InObserverId,
			const int32 InDay,
			FDiscoveryLedger& InLedger
		)
			: Snapshot(InSnapshot)
			, Settings(InSettings)
			, ObserverId(InObserverId)
			, Day(InDay)
			, Ledger(InLedger)
		{
		}

		TArray<FKnowledgeReport> Observe(const FName StartingSiteId)
		{
			const FFrozenFaction& Self = Snapshot.Factions[ObserverId];
			const TSet<FName> InView = FindSitesInView(Snapshot, Self, StartingSiteId);
			TSet<FName> InContact;

			for (const TPair<FName, int32>& Presence : Self.SightByPresence)
			{
				InContact.Append(Snapshot.ContactSites[Presence.Key]);
			}

			for (const FName& SiteId : InView)
			{
				ObserveSite(SiteId);
			}

			TSet<FName> SharingSite;

			for (const FName& SiteId : InView.Union(InContact))
			{
				ObserveOthersAt(
					SiteId,
					InView.Contains(SiteId),
					InContact.Contains(SiteId),
					Self.SightByPresence.Contains(SiteId),
					SharingSite);
			}

			for (const FName& FactionId : SharingSite)
			{
				ObserveClassification(FactionId);
			}

			return MoveTemp(Reports);
		}

	private:
		/** Map facts and the owner. The scenario decides how guarded these are. */
		void ObserveSite(const FName SiteId)
		{
			const FFrozenSite& Site = Snapshot.Sites[SiteId];

			// Nobody has to investigate a place they run themselves.
			const bool bOwn = Site.OwnerId == ObserverId;

			if (SpendOnSite(SiteId, FKnowledgeModel::SiteExistsFactId) || bOwn)
			{
				FFactValue Exists;
				Exists.Kind = EFactValue::Bool;
				Exists.bValue = true;
				Report(FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SiteExistsFactId, Exists);
			}

			if (SpendOnSite(SiteId, FKnowledgeModel::SiteExitsFactId) || bOwn)
			{
				FFactValue Exits;
				Exits.Kind = EFactValue::Routes;
				Exits.Routes = Site.Exits;
				Report(FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SiteExitsFactId, Exits);
			}

			if (SpendOnSite(SiteId, FKnowledgeModel::SiteOwnerFactId) || bOwn)
			{
				FFactValue Owner;
				Owner.Kind = EFactValue::Entity;

				if (!Site.OwnerId.IsNone())
				{
					Owner.Entity.Kind = FKnowledgeModel::FactionSubjectKind;
					Owner.Entity.Id = Site.OwnerId;
				}

				Report(FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SiteOwnerFactId, Owner);
			}
		}

		/**
		 * Other factions at one site. Units that hide produce no report of any kind
		 * until enough effort was spent on them, and neither does an empty site, so
		 * the observer cannot tell the two apart.
		 */
		void ObserveOthersAt(
			const FName SiteId,
			const bool bInView,
			const bool bInContact,
			const bool bSharingSite,
			TSet<FName>& InOutSharingSite
		)
		{
			const FFrozenSite& Site = Snapshot.Sites[SiteId];

			// Holding a site is done openly, even by a faction whose units hide.
			if (Site.OwnerId != ObserverId && Snapshot.Factions.Contains(Site.OwnerId))
			{
				if (bInContact)
				{
					Identify(Site.OwnerId);
				}

				if (bSharingSite)
				{
					InOutSharingSite.Add(Site.OwnerId);
				}
			}

			for (const FName& UnitOwnerId : Site.UnitOwnerIds)
			{
				if (UnitOwnerId == ObserverId)
				{
					continue;
				}

				const FFrozenFaction* UnitOwner = Snapshot.Factions.Find(UnitOwnerId);
				const EInformationControl Control = UnitOwner
					? UnitOwner->PresenceControl
					: FKnowledgeModel::ResolveControl(Settings, FKnowledgeModel::SitePresenceFactId, {});

				if (!Spend(
					FKnowledgeModel::SiteSubjectKind, SiteId,
					FKnowledgeModel::SitePresenceFactId, UnitOwnerId, Control))
				{
					continue;
				}

				if (bInView)
				{
					FFactValue Presence;
					Presence.Kind = EFactValue::Bool;
					Presence.bValue = true;
					Report(FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SitePresenceFactId, Presence);
				}

				if (!bInContact || !UnitOwner)
				{
					continue;
				}

				// Meeting somebody says who they are, not where they live. Only a
				// group that is also in view gets a place.
				Identify(UnitOwnerId);

				if (bInView)
				{
					FFactValue Sighting;
					Sighting.Kind = EFactValue::Entity;
					Sighting.Entity.Kind = FKnowledgeModel::SiteSubjectKind;
					Sighting.Entity.Id = SiteId;
					Report(
						FKnowledgeModel::FactionSubjectKind, UnitOwnerId,
						FKnowledgeModel::FactionSightingFactId, Sighting);
				}

				if (bSharingSite)
				{
					InOutSharingSite.Add(UnitOwnerId);
				}
			}
		}

		void ObserveClassification(const FName FactionId)
		{
			const EInformationControl Control =
				FKnowledgeModel::ResolveControl(Settings, FKnowledgeModel::FactionTagsFactId, {});

			if (Spend(
				FKnowledgeModel::FactionSubjectKind, FactionId,
				FKnowledgeModel::FactionTagsFactId, NAME_None, Control))
			{
				FFactValue Tags;
				Tags.Kind = EFactValue::Tags;
				Tags.Tags = Snapshot.Factions[FactionId].EntityTags;
				Report(FKnowledgeModel::FactionSubjectKind, FactionId, FKnowledgeModel::FactionTagsFactId, Tags);
			}
		}

		void Identify(const FName FactionId)
		{
			FFactValue Exists;
			Exists.Kind = EFactValue::Bool;
			Exists.bValue = true;
			Report(FKnowledgeModel::FactionSubjectKind, FactionId, FKnowledgeModel::FactionExistsFactId, Exists);
		}

		bool SpendOnSite(const FName SiteId, const FName FactId)
		{
			return Spend(
				FKnowledgeModel::SiteSubjectKind, SiteId, FactId, NAME_None,
				FKnowledgeModel::ResolveControl(Settings, FactId, {}));
		}

		bool Spend(
			const FName SubjectKind,
			const FName SubjectId,
			const FName FactId,
			const FName ControllerId,
			const EInformationControl Control
		)
		{
			FDiscoveryEffortKey Key;
			Key.Fact.Subject.Kind = SubjectKind;
			Key.Fact.Subject.Id = SubjectId;
			Key.Fact.FactId = FactId;
			Key.ControllerId = ControllerId;
			return FKnowledgeObservation::AddDiscoveryEffort(
				Ledger, Key, PassiveEffortPerDay,
				FKnowledgeModel::GetRequiredEffort(Settings, Control), Day);
		}

		void Report(
			const FName SubjectKind,
			const FName SubjectId,
			const FName FactId,
			const FFactValue& Value
		)
		{
			FKnowledgeReport NewReport;
			NewReport.Key.Subject.Kind = SubjectKind;
			NewReport.Key.Subject.Id = SubjectId;
			NewReport.Key.FactId = FactId;
			NewReport.Value = Value;
			NewReport.OriginId = ObserverId;
			NewReport.ObservedDay = Day;
			NewReport.ReceivedDay = Day;
			NewReport.Method = EObservationMethod::Local;
			FKnowledgeModel::AppendImpliedIdentities(NewReport, ObserverId, Reports);
			Reports.Add(MoveTemp(NewReport));
		}

		const FWorldSnapshot& Snapshot;
		const FKnowledgeSettings& Settings;
		const FName ObserverId;
		const int32 Day;
		FDiscoveryLedger& Ledger;
		TArray<FKnowledgeReport> Reports;
	};

	static void ObserveEverybody(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		const TMap<FName, FName>& StartingSites,
		FLivingWorldSimulationState& State
	)
	{
		if (!State.Knowledge.bEnabled)
		{
			return;
		}

		const FWorldSnapshot Snapshot = FreezeWorld(Units, Stats, State);
		TArray<TArray<FKnowledgeReport>> ReportsByFaction;

		for (const FFactionInstanceState& Faction : State.Factions)
		{
			FDiscoveryLedger& Ledger = State.Knowledge.EffortByObserver.FindOrAdd(Faction.FactionId);
			ReportsByFaction.Add(
				FObserver(Snapshot, State.Knowledge.Settings, Faction.FactionId, State.SimulatedDayCount, Ledger)
					.Observe(StartingSites.FindRef(Faction.FactionId)));
		}

		for (int32 Index = 0; Index < State.Factions.Num(); ++Index)
		{
			FKnowledgeModel::MergeReports(
				State.Factions[Index].Knowledge, State.Knowledge.Settings, ReportsByFaction[Index]);
		}
	}
}

void FKnowledgeObservation::ObserveDay(
	TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
	TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
	FLivingWorldSimulationState& State
)
{
	LivingWorldObservation::ObserveEverybody(Units, Stats, {}, State);
}

void FKnowledgeObservation::ObserveScenarioStart(
	const UScenarioDefinition& Scenario,
	TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
	TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
	FLivingWorldSimulationState& State
)
{
	TMap<FName, FName> StartingSites;

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		StartingSites.Add(Start.FactionId, Start.StartingSiteId);
	}

	LivingWorldObservation::ObserveEverybody(Units, Stats, StartingSites, State);
}

bool FKnowledgeObservation::AddDiscoveryEffort(
	FDiscoveryLedger& Ledger,
	const FDiscoveryEffortKey& Key,
	const int32 Effort,
	const int32 RequiredEffort,
	const int32 Day
)
{
	const FDiscoveryEffort* Unfinished = Ledger.Entries.Find(Key);
	const int32 Total = (Unfinished ? Unfinished->Effort : 0) + FMath::Max(0, Effort);

	if (Total >= FMath::Max(1, RequiredEffort))
	{
		// Anything above the requirement is lost: it cannot prepay a later reading.
		Ledger.Entries.Remove(Key);
		return true;
	}

	if (Total > 0)
	{
		FDiscoveryEffort Updated;
		Updated.Effort = Total;
		Updated.StartDay = Unfinished ? Unfinished->StartDay : Day;
		Ledger.Entries.Add(Key, Updated);
	}

	return false;
}
