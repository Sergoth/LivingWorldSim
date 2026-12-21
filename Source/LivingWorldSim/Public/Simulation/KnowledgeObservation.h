#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/KnowledgeTypes.h"
#include "Types/SimulationState.h"

class UScenarioDefinition;
class UStatDefinition;
class UUnitDefinition;

/**
 * What factions learn just by being somewhere. This is the only knowledge
 * service that reads the real world, and all it gives back is dated reports in
 * each observer's own book.
 *
 * One pass serves everybody: it copies what can be seen, works out every
 * faction's reports from that copy, and only then merges them. The order of
 * factions, sites, units and connections therefore never matters.
 *
 *  - A presence is a site the faction owns or has units at, assigned or not.
 *  - From a presence it sees that site, and with a sight stat also sites along
 *    the ways out. Each seen site gives its exits, its owner, and whether
 *    somebody else's units are there, but not whose.
 *  - Meeting a faction within the contact cost says who it is. If the units met
 *    are in view, the unidentified group becomes an identified one.
 *  - Sharing a site with a faction shows what kind of faction it is.
 */
class LIVINGWORLDSIM_API FKnowledgeObservation
{
public:
	/** Today's observation for every faction, dated State.SimulatedDayCount. */
	static void ObserveDay(
		TConstArrayView<TObjectPtr<UUnitDefinition>> Units,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		FLivingWorldSimulationState& State
	);

	/**
	 * The first observation, on day zero. Every faction also knows the site it
	 * starts at, even without owning it or having units there.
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
};
