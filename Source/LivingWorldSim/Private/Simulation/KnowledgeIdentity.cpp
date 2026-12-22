#include "Simulation/KnowledgeIdentity.h"

#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/UnitDefinition.h"
#include "Hash/CityHash.h"
#include "Simulation/KnowledgeModel.h"

namespace LivingWorldIdentity
{
	/** No scenario with knowledge on may start a faction whose ID begins like this. */
	static const TCHAR* const StandInPrefix = TEXT("Unknown.");

	static bool IsFaction(const FSubjectRef& Subject)
	{
		return Subject.Kind == FKnowledgeModel::FactionSubjectKind && !Subject.Id.IsNone();
	}

	static bool IsExistence(const FKnowledgeReport& Report)
	{
		return Report.Key.FactId == FKnowledgeModel::FactionExistsFactId;
	}

	/** Something the faction saw for itself. Seeing somebody never says who it is. */
	static bool IsOwnLook(const FKnowledgeReport& Report)
	{
		return Report.Hops == 0 && (
			Report.Method == EObservationMethod::Local ||
			Report.Method == EObservationMethod::Survey ||
			Report.Method == EObservationMethod::Investigation);
	}

	static uint64 HashText(const FString& Text)
	{
		const FTCHARToUTF8 Bytes(*Text);
		return CityHash64(Bytes.Get(), static_cast<uint32>(Bytes.Length()));
	}

	/**
	 * Names for groups seen for the first time. Two seen on one morning need an order that
	 * tells nothing, so it comes from a scrambled key and not from the ID or the list of
	 * factions. The ID decides only between factions that start exactly alike in every
	 * respect, where there is nothing else to tell them apart by.
	 */
	static void NameStrangers(
		const FLivingWorldSimulationState& State,
		const FName ObserverId,
		const TSet<FName>& Strangers,
		FUnknownGroups& Groups,
		TMap<FName, FName>& OutNewNames
	)
	{
		struct FStranger
		{
			uint64 Key = 0;
			FName Id;
		};

		TArray<FStranger> Ordered;
		const uint64 Scramble = HashText(ObserverId.ToString().ToLower());

		for (const FName& Id : Strangers)
		{
			const FFactionInstanceState* Faction = State.Factions.FindByPredicate(
				[Id](const FFactionInstanceState& Candidate) { return Candidate.FactionId == Id; });
			Ordered.Add({ CityHash128to64({ Faction ? Faction->BannerKey : 0, Scramble }), Id });
		}

		Ordered.Sort([](const FStranger& Left, const FStranger& Right)
		{
			return Left.Key != Right.Key ? Left.Key < Right.Key : Left.Id.ToString() < Right.Id.ToString();
		});

		for (const FStranger& Stranger : Ordered)
		{
			const FName StandIn = FKnowledgeIdentity::MakeStandIn(++Groups.LastNumber);
			Groups.StandInByFaction.Add(Stranger.Id, StandIn);
			OutNewNames.Add(Stranger.Id, StandIn);
		}
	}

	/** Takes everything out of a collection that uses an old name, and hands it back with the new one. */
	static void TakeRenamed(
		TMap<FFactKey, FKnowledgeReport>& Held,
		const TMap<FName, FName>& NewNames,
		TArray<FKnowledgeReport>& OutRenamed
	)
	{
		for (auto Entry = Held.CreateIterator(); Entry; ++Entry)
		{
			bool bRenamed = false;
			FKnowledgeReport& Report = Entry.Value();
			FKnowledgeIdentity::ForEachGroup(Report, [&NewNames, &bRenamed](FName& Id)
			{
				if (const FName* NewName = NewNames.Find(Id))
				{
					Id = *NewName;
					bRenamed = true;
				}
			});

			if (bRenamed)
			{
				OutRenamed.Add(MoveTemp(Report));
				Entry.RemoveCurrent();
			}
		}
	}

	static void RenameWork(FDiscoveryLedger& Ledger, const TMap<FName, FName>& NewNames)
	{
		TArray<TPair<FDiscoveryEffortKey, FDiscoveryEffort>> Renamed;

		for (auto Entry = Ledger.Entries.CreateIterator(); Entry; ++Entry)
		{
			FDiscoveryEffortKey Key = Entry.Key();
			const FName* NewName = IsFaction(Key.Fact.Subject) ? NewNames.Find(Key.Fact.Subject.Id) : nullptr;

			if (!NewName)
			{
				continue;
			}

			Key.ControllerId = Key.ControllerId == Key.Fact.Subject.Id ? *NewName : Key.ControllerId;
			Key.Fact.Subject.Id = *NewName;

			// Finding out who somebody is ends with knowing it, however one came to know.
			if (Key.Fact.FactId != FKnowledgeModel::FactionIdentityFactId || FKnowledgeIdentity::IsStandIn(*NewName))
			{
				Renamed.Emplace(Key, Entry.Value());
			}

			Entry.RemoveCurrent();
		}

		for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry : Renamed)
		{
			Ledger.Entries.Add(Entry.Key, Entry.Value);
		}
	}

	static void RenameJobs(
		FLivingWorldSimulationState& State,
		FFactionInstanceState& Faction,
		const TMap<FName, FName>& NewNames
	)
	{
		auto Rename = [&NewNames](FKnowledgeJob& Job)
		{
			if (const FName* NewName = NewNames.Find(Job.SubjectId))
			{
				Job.SubjectId = *NewName;
			}
		};

		for (FActiveFactionAction& Active : Faction.ActiveActions)
		{
			Rename(Active.KnowledgeJob);
		}

		for (FPendingObservation& Pending : State.Knowledge.PendingObservations)
		{
			if (Pending.ObserverId == Faction.FactionId)
			{
				Rename(Pending.Job);
			}
		}
	}
}

bool FKnowledgeIdentity::IsStandIn(const FName Id)
{
	return Id.ToString().StartsWith(LivingWorldIdentity::StandInPrefix);
}

FName FKnowledgeIdentity::MakeStandIn(const int32 Number)
{
	return FName(*FString::Printf(TEXT("%s%d"), LivingWorldIdentity::StandInPrefix, Number));
}

FName FKnowledgeIdentity::FindFaction(const FUnknownGroups* Groups, const FName Id)
{
	const FName* Found = Groups ? Groups->StandInByFaction.FindKey(Id) : nullptr;
	return Found ? *Found : Id;
}

TSet<FName> FKnowledgeIdentity::FindKnownFactions(
	const FKnowledgeBook& Book,
	const TSet<FName>& FactionIds,
	const FName ObserverId
)
{
	TSet<FName> Known;
	auto Add = [&Known, &FactionIds, ObserverId](const FName Id)
	{
		// Checked against the list, so that stand-ins and sources that are no factions drop out.
		if (Id != ObserverId && !Known.Contains(Id) && FactionIds.Contains(Id))
		{
			Known.Add(Id);
		}
	};

	for (const TMap<FFactKey, FKnowledgeReport>* Collection : { &Book.Claims, &Book.Announcements })
	{
		for (const TPair<FFactKey, FKnowledgeReport>& Held : *Collection)
		{
			ForEachGroup(Held.Value, Add);
			Add(Held.Value.OriginId);
			Add(Held.Value.ViaId);
		}
	}

	return Known;
}

uint64 FKnowledgeIdentity::MakeBannerKey(const FScenarioFactionStart& Start)
{
	// Everything a faction starts with except its ID and its name. Reports and permissions
	// are left out too, because they name other factions.
	TArray<FString> Parts;

	for (const FScenarioUnitStart& Unit : Start.StartingUnits)
	{
		Parts.Add(FString::Printf(TEXT("U|%s|%.9g"),
			Unit.UnitDefinition ? *Unit.UnitDefinition->UnitTypeId.ToString() : TEXT(""), Unit.StartingCount));
	}

	for (const FScenarioFactionResourceStart& Resource : Start.StartingResources)
	{
		Parts.Add(FString::Printf(TEXT("R|%s|%.9g"),
			Resource.ResourceDefinition ? *Resource.ResourceDefinition->ResourceId.ToString() : TEXT(""),
			Resource.StartingAmount));
	}

	for (const FGameplayTag& Tag : Start.EntityTags)
	{
		Parts.Add(TEXT("T|") + Tag.ToString());
	}

	for (const FInformationControlOverride& Guard : Start.InformationControls)
	{
		Parts.Add(FString::Printf(TEXT("G|%s|%d"),
			*Guard.FactId.ToString(), static_cast<int32>(Guard.InformationControl)));
	}

	for (const FMetricDisclosure& Row : Start.Disclosure)
	{
		Parts.Add(FString::Printf(TEXT("D|%s|%d"), *Row.FactId.ToString(), static_cast<int32>(Row.Mode)));
	}

	// The order in which somebody typed the lists must not matter.
	Parts.Sort();
	Parts.Add(FString::Printf(TEXT("S|%s|%d|%s|%.9g"), *Start.StartingSiteId.ToString(),
		Start.bClaimsStartingSite ? 1 : 0, *Start.FactionType.ToString(), Start.Curiosity));
	return LivingWorldIdentity::HashText(FString::Join(Parts, TEXT("\n")).ToLower());
}

void FKnowledgeIdentity::AppendExistence(
	const FKnowledgeReport& NamedIn,
	const FName FactionId,
	TArray<FKnowledgeReport>& InOutReports
)
{
	// Copied first: NamedIn may be an element of the array that is about to grow.
	FKnowledgeReport Existence = NamedIn;
	Existence.Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
	Existence.Key.Subject.Id = FactionId;
	Existence.Key.FactId = FKnowledgeModel::FactionExistsFactId;
	Existence.Value = FFactValue();
	Existence.Value.Kind = EFactValue::Bool;
	Existence.Value.bValue = true;

	// An announcement never vouches for more than the amount it states, and would be filed
	// with the announcements. That its speaker exists is simply true.
	if (Existence.Method == EObservationMethod::Broadcast)
	{
		Existence.Method = EObservationMethod::External;
	}

	InOutReports.Add(MoveTemp(Existence));
}

TArray<FName> FKnowledgeIdentity::FindIncidentalNames(
	const FKnowledgeReport& Report,
	const TSet<FName>& FactionIds,
	const bool bBuiltInFact
)
{
	TArray<FName> Names;

	if (FactionIds.Contains(Report.OriginId))
	{
		Names.Add(Report.OriginId);
	}

	// Built-in facts about a group either say themselves that it exists or are never
	// forgotten. A designer fact can be, when a faction holds too many.
	if (!bBuiltInFact)
	{
		ForEachGroup(Report, [&Names, &FactionIds](const FName Id)
		{
			if (FactionIds.Contains(Id))
			{
				Names.AddUnique(Id);
			}
		});
	}

	return Names;
}

void FKnowledgeIdentity::Admit(
	FLivingWorldSimulationState& State,
	const int32 FactionIndex,
	const TSet<FName>& FactionIds,
	const TSet<FName>& KnownBefore,
	const TSet<FName>& Told,
	TArray<FKnowledgeReport>& InOutReports,
	TArray<FIdentification>* OutIdentified
)
{
	using namespace LivingWorldIdentity;

	FFactionInstanceState& Faction = State.Factions[FactionIndex];
	const FName SelfId = Faction.FactionId;
	FUnknownGroups& Groups = State.Knowledge.UnknownGroupsByObserver.FindOrAdd(SelfId);
	TMap<FName, FName> NewNames;
	TArray<FIdentification> Identified;

	for (const FName& FactionId : Told)
	{
		FName StandIn;

		if (Groups.StandInByFaction.RemoveAndCopyValue(FactionId, StandIn))
		{
			NewNames.Add(StandIn, FactionId);
			Identified.Add({ SelfId, StandIn, FactionId });
		}
	}

	TSet<FName> Strangers;
	auto IsStranger = [&](const FName Id)
	{
		// A designer fact may name a faction that does not take part. Nobody can see that one.
		return FactionIds.Contains(Id) && Id != SelfId && !KnownBefore.Contains(Id) && !Told.Contains(Id);
	};

	for (const FKnowledgeReport& Report : InOutReports)
	{
		ForEachGroup(Report, [&](const FName Id)
		{
			if (IsStranger(Id) && !Groups.StandInByFaction.Contains(Id))
			{
				Strangers.Add(Id);
			}
		});
	}

	if (!Strangers.IsEmpty())
	{
		NameStrangers(State, SelfId, Strangers, Groups, NewNames);
	}

	for (FKnowledgeReport& Report : InOutReports)
	{
		ForEachGroup(Report, [&](FName& Id)
		{
			if (IsStranger(Id))
			{
				Id = Groups.StandInByFaction[Id];
			}
		});
	}

	TArray<FKnowledgeReport> Renamed;

	if (!NewNames.IsEmpty())
	{
		TakeRenamed(Faction.Knowledge.Claims, NewNames, Renamed);
		TakeRenamed(Faction.Knowledge.Announcements, NewNames, Renamed);
		RenameWork(State.Knowledge.EffortByObserver.FindOrAdd(SelfId), NewNames);
		RenameJobs(State, Faction, NewNames);
	}

	// How far the faction trusts that it knows who somebody is depends on the contact or on
	// whoever told it. Seeing the group before or again adds nothing to that, so its own
	// look counts only while there is nothing else.
	TSet<FName> Settled;

	for (const FKnowledgeReport& Report : InOutReports)
	{
		if (IsExistence(Report) && !IsOwnLook(Report))
		{
			Settled.Add(Report.Key.Subject.Id);
		}
	}

	Renamed.RemoveAll([&Settled](const FKnowledgeReport& Report)
	{
		return IsExistence(Report) && Settled.Contains(Report.Key.Subject.Id);
	});

	for (const FKnowledgeReport& Report : Renamed)
	{
		if (IsExistence(Report))
		{
			Settled.Add(Report.Key.Subject.Id);
		}
	}

	InOutReports.RemoveAll([&Settled, &Faction](const FKnowledgeReport& Report)
	{
		return IsExistence(Report) && IsOwnLook(Report) &&
			(Settled.Contains(Report.Key.Subject.Id) || Faction.Knowledge.Claims.Contains(Report.Key));
	});
	InOutReports.Append(MoveTemp(Renamed));

	if (OutIdentified)
	{
		Identified.Sort([](const FIdentification& Left, const FIdentification& Right)
		{
			return Left.StandInId.ToString() < Right.StandInId.ToString();
		});
		OutIdentified->Append(Identified);
	}
}

bool FKnowledgeIdentity::MakeReportedContact(
	const FLivingWorldSimulationState& State,
	const FName ObserverId,
	const FName TargetId,
	const bool bNoticed,
	const float Reliability,
	FReportedContact& OutContact,
	FString& OutError
)
{
	OutContact = FReportedContact();
	OutError.Reset();

	if (!State.Knowledge.bEnabled)
	{
		OutError = TEXT("The scenario runs without knowledge, so everybody knows everybody.");
		return false;
	}

	for (const FName& Id : { ObserverId, TargetId })
	{
		if (!State.Factions.ContainsByPredicate(
			[Id](const FFactionInstanceState& Faction) { return Faction.FactionId == Id; }))
		{
			OutError = FString::Printf(TEXT("There is no faction '%s'."), *Id.ToString());
			return false;
		}
	}

	if (ObserverId == TargetId)
	{
		OutError = FString::Printf(TEXT("Faction '%s' cannot get in contact with itself."), *ObserverId.ToString());
		return false;
	}

	if (!FMath::IsFinite(Reliability) || Reliability <= 0.f || Reliability > 1.f)
	{
		OutError = TEXT("A contact needs a Reliability above 0 and at most 1.");
		return false;
	}

	OutContact.ObserverId = ObserverId;
	OutContact.TargetId = TargetId;
	OutContact.bNoticed = bNoticed;
	OutContact.Reliability = Reliability;
	OutContact.ObservedDay = State.SimulatedDayCount;
	OutContact.DueDay = State.SimulatedDayCount + 1;
	return true;
}
