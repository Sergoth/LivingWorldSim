#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/FactionTypes.h"
#include "Types/KnowledgeTypes.h"
#include "Types/PlanningTypes.h"

class UActionDefinition;
class UNeedDefinition;
class UScenarioDefinition;
struct FLivingWorldSimulationState;
struct FScenarioStagingDefinitions;

/** One site the faction believes it can get to, and how well it knows it. */
struct LIVINGWORLDSIM_API FFrontierSite
{
	FName SiteId = NAME_None;

	/** Believed travel cost and connections from the nearest own presence. */
	double RouteCost = 0.0;
	int32 Hops = 0;

	/** The site before this one on that way, or INDEX_NONE for an own presence. */
	int32 PreviousIndex = INDEX_NONE;

	bool bExitsKnown = false;
	bool bOwnerKnown = false;

	/** Effort already spent on what is not known, and how much it is expected to take. */
	int32 ExitsEffort = 0;
	int32 ExitsRequired = 1;
	int32 OwnerEffort = 0;
	int32 OwnerRequired = 1;

	/** False when no way there is known any more, but a survey is still under way. */
	bool bReachable = true;

	/** How much of the site is known, from 0 to 1, after AddedEffort more. */
	double GetCredit(int32 AddedEffort) const;
};

/** A need that wants the frontier surveyed. */
struct LIVINGWORLDSIM_API FExplorationNeed
{
	FName NeedId = NAME_None;
	FName KnownResourceId = NAME_None;
	FName ReachableResourceId = NAME_None;
	double Weight = 1.0;

	/** Share of the frontier that satisfies the need. */
	double DesiredCoverage = 1.0;
};

/**
 * Everything a faction may use to plan surveys, worked out once per decision from
 * its own book and its own state. Planning shares it unchanged between all imagined
 * futures: they add completed work on top (FFactionPlanningState::SurveyProgress),
 * never sites, ways or owners.
 */
struct LIVINGWORLDSIM_API FExplorationView
{
	/** Nearest first, then by ID. Empty when the faction has no way to survey. */
	TArray<FFrontierSite> Sites;

	/** Sites that are reachable and not fully known, in the order of Sites. */
	TArray<int32> OpenSites;

	/** Knowledge needs of the faction, also when Sites is empty. */
	TArray<FExplorationNeed> Needs;

	/** Sum of GetCredit(0) over Sites. */
	double KnownCredit = 0.0;

	/** Sites the faction holds or has units at. */
	TSet<FName> Presences;

	/** Believed ways out, to check whether a planned route is still believed in. */
	TMap<FName, TArray<FKnownRoute>> KnownExits;

	int32 FindSite(FName SiteId) const;

	/** Sites from an own presence to the given one, both included. */
	TArray<FName> MakeRoute(int32 SiteIndex) const;
};

/** How one survey ended. For logs: factions learn only from the reports. */
struct LIVINGWORLDSIM_API FSurveyOutcome
{
	enum class EResult : uint8
	{
		Arrived,
		/** The faction no longer has anybody where the survey set out. Nothing is learned. */
		OriginLost,
		/** A way on the route does not exist or is closed. */
		RouteBroken,
		/** The real way costs more than the method allows. */
		TooFar
	};

	FPendingObservation Survey;
	EResult Result = EResult::Arrived;

	/** The site it got to. */
	FName LastSiteId = NAME_None;
};

/**
 * Plain C++ rules for exploring: what a faction believes it could survey, how much
 * of that it knows, and which site is worth surveying next.
 *
 * It answers from one faction's book and that faction's own state. What is really
 * at a site is read by FKnowledgeObservation when a survey reports, and only then.
 */
class LIVINGWORLDSIM_API FKnowledgeExploration
{
public:
	static bool IsSurvey(const UActionDefinition* Action);
	static bool IsKnowledgeNeed(const UNeedDefinition* Need);

	/** The factor curiosity puts on the need's score scale. 1 for ordinary needs. */
	static float GetScoreScaleMultiplier(const UNeedDefinition* Need, float Curiosity);

	/** Where a faction is, from its own holdings and units, at work or not. */
	static TSet<FName> FindPresences(
		const FLivingWorldSimulationState& State,
		const FFactionInstanceState& Self
	);

	/**
	 * Follows the ways out in the faction's book from its presences. UsableSurveys
	 * are the surveys it has the means for. With none, and none under way, there is
	 * nothing it could do about its curiosity, so the view has no sites.
	 *
	 * Of Effort only work on ways out and owners is used. Work on hidden units is in
	 * the same ledger and must never influence a decision.
	 */
	static FExplorationView BuildView(
		const FFactionInstanceState& Self,
		const TSet<FName>& Presences,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		TConstArrayView<TObjectPtr<UNeedDefinition>> Needs,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		TConstArrayView<const UActionDefinition*> UsableSurveys
	);

	/** Writes known and reachable amounts to the resources the needs read. */
	static void WriteCoverage(
		const FExplorationView& View,
		TConstArrayView<FProjectedSurvey> Progress,
		TArray<FResourceState>& Resources
	);

	/**
	 * The most useful site for one more survey: the one that would become known
	 * furthest, then the nearest, then the first by ID. Sites that are already being
	 * surveyed are left out. False when no survey would improve any need.
	 */
	static bool ChooseJob(
		const FExplorationView& View,
		TConstArrayView<FProjectedSurvey> Progress,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		const UActionDefinition& Survey,
		FKnowledgeJob& OutJob
	);

	/** Whether a survey planned earlier still makes sense. OutReason says why not. */
	static bool IsJobUseful(
		const FExplorationView& View,
		TConstArrayView<FProjectedSurvey> Progress,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		const UActionDefinition& Survey,
		const FKnowledgeJob& Job,
		FString& OutReason
	);

	/** Credits a survey that an imagined future completes. */
	static void AddProgress(
		const FExplorationView& View,
		const UActionDefinition& Survey,
		const FKnowledgeJob& Job,
		TArray<FProjectedSurvey>& InOutProgress
	);

	/** True within the limit, whatever the rounding. A limit of 0 allows any distance. */
	static bool IsWithinRouteLimit(double Cost, float MaxRouteCost);

	/** Checks survey actions, knowledge needs and curiosity of a scenario with knowledge on. */
	static bool ValidateSetup(
		const UScenarioDefinition& Scenario,
		const FScenarioStagingDefinitions& Definitions,
		FString& OutError
	);
};
