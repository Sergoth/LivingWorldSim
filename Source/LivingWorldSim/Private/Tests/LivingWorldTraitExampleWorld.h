#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/LivingWorldKnowledgeExampleWorld.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// The real assets of DA_Scenario_TraitExample, which Scripts/CreateTraitExample.py creates.

namespace LivingWorldTraitExample
{
	using namespace LivingWorldKnowledgeExample;

	inline FTraitActor GuildActor() { return FActorTraits::MakeFaction(Guild); }
	inline FTraitActor RiverClan() { return FTraitActor(TEXT("Organization"), TEXT("RiverClan")); }
	inline const TCHAR* const ClanTeachings = TEXT("ClanTeachings");

	struct FTraitExample : FExample
	{
		TArray<UTraitDefinition*> Traits;
		TArray<UTraitPackageDefinition*> TraitPackages;
		TArray<UTraitRuleDefinition*> TraitRules;

		bool LoadAssets(const TCHAR* Path =
			TEXT("/Game/DataAssets/Scenarios/TraitExample/DA_Scenario_TraitExample.DA_Scenario_TraitExample"))
		{
			const UScenarioDefinition* Asset = LoadObject<UScenarioDefinition>(nullptr, Path);
			if (!Asset)
			{
				return false;
			}
			for (const TSoftObjectPtr<ULivingWorldContentSetDefinition>& Entry : Asset->ContentSets)
			{
				const ULivingWorldContentSetDefinition* Set = Entry.LoadSynchronous();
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
				LoadAll(Set->Traits, Traits);
				LoadAll(Set->TraitPackages, TraitPackages);
				LoadAll(Set->TraitRules, TraitRules);
			}
			Scenario.Reset(DuplicateObject<UScenarioDefinition>(Asset, GetTransientPackage()));
			return true;
		}

		FScenarioFactionStart& Start(const FName Id) const
		{
			return *Scenario->FactionStarts.FindByPredicate(
				[Id](const FScenarioFactionStart& Candidate) { return Candidate.FactionId == Id; });
		}

		bool Begin()
		{
			Subsystem->SetSimulationDefinitions(Resources, Needs, Goals, Actions, Units, Stats, SimulationRules,
				nullptr, EvaluationRules, 3, Traits, TraitPackages, TraitRules);
			Configure(*Subsystem);
			return Subsystem->LoadScenarioDefinition(Scenario.Get());
		}

		/** What the guild sets out to do on each of the coming days. */
		TArray<FString> Live(const int32 Days, const FName FactionId = Guild) const
		{
			TArray<FString> Result;
			for (int32 Day = 0; Day < Days; ++Day)
			{
				Subsystem->RunDailySimulationTick();
				Result.Add(FString::JoinBy(Started(*Subsystem, FactionId), TEXT("+"),
					[](const FName Id) { return Id.ToString(); }));
			}
			return Result;
		}
	};
}

#endif
