#include "Simulation/KnowledgeObservation.h"

#include "Algo/AnyOf.h"
#include "Data/ScenarioDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeSharing.h"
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

		/** The same, but only the sites that can be reached from there. */
		TMap<FName, TSet<FName>> ReachableSites;
	};

	/** What one faction took away from today. */
	struct FObservedDay
	{
		TArray<FKnowledgeReport> Reports;

		/** Whom it noticed close enough to meet, and at which sites. */
		TMap<FName, TSet<FName>> Met;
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
				Snapshot.ReachableSites.FindOrAdd(Start).Add(Reached.Key);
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

		FObservedDay Observe(const FName StartingSiteId)
		{
			const FFrozenFaction& Self = Snapshot.Factions[ObserverId];
			const TSet<FName> InView = FindSitesInView(Snapshot, Self, StartingSiteId);
			TSet<FName> InContact;

			for (const TPair<FName, int32>& Presence : Self.SightByPresence)
			{
				InContact.Append(Snapshot.ContactSites[Presence.Key]);

				// A site is held openly, whatever its garrison does.
				if (Snapshot.Sites[Presence.Key].OwnerId == ObserverId)
				{
					InOpenContact.Append(Snapshot.ContactSites[Presence.Key]);
				}
			}

			for (const FName& SiteId : InView)
			{
				ObserveSite(SiteId);
			}

			TMap<FName, EInformationControl> SharingSite;

			for (const FName& SiteId : InView.Union(InContact))
			{
				ObserveOthersAt(
					SiteId,
					InView.Contains(SiteId),
					InContact.Contains(SiteId),
					Self.SightByPresence.Contains(SiteId),
					SharingSite);
			}

			for (const TPair<FName, EInformationControl>& Other : SharingSite)
			{
				ObserveClassification(Other.Key, Other.Value);
			}

			return MoveTemp(Result);
		}

		/** Work that ended yesterday. Call before Observe, which hands out the reports. */
		FSurveyOutcome Resolve(const FPendingObservation& Survey)
		{
			FSurveyOutcome Outcome;
			Outcome.Survey = Survey;
			const TArray<FName>& Route = Survey.Job.Route;

			if (Route.IsEmpty() || !Snapshot.Factions[ObserverId].SightByPresence.Contains(Route[0]))
			{
				Outcome.Result = FSurveyOutcome::EResult::OriginLost;
				return Outcome;
			}

			Outcome.LastSiteId = Route[0];
			double Cost = 0.0;

			for (int32 Leg = 1; Leg < Route.Num(); ++Leg)
			{
				const FKnownRoute* Exit = Snapshot.Sites[Outcome.LastSiteId].Exits.FindByPredicate(
					[&Route, Leg](const FKnownRoute& Candidate) { return Candidate.ToSiteId == Route[Leg]; });
				Cost += Exit ? Exit->Cost : 0.f;

				if (!Exit || !FKnowledgeExploration::IsWithinRouteLimit(Cost, Survey.Effect.MaxRouteCost))
				{
					Outcome.Result = Exit
						? FSurveyOutcome::EResult::TooFar
						: FSurveyOutcome::EResult::RouteBroken;

					// The mistake in the map gets corrected, or the same way would be
					// tried again and again. A missing way is a mistake about the last
					// site; a cost that is too high may be one about any site passed.
					for (int32 Passed = Exit ? 0 : Leg - 1; Passed < Leg; ++Passed)
					{
						SurveyFact(Route[Passed], FKnowledgeModel::SiteExitsFactId, Survey.Effect);
					}

					return Outcome;
				}

				Outcome.LastSiteId = Route[Leg];
			}

			SurveyFact(Outcome.LastSiteId, FKnowledgeModel::SiteExistsFactId, Survey.Effect);
			SurveyFact(Outcome.LastSiteId, FKnowledgeModel::SiteExitsFactId, Survey.Effect);
			SurveyFact(Outcome.LastSiteId, FKnowledgeModel::SiteOwnerFactId, Survey.Effect);
			SurveyPresence(Outcome.LastSiteId, Survey.Effect);
			return Outcome;
		}

	private:
		void SurveyFact(const FName SiteId, const FName FactId, const FKnowledgeEffect& Effect)
		{
			const EInformationControl Control = FKnowledgeModel::ResolveControl(Settings, FactId, {});

			if (Spend(FKnowledgeModel::SiteSubjectKind, SiteId, FactId, NAME_None, Control, Effect.DiscoveryEffort))
			{
				Report(
					FKnowledgeModel::SiteSubjectKind, SiteId, FactId, ReadSiteFact(SiteId, FactId),
					GetSiteControl(SiteId, FactId), EObservationMethod::Survey, Effect.Reliability);
			}
		}

		/**
		 * That somebody is there, never who: recognising them takes a meeting. Units
		 * that hide are skipped entirely. Nothing records that they were missed, not
		 * even the unfinished work, so the result is that of an empty site.
		 */
		void SurveyPresence(const FName SiteId, const FKnowledgeEffect& Effect)
		{
			for (const FName& UnitOwnerId : Snapshot.Sites[SiteId].UnitOwnerIds)
			{
				const EInformationControl Control = GetPresenceControl(UnitOwnerId);

				if (
					UnitOwnerId != ObserverId &&
					Control == EInformationControl::Public &&
					Spend(
						FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SitePresenceFactId,
						UnitOwnerId, Control, Effect.DiscoveryEffort)
				)
				{
					FFactValue Presence;
					Presence.Kind = EFactValue::Bool;
					Presence.bValue = true;
					Report(
						FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SitePresenceFactId, Presence,
						GuardOfView(SiteId), EObservationMethod::Survey, Effect.Reliability);
				}
			}
		}

		EInformationControl GetPresenceControl(const FName UnitOwnerId) const
		{
			const FFrozenFaction* UnitOwner = Snapshot.Factions.Find(UnitOwnerId);
			return UnitOwner
				? UnitOwner->PresenceControl
				: FKnowledgeModel::ResolveControl(Settings, FKnowledgeModel::SitePresenceFactId, {});
		}

		/** What the site is really like today. */
		FFactValue ReadSiteFact(const FName SiteId, const FName FactId) const
		{
			const FFrozenSite& Site = Snapshot.Sites[SiteId];
			FFactValue Value;

			if (FactId == FKnowledgeModel::SiteExitsFactId)
			{
				Value.Kind = EFactValue::Routes;
				Value.Routes = Site.Exits;
			}
			else if (FactId == FKnowledgeModel::SiteOwnerFactId)
			{
				Value.Kind = EFactValue::Entity;

				if (!Site.OwnerId.IsNone())
				{
					Value.Entity.Kind = FKnowledgeModel::FactionSubjectKind;
					Value.Entity.Id = Site.OwnerId;
				}
			}
			else
			{
				Value.Kind = EFactValue::Bool;
				Value.bValue = true;
			}

			return Value;
		}

		/**
		 * How guarded the observer's own part in an observation is. Everybody who
		 * hears of it learns that the observer saw it, so what only hidden units
		 * could have seen is as guarded as they are.
		 */
		EInformationControl GuardOfView(const FName SiteId) const
		{
			return Snapshot.Sites[SiteId].OwnerId == ObserverId
				? EInformationControl::Public
				: Snapshot.Factions[ObserverId].PresenceControl;
		}

		EInformationControl GuardOfMeeting(const FName SiteId) const
		{
			return InOpenContact.Contains(SiteId)
				? EInformationControl::Public
				: Snapshot.Factions[ObserverId].PresenceControl;
		}

		EInformationControl GetSiteControl(const FName SiteId, const FName FactId) const
		{
			return FMath::Max(FKnowledgeModel::ResolveControl(Settings, FactId, {}), GuardOfView(SiteId));
		}

		/** Remembers the most open way in which a neighbour was seen. */
		static void AddNeighbour(
			TMap<FName, EInformationControl>& Neighbours,
			const FName FactionId,
			const EInformationControl Guard
		)
		{
			EInformationControl& Known = Neighbours.FindOrAdd(FactionId, Guard);
			Known = FMath::Min(Known, Guard);
		}

		/** Map facts and the owner. The scenario decides how guarded these are. */
		void ObserveSite(const FName SiteId)
		{
			// Nobody has to investigate a place they run themselves.
			const bool bOwn = Snapshot.Sites[SiteId].OwnerId == ObserverId;

			for (const FName& FactId : {
				FKnowledgeModel::SiteExistsFactId,
				FKnowledgeModel::SiteExitsFactId,
				FKnowledgeModel::SiteOwnerFactId })
			{
				if (SpendOnSite(SiteId, FactId) || bOwn)
				{
					Report(
						FKnowledgeModel::SiteSubjectKind, SiteId, FactId, ReadSiteFact(SiteId, FactId),
						GetSiteControl(SiteId, FactId));
				}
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
			TMap<FName, EInformationControl>& InOutSharingSite
		)
		{
			const FFrozenSite& Site = Snapshot.Sites[SiteId];

			// Holding a site is done openly, even by a faction whose units hide.
			if (Site.OwnerId != ObserverId && Snapshot.Factions.Contains(Site.OwnerId))
			{
				if (bInContact)
				{
					Identify(Site.OwnerId, SiteId, GuardOfMeeting(SiteId));
				}

				if (bSharingSite)
				{
					AddNeighbour(InOutSharingSite, Site.OwnerId, GuardOfView(SiteId));
				}
			}

			for (const FName& UnitOwnerId : Site.UnitOwnerIds)
			{
				if (UnitOwnerId == ObserverId)
				{
					continue;
				}

				const FFrozenFaction* UnitOwner = Snapshot.Factions.Find(UnitOwnerId);
				const EInformationControl Control = GetPresenceControl(UnitOwnerId);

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
					Report(
						FKnowledgeModel::SiteSubjectKind, SiteId, FKnowledgeModel::SitePresenceFactId, Presence,
						FMath::Max(Control, GuardOfView(SiteId)));
				}

				if (!bInContact || !UnitOwner)
				{
					continue;
				}

				// Meeting somebody says who they are, not where they live. Only a
				// group that is also in view gets a place.
				const EInformationControl MeetingGuard = FMath::Max(Control, GuardOfMeeting(SiteId));
				Identify(UnitOwnerId, SiteId, MeetingGuard);

				if (bInView)
				{
					FFactValue Sighting;
					Sighting.Kind = EFactValue::Entity;
					Sighting.Entity.Kind = FKnowledgeModel::SiteSubjectKind;
					Sighting.Entity.Id = SiteId;
					Report(
						FKnowledgeModel::FactionSubjectKind, UnitOwnerId,
						FKnowledgeModel::FactionSightingFactId, Sighting,
						FMath::Max3(
							FKnowledgeModel::ResolveControl(Settings, FKnowledgeModel::FactionSightingFactId, {}),
							MeetingGuard,
							GuardOfView(SiteId)));
				}

				if (bSharingSite)
				{
					AddNeighbour(InOutSharingSite, UnitOwnerId, FMath::Max(Control, GuardOfView(SiteId)));
				}
			}
		}

		void ObserveClassification(const FName FactionId, const EInformationControl Guard)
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
				Report(
					FKnowledgeModel::FactionSubjectKind, FactionId, FKnowledgeModel::FactionTagsFactId, Tags,
					FMath::Max(Control, Guard));
			}
		}

		/** Someone met at a site. The name is as guarded as the meeting was. */
		void Identify(const FName FactionId, const FName SiteId, const EInformationControl Guard)
		{
			Result.Met.FindOrAdd(FactionId).Add(SiteId);

			FFactValue Exists;
			Exists.Kind = EFactValue::Bool;
			Exists.bValue = true;
			Report(
				FKnowledgeModel::FactionSubjectKind, FactionId, FKnowledgeModel::FactionExistsFactId, Exists, Guard);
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
			const EInformationControl Control,
			const int32 Effort = PassiveEffortPerDay
		)
		{
			FDiscoveryEffortKey Key;
			Key.Fact.Subject.Kind = SubjectKind;
			Key.Fact.Subject.Id = SubjectId;
			Key.Fact.FactId = FactId;
			Key.ControllerId = ControllerId;
			return FKnowledgeObservation::AddDiscoveryEffort(
				Ledger, Key, Effort,
				FKnowledgeModel::GetRequiredEffort(Settings, Control), Day);
		}

		void Report(
			const FName SubjectKind,
			const FName SubjectId,
			const FName FactId,
			const FFactValue& Value,
			const EInformationControl Control,
			const EObservationMethod Method = EObservationMethod::Local,
			const float Reliability = 1.f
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
			NewReport.SourceReliability = Reliability;
			NewReport.Method = Method;
			NewReport.InformationControl = Control;
			FKnowledgeModel::AppendImpliedIdentities(NewReport, ObserverId, Result.Reports);
			Result.Reports.Add(MoveTemp(NewReport));
		}

		const FWorldSnapshot& Snapshot;
		const FKnowledgeSettings& Settings;
		const FName ObserverId;
		const int32 Day;
		FDiscoveryLedger& Ledger;
		FObservedDay Result;

		/** Sites in contact with one the observer holds openly. */
		TSet<FName> InOpenContact;
	};

	/** Everything factions tell each other today, by recipient. */
	static TArray<TArray<FKnowledgeReport>> ExchangeReports(
		const FWorldSnapshot& Snapshot,
		const TArray<FObservedDay>& Days,
		const FLivingWorldSimulationState& State
	)
	{
		TMap<FName, int32> IndexById;
		TArray<TSet<FName>> OccupiedSites;
		OccupiedSites.SetNum(State.Factions.Num());

		for (int32 Index = 0; Index < State.Factions.Num(); ++Index)
		{
			IndexById.Add(State.Factions[Index].FactionId, Index);
		}

		for (const TPair<FName, FFrozenSite>& Site : Snapshot.Sites)
		{
			for (const FName& UnitOwnerId : Site.Value.UnitOwnerIds)
			{
				if (const int32* Index = IndexById.Find(UnitOwnerId))
				{
					OccupiedSites[*Index].Add(Site.Key);
				}
			}
		}

		TArray<FKnowledgeContact> Contacts;

		for (int32 Sender = 0; Sender < Days.Num(); ++Sender)
		{
			for (const TPair<FName, TSet<FName>>& Other : Days[Sender].Met)
			{
				const int32 Recipient = IndexById[Other.Key];
				const TSet<FName>* SenderSites =
					Days[Recipient].Met.Find(State.Factions[Sender].FactionId);

				// Speaking to somebody shows that one is there. Only places where
				// each side noticed the other count, in the sender's direction.
				const bool bCanReach = SenderSites && Algo::AnyOf(*SenderSites,
					[&Snapshot, &Other](const FName& From)
					{
						const TSet<FName>& Reachable = Snapshot.ReachableSites[From];
						return Algo::AnyOf(Other.Value,
							[&Reachable](const FName& To) { return Reachable.Contains(To); });
					});

				if (bCanReach)
				{
					Contacts.Add({ Sender, Recipient });
				}
			}
		}

		return FKnowledgeSharing::Exchange(
			State.Factions, OccupiedSites, Contacts, State.Knowledge.Settings, State.SimulatedDayCount);
	}

	static void ObserveEverybody(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		const TMap<FName, FName>& StartingSites,
		const bool bExchange,
		FLivingWorldSimulationState& State,
		TArray<FSurveyOutcome>* OutSurveys
	)
	{
		if (!State.Knowledge.bEnabled)
		{
			return;
		}

		const FWorldSnapshot Snapshot = FreezeWorld(Units, Stats, State);
		const FKnowledgeSettings& Settings = State.Knowledge.Settings;
		const int32 Day = State.SimulatedDayCount;
		TArray<FObservedDay> Days;

		// In a fixed order, not the one in which actions happened to finish.
		TArray<FPendingObservation> Surveys = MoveTemp(State.Knowledge.PendingObservations);
		State.Knowledge.PendingObservations = Surveys.FilterByPredicate(
			[Day](const FPendingObservation& Survey) { return Survey.DueDay > Day; });
		Surveys.RemoveAll([Day](const FPendingObservation& Survey) { return Survey.DueDay > Day; });
		Surveys.Sort([](const FPendingObservation& Left, const FPendingObservation& Right)
		{
			return Left.Job.SiteId != Right.Job.SiteId
				? Left.Job.SiteId.ToString() < Right.Job.SiteId.ToString()
				: Left.ActionId.ToString() < Right.ActionId.ToString();
		});

		for (const FFactionInstanceState& Faction : State.Factions)
		{
			FDiscoveryLedger& Ledger = State.Knowledge.EffortByObserver.FindOrAdd(Faction.FactionId);
			FObserver Observer(Snapshot, Settings, Faction.FactionId, Day, Ledger);

			for (const FPendingObservation& Survey : Surveys)
			{
				if (Survey.ObserverId == Faction.FactionId)
				{
					const FSurveyOutcome Outcome = Observer.Resolve(Survey);

					if (OutSurveys)
					{
						OutSurveys->Add(Outcome);
					}
				}
			}

			Days.Add(Observer.Observe(StartingSites.FindRef(Faction.FactionId)));
		}

		// Books have not changed yet, so everybody still speaks from yesterday's.
		if (bExchange)
		{
			TArray<TArray<FKnowledgeReport>> Received = ExchangeReports(Snapshot, Days, State);

			for (int32 Index = 0; Index < Days.Num(); ++Index)
			{
				Days[Index].Reports.Append(MoveTemp(Received[Index]));
			}
		}

		for (int32 Index = 0; Index < State.Factions.Num(); ++Index)
		{
			FFactionInstanceState& Faction = State.Factions[Index];
			FKnowledgeModel::MergeReports(Faction.Knowledge, Settings, Days[Index].Reports);
			FKnowledgeObservation::DropAnsweredEffort(
				State.Knowledge.EffortByObserver[Faction.FactionId], Faction.Knowledge, Day);

			const int32 Forgotten = FKnowledgeModel::LimitExternalKeys(Faction.Knowledge, Settings, Day);

			if (Forgotten > 0)
			{
				UE_LOG(LogTemp, Log, TEXT("Knowledge | Day: %d | Faction: %s | Designer facts forgotten over the limit of %d: %d"),
					Day, *Faction.FactionId.ToString(), Settings.MaxExternalKeysPerObserver, Forgotten);
			}
		}
	}
}

void FKnowledgeObservation::ObserveDay(
	TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
	TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
	FLivingWorldSimulationState& State,
	TArray<FSurveyOutcome>* OutSurveys
)
{
	LivingWorldObservation::ObserveEverybody(Units, Stats, {}, true, State, OutSurveys);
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

	LivingWorldObservation::ObserveEverybody(Units, Stats, StartingSites, false, State, nullptr);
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

void FKnowledgeObservation::DropAnsweredEffort(
	FDiscoveryLedger& Ledger,
	const FKnowledgeBook& Book,
	const int32 Day
)
{
	for (auto Entry = Ledger.Entries.CreateIterator(); Entry; ++Entry)
	{
		const FFactKey& Fact = Entry.Key().Fact;
		const FName ControllerId = Entry.Key().ControllerId;

		// Several groups can hide at one site. A report that somebody is there
		// does not say which of them it means.
		const bool bUnambiguous = ControllerId.IsNone() || (
			Fact.Subject.Kind == FKnowledgeModel::FactionSubjectKind &&
			Fact.Subject.Id == ControllerId);
		const FKnowledgeReport* Claim = bUnambiguous ? Book.Claims.Find(Fact) : nullptr;

		if (
			Claim &&
			Claim->Hops > 0 &&
			Claim->ReceivedDay == Day &&
			Claim->ObservedDay >= Entry.Value().StartDay
		)
		{
			Entry.RemoveCurrent();
		}
	}
}
