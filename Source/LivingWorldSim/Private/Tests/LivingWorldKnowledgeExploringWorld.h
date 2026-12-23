#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Simulation/HorizonPlanner.h"
#include "Simulation/KnowledgeExploration.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldKnowledgeTestWorld.h"

// The small knowledge test world with whole days, for tests of finding things out.

namespace LivingWorldKnowledgeTestWorld
{
	inline const TCHAR* const Explorer = TEXT("Explorers");

	/** A need for surveyed sites, with a goal and a survey that serve it. */
	struct FExplorationContent
	{
		TStrongObjectPtr<UResourceDefinition> Known{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Reachable{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Need{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Goal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Survey{ NewDefinition<UActionDefinition>() };

		FExplorationContent()
		{
			Known->ResourceId = TEXT("KnownSites");
			Reachable->ResourceId = TEXT("ReachableSites");

			Need->NeedId = TEXT("Exploration");
			Need->TrackedResource = Known.Get();
			Need->BaselineResource = Reachable.Get();
			Need->DesiredCoverageRatio = 1.f;
			Need->NeedScoreScale = 20.f;
			Need->MaxSurplusValue = 0.f;
			Need->DeficitExposureWeight = 0.25f;
			Need->CuriosityWeight = 1.f;
			Need->KnowledgeTerms.AddDefaulted();

			Goal->GoalId = TEXT("Explore");
			Goal->RelevantNeeds.Add(Need.Get());

			Survey->ActionId = TEXT("Survey");
			Survey->LinkedGoal = Goal.Get();
			Survey->MinimumPlanScore = 0.f;
			Survey->KnowledgeEffect.Mode = EKnowledgeMode::Survey;
		}
	};

	/** The spec's sample: a need for a first report, one for a fresh report, and an investigation. */
	struct FInvestigationContent
	{
		TStrongObjectPtr<UResourceDefinition> Read{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Readable{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Fresh{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Refreshable{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Discover{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Refresh{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Goal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Investigate{ NewDefinition<UActionDefinition>() };

		explicit FInvestigationContent(FName FactId)
		{
			Read->ResourceId = TEXT("ReadFactions");
			Readable->ResourceId = TEXT("ReadableFactions");
			Fresh->ResourceId = TEXT("FreshReadings");
			Refreshable->ResourceId = TEXT("RefreshableReadings");

			SetUp(*Discover, TEXT("Discovery"), *Read, *Readable, ECoverageMode::FirstReading, FactId, 1.f, 20.f, 0.25f);
			Discover->CuriosityWeight = 1.f;
			SetUp(*Refresh, TEXT("Refresh"), *Fresh, *Refreshable, ECoverageMode::Freshness, FactId, 0.65f, 8.f, 0.1f);

			Goal->GoalId = TEXT("KnowOthers");
			Goal->RelevantNeeds = { Discover.Get(), Refresh.Get() };

			Investigate->ActionId = TEXT("Investigate");
			Investigate->LinkedGoal = Goal.Get();
			Investigate->MinimumPlanScore = 0.f;
			Investigate->KnowledgeEffect.Mode = EKnowledgeMode::Investigate;
			Investigate->KnowledgeEffect.FactId = FactId;
			Investigate->KnowledgeEffect.DiscoveryEffort = 2;
		}

		static void SetUp(UNeedDefinition& Need, FName NeedId, UResourceDefinition& Known, UResourceDefinition& Reachable,
			ECoverageMode Mode, FName FactId, float Desired, float Scale, float Exposure)
		{
			Need.NeedId = NeedId;
			Need.TrackedResource = &Known;
			Need.BaselineResource = &Reachable;
			Need.DesiredCoverageRatio = Desired;
			Need.NeedScoreScale = Scale;
			Need.MaxSurplusValue = 0.f;
			Need.DeficitExposureWeight = Exposure;
			FCoverageTerm Term;
			Term.Mode = Mode;
			Term.FactId = FactId;
			Need.KnowledgeTerms = { Term };
		}
	};

	/** The small test world with whole days, a crew that can survey, and a rival use for it. */
	struct FExploringWorld : FWorld
	{
		FExplorationContent Content;
		TStrongObjectPtr<UStatDefinition> Hands{ NewDefinition<UStatDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Food{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> FoodWanted{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> FoodNeed{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> FoodGoal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Gather{ NewDefinition<UActionDefinition>() };
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem{ NewDefinition<ULivingWorldSimSubsystem>() };
		bool bFood = false;
		int32 DecisionDays = 1;

		/** What a test adds on top. Without bSurveys nobody has a map to complete. */
		bool bSurveys = true;
		TArray<UResourceDefinition*> MoreResources;
		TArray<UNeedDefinition*> MoreNeeds;
		TArray<UGoalDefinition*> MoreGoals;
		TArray<UActionDefinition*> MoreActions;
		TArray<UEvaluationRuleDefinition*> MoreRules;
		TArray<USimulationRuleDefinition*> Upkeep;
		TArray<UTraitDefinition*> Traits;
		TArray<UTraitPackageDefinition*> TraitPackages;
		TArray<UTraitRuleDefinition*> TraitRules;

		explicit FExploringWorld(const TArray<FName>& SiteIds) : FWorld(SiteIds)
		{
			Hands->StatId = TEXT("Hands");
			Stats.Add(Hands.Get());
			FStatValue OneHand;
			OneHand.Stat = Hands.Get();
			OneHand.Value = 1.f;
			Crew->UnitStats = { OneHand };
			SetScoutSight(1.f);
			Scout->UnitStats.Add(OneHand);

			// Three units, all needed: one crew, one job at a time.
			RequireHands(*Content.Survey, 3.f);

			Food->ResourceId = TEXT("Food");
			FoodWanted->ResourceId = TEXT("FoodWanted");
			FoodNeed->NeedId = TEXT("Supply");
			FoodNeed->TrackedResource = Food.Get();
			FoodNeed->BaselineResource = FoodWanted.Get();
			FoodNeed->DesiredCoverageRatio = 1.f;
			FoodNeed->NeedScoreScale = 100.f;
			FoodNeed->MaxSurplusValue = 0.f;
			FoodNeed->DeficitExposureWeight = 0.f;
			FoodGoal->GoalId = TEXT("Supply");
			FoodGoal->RelevantNeeds.Add(FoodNeed.Get());
			Gather->ActionId = TEXT("Gather");
			Gather->LinkedGoal = FoodGoal.Get();
			Gather->MinimumPlanScore = 0.f;
			FResourceAmount Output;
			Output.Resource = Food.Get();
			Output.Amount = 2.f;
			Gather->ResourceOutputs.Add(Output);
			RequireHands(*Gather, 3.f);

			Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		}

		void RequireHands(UActionDefinition& Action, float Amount) const
		{
			FUnitStatRequirement Requirement;
			Requirement.RequiredStat = Hands.Get();
			Requirement.RequiredAmount = Amount;
			Action.UnitStatRequirements = { Requirement };
		}

		/** Gives everybody a food need with this much of the four wanted. */
		void AddFood(float Amount)
		{
			bFood = true;
			for (FScenarioFactionStart& Start : Scenario->FactionStarts)
			{
				FScenarioFactionResourceStart Entry;
				Entry.ResourceDefinition = Food.Get();
				Entry.StartingAmount = Amount;
				Start.StartingResources.Add(Entry);
				Entry.ResourceDefinition = FoodWanted.Get();
				Entry.StartingAmount = 4.f;
				Start.StartingResources.Add(Entry);
			}
		}

		bool Load() const
		{
			TArray<UResourceDefinition*> AllResources = { Strength.Get(), Content.Known.Get(), Content.Reachable.Get() };
			TArray<UNeedDefinition*> AllNeeds = MoreNeeds;
			TArray<UGoalDefinition*> AllGoals = MoreGoals;
			TArray<UActionDefinition*> AllActions = MoreActions;
			AllResources.Append(MoreResources);
			if (bSurveys)
			{
				AllNeeds.Add(Content.Need.Get());
				AllGoals.Add(Content.Goal.Get());
				AllActions.Add(Content.Survey.Get());
			}
			if (bFood)
			{
				AllResources.Append({ Food.Get(), FoodWanted.Get() });
				AllNeeds.Add(FoodNeed.Get());
				AllGoals.Add(FoodGoal.Get());
				AllActions.Add(Gather.Get());
			}
			Subsystem->SetSimulationDefinitions(AllResources, AllNeeds, AllGoals, AllActions,
				{ Crew.Get(), Scout.Get() }, { Sight.Get(), Hands.Get() }, Upkeep, nullptr, MoreRules, DecisionDays, Traits, TraitPackages, TraitRules);
			// The search limits a scenario runs with unless somebody changes them.
			Subsystem->SetHorizonPlannerSettings(DecisionDays, 1024, 4, 3);
			return Subsystem->LoadScenarioDefinition(Scenario.Get());
		}

		void Tick() const
		{
			Subsystem->RunDailySimulationTick();
		}

		const FFactionInstanceState& Live(FName FactionId = Explorer) const
		{
			return *Subsystem->GetSimulationState().Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
		}

		bool Knows(FName SiteId, FName FactId) const
		{
			return Live().Knowledge.Claims.Contains(SiteKey(SiteId, FactId));
		}

		/** Sites whose ways out and owner are both known. */
		int32 CountSurveyed() const
		{
			int32 Count = 0;
			for (const FSiteState& Site : Subsystem->GetSimulationState().Sites)
			{
				Count += Knows(Site.SiteId, FKnowledgeModel::SiteExitsFactId) &&
					Knows(Site.SiteId, FKnowledgeModel::SiteOwnerFactId) ? 1 : 0;
			}
			return Count;
		}

		/** Sites of the surveys that finished today, comma-separated. */
		FString Finished(FName FactionId = Explorer) const
		{
			TArray<FString> Names;
			for (const FPendingObservation& Pending : Subsystem->GetSimulationState().Knowledge.PendingObservations)
			{
				if (Pending.ObserverId == FactionId)
				{
					Names.Add(Pending.Job.SiteId.ToString());
				}
			}
			Names.Sort();
			return FString::Join(Names, TEXT(","));
		}

		float NeedValue(FName NeedId = TEXT("Exploration")) const
		{
			const FFactionNeedState* Found = Live().Needs.FindByPredicate(
				[NeedId](const FFactionNeedState& Candidate) { return Candidate.NeedId == NeedId; });
			return Found ? Found->Value : -1.f;
		}

		/** Everything the faction believes, wants, does and plans. Not the hidden effort. */
		FString DescribeMind(FName FactionId = Explorer) const
		{
			FFactionInstanceState Mind = Live(FactionId);
			FString Jobs;
			for (FActiveFactionAction& Active : Mind.ActiveActions)
			{
				Active.ActionInstanceId.Invalidate();
				Jobs += TEXT("|") + Active.KnowledgeJob.SiteId.ToString() + Active.KnowledgeJob.SubjectId.ToString();
			}
			if (const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(FactionId))
			{
				Jobs += FString::Printf(TEXT("|%.6f|%d|%s"), Plan->PlanScore, Plan->NextDayIndex, *Plan->LastReplanReason);
				for (const FHorizonPlanCommitmentDay& Day : Plan->Days)
				{
					for (int32 Index = 0; Index < Day.ActionIds.Num(); ++Index)
					{
						Jobs += FString::Printf(TEXT("|%s>%s%s=%.6f"), *Day.ActionIds[Index].ToString(),
							*Day.KnowledgeJobs[Index].SiteId.ToString(), *Day.KnowledgeJobs[Index].SubjectId.ToString(),
							Day.ActionScores[Index]);
					}
				}
			}
			return FLivingWorldPlannerTestFixture::FingerprintFaction(Mind) + Jobs + TEXT("|") + Finished(FactionId);
		}
	};
}

#endif
