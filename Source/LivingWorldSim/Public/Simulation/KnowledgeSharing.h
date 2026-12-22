#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/FactionTypes.h"
#include "Types/KnowledgeTypes.h"

/**
 * One faction able to tell another something today. Directed: the way back is a
 * contact of its own. Indices refer to the factions given to the exchange.
 */
struct LIVINGWORLDSIM_API FKnowledgeContact
{
	int32 SenderIndex = INDEX_NONE;
	int32 RecipientIndex = INDEX_NONE;
};

/** What one faction is told today. Names real factions, also where nobody could say the name. */
struct LIVINGWORLDSIM_API FKnowledgeInbox
{
	TArray<FKnowledgeReport> Reports;

	/** Factions whose name it was told. Others in Reports stay unknown groups to it. */
	TSet<FName> Named;
};

/**
 * What factions tell each other when they meet. Automatic and truthful: a sender
 * passes on what it believes, within what the subject of the information allows.
 *
 *  - Everybody speaks from the book of the evening before, so a report travels
 *    one meeting a day. The only news of the same day is what a faction
 *    announces about itself.
 *  - A copy keeps its origin, date, method and control level, and loses trust.
 *  - Permission is checked for every copy, against the recipient at hand. Being
 *    allowed to know something is not being allowed to spread it.
 *  - Nobody is told about itself, or its own observations.
 *  - Speaking about a faction by name tells the listener who that is. A speaker that does
 *    not know the name, or may not say it, describes the group instead: the listener takes
 *    it for the group it calls so itself. A report from a source that may not be named is
 *    not passed on at all.
 *
 * This service never sees the map, units or sites. Who meets whom is decided by
 * FKnowledgeObservation.
 */
class LIVINGWORLDSIM_API FKnowledgeSharing
{
public:
	/**
	 * Today's incoming reports for each faction, in the order of Factions. Changes
	 * nothing: the caller merges them once everybody's are known.
	 *
	 * KnownFactions holds, per faction, whom it knew by name yesterday evening, and
	 * UnknownGroups what it calls the others. Contacts are only between factions that know
	 * each other.
	 *
	 * OccupiedSites holds, per faction, the sites where it has units today. A
	 * report that somebody is there might be about those units, and the faction
	 * sees the place itself, so it is not told.
	 */
	static TArray<FKnowledgeInbox> Exchange(
		TConstArrayView<FFactionInstanceState> Factions,
		TConstArrayView<TSet<FName>> KnownFactions,
		const TMap<FName, FUnknownGroups>& UnknownGroups,
		TConstArrayView<TSet<FName>> OccupiedSites,
		TConstArrayView<FKnowledgeContact> Contacts,
		const FKnowledgeSettings& Settings,
		int32 Day
	);
};
