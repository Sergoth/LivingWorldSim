#include "Simulation/KnowledgeSharing.h"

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
		const FKnowledgeReport* Report = nullptr;

		/** Position of the fact in the fixed order of facts. */
		int32 FactIndex = INDEX_NONE;

		bool bAnnounced = false;
	};

	/** A report the sender may pass on to somebody, as the recipient would hold it. */
	struct FOffer
	{
		FReportStanding Standing;
		float PathReliability = 0.f;
		float Confidence = 0.f;
		int32 FactIndex = INDEX_NONE;
		bool bAnnounced = false;

		/** Set when only these factions may be told. */
		const TArray<FName>* OnlyFor = nullptr;

		/** The faction that needs no report about this, because it is about itself. */
		FName AboutFactionId = NAME_None;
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
		int32 FactIndex = INDEX_NONE;

		bool IsBeatenBy(const float OtherConfidence, const int32 OtherDay, const int32 OtherFact) const
		{
			if (OtherConfidence != Confidence)
			{
				return OtherConfidence > Confidence;
			}

			return OtherDay != ObservedDay ? OtherDay > ObservedDay : OtherFact < FactIndex;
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

		if (Left.Offer->FactIndex != Right.Offer->FactIndex)
		{
			return Left.Offer->FactIndex < Right.Offer->FactIndex;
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
			TConstArrayView<TSet<FName>> InOccupiedSites,
			const FKnowledgeSettings& InSettings,
			const int32 InDay
		)
			: Factions(InFactions)
			, OccupiedSites(InOccupiedSites)
			, Settings(InSettings)
			, Day(InDay)
		{
			for (const FFactionInstanceState& Faction : Factions)
			{
				Statements.Add(MakeStatements(Faction, Settings, Day));
			}

			IndexFacts();
		}

		TArray<TArray<FKnowledgeReport>> Run(TConstArrayView<FKnowledgeContact> Contacts)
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

			TArray<TArray<FKnowledgeReport>> Inboxes;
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
		/** Lists every fact anybody could mention today, in a fixed order. */
		void IndexFacts()
		{
			TSet<FFactKey> Keys;

			for (int32 Index = 0; Index < Factions.Num(); ++Index)
			{
				for (const TPair<FFactKey, FKnowledgeReport>& Claim : Factions[Index].Knowledge.Claims)
				{
					Keys.Add(Claim.Key);
				}

				for (const TPair<FFactKey, FKnowledgeReport>& Claim : Factions[Index].Knowledge.Announcements)
				{
					Keys.Add(Claim.Key);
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

		TArray<FHeldReport> ListHeld(const FKnowledgeBook& Book) const
		{
			TArray<FHeldReport> Entries;
			Entries.Reserve(Book.Claims.Num() + Book.Announcements.Num());

			for (const TMap<FFactKey, FKnowledgeReport>* Collection : { &Book.Claims, &Book.Announcements })
			{
				for (const TPair<FFactKey, FKnowledgeReport>& Claim : *Collection)
				{
					if (const int32* FactIndex = FactIndexByKey.Find(Claim.Key))
					{
						Entries.Add({ &Claim.Value, *FactIndex, Collection == &Book.Announcements });
					}
				}
			}

			return Entries;
		}

		/** Everything the sender may tell at least somebody. */
		TArray<FOffer> MakeOffers(const int32 SenderIndex) const
		{
			const FName SenderId = Factions[SenderIndex].FactionId;
			TArray<FHeldReport> Sources = ListHeld(Factions[SenderIndex].Knowledge);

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
					Sources.Add({ &Statement, *FactIndex, true });
				}
			}

			TArray<FOffer> Offers;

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

			for (const FHeldReport& Entry : ListHeld(Factions[Recipient].Knowledge))
			{
				const FFactInfo& Fact = Facts[Entry.FactIndex];
				Held[Entry.bAnnounced ? 1 : 0][Entry.FactIndex] =
					FReportStanding(*Entry.Report, Fact.HalfLifeDays);

				if (Fact.bExternal)
				{
					++ExternalCount;
					const float Confidence =
						FKnowledgeModel::CalculateConfidence(*Entry.Report, Fact.HalfLifeDays, Day);

					if (!Floor.IsBeatenBy(Confidence, Entry.Report->ObservedDay, Entry.FactIndex))
					{
						Floor.Confidence = Confidence;
						Floor.ObservedDay = Entry.Report->ObservedDay;
						Floor.FactIndex = Entry.FactIndex;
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
				(Offer.OnlyFor && !Offer.OnlyFor->Contains(RecipientId))
			)
			{
				return false;
			}

			return Report.Key.FactId != FKnowledgeModel::SitePresenceFactId ||
				!OccupiedSites.IsValidIndex(Recipient) ||
				!OccupiedSites[Recipient].Contains(Report.Key.Subject.Id);
		}

		/** One meeting: the most useful reports, as many as there is time for. */
		void Deliver(
			const int32 Recipient,
			TConstArrayView<FOffer> Offers,
			TArray<FKnowledgeReport>& Inbox
		) const
		{
			// The least useful one is on top, ready to make room for a better one.
			TArray<FRankedOffer> Chosen;
			auto LeastUsefulFirst = [](const FRankedOffer& Left, const FRankedOffer& Right)
			{
				return IsMoreUseful(Right, Left);
			};

			for (const FOffer& Offer : Offers)
			{
				const FReportStanding& Incumbent = Held[Offer.bAnnounced ? 1 : 0][Offer.FactIndex];
				const FFactInfo& Fact = Facts[Offer.FactIndex];
				FRankedOffer Ranked;
				Ranked.Offer = &Offer;
				Ranked.bMissing = Incumbent.Report == nullptr;

				if (Ranked.bMissing)
				{
					// Something that would be forgotten on arrival is not worth saying.
					if (Fact.bExternal && Floor.bFull && !Floor.IsBeatenBy(
						Offer.Confidence, Offer.Standing.Report->ObservedDay, Offer.FactIndex))
					{
						continue;
					}
				}
				else if (FKnowledgeModel::WouldReplace(Offer.Standing, Incumbent, Fact.HalfLifeDays))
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
				FKnowledgeModel::AppendImpliedIdentities(Report, Factions[Recipient].FactionId, Inbox);
				Inbox.Add(MoveTemp(Report));
			}
		}

		TConstArrayView<FFactionInstanceState> Factions;
		TConstArrayView<TSet<FName>> OccupiedSites;
		const FKnowledgeSettings& Settings;
		const int32 Day;

		TArray<TArray<FKnowledgeReport>> Statements;
		TArray<FFactInfo> Facts;
		TMap<FFactKey, int32> FactIndexByKey;

		/** The current recipient's evidence and announcements, by fact index. */
		TArray<FReportStanding> Held[2];
		FExternalFloor Floor;
	};
}

TArray<TArray<FKnowledgeReport>> FKnowledgeSharing::Exchange(
	TConstArrayView<FFactionInstanceState> Factions,
	TConstArrayView<TSet<FName>> OccupiedSites,
	TConstArrayView<FKnowledgeContact> Contacts,
	const FKnowledgeSettings& Settings,
	const int32 Day
)
{
	if (Contacts.IsEmpty() || Settings.RelayReliability <= 0.f || Settings.ReportsPerContact <= 0)
	{
		TArray<TArray<FKnowledgeReport>> Nothing;
		Nothing.SetNum(Factions.Num());
		return Nothing;
	}

	return LivingWorldSharing::FExchange(Factions, OccupiedSites, Settings, Day).Run(Contacts);
}
