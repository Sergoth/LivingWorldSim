#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/FactionTypes.h"
#include "Types/KnowledgeQueryTypes.h"

class UEvaluationRuleDefinition;
struct FExplorationView;

/**
 * Answers questions about one faction's knowledge, for game code and Blueprints.
 *
 * It receives that faction's own record, the settings and a day, and never the world,
 * so an answer cannot contain hidden units or somebody else's real amounts. Unfinished
 * work is passed in as a whole ledger, which does contain traces of hidden units:
 * GetProgress is the only function that takes it, and refuses to speak about units.
 */
class LIVINGWORLDSIM_API FKnowledgeQueries
{
public:
	/**
	 * The report the faction goes by: independent evidence or an announcement,
	 * whichever it trusts more, and the evidence if both are equal.
	 */
	static EKnowledgeAnswer FindBelief(
		const FFactionInstanceState& Self,
		const FKnowledgeSettings& Settings,
		int32 Day,
		const FFactKey& Key,
		FKnowledgeBelief& OutBelief
	);

	static FMetricEvidence GetMetricEvidence(
		const FFactionInstanceState& Self,
		const FKnowledgeSettings& Settings,
		int32 Day,
		const FFactKey& Key
	);

	/**
	 * Every report about a subject, or the whole book for a subject without an ID. By
	 * subject, then fact, with independent evidence before an announcement.
	 */
	static TArray<FKnowledgeBelief> GetBeliefs(
		const FFactionInstanceState& Self,
		const FKnowledgeSettings& Settings,
		int32 Day,
		const FSubjectRef& About
	);

	static FKnowledgeEvaluation Evaluate(
		const FFactionInstanceState& Self,
		const FKnowledgeSettings& Settings,
		int32 Day,
		const UEvaluationRuleDefinition& Rule
	);

	/** View is the one the faction plans with today. */
	static FKnowledgeCoverage GetCoverage(const FExplorationView& View, FName NeedId);
	static FKnownFrontier GetFrontier(const FExplorationView& View);
	static FInvestigationTargets GetTargets(const FExplorationView& View);

	static FDiscoveryProgress GetProgress(
		const FFactionInstanceState& Self,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		const FFactKey& Key
	);
};
