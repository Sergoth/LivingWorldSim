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

/** A site the faction connects with a subject, and how it would get there. */
struct LIVINGWORLDSIM_API FBelievedArea
{
	FName SiteId = NAME_None;

	/** False when no way there is known. Only a remote method can look at it then. */
	bool bHasRoute = false;
	double RouteCost = 0.0;
	TArray<FName> Route;
};

/** Somebody the faction could find out one thing about: an amount, or who it is. */
struct LIVINGWORLDSIM_API FReadingTarget
{
	/**
	 * By the faction's own name for the group, a stand-in if it does not know who it is.
	 * None for units it only knows to be at SiteId, because that was all it was told.
	 */
	FName SubjectId = NAME_None;
	FName SiteId = NAME_None;

	/** The amount, or Faction.Identity. */
	FName FactId = NAME_None;

	/**
	 * Where to look, nearest first, then by ID: sites the subject is believed to own
	 * and the one it was last seen at. Empty when the last trace was lost while an
	 * investigation is still under way.
	 */
	TArray<FBelievedArea> Areas;

	/**
	 * The independent report held, if any. An announcement is none. For who a group is, it
	 * means that the name is known.
	 */
	bool bHasReading = false;
	double Trust = 0.0;
	int32 AgeDays = 0;
	double HalfLifeDays = 0.0;

	/** Effort already spent, and how much the next report is expected to take. */
	int32 Spent = 0;
	int32 Required = 1;

	/** The same for the report after that, when nothing is spent yet. */
	int32 RequiredAfterwards = 1;

	/** Reliability of the best method that can be used on this subject. */
	double BestReliability = 0.0;

	/** How far the report held today is still trusted DaysAhead days from now. */
	double GetConfidence(int32 DaysAhead) const;
};

/** Work on one fact that is not finished, and what the faction expects it to take. */
struct LIVINGWORLDSIM_API FEffortEstimate
{
	int32 Spent = 0;

	/** Always more than what is spent: it has not been enough yet. */
	int32 Required = 1;

	/** What a report takes that is started from nothing. */
	int32 RequiredFromStart = 1;
};

/** One kind of thing a need counts. */
struct LIVINGWORLDSIM_API FExplorationTerm
{
	ECoverageMode Mode = ECoverageMode::Surveyed;
	FName FactId = NAME_None;
	double Weight = 1.0;
};

/** A need to know things. */
struct LIVINGWORLDSIM_API FExplorationNeed
{
	FName NeedId = NAME_None;
	FName KnownResourceId = NAME_None;
	FName ReachableResourceId = NAME_None;
	TArray<FExplorationTerm> Terms;

	/** Share of what there is to know that satisfies the need. */
	double DesiredCoverage = 1.0;

	/** What the whole need is worth, before curiosity. */
	float BaseScoreScale = 1.f;

	/** The factor of the faction's curiosity, today first and then for each coming day. Never empty. */
	TArray<float> ScoreScaleMultipliers = { 1.f };

	/** Past the last day that was worked out, that one is the best guess. */
	float GetScoreScaleMultiplier(int32 DaysAhead) const
	{
		return ScoreScaleMultipliers[FMath::Clamp(DaysAhead, 0, ScoreScaleMultipliers.Num() - 1)];
	}

	/** What the whole need is worth to this faction on that day. */
	double GetScoreScale(int32 DaysAhead) const { return BaseScoreScale * GetScoreScaleMultiplier(DaysAhead); }
};

/**
 * Everything a faction may use to plan surveys, investigations and contacts, worked out once per
 * decision from its own book and its own state. Planning shares it unchanged between
 * all imagined futures: they add completed work on top
 * (FFactionPlanningState::KnowledgeProgress), never sites, ways, owners or amounts.
 */
struct LIVINGWORLDSIM_API FExplorationView
{
	/** Nearest first, then by ID. Empty when the faction has no way to survey. */
	TArray<FFrontierSite> Sites;

	/** Sites that are reachable and not fully known, in the order of Sites. */
	TArray<int32> OpenSites;

	/** Knowledge needs of the faction, also when Sites is empty. */
	TArray<FExplorationNeed> Needs;

	/** Today's effective curiosity. The coming days are only in the needs. */
	float Curiosity = 0.f;

	/** Sum of GetCredit(0) over Sites. */
	double KnownCredit = 0.0;

	/** Whom it could investigate or contact, by subject, then site, then what to find out. */
	TArray<FReadingTarget> Targets;

	/** Sites the faction holds or has units at. */
	TSet<FName> Presences;

	/** Believed ways out, to check whether a planned route is still believed in. */
	TMap<FName, TArray<FKnownRoute>> KnownExits;

	int32 FindSite(FName SiteId) const;

	/** Sites from an own presence to the given one, both included. */
	TArray<FName> MakeRoute(int32 SiteIndex) const;
};

/** How one survey, investigation or contact ended. For logs: factions learn only from the reports. */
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
		TooFar,
		/** It got there, but did not find the group it was looking for. */
		SubjectNotFound,
		/** A contact found the group, but not yet who it is. The next visit continues from here. */
		NotIdentifiedYet
	};

	FPendingObservation Survey;
	EResult Result = EResult::Arrived;

	/** The site it got to. */
	FName LastSiteId = NAME_None;
};

/**
 * Plain C++ rules for finding things out: what a faction believes it could survey and
 * whom it could investigate, how much of that it knows, and what is worth doing next.
 *
 * It answers from one faction's book and that faction's own state. What is really
 * at a site is read by FKnowledgeObservation when the work reports, and only then.
 */
class LIVINGWORLDSIM_API FKnowledgeExploration
{
public:
	/** Any action that finds something out: a survey, an investigation or a contact. */
	static bool IsKnowledgeAction(const UActionDefinition* Action);

	/** An investigation or a contact. Both go to a group, a survey goes to a site. */
	static bool SeeksSomebody(const UActionDefinition* Action);

	/** What its jobs find out about a group. None for a survey. */
	static FName GetSoughtFact(const FKnowledgeEffect& Effect);
	static bool IsKnowledgeNeed(const UNeedDefinition* Need);

	/** What traits name to change curiosity. */
	static FGameplayTag GetCuriosityTarget();

	static constexpr float MinCuriosity = 0.f;
	static constexpr float MaxCuriosity = 1.f;

	/** The factor curiosity puts on the need's score scale. 1 for ordinary needs. */
	static float GetScoreScaleMultiplier(const UNeedDefinition* Need, float Curiosity);

	/**
	 * What a report about a way out, an owner, a kind of faction, an amount or a name is
	 * expected to take. Only from what the faction can know: how guarded the fact is by default,
	 * or how guarded its last report was. Never ask it about units, the ledger also holds
	 * work on hidden ones.
	 */
	static FEffortEstimate EstimateEffort(
		const FFactionInstanceState& Self,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		const FFactKey& Key
	);

	/** Where a faction is, from its own holdings and units, at work or not. */
	static TSet<FName> FindPresences(
		const FLivingWorldSimulationState& State,
		const FFactionInstanceState& Self
	);

	/**
	 * Follows the ways out in the faction's book from its presences. UsableActions
	 * are the knowledge actions it has the means for. With no survey, and none under
	 * way, there is nothing it could do about its map, so the view has no sites. The
	 * same goes for investigations, contacts and targets.
	 *
	 * Of Effort only work on ways out, owners and on groups in the book is used. Work on hidden units is in the same ledger and must never influence a
	 * decision.
	 *
	 * CuriosityByDay is the effective value, with traits: today's, and as many expected ones of
	 * the coming days as the caller needs. Self only has the authored one.
	 */
	static FExplorationView BuildView(
		const FFactionInstanceState& Self,
		TConstArrayView<float> CuriosityByDay,
		const TSet<FName>& Presences,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		int32 Day,
		TConstArrayView<TObjectPtr<UNeedDefinition>> Needs,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		TConstArrayView<const UActionDefinition*> UsableActions
	);

	/**
	 * How much of what the need counts is known, and how much there is, ForecastDay
	 * days ahead. Reports held today have aged by then.
	 */
	static void GetCoverage(
		const FExplorationView& View,
		const FExplorationNeed& Need,
		const FProjectedKnowledge& Progress,
		int32 ForecastDay,
		double& OutKnown,
		double& OutReachable
	);

	/** Writes known and reachable amounts to the resources the needs read. */
	static void WriteCoverage(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		int32 ForecastDay,
		TArray<FResourceState>& Resources
	);

	/**
	 * What one more survey, investigation or contact should look at.
	 *
	 * A survey: the site that would become known furthest, then the nearest, then the
	 * first by ID. An investigation or a contact: the subject whose result would relieve the needs
	 * most on the day it arrives, then the nearest, then the first by ID. Work that is
	 * under way already is left out. False when nothing would improve any need.
	 */
	static bool ChooseJob(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		int32 ForecastDay,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		const UActionDefinition& Action,
		FKnowledgeJob& OutJob
	);

	/** Whether a job planned earlier still makes sense. OutReason says why not. */
	static bool IsJobUseful(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		int32 ForecastDay,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		const UActionDefinition& Action,
		const FKnowledgeJob& Job,
		FString& OutReason
	);

	/** Credits work that an imagined future completes, with its report due on ReportDay. */
	static void AddProgress(
		const FExplorationView& View,
		const UActionDefinition& Action,
		const FKnowledgeJob& Job,
		int32 ReportDay,
		FProjectedKnowledge& InOutProgress
	);

	/** True within the limit, whatever the rounding. A limit of 0 allows any distance. */
	static bool IsWithinRouteLimit(double Cost, float MaxRouteCost);

	/** Checks knowledge actions, knowledge needs and curiosity of a scenario with knowledge on. */
	static bool ValidateSetup(
		const UScenarioDefinition& Scenario,
		const FScenarioStagingDefinitions& Definitions,
		FString& OutError
	);
};
