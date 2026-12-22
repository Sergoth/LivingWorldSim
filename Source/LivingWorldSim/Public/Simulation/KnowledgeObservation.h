#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Simulation/KnowledgeExploration.h"
#include "Types/KnowledgeTypes.h"
#include "Types/SimulationState.h"

class UScenarioDefinition;
class UStatDefinition;
class UUnitDefinition;

/**
 * What factions learn just by being somewhere, and who meets whom. This is the
 * only knowledge service that reads the map and the units, and all it gives back
 * is dated reports in each observer's own book.
 *
 * One pass serves everybody: it copies what can be seen, works out every
 * faction's reports from that copy, lets those who met exchange yesterday's
 * reports through FKnowledgeSharing, and only then merges everything. The order of
 * factions, sites, units and connections therefore never matters.
 *
 *  - A presence is a site the faction owns or has units at, assigned or not.
 *  - From a presence it sees that site, and with a sight stat also sites along
 *    the ways out. Each seen site gives its exits, its owner, and whether
 *    somebody else's units are there, but not whose.
 *  - Meeting a faction within the contact cost says who it is. If the units met
 *    are in view, the unidentified group becomes an identified one.
 *  - Sharing a site with a faction shows what kind of faction it is.
 *  - Two factions talk only when both noticed each other that day, and each only
 *    if its own people can reach the other within the contact cost. Units that
 *    hide are therefore neither told anything nor heard from until found.
 *  - A survey that ended yesterday is resolved here too. It follows its planned way
 *    on the real map and reports what a look around shows: the ways out, the owner,
 *    and that somebody's units are there, but not whose. Units that hide are left
 *    out without a word. If the way is broken it reports the ways out where it stopped.
 *  - An investigation that ended yesterday travels the same way, or looks from afar.
 *    At the site it recognises whoever it finds, corrects traces of units that are
 *    not there, and measures the one it was sent for, or everybody if it was sent to
 *    look at units nobody had recognised. The amount is the real one on that morning.
 *  - What a faction could only see or meet through units that hide is as guarded
 *    as those units, so that passing it on does not give them away.
 */
class LIVINGWORLDSIM_API FKnowledgeObservation
{
public:
	/**
	 * Today's observation and exchange for every faction, dated State.SimulatedDayCount.
	 * OutSurveys, if given, receives how each survey and investigation due today ended, for logs.
	 */
	static void ObserveDay(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		FLivingWorldSimulationState& State,
		TArray<FSurveyOutcome>* OutSurveys = nullptr
	);

	/**
	 * The first observation, on day zero. Every faction also knows the site it
	 * starts at, even without owning it or having units there. Nothing is
	 * exchanged yet: there is no yesterday to talk about.
	 */
	static void ObserveScenarioStart(
		const UScenarioDefinition& Scenario,
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		FLivingWorldSimulationState& State
	);

	/**
	 * Spends effort on one reading. Returns true when the reading is complete:
	 * the caller then samples the current value, and the next reading starts from
	 * zero. Until then nothing about the subject may reach the observer.
	 */
	static bool AddDiscoveryEffort(
		FDiscoveryLedger& Ledger,
		const FDiscoveryEffortKey& Key,
		int32 Effort,
		int32 RequiredEffort,
		int32 Day
	);

	/**
	 * Drops unfinished work that a report received on Day has answered: one that
	 * was believed, and that describes the subject no earlier than the work began.
	 * Only independent evidence counts, never an announcement. Work on somebody's
	 * hidden units continues, because no report says whose presence it is about.
	 */
	static void DropAnsweredEffort(
		FDiscoveryLedger& Ledger,
		const FKnowledgeBook& Book,
		int32 Day
	);
};
