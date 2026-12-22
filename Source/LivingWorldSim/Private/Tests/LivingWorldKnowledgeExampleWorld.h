#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/LivingWorldContentSetDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldKnowledgeTestWorld.h"

// The real assets of DA_Scenario_KnowledgeExample, which Scripts/CreateKnowledgeExample.py
// creates, with ways to leave one part out for a comparison.

namespace LivingWorldKnowledgeExample
{
	using namespace LivingWorldKnowledgeTestWorld;

	inline const TCHAR* const Guild = TEXT("RiverGuild");
	inline const TCHAR* const League = TEXT("HarborLeague");
	inline const TCHAR* const Clan = TEXT("HighlandClan");
	inline const TCHAR* const Hermits = TEXT("Hermits");
	inline const TCHAR* const StrengthFact = TEXT("Metric.Strength");
	inline const TCHAR* const TollFact = TEXT("Trade.Toll");
	inline const TCHAR* const RivalRule = TEXT("StrongestRival");

	inline FPrimaryAssetId ScenarioAssetId()
	{
		return FPrimaryAssetId(FPrimaryAssetType(TEXT("ScenarioDefinition")), FName(TEXT("DA_Scenario_KnowledgeExample")));
	}

	/** What a comparison run goes without. */
	enum class EWithout : uint8
	{
		Nothing,
		Sharing,
		Surveys,
		Investigations,
		Contacts,
		Knowledge
	};

	struct FExample
	{
		TArray<UResourceDefinition*> Resources;
		TArray<UNeedDefinition*> Needs;
		TArray<UGoalDefinition*> Goals;
		TArray<UActionDefinition*> Actions;
		TArray<UUnitDefinition*> Units;
		TArray<UStatDefinition*> Stats;
		TArray<USimulationRuleDefinition*> SimulationRules;
		TArray<UEvaluationRuleDefinition*> EvaluationRules;

		/** A copy, so that a comparison never changes the asset. */
		TStrongObjectPtr<UScenarioDefinition> Scenario;
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem{ NewDefinition<ULivingWorldSimSubsystem>() };

		template <typename TDefinition>
		static void LoadAll(const TArray<TSoftObjectPtr<TDefinition>>& From, TArray<TDefinition*>& To)
		{
			for (const TSoftObjectPtr<TDefinition>& Entry : From)
			{
				To.Add(Entry.LoadSynchronous());
			}
		}

		template <typename TDefinition>
		static void Drop(TArray<TDefinition*>& From, const TSet<FName>& Ids, FName TDefinition::* Id)
		{
			From.RemoveAll([&Ids, Id](const TDefinition* Entry) { return Ids.Contains(Entry->*Id); });
		}

		bool LoadAssets(EWithout Without = EWithout::Nothing)
		{
			const UScenarioDefinition* Asset = LoadObject<UScenarioDefinition>(nullptr,
				TEXT("/Game/DataAssets/Scenarios/KnowledgeExample/DA_Scenario_KnowledgeExample.DA_Scenario_KnowledgeExample"));
			const ULivingWorldContentSetDefinition* Set =
				Asset && Asset->ContentSets.Num() == 1 ? Asset->ContentSets[0].LoadSynchronous() : nullptr;
			if (!Set)
			{
				return false;
			}
			LoadAll(Set->Resources, Resources);
			LoadAll(Set->Needs, Needs);
			LoadAll(Set->Goals, Goals);
			LoadAll(Set->Actions, Actions);
			LoadAll(Set->Units, Units);
			LoadAll(Set->Stats, Stats);
			LoadAll(Set->SimulationRules, SimulationRules);
			LoadAll(Set->EvaluationRules, EvaluationRules);
			Scenario.Reset(DuplicateObject<UScenarioDefinition>(Asset, GetTransientPackage()));

			switch (Without)
			{
				case EWithout::Sharing:
					Scenario->Knowledge.RelayReliability = 0.f;
					break;
				case EWithout::Surveys:
					Drop<UActionDefinition>(Actions, { TEXT("Survey") }, &UActionDefinition::ActionId);
					Drop<UGoalDefinition>(Goals, { TEXT("Explore") }, &UGoalDefinition::GoalId);
					Drop<UNeedDefinition>(Needs, { TEXT("KnowTheLand") }, &UNeedDefinition::NeedId);
					break;
				case EWithout::Investigations:
					Drop<UActionDefinition>(Actions, { TEXT("Investigate") }, &UActionDefinition::ActionId);
					Drop<UGoalDefinition>(Goals, { TEXT("Watch") }, &UGoalDefinition::GoalId);
					Drop<UNeedDefinition>(Needs, { TEXT("KnowTheRivals"), TEXT("StayInformed") }, &UNeedDefinition::NeedId);
					break;
				case EWithout::Contacts:
					Drop<UActionDefinition>(Actions, { TEXT("SendEnvoy") }, &UActionDefinition::ActionId);
					Drop<UGoalDefinition>(Goals, { TEXT("Meet") }, &UGoalDefinition::GoalId);
					Drop<UNeedDefinition>(Needs, { TEXT("KnowTheBanners") }, &UNeedDefinition::NeedId);
					break;
				case EWithout::Knowledge:
					Scenario->bEnableKnowledge = false;
					break;
				default:
					break;
			}
			return true;
		}

		static void Configure(ULivingWorldSimSubsystem& Target)
		{
			// The search limits a scenario runs with unless somebody changes them.
			Target.SetHorizonPlannerSettings(3, 1024, 4, 3);
			Target.SetSimulationLoggingSettings(false, false, false, false, false, false);
		}

		bool Start()
		{
			Subsystem->SetSimulationDefinitions(
				Resources, Needs, Goals, Actions, Units, Stats, SimulationRules, nullptr, EvaluationRules, 3);
			Configure(*Subsystem);
			return Subsystem->LoadScenarioDefinition(Scenario.Get());
		}

		bool LoadAndStart(EWithout Without = EWithout::Nothing)
		{
			return LoadAssets(Without) && Start();
		}
	};

	inline const FFactionInstanceState& Live(const ULivingWorldSimSubsystem& Subsystem, FName FactionId)
	{
		return *Subsystem.GetSimulationState().Factions.FindByPredicate(
			[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
	}

	/** What a faction calls another one: its name, a stand-in, or None if it never saw it. */
	inline FName Called(const ULivingWorldSimSubsystem& Subsystem, FName ObserverId, FName FactionId)
	{
		if (Live(Subsystem, ObserverId).Knowledge.Claims.Contains(FactionKey(FactionId, FKnowledgeModel::FactionExistsFactId)))
		{
			return FactionId;
		}
		const FUnknownGroups* Groups = Subsystem.GetSimulationState().Knowledge.UnknownGroupsByObserver.Find(ObserverId);
		return Groups ? Groups->StandInByFaction.FindRef(FactionId) : NAME_None;
	}

	inline float Amount(const ULivingWorldSimSubsystem& Subsystem, FName FactionId, FName ResourceId)
	{
		const FResourceState* Found = Live(Subsystem, FactionId).Resources.FindByPredicate(
			[ResourceId](const FResourceState& Entry) { return Entry.ResourceId == ResourceId; });
		return Found ? Found->CurrentAmount : 0.f;
	}

	/** What a faction set out to do today. */
	inline TArray<FName> Started(const ULivingWorldSimSubsystem& Subsystem, FName FactionId)
	{
		const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(FactionId);
		return Plan && Plan->Days.IsValidIndex(Plan->NextDayIndex - 1)
			? Plan->Days[Plan->NextDayIndex - 1].ActionIds
			: TArray<FName>();
	}

	inline FString ExportValue(const FFactValue& Value)
	{
		FString Text;
		FFactValue::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
		return Text;
	}

	/** Everything that decides how a run goes on, written so that order never matters. */
	inline FString DescribeWorld(const ULivingWorldSimSubsystem& Subsystem)
	{
		TArray<FString> Lines;
		for (const FFactionInstanceState& Source : Subsystem.GetSimulationState().Factions)
		{
			const FString Name = Source.FactionId.ToString() + TEXT(" ");
			for (const FResourceState& Entry : Source.Resources)
			{
				Lines.Add(Name + FString::Printf(TEXT("%s %.6f"), *Entry.ResourceId.ToString(), Entry.CurrentAmount));
			}
			for (const FFactionNeedState& Entry : Source.Needs)
			{
				Lines.Add(Name + FString::Printf(TEXT("%s %.6f %.6f %d %d"), *Entry.NeedId.ToString(), Entry.Value,
					Entry.DeficitExposure, Entry.TrackedAmountHistory.Num(), Entry.bTrackedIncomeStable));
			}
			for (const FActiveFactionAction& Entry : Source.ActiveActions)
			{
				Lines.Add(Name + FString::Printf(TEXT("runs %s %s %s %d"), *Entry.ActionId.ToString(),
					*Entry.KnowledgeJob.SiteId.ToString(), *Entry.KnowledgeJob.SubjectId.ToString(), Entry.RemainingDays));
			}
			for (const FKnowledgeBelief& Belief : Subsystem.GetBeliefs(Source.FactionId, {}))
			{
				Lines.Add(Name + FString::Printf(TEXT("holds %s %s %.6f %s %d"),
					*FKnowledgeModel::DescribeKey(Belief.Report.Key), *ExportValue(Belief.Report.Value),
					Belief.Confidence, *Belief.Report.OriginId.ToString(), Belief.Report.Hops));
			}
			if (const FHorizonPlanCommitment* Plan = Subsystem.FindPlanCommitment(Source.FactionId))
			{
				FString Text = FString::Printf(TEXT("plans %.6f %d %s"), Plan->PlanScore, Plan->NextDayIndex, *Plan->LastReplanReason);
				for (const FHorizonPlanCommitmentDay& Day : Plan->Days)
				{
					TArray<FString> Ids;
					for (const FName& ActionId : Day.ActionIds)
					{
						Ids.Add(ActionId.ToString());
					}
					Ids.Sort();
					Text += TEXT(" [") + FString::Join(Ids, TEXT(",")) + TEXT("]");
				}
				Lines.Add(Name + Text);
			}
		}
		for (const FWorldUnitGroupState& Group : Subsystem.GetSimulationState().UnitGroups)
		{
			Lines.Add(FString::Printf(TEXT("%s has %s %.4f"),
				*Group.OwningFactionId.ToString(), *Group.UnitTypeId.ToString(), Group.Count));
		}
		Lines.Sort();
		return FString::Join(Lines, TEXT("\n"));
	}

	/** One readable line: what the faction believes, what it is, and what it does about it. */
	inline FString DescribeDay(const ULivingWorldSimSubsystem& Subsystem, FName FactionId)
	{
		const int32 Day = Subsystem.GetSimulationState().SimulatedDayCount;
		int32 Surveyed = 0;
		const FKnownFrontier Frontier = Subsystem.GetKnownFrontier(FactionId);
		for (const FKnownFrontierSite& Site : Frontier.Sites)
		{
			Surveyed += Site.bSurveyed ? 1 : 0;
		}
		FString Reason = TEXT("nothing known");
		for (const FCountedReading& Reading : Subsystem.GetEvaluationEvidence(FactionId, RivalRule).Readings)
		{
			const FKnowledgeReport& Report = Reading.Belief.Report;
			Reason = (Reason == TEXT("nothing known") ? FString() : Reason + TEXT("; ")) + FString::Printf(
				TEXT("%s %.0f from day %d by %s, trust %.2f"), *Report.Key.Subject.Id.ToString(), Report.Value.Number,
				Report.ObservedDay, *Report.OriginId.ToString(), Reading.Belief.Confidence);
		}
		TMap<FName, int32> Counts;
		for (const FName& ActionId : Started(Subsystem, FactionId))
		{
			++Counts.FindOrAdd(ActionId);
		}
		TArray<FString> Names;
		for (const TPair<FName, int32>& Entry : Counts)
		{
			FString Text = Entry.Key.ToString() + (Entry.Value > 1 ? FString::Printf(TEXT(" x%d"), Entry.Value) : FString());
			// The job says where to. It is finished already if it takes no longer than today.
			for (const FActiveFactionAction& Active : Live(Subsystem, FactionId).ActiveActions)
			{
				if (Active.ActionId == Entry.Key && Active.KnowledgeJob.IsSet())
				{
					Text += TEXT(" ") + Active.KnowledgeJob.SiteId.ToString();
				}
			}
			Names.Add(Text);
		}
		Names.Sort();
		return FString::Printf(
			TEXT("Day %2d | %-12s | strength %3.0f, strongest rival believed %3.0f (%s) | sites %d of %d surveyed | supplies %3.0f | starts %s"),
			Day, *FactionId.ToString(), Amount(Subsystem, FactionId, TEXT("Strength")), Amount(Subsystem, FactionId, RivalRule),
			*Reason, Surveyed, Frontier.Sites.Num(), Amount(Subsystem, FactionId, TEXT("Supplies")),
			Names.IsEmpty() ? TEXT("nothing") : *FString::Join(Names, TEXT(", ")));
	}
}

#endif
