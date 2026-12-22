#include "Simulation/KnowledgeSharing.h"

#include "Simulation/KnowledgeIdentity.h"
#include "Simulation/KnowledgeModel.h"

namespace LivingWorldSharing
{
	/** What the exchange needs to know about one fact, worked out once a day. */
	struct FFactInfo
	{
		FFactKey Key;
		FString Name;
		float HalfLifeDays = 0.f;
		bool bExternal = false;

		/** Whom the subject lets others tell while the fact is guarded. Null means nobody. */
		const TArray<FName>* AuthorizedRecipients = nullptr;
	};

	/** One report a faction holds, or announces today. */
	struct FHeldReport
	{
		/** With the real factions in it, so that books can be compared. */
		const FKnowledgeReport* Report = nullptr;

		/** The fact as it stands in the faction's own book. */
		const FFactKey* OwnKey = nullptr;

		/** Position of the fact in the fixed order of facts. */
		int32 FactIndex = INDEX_NONE;

		/**
		 * Position among everything this faction holds. Follows its own names for things, or
		 * the choice between equally useful reports would depend on who somebody really is.
		 */
		int32 Order = INDEX_NONE;

		bool bAnnounced = false;
	};

	/** A report the sender may pass on to somebody, as the recipient would hold it. */
	struct FOffer
	{
		FReportStanding Standing;
		float PathReliability = 0.f;
		float Confidence = 0.f;
		int32 FactIndex = INDEX_NONE;
		int32 Order = INDEX_NONE;
		bool bAnnounced = false;

		/** Set when only these factions may be told. */
		const TArray<FName>* OnlyFor = nullptr;

		/** The faction that needs no report about this, because it is about itself. */
		FName AboutFactionId = NAME_None;

		/** Factions the report is about, and those of them the sender cannot or may not name. */
		TArray<FName, TInlineAllocator<2>> Groups;
		TArray<FName, TInlineAllocator<2>> Unnamed;

		/** Set when the source of the report may not be named to somebody who does not know it. */
		bool bSecretSource = false;
	};

	struct FRankedOffer
	{
		const FOffer* Offer = nullptr;
		bool bMissing = false;

		/** Day of what the recipient already has. Meaningless when it has nothing. */
		int32 HeldDay = 0;
	};

	/** The designer fact a recipient with a full memory would forget first. */
	struct FExternalFloor
	{
		bool bFull = false;
		float Confidence = 2.f;
		int32 ObservedDay = MAX_int32;

		/** In the recipient's own words, like the order in which it forgets. */
		FFactKey Key;

		bool IsBeatenBy(const float OtherConfidence, const int32 OtherDay, const FFactKey& OtherKey) const
		{
			if (OtherConfidence != Confidence)
			{
				return OtherConfidence > Confidence;
			}

			return OtherDay != ObservedDay
				? OtherDay > ObservedDay
				: FKnowledgeModel::DescribeKey(OtherKey) < FKnowledgeModel::DescribeKey(Key);
		}
	};

	/** What serves the recipient best comes first. A total order within one meeting. */
	static bool IsMoreUseful(const FRankedOffer& Left, const FRankedOffer& Right)
	{
		if (Left.bMissing != Right.bMissing)
		{
			return Left.bMissing;
		}

		if (!Left.bMissing && Left.HeldDay != Right.HeldDay)
		{
			return Left.HeldDay < Right.HeldDay;
		}

		if (Left.Offer->Confidence != Right.Offer->Confidence)
		{
			return Left.Offer->Confidence > Right.Offer->Confidence;
		}

		if (Left.Offer->Order != Right.Offer->Order)
		{
			return Left.Offer->Order < Right.Offer->Order;
		}

		return !Left.Offer->bAnnounced && Right.Offer->bAnnounced;
	}

	/** Announcements for today, from the faction's real amounts. */
	static TArray<FKnowledgeReport> MakeStatements(
		const FFactionInstanceState& Faction,
		const FKnowledgeSettings& Settings,
		const int32 Day
	)
	{
		TArray<FKnowledgeReport> Statements;

		for (const FMetricDisclosure& Row : Faction.Disclosure)
		{
			if (Row.Mode != EDisclosure::Broadcast)
			{
				continue;
			}

			const FResourceState* Resource = Faction.Resources.FindByPredicate(
				[&Row](const FResourceState& Candidate)
				{
					return FKnowledgeModel::MakeMetricFactId(Candidate.ResourceId) == Row.FactId;
				});
			FKnowledgeFactPolicy Policy;

			if (
				!Resource ||
				!FMath::IsFinite(Resource->CurrentAmount) ||
				!FKnowledgeModel::FindFactPolicy(Settings, Row.FactId, Policy)
			)
			{
				continue;
			}

			FKnowledgeReport& Statement = Statements.AddDefaulted_GetRef();
			Statement.Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
			Statement.Key.Subject.Id = Faction.FactionId;
			Statement.Key.FactId = Row.FactId;
			Statement.Value.Kind = EFactValue::Number;
			Statement.Value.Number = Resource->CurrentAmount;
			Statement.OriginId = Faction.FactionId;
			Statement.ObservedDay = Day;
			Statement.ReceivedDay = Day;
			Statement.SourceReliability = Policy.BroadcastReliability;
			Statement.Method = EObservationMethod::Broadcast;

			// The statement is public. That the real amount is guarded is not
			// mentioned, and stays as it is.
			Statement.InformationControl = EInformationControl::Public;
		}

		return Statements;
	}

	/** State of one day's exchange. Reads the books it was given and nothing else. */
	class FExchange
	{
	public:
		FExchange(
			TConstArrayView<FFactionInstanceState> InFactions,
			TConstArrayView<TSet<FName>> InKnownFactions,
			const TMap<FName, FUnknownGroups>& InUnknownGroups,
			TConstArrayView<TSet<FName>> InOccupiedSites,
			const FKnowledgeSettings& InSettings,
			const int32 InDay
		)
			: Factions(InFactions)
			, KnownFactions(InKnownFactions)
			, UnknownGroups(InUnknownGroups)
			, OccupiedSites(InOccupiedSites)
			, Settings(InSettings)
			, Day(InDay)
		{
			for (const FFactionInstanceState& Faction : Factions)
			{
				Statements.Add(MakeStatements(Faction, Settings, Day));
				IndexById.Add(Faction.FactionId, IndexById.Num());
				FactionIds.Add(Faction.FactionId);
			}

			check(KnownFactions.Num() == Factions.Num());

			for (const FFactionInstanceState& Faction : Factions)
			{
				HeldByFaction.Add(ReadBook(Faction));
			}

			IndexFacts();
		}

		TArray<FKnowledgeInbox> Run(TConstArrayView<FKnowledgeContact> Contacts)
		{
			TArray<TArray<int32>> SendersByRecipient;
			SendersByRecipient.SetNum(Factions.Num());
			TArray<TArray<FOffer>> OffersBySender;
			OffersBySender.SetNum(Factions.Num());
			TBitArray<> bOffersMade(false, Factions.Num());

			for (const FKnowledgeContact& Contact : Contacts)
			{
				if (
					!Factions.IsValidIndex(Contact.SenderIndex) ||
					!Factions.IsValidIndex(Contact.RecipientIndex) ||
					Contact.SenderIndex == Contact.RecipientIndex
				)
				{
					continue;
				}

				// Two factions talk once a day, however many of their people meet.
				SendersByRecipient[Contact.RecipientIndex].AddUnique(Contact.SenderIndex);

				if (!bOffersMade[Contact.SenderIndex])
				{
					bOffersMade[Contact.SenderIndex] = true;
					OffersBySender[Contact.SenderIndex] = MakeOffers(Contact.SenderIndex);
				}
			}

			TArray<FKnowledgeInbox> Inboxes;
			Inboxes.SetNum(Factions.Num());

			for (int32 Recipient = 0; Recipient < Factions.Num(); ++Recipient)
			{
				if (SendersByRecipient[Recipient].IsEmpty())
				{
					continue;
				}

				ReadRecipient(Recipient);

				for (const int32 Sender : SendersByRecipient[Recipient])
				{
					Deliver(Recipient, OffersBySender[Sender], Inboxes[Recipient]);
				}
			}

			return Inboxes;
		}

	private:
		/**
		 * Everything in a book, with real factions for the faction's own words. Two books can
		 * only be compared that way, and nothing of it reaches anybody: what is delivered is
		 * translated for its reader before it is merged.
		 */
		TArray<FHeldReport> ReadBook(const FFactionInstanceState& Faction)
		{
			TMap<FName, FName> FactionByStandIn;

			if (const FUnknownGroups* Groups = UnknownGroups.Find(Faction.FactionId))
			{
				for (const TPair<FName, FName>& Group : Groups->StandInByFaction)
				{
					FactionByStandIn.Add(Group.Value, Group.Key);
				}
			}

			TArray<FHeldReport> Entries;
			Entries.Reserve(Faction.Knowledge.Claims.Num() + Faction.Knowledge.Announcements.Num());

			for (const TMap<FFactKey, FKnowledgeReport>* Collection :
				{ &Faction.Knowledge.Claims, &Faction.Knowledge.Announcements })
			{
				for (const TPair<FFactKey, FKnowledgeReport>& Claim : *Collection)
				{
					FHeldReport& Entry = Entries.AddDefaulted_GetRef();
					Entry.Report = &Claim.Value;
					Entry.OwnKey = &Claim.Key;
					Entry.bAnnounced = Collection == &Faction.Knowledge.Announcements;

					if (FactionByStandIn.IsEmpty())
					{
						continue;
					}

					bool bUnknown = false;
					FKnowledgeIdentity::ForEachGroup(Claim.Value, [&](const FName Id)
					{
						bUnknown |= FactionByStandIn.Contains(Id);
					});

					if (bUnknown)
					{
						FKnowledgeReport* Translated = new FKnowledgeReport(Claim.Value);
						TranslatedReports.Add(Translated);
						FKnowledgeIdentity::ForEachGroup(*Translated, [&](FName& Id)
						{
							const FName* Real = FactionByStandIn.Find(Id);
							Id = Real ? *Real : Id;
						});
						Entry.Report = Translated;
					}
				}
			}

			return Entries;
		}

		/** Lists every fact anybody could mention today, in a fixed order. */
		void IndexFacts()
		{
			TSet<FFactKey> Keys;

			for (int32 Index = 0; Index < Factions.Num(); ++Index)
			{
				for (const FHeldReport& Entry : HeldByFaction[Index])
				{
					Keys.Add(Entry.Report->Key);
				}

				for (const FKnowledgeReport& Statement : Statements[Index])
				{
					Keys.Add(Statement.Key);
				}
			}

			for (const FFactKey& Key : Keys)
			{
				FKnowledgeFactPolicy Policy;

				if (!FKnowledgeModel::FindFactPolicy(Settings, Key.FactId, Policy))
				{
					continue;
				}

				FFactInfo& Fact = Facts.AddDefaulted_GetRef();
				Fact.Key = Key;
				Fact.Name = FKnowledgeModel::DescribeKey(Key);
				Fact.HalfLifeDays = Policy.HalfLifeDays;
				Fact.bExternal = !Policy.bBuiltIn;

				// Only amounts have somebody in particular who can authorize.
				if (Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind && FKnowledgeModel::IsMetricFact(Key.FactId))
				{
					Fact.AuthorizedRecipients = FindAuthorizedRecipients(Key);
				}
			}

			Facts.Sort([](const FFactInfo& Left, const FFactInfo& Right) { return Left.Name < Right.Name; });

			for (int32 Index = 0; Index < Facts.Num(); ++Index)
			{
				FactIndexByKey.Add(Facts[Index].Key, Index);
			}

			for (TArray<FHeldReport>& Entries : HeldByFaction)
			{
				TArray<TPair<FString, FHeldReport*>> Nameless;

				for (FHeldReport& Entry : Entries)
				{
					const int32* FactIndex = FactIndexByKey.Find(Entry.Report->Key);
					Entry.FactIndex = Entry.Order = FactIndex ? *FactIndex : INDEX_NONE;

					// The position of an unknown group in the common order would follow its
					// real name, so these come last, in the order of the faction's own words.
					if (FactIndex && *Entry.OwnKey != Entry.Report->Key)
					{
						Nameless.Emplace(FKnowledgeModel::DescribeKey(*Entry.OwnKey), &Entry);
					}
				}

				Nameless.Sort([](const TPair<FString, FHeldReport*>& Left, const TPair<FString, FHeldReport*>& Right)
				{
					return Left.Key < Right.Key;
				});

				for (int32 Index = 0; Index < Nameless.Num(); ++Index)
				{
					Nameless[Index].Value->Order = Facts.Num() + Index;
				}

				// Facts without a policy are of no use to anybody.
				Entries.RemoveAllSwap([](const FHeldReport& Entry) { return Entry.FactIndex == INDEX_NONE; });
			}
		}

		/**
		 * Whether the sender knows this name and may say it. A name is guarded like
		 * everything else, by its owner and by how the sender came to know it. Nobody can be
		 * authorized for a name in particular, so only one that is open to all is said.
		 */
		bool MayName(const int32 SenderIndex, const FName FactionId) const
		{
			if (FactionId == Factions[SenderIndex].FactionId)
			{
				return true;
			}

			const int32* Subject = IndexById.Find(FactionId);

			if (!Subject || !KnownFactions[SenderIndex].Contains(FactionId))
			{
				return false;
			}

			EInformationControl Control = FKnowledgeModel::ResolveControl(
				Settings, FKnowledgeModel::FactionIdentityFactId, Factions[*Subject].InformationControls);
			FFactKey Existence;
			Existence.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
			Existence.Subject.Id = FactionId;
			Existence.FactId = FKnowledgeModel::FactionExistsFactId;

			if (const FKnowledgeReport* Known = Factions[SenderIndex].Knowledge.Claims.Find(Existence))
			{
				Control = FMath::Max(Control, Known->InformationControl);
			}

			return FKnowledgeModel::GetRelayPermission(Settings, Control) == ERelayPermission::Open;
		}

		/** What the recipient will call a faction, once it was told the given names. */
		FName NameFor(const int32 Recipient, const FName FactionId, TConstArrayView<FName> Named) const
		{
			const FName RecipientId = Factions[Recipient].FactionId;

			if (!FactionIds.Contains(FactionId) || FactionId == RecipientId ||
				KnownFactions[Recipient].Contains(FactionId) || Named.Contains(FactionId))
			{
				return FactionId;
			}

			const FUnknownGroups* Groups = UnknownGroups.Find(RecipientId);
			const FName* StandIn = Groups ? Groups->StandInByFaction.Find(FactionId) : nullptr;
			return StandIn ? *StandIn : FKnowledgeIdentity::MakeStandIn(Groups ? Groups->LastNumber + 1 : 1);
		}

		const TArray<FName>* FindAuthorizedRecipients(const FFactKey& Key) const
		{
			const FFactionInstanceState* Subject = Factions.FindByPredicate(
				[&Key](const FFactionInstanceState& Candidate) { return Candidate.FactionId == Key.Subject.Id; });
			const FMetricDisclosure* Row = Subject
				? Subject->Disclosure.FindByPredicate(
					[&Key](const FMetricDisclosure& Candidate) { return Candidate.FactId == Key.FactId; })
				: nullptr;
			return Row ? &Row->AuthorizedRecipients : nullptr;
		}

		/** Everything the sender may tell at least somebody. */
		TArray<FOffer> MakeOffers(const int32 SenderIndex) const
		{
			const FName SenderId = Factions[SenderIndex].FactionId;
			TArray<FHeldReport> Sources = HeldByFaction[SenderIndex];

			// A faction speaks for itself only through its announcements, never by
			// repeating what is said about it.
			Sources.RemoveAllSwap([SenderId](const FHeldReport& Source)
			{
				return Source.Report->Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind &&
					Source.Report->Key.Subject.Id == SenderId;
			});

			for (const FKnowledgeReport& Statement : Statements[SenderIndex])
			{
				if (const int32* FactIndex = FactIndexByKey.Find(Statement.Key))
				{
					Sources.Add({ &Statement, &Statement.Key, *FactIndex, *FactIndex, true });
				}
			}

			TArray<FOffer> Offers;
			TMap<FName, bool> NameableById;
			auto CanName = [this, SenderIndex, &NameableById](const FName FactionId)
			{
				if (const bool* Known = NameableById.Find(FactionId))
				{
					return *Known;
				}

				return NameableById.Add(FactionId, MayName(SenderIndex, FactionId));
			};

			for (const FHeldReport& Source : Sources)
			{
				const FKnowledgeReport& Report = *Source.Report;
				const FFactInfo& Fact = Facts[Source.FactIndex];
				const ERelayPermission Permission =
					FKnowledgeModel::GetRelayPermission(Settings, Report.InformationControl);

				if (
					Permission == ERelayPermission::Closed ||
					(Permission == ERelayPermission::AuthorizedOnly && !Fact.AuthorizedRecipients)
				)
				{
					continue;
				}

				FOffer Offer;
				FKnowledgeIdentity::ForEachGroup(Report, [&](const FName Id)
				{
					if (FactionIds.Contains(Id))
					{
						Offer.Groups.AddUnique(Id);

						if (!CanName(Id))
						{
							Offer.Unnamed.AddUnique(Id);
						}
					}
				});

				// That there is somebody one cannot name says nothing. And who may be told an
				// amount is up to its owner, so without knowing the owner nobody may be.
				if (!Offer.Unnamed.IsEmpty() && (
					Report.Key.FactId == FKnowledgeModel::FactionExistsFactId ||
					(Permission == ERelayPermission::AuthorizedOnly && *Source.OwnKey != Report.Key)))
				{
					continue;
				}

				Offer.bSecretSource = FactionIds.Contains(Report.OriginId) && !CanName(Report.OriginId);
				Offer.Order = Source.Order;
				Offer.PathReliability = Report.PathReliability * Settings.RelayReliability;

				// Passed on so often that nothing is left of it.
				if (Offer.PathReliability <= 0.f)
				{
					continue;
				}

				Offer.Standing = FReportStanding::Relayed(
					Report, Fact.HalfLifeDays, Offer.PathReliability, SenderId, Day);
				Offer.FactIndex = Source.FactIndex;
				Offer.bAnnounced = Source.bAnnounced;
				Offer.OnlyFor = Permission == ERelayPermission::AuthorizedOnly ? Fact.AuthorizedRecipients : nullptr;

				FKnowledgeReport Trust;
				Trust.ObservedDay = Report.ObservedDay;
				Trust.SourceReliability = Report.SourceReliability;
				Trust.PathReliability = Offer.PathReliability;
				Offer.Confidence = FKnowledgeModel::CalculateConfidence(Trust, Fact.HalfLifeDays, Day);

				// Who owns a site is about the owner as well: a faction knows its
				// own territory better than anybody who tells it.
				if (Report.Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind)
				{
					Offer.AboutFactionId = Report.Key.Subject.Id;
				}
				else if (Report.Key.FactId == FKnowledgeModel::SiteOwnerFactId)
				{
					Offer.AboutFactionId = Report.Value.Entity.Id;
				}

				Offers.Add(Offer);
			}

			return Offers;
		}

		/** Lays out what the recipient has, for the many comparisons that follow. */
		void ReadRecipient(const int32 Recipient)
		{
			Held[0].Reset();
			Held[1].Reset();
			Held[0].SetNum(Facts.Num());
			Held[1].SetNum(Facts.Num());
			Floor = FExternalFloor();
			int32 ExternalCount = 0;

			for (const FHeldReport& Entry : HeldByFaction[Recipient])
			{
				const FFactInfo& Fact = Facts[Entry.FactIndex];
				Held[Entry.bAnnounced ? 1 : 0][Entry.FactIndex] =
					FReportStanding(*Entry.Report, Fact.HalfLifeDays);

				if (Fact.bExternal)
				{
					++ExternalCount;
					const float Confidence =
						FKnowledgeModel::CalculateConfidence(*Entry.Report, Fact.HalfLifeDays, Day);

					if (!Floor.IsBeatenBy(Confidence, Entry.Report->ObservedDay, *Entry.OwnKey))
					{
						Floor.Confidence = Confidence;
						Floor.ObservedDay = Entry.Report->ObservedDay;
						Floor.Key = *Entry.OwnKey;
					}
				}
			}

			Floor.bFull = ExternalCount >= Settings.MaxExternalKeysPerObserver;
		}

		bool MayTell(const int32 Recipient, const FOffer& Offer) const
		{
			const FName RecipientId = Factions[Recipient].FactionId;
			const FKnowledgeReport& Report = *Offer.Standing.Report;

			if (
				Report.OriginId == RecipientId ||
				Offer.AboutFactionId == RecipientId ||
				Offer.Unnamed.Contains(RecipientId) ||
				(Offer.bSecretSource && !KnownFactions[Recipient].Contains(Report.OriginId)) ||
				(Offer.OnlyFor && !Offer.OnlyFor->Contains(RecipientId))
			)
			{
				return false;
			}

			return Report.Key.FactId != FKnowledgeModel::SitePresenceFactId ||
				!OccupiedSites.IsValidIndex(Recipient) ||
				!OccupiedSites[Recipient].Contains(Report.Key.Subject.Id);
		}

		/**
		 * True when the recipient would keep the offer over what it has. Two reports that are
		 * equally good are told apart by their contents, so both are read in the recipient's
		 * own words: the real name of an unknown group must not decide.
		 */
		bool WouldReplace(
			const int32 Recipient,
			const FOffer& Offer,
			const FReportStanding& Incumbent,
			TConstArrayView<FName> Named
		) const
		{
			FKnowledgeReport Mine = *Incumbent.Report;
			FKnowledgeReport Theirs = *Offer.Standing.Report;

			for (FKnowledgeReport* Report : { &Mine, &Theirs })
			{
				FKnowledgeIdentity::ForEachGroup(*Report, [&](FName& Id) { Id = NameFor(Recipient, Id, Named); });
			}

			FReportStanding MyStanding = Incumbent;
			FReportStanding TheirStanding = Offer.Standing;
			MyStanding.Report = &Mine;
			TheirStanding.Report = &Theirs;
			return FKnowledgeModel::WouldReplace(TheirStanding, MyStanding);
		}

		/** One meeting: the most useful reports, as many as there is time for. */
		void Deliver(
			const int32 Recipient,
			TConstArrayView<FOffer> Offers,
			FKnowledgeInbox& Inbox
		) const
		{
			// The least useful one is on top, ready to make room for a better one.
			TArray<FRankedOffer> Chosen;
			auto LeastUsefulFirst = [](const FRankedOffer& Left, const FRankedOffer& Right)
			{
				return IsMoreUseful(Right, Left);
			};

			TArray<FName, TInlineAllocator<2>> Named;

			for (const FOffer& Offer : Offers)
			{
				Named.Reset();

				for (const FName& GroupId : Offer.Groups)
				{
					if (GroupId != Factions[Recipient].FactionId &&
						!KnownFactions[Recipient].Contains(GroupId) && !Offer.Unnamed.Contains(GroupId))
					{
						Named.Add(GroupId);
					}
				}

				const FReportStanding& Incumbent = Held[Offer.bAnnounced ? 1 : 0][Offer.FactIndex];
				const FFactInfo& Fact = Facts[Offer.FactIndex];
				FRankedOffer Ranked;
				Ranked.Offer = &Offer;

				// Having seen a group is not the same as being told who it is.
				Ranked.bMissing = Incumbent.Report == nullptr ||
					(!Named.IsEmpty() && Fact.Key.FactId == FKnowledgeModel::FactionExistsFactId);

				if (Ranked.bMissing)
				{
					// Something that would be forgotten on arrival is not worth saying.
					if (Fact.bExternal && Floor.bFull)
					{
						FFactKey Key = Fact.Key;

						if (Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind)
						{
							Key.Subject.Id = NameFor(Recipient, Key.Subject.Id, Named);
						}

						if (!Floor.IsBeatenBy(Offer.Confidence, Offer.Standing.Report->ObservedDay, Key))
						{
							continue;
						}
					}
				}
				else if (Offer.Groups.IsEmpty() || Offer.Standing.Strength != Incumbent.Strength
					? FKnowledgeModel::WouldReplace(Offer.Standing, Incumbent)
					: WouldReplace(Recipient, Offer, Incumbent, Named))
				{
					Ranked.HeldDay = Incumbent.Report->ObservedDay;
				}
				else
				{
					continue;
				}

				if (
					!MayTell(Recipient, Offer) ||
					(Chosen.Num() >= Settings.ReportsPerContact && !IsMoreUseful(Ranked, Chosen.HeapTop()))
				)
				{
					continue;
				}

				Chosen.HeapPush(Ranked, LeastUsefulFirst);

				if (Chosen.Num() > Settings.ReportsPerContact)
				{
					Chosen.HeapPopDiscard(LeastUsefulFirst);
				}
			}

			for (const FRankedOffer& Ranked : Chosen)
			{
				FKnowledgeReport Report = *Ranked.Offer->Standing.Report;
				Report.PathReliability = Ranked.Offer->PathReliability;
				Report.Hops = Ranked.Offer->Standing.Hops;
				Report.ViaId = Ranked.Offer->Standing.ViaId;
				Report.ReceivedDay = Day;
				FKnowledgeModel::AppendImpliedIdentities(Report, Factions[Recipient].FactionId, Inbox.Reports);

				auto IsNews = [&](const FName FactionId)
				{
					return FactionId != Factions[Recipient].FactionId &&
						!KnownFactions[Recipient].Contains(FactionId) &&
						!Ranked.Offer->Unnamed.Contains(FactionId);
				};

				for (const FName& GroupId : Ranked.Offer->Groups)
				{
					if (IsNews(GroupId))
					{
						Inbox.Named.Add(GroupId);
					}
				}

				for (const FName& NamedId : FKnowledgeIdentity::FindIncidentalNames(
					Report, FactionIds, !Facts[Ranked.Offer->FactIndex].bExternal))
				{
					if (IsNews(NamedId))
					{
						Inbox.Named.Add(NamedId);
						FKnowledgeIdentity::AppendExistence(Report, NamedId, Inbox.Reports);
					}
				}

				Inbox.Reports.Add(MoveTemp(Report));
			}
		}

		TConstArrayView<FFactionInstanceState> Factions;
		TConstArrayView<TSet<FName>> KnownFactions;
		const TMap<FName, FUnknownGroups>& UnknownGroups;
		TConstArrayView<TSet<FName>> OccupiedSites;
		const FKnowledgeSettings& Settings;
		const int32 Day;

		TSet<FName> FactionIds;
		TMap<FName, int32> IndexById;
		TArray<TArray<FHeldReport>> HeldByFaction;

		/** Copies of reports about unknown groups, with the real factions in them. */
		TIndirectArray<FKnowledgeReport> TranslatedReports;
		TArray<TArray<FKnowledgeReport>> Statements;
		TArray<FFactInfo> Facts;
		TMap<FFactKey, int32> FactIndexByKey;

		/** The current recipient's evidence and announcements, by fact index. */
		TArray<FReportStanding> Held[2];
		FExternalFloor Floor;
	};
}

TArray<FKnowledgeInbox> FKnowledgeSharing::Exchange(
	TConstArrayView<FFactionInstanceState> Factions,
	TConstArrayView<TSet<FName>> KnownFactions,
	const TMap<FName, FUnknownGroups>& UnknownGroups,
	TConstArrayView<TSet<FName>> OccupiedSites,
	TConstArrayView<FKnowledgeContact> Contacts,
	const FKnowledgeSettings& Settings,
	const int32 Day
)
{
	if (Contacts.IsEmpty() || Settings.RelayReliability <= 0.f || Settings.ReportsPerContact <= 0)
	{
		TArray<FKnowledgeInbox> Nothing;
		Nothing.SetNum(Factions.Num());
		return Nothing;
	}

	return LivingWorldSharing::FExchange(
		Factions, KnownFactions, UnknownGroups, OccupiedSites, Settings, Day).Run(Contacts);
}
