#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/KnowledgeIdentity.h"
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
 *    the ways out. Each seen site gives its exits, which group holds it and which
 *    groups have units there.
 *  - Seeing a group never says who it is. Unless the observer knows it already, it
 *    appears in the book under a stand-in, see FKnowledgeIdentity.
 *  - Sharing a site with a faction one knows shows what kind of faction it is.
 *  - Two factions talk only when they know each other, both noticed the other that
 *    day, and only in a direction in which the speaker's people can reach the other
 *    within the contact cost. Units that hide are therefore neither told anything nor
 *    heard from until found.
 *  - A survey that ended yesterday is resolved here too. It follows its planned way
 *    on the real map and reports what a look around shows: the ways out, the owner
 *    and whose units are there. Units that hide are left out without a word. If the way is broken it reports the ways out where it stopped.
 *  - An investigation that ended yesterday travels the same way, or looks from afar.
 *    At the site it takes a close look at whoever is there, corrects traces of units that
 *    are not, and measures the one it was sent for, or everybody if it was sent to look
 *    at units nobody had a word for. The amount is the real one on that morning.
 *  - A contact that ended yesterday does the same, but instead of measuring anything it
 *    finds out who the group is. If the others notice, they learn who came.
 *  - What a faction could only see or meet through units that hide is as guarded
 *    as those units, so that passing it on does not give them away.
 */
class LIVINGWORLDSIM_API FKnowledgeObservation
{
public:
	/**
	 * Today's observation and exchange for every faction, dated State.SimulatedDayCount.
	 * OutSurveys, if given, receives how each piece of work due today ended, for logs.
	 * OutIdentified receives which unknown groups got a name, for plans that still use the
	 * stand-in.
	 */
	static void ObserveDay(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		FLivingWorldSimulationState& State,
		TArray<FSurveyOutcome>* OutSurveys = nullptr,
		TArray<FIdentification>* OutIdentified = nullptr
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
