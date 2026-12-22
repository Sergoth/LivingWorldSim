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

	/** Trust in a faction's own announcement of the amount. */
	float BroadcastReliability = 0.75f;

	/** False for facts the designer declared. */
	bool bBuiltIn = false;
};

/**
 * How a report ranks against others about the same fact. Separate from the
 * report, so that a copy somebody might pass on can be judged before it is made.
 */
struct LIVINGWORLDSIM_API FReportStanding
{
	const FKnowledgeReport* Report = nullptr;

	/**
	 * Confidence on a logarithmic scale without the shared "today" term. Two
	 * reports of the same fact age at the same rate, so whichever is stronger
	 * now stays stronger, and old reports never underflow to a false tie.
	 * What the holder saw itself counts in full where nothing ages.
	 */
	double Strength = 0.0;

	int32 Hops = 0;
	FName ViaId = NAME_None;
	int32 ReceivedDay = 0;

	FReportStanding() = default;
	FReportStanding(const FKnowledgeReport& InReport, float HalfLifeDays);

	/** The standing of Original once the sender has passed it on. */
	static FReportStanding Relayed(
		const FKnowledgeReport& Original,
		float HalfLifeDays,
		float RelayedPathReliability,
		FName SenderId,
		int32 Day
	);
};

/** One report an evaluation rule counted, and what it counted for. */
struct LIVINGWORLDSIM_API FEvaluationReading
{
	/** Points into the evaluated book. */
	const FKnowledgeReport* Report = nullptr;

	float Confidence = 0.f;

	/** The reported amount after moving towards the rule's prior. */
	float Estimate = 0.f;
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

	/**
	 * Who a group is. Nobody holds a report about it: knowing it means having the name in
	 * the book. The ID says how guarded a faction's name is and what a contact works on.
	 */
	static const FName FactionIdentityFactId;

	/** Site at which the observer last saw the group's units, whoever they are. */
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

	static bool IsMetricFact(FName FactId);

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

	/** Who may be told about information at a control level. */
	static ERelayPermission GetRelayPermission(
		const FKnowledgeSettings& Settings,
		EInformationControl Control
	);

	/**
	 * Adds the existence claims a report cannot be made without: the site it is
	 * about, the ends of its routes, the owner or faction it names. They inherit
	 * its source, date, trust and control level, and are never looked up in the
	 * real world. A name learned only from a guarded report is guarded as well.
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
	 * Merges reports into a book, keeping one winner per fact. Announcements only
	 * ever compete with other announcements.
	 *
	 * The more trusted report wins, then the newer, then the more direct, then
	 * the faction's own observation, then a lexical order, so the result never
	 * depends on the order of Reports, or on the day each of them arrives.
	 *
	 * For facts that never age, what the faction saw itself ranks as fully
	 * trusted: otherwise a slightly unreliable survey could never correct an
	 * outdated report.
	 */
	static void MergeReports(
		FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		TConstArrayView<FKnowledgeReport> Reports
	);

	/** True when merging Candidate into a book that holds Incumbent would replace it. */
	static bool WouldReplace(
		const FReportStanding& Candidate,
		const FReportStanding& Incumbent
	);

	/**
	 * The report that counts for a fact: independent evidence or an announcement, never
	 * both. The more trusted one, and the evidence if both are equal.
	 */
	static const FKnowledgeReport* FindBestReport(
		const FKnowledgeBook& Book,
		const FFactKey& Key,
		float HalfLifeDays
	);

	/**
	 * Checks a report the game wants to give a faction while the simulation runs, by the
	 * rules for starting reports, and dates it. Designer facts only: built-in ones are the
	 * simulation's own business, and a second source for them could contradict it.
	 */
	static bool MakeSubmittedReport(
		const FLivingWorldSimulationState& State,
		FName ObserverId,
		const FKnowledgeSeed& Seed,
		FKnowledgeReport& OutReport,
		FString& OutError
	);

	/**
	 * Forgets the least trusted designer facts beyond the scenario's limit.
	 * Returns how many were forgotten.
	 */
	static int32 LimitExternalKeys(
		FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		int32 Day
	);

	/** Text that puts facts in a fixed order, however names or maps are stored. */
	static FString DescribeKey(const FFactKey& Key);

	/**
	 * Applies an evaluation rule to what the observer believes on Day. A subject
	 * counts once: with the measurement or the announcement, whichever is more
	 * trusted, and with the measurement if both are equal.
	 *
	 * OutReadings, if given, receives one entry per subject that counted, in the
	 * order they were combined. It is valid only as long as Book is unchanged.
	 */
	static FEvaluationEvidence EvaluateRule(
		const UEvaluationRuleDefinition& Rule,
		FName ObserverId,
		const FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		int32 Day,
		TArray<FEvaluationReading>* OutReadings = nullptr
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
