#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Simulation/PlanningModel.h"
#include "Types/KnowledgeTypes.h"
#include "Types/SimulationState.h"

class UEvaluationRuleDefinition;
class UResourceDefinition;
class UScenarioDefinition;
class UStatDefinition;

/** Shape and aging of one fact, after scenario overrides. */
struct LIVINGWORLDSIM_API FKnowledgeFactPolicy
{
	FName SubjectKind = NAME_None;
	EFactValue ValueKind = EFactValue::Number;

	/** 0 means reports never age. */
	float HalfLifeDays = 0.f;

	/** Level that applies when nobody in particular guards the fact. */
	EInformationControl InformationControl = EInformationControl::Restricted;
};

/**
 * Plain C++ rules for what a faction believes: how far a report is trusted,
 * which of several reports is kept, and what an evaluation rule concludes from
 * them.
 *
 * Every query takes one faction's book and never the world, so a caller cannot
 * leak the real value of something the faction has not observed.
 */
class LIVINGWORLDSIM_API FKnowledgeModel
{
public:
	static const FName FactionSubjectKind;
	static const FName FactionExistsFactId;
	static const FName FactionTagsFactId;

	/** Site at which the observer last recognised the faction's units. */
	static const FName FactionSightingFactId;

	static const FName SiteSubjectKind;
	static const FName SiteExistsFactId;
	static const FName SiteExitsFactId;
	static const FName SiteOwnerFactId;

	/**
	 * Somebody else's units are at the site, whoever they are. Only ever true:
	 * seeing nobody leaves no record, so it cannot hint at a hidden group.
	 */
	static const FName SitePresenceFactId;

	/** The fact that holds another faction's amount of a resource. */
	static FName MakeMetricFactId(FName ResourceId);

	/** False when the ID is neither built in nor declared by the settings. */
	static bool FindFactPolicy(
		const FKnowledgeSettings& Settings,
		FName FactId,
		FKnowledgeFactPolicy& OutPolicy
	);

	/**
	 * Level of a fact guarded by a faction with these overrides. Pass none for
	 * facts the scenario controls.
	 */
	static EInformationControl ResolveControl(
		const FKnowledgeSettings& Settings,
		FName FactId,
		TConstArrayView<FInformationControlOverride> ControllerOverrides
	);

	/** Discovery effort one reading takes at a control level. */
	static int32 GetRequiredEffort(
		const FKnowledgeSettings& Settings,
		EInformationControl Control
	);

	/**
	 * Adds the existence claims a report cannot be made without: the site it is
	 * about, the ends of its routes, the owner or faction it names. They inherit
	 * its source, date and trust, and are never looked up in the real world.
	 */
	static void AppendImpliedIdentities(
		const FKnowledgeReport& Report,
		FName HolderId,
		TArray<FKnowledgeReport>& InOutReports
	);

	/** Trust in a report on a given day: source * path * 2^(-age / half-life). */
	static float CalculateConfidence(
		const FKnowledgeReport& Report,
		float HalfLifeDays,
		int32 Day
	);

	/**
	 * Merges reports into a book, keeping one winner per fact.
	 *
	 * The more trusted report wins, then the newer, then the more direct, then
	 * a lexical order, so the result never depends on the order of Reports. For
	 * facts that never age, the faction's own newer first-hand observation
	 * also displaces anything older: without that rule a slightly unreliable
	 * survey could never correct an outdated report.
	 */
	static void MergeReports(
		FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		TConstArrayView<FKnowledgeReport> Reports
	);

	/** Applies an evaluation rule to what the observer believes on Day. */
	static FEvaluationEvidence EvaluateRule(
		const UEvaluationRuleDefinition& Rule,
		FName ObserverId,
		const FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		int32 Day
	);

	/**
	 * What every evaluation rule will conclude today (index 0) and on each of
	 * the next DaysAhead days if nothing new is learned. Reports age the same
	 * way whatever the faction does, so one table serves a whole plan search.
	 */
	static TArray<FBeliefForecastDay> BuildForecast(
		TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
		FName ObserverId,
		const FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		int32 Day,
		int32 DaysAhead
	);

	/**
	 * Starts knowledge for a newly staged world: validates the scenario's
	 * settings and faction starts, then fills each faction's book with its
	 * starting reports. Needs the staged geography and factions. A scenario with
	 * knowledge off is left without books and is not validated. What factions
	 * see on day zero is added later, by FKnowledgeObservation.
	 *
	 * On failure State may be partly written and must be discarded.
	 */
	static bool InitializeWorld(
		const UScenarioDefinition& Scenario,
		TConstArrayView<TObjectPtr<UResourceDefinition>> Resources,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules,
		FLivingWorldSimulationState& State,
		FString& OutError
	);
};
