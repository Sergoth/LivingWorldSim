#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Simulation/KnowledgeModel.h"
#include "Types/KnowledgeTypes.h"
#include "Types/SimulationState.h"

struct FScenarioFactionStart;

/** One faction finding out who an unknown group is. */
struct LIVINGWORLDSIM_API FIdentification
{
	FName ObserverId = NAME_None;

	/** What the observer called the group until now. */
	FName StandInId = NAME_None;
	FName FactionId = NAME_None;
};

/**
 * The line between seeing a group and knowing who it is.
 *
 * A faction knows another one exactly when that faction's name stands in its book: from a
 * starting report, from a contact, or because somebody said it. Everybody else it sees is
 * an unknown group and gets a stand-in, like a banner it does not recognise. The stand-in
 * is the same wherever and whenever this faction sees the group, and means nothing to
 * anybody else.
 *
 * Observation and sharing work with real factions, because they read the real world. What
 * they produce passes through Admit before it reaches a book, and nothing gets into a book
 * any other way. Everything built on the book therefore never meets a name the faction
 * does not know: needs, plans, scores, answers, logs.
 */
class LIVINGWORLDSIM_API FKnowledgeIdentity
{
public:
	/** Whether an ID stands for a group whose name the faction does not know. */
	static bool IsStandIn(FName Id);

	/** The stand-in with this number. */
	static FName MakeStandIn(int32 Number);

	/** The real faction behind an ID from the observer's book, which may be that same ID. */
	static FName FindFaction(const FUnknownGroups* Groups, FName Id);

	/**
	 * Every place in a report that says which group it is about: its subject, and its value
	 * where that is a faction.
	 */
	template <typename TReport, typename TFunction>
	static void ForEachGroup(TReport& Report, TFunction Do)
	{
		const FName FactionKind = FKnowledgeModel::FactionSubjectKind;

		if (Report.Key.Subject.Kind == FactionKind && !Report.Key.Subject.Id.IsNone())
		{
			Do(Report.Key.Subject.Id);
		}

		if (Report.Value.Kind == EFactValue::Entity &&
			Report.Value.Entity.Kind == FactionKind && !Report.Value.Entity.Id.IsNone())
		{
			Do(Report.Value.Entity.Id);
		}
	}

	/** Everybody whose name stands in the book. FactionIds are all factions there are. */
	static TSet<FName> FindKnownFactions(
		const FKnowledgeBook& Book,
		const TSet<FName>& FactionIds,
		FName ObserverId
	);

	/** See FFactionInstanceState::BannerKey. */
	static uint64 MakeBannerKey(const FScenarioFactionStart& Start);

	/**
	 * Adds a report that a faction exists, taken from another report that names it. Without
	 * one, a name that only stands in the margin, as the source of a report, would be
	 * forgotten together with that report.
	 */
	static void AppendExistence(
		const FKnowledgeReport& NamedIn,
		FName FactionId,
		TArray<FKnowledgeReport>& InOutReports
	);

	/** Factions a report names outside its own existence claims: its source, and designer facts. */
	static TArray<FName> FindIncidentalNames(
		const FKnowledgeReport& Report,
		const TSet<FName>& FactionIds,
		bool bBuiltInFact
	);

	/**
	 * Turns today's reports for one faction, which name real factions, into what it can
	 * understand. Told are the factions it learned the name of today.
	 *
	 * For each of them that it knew by a stand-in, everything under the stand-in moves to
	 * the name: reports with their dates and trust, unfinished work, and running jobs. The
	 * moved reports join today's, so where both say something about the same fact the usual
	 * rule keeps one, and nothing counts twice. Factions it still does not know are
	 * replaced by stand-ins, new ones if need be.
	 */
	static void Admit(
		FLivingWorldSimulationState& State,
		int32 FactionIndex,
		const TSet<FName>& FactionIds,
		const TSet<FName>& KnownBefore,
		const TSet<FName>& Told,
		TArray<FKnowledgeReport>& InOutReports,
		TArray<FIdentification>* OutIdentified
	);

	/** Checks a contact the game says was made, and dates it. */
	static bool MakeReportedContact(
		const FLivingWorldSimulationState& State,
		FName ObserverId,
		FName TargetId,
		bool bNoticed,
		float Reliability,
		FReportedContact& OutContact,
		FString& OutError
	);
};
