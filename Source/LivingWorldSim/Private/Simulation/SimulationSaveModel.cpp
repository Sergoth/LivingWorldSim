#include "Simulation/SimulationSaveModel.h"

#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Simulation/ActorTraits.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/ScenarioModel.h"

namespace LivingWorldSimulationSave
{
	/** The IDs that are active, and the first one a save asked for in vain. */
	class FActiveIds
	{
	public:
		TMap<FName, UResourceDefinition*> Resources;
		TMap<FName, UStatDefinition*> Stats;
		TSet<FName> Needs;
		TSet<FName> Goals;
		TSet<FName> Actions;
		TSet<FName> Units;

		explicit FActiveIds(const FScenarioStagingDefinitions& Definitions)
		{
			for (UResourceDefinition* Resource : Definitions.Resources)
			{
				if (Resource)
				{
					Resources.Add(Resource->ResourceId, Resource);
				}
			}

			for (UStatDefinition* Stat : Definitions.Stats)
			{
				if (Stat)
				{
					Stats.Add(Stat->StatId, Stat);
				}
			}

			for (const UNeedDefinition* Need : Definitions.Needs)
			{
				Needs.Add(Need ? Need->NeedId : NAME_None);
			}

			for (const UGoalDefinition* Goal : Definitions.Goals)
			{
				Goals.Add(Goal ? Goal->GoalId : NAME_None);
			}

			for (const UActionDefinition* Action : Definitions.Actions)
			{
				Actions.Add(Action ? Action->ActionId : NAME_None);
			}

			for (const UUnitDefinition* Unit : Definitions.Units)
			{
				Units.Add(Unit ? Unit->UnitTypeId : NAME_None);
			}

			for (const UResourceDefinition* Resource : Definitions.Resources)
			{
				if (Resource)
				{
					MetricFacts.Add(FKnowledgeModel::MakeMetricFactId(Resource->ResourceId));
				}
			}
		}

		/** An empty ID refers to nothing, so nothing can be missing. */
		template <typename TContainer>
		void Require(const TContainer& Active, const FName Id, const TCHAR* Kind)
		{
			if (!Id.IsNone() && !Active.Contains(Id) && Missing.IsEmpty())
			{
				Missing = FString::Printf(TEXT("%s '%s'"), Kind, *Id.ToString());
			}
		}

		void RequireMetric(const FName FactId)
		{
			if (FKnowledgeModel::IsMetricFact(FactId))
			{
				Require(MetricFacts, FactId, TEXT("the resource behind"));
			}
		}

		FString Missing;

	private:
		TSet<FName> MetricFacts;
	};

	static void AttachResources(TArray<FResourceState>& Entries, FActiveIds& Active)
	{
		for (FResourceState& Entry : Entries)
		{
			Active.Require(Active.Resources, Entry.ResourceId, TEXT("resource"));
			Entry.Resource = Active.Resources.FindRef(Entry.ResourceId);
		}
	}

	static void CheckNeeds(TConstArrayView<FFactionNeedState> Needs, FActiveIds& Active)
	{
		for (const FFactionNeedState& Need : Needs)
		{
			Active.Require(Active.Needs, Need.NeedId, TEXT("need"));
		}
	}

	static void AttachFaction(FFactionInstanceState& Faction, FActiveIds& Active)
	{
		AttachResources(Faction.Resources, Active);
		CheckNeeds(Faction.Needs, Active);

		for (const FFactionGoalState& Goal : Faction.Goals)
		{
			Active.Require(Active.Goals, Goal.GoalId, TEXT("goal"));
		}

		for (const FFactionActionState& Action : Faction.Actions)
		{
			Active.Require(Active.Actions, Action.ActionId, TEXT("action"));
		}

		for (FActiveFactionAction& Running : Faction.ActiveActions)
		{
			Active.Require(Active.Actions, Running.ActionId, TEXT("action"));
			Active.RequireMetric(Running.KnowledgeJob.FactId);
			AttachResources(Running.ReservedResources, Active);

			for (const FAssignedUnitAmount& Assigned : Running.AssignedUnits)
			{
				Active.Require(Active.Units, Assigned.UnitTypeId, TEXT("unit"));
				Active.Require(Active.Units, Assigned.ConversionTargetUnitTypeId, TEXT("unit"));
				Active.Require(Active.Stats, Assigned.RequiredStatId, TEXT("stat"));
			}
		}
	}
}

void FSimulationSaveModel::DetachDefinitions(FLivingWorldSimulationSave& InOutSave)
{
	auto Detach = [](TArray<FResourceState>& Entries)
	{
		for (FResourceState& Entry : Entries)
		{
			Entry.Resource = nullptr;
		}
	};

	for (FFactionInstanceState& Faction : InOutSave.State.Factions)
	{
		Detach(Faction.Resources);

		for (FActiveFactionAction& Running : Faction.ActiveActions)
		{
			Detach(Running.ReservedResources);
		}
	}

	TObjectPtr<UStatDefinition>& SightStat = InOutSave.State.Knowledge.Settings.SightStat;
	InOutSave.SightStatId = SightStat ? SightStat->StatId : NAME_None;
	SightStat = nullptr;
}

bool FSimulationSaveModel::AttachDefinitions(
	const FScenarioStagingDefinitions& Definitions,
	FLivingWorldSimulationSave& InOutSave,
	FString& OutError
)
{
	using namespace LivingWorldSimulationSave;

	OutError.Reset();
	FActiveIds Active(Definitions);
	FLivingWorldSimulationState& State = InOutSave.State;

	for (FFactionInstanceState& Faction : State.Factions)
	{
		AttachFaction(Faction, Active);
	}

	for (const FWorldUnitGroupState& Group : State.UnitGroups)
	{
		Active.Require(Active.Units, Group.UnitTypeId, TEXT("unit"));
	}

	for (const FPendingObservation& Pending : State.Knowledge.PendingObservations)
	{
		Active.Require(Active.Actions, Pending.ActionId, TEXT("action"));
		Active.RequireMetric(Pending.Effect.FactId);
	}

	for (const FFactDefinition& Fact : State.Knowledge.Settings.Facts)
	{
		Active.RequireMetric(Fact.FactId);
	}

	Active.Require(Active.Stats, InOutSave.SightStatId, TEXT("stat"));
	State.Knowledge.Settings.SightStat = Active.Stats.FindRef(InOutSave.SightStatId);

	for (const TPair<FName, FHorizonPlanCommitment>& Plan : InOutSave.PlanCommitments)
	{
		for (const FHorizonPlanCommitmentDay& Day : Plan.Value.Days)
		{
			CheckNeeds(Day.ExpectedNeeds, Active);

			for (const FName& ActionId : Day.ActionIds)
			{
				Active.Require(Active.Actions, ActionId, TEXT("action"));
			}
		}
	}

	for (const TPair<FName, FSavedConversions>& Memory : InOutSave.ConversionMemory)
	{
		for (const FLivingWorldRecordedConversion& Entry : Memory.Value.Entries)
		{
			Active.Require(Active.Units, Entry.FromUnitTypeId, TEXT("unit"));
			Active.Require(Active.Units, Entry.ToUnitTypeId, TEXT("unit"));
		}
	}

	if (!Active.Missing.IsEmpty())
	{
		OutError = FString::Printf(
			TEXT("The save uses %s, which the active content does not contain."), *Active.Missing);
		return false;
	}

	// A save from before traits has none, and that is fine.
	FString TraitError;
	if (!FActorTraits::Validate(State, Definitions.Traits, Definitions.TraitPackages, Definitions.TraitRules, TraitError))
	{
		OutError = FString::Printf(TEXT("The traits in the save do not fit. %s"), *TraitError);
		return false;
	}

	return true;
}
