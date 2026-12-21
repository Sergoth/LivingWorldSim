#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/UnitDefinition.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldTestFixtures.h"

// Shared real-content helpers for Stage 4/5 tests: the exact Phase 3B
// BP_SimRunner registration of the FiveRegionTest content.

namespace LivingWorldPhase3BContent
{
	inline UObject* Load(const TCHAR* PackagePath)
	{
		const FString Package(PackagePath);
		return FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package)).TryLoad();
	}

	/** The exact Phase 3B BP_SimRunner registration, including the trailing null. */
	struct FLegacyArrays
	{
		TArray<UResourceDefinition*> Resources;
		TArray<UNeedDefinition*> Needs;
		TArray<UGoalDefinition*> Goals;
		TArray<UActionDefinition*> Actions;
		TArray<UUnitDefinition*> Units;
		TArray<UStatDefinition*> Stats;
		TArray<USimulationRuleDefinition*> SimulationRules;
		TArray<UEvaluationRuleDefinition*> EvaluationRules;
		UTerritoryControlRulesDefinition* Territory = nullptr;
		UScenarioDefinition* Scenario = nullptr;

		bool Load()
		{
			using LivingWorldPhase3BContent::Load;
			Resources = {
				Cast<UResourceDefinition>(Load(TEXT("/Game/DataAssets/Resources/DA_Resource_Food"))),
				Cast<UResourceDefinition>(Load(TEXT("/Game/DataAssets/Resources/DA_Resource_MilitaryStrength"))),
				Cast<UResourceDefinition>(Load(TEXT("/Game/DataAssets/Resources/DA_Resource_LaborCapacity"))),
				Cast<UResourceDefinition>(Load(TEXT("/Game/DataAssets/Resources/DA_Resource_FoodUpkeep"))),
				Cast<UResourceDefinition>(Load(TEXT("/Game/DataAssets/Resources/DA_Resource_LargestPerceivedThreatLevel"))),
				nullptr };
			Needs = {
				Cast<UNeedDefinition>(Load(TEXT("/Game/DataAssets/Needs/DA_Need_FoodSecurity"))),
				Cast<UNeedDefinition>(Load(TEXT("/Game/DataAssets/Needs/DA_Need_Security"))) };
			Goals = {
				Cast<UGoalDefinition>(Load(TEXT("/Game/DataAssets/Goals/DA_Goal_IncreaseFoodSupply"))),
				Cast<UGoalDefinition>(Load(TEXT("/Game/DataAssets/Goals/DA_Goal_ImproveSecurity"))) };
			Actions = {
				Cast<UActionDefinition>(Load(TEXT("/Game/DataAssets/Actions/DA_Action_BasicGatherFoodMission"))),
				Cast<UActionDefinition>(Load(TEXT("/Game/DataAssets/Actions/DA_Action_BasicTrainWarrior"))),
				Cast<UActionDefinition>(Load(TEXT("/Game/DataAssets/Actions/DA_Action_BasicDemoteWarrior"))),
				Cast<UActionDefinition>(Load(TEXT("/Game/DataAssets/Actions/DA_Action_BasicScavengeFood"))),
				Cast<UActionDefinition>(Load(TEXT("/Game/DataAssets/Actions/DA_Action_BasicRecruitWorker"))) };
			Units = {
				Cast<UUnitDefinition>(Load(TEXT("/Game/DataAssets/Units/DA_Unit_Worker"))),
				Cast<UUnitDefinition>(Load(TEXT("/Game/DataAssets/Units/DA_Unit_Scout"))),
				Cast<UUnitDefinition>(Load(TEXT("/Game/DataAssets/Units/DA_Unit_Warrior"))),
				Cast<UUnitDefinition>(Load(TEXT("/Game/DataAssets/Units/DA_Unit_Drake"))) };
			Stats = {
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_Attack"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_Defense"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_LaborCapacity"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_MilitaryStrength"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_LaborOutput"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_FoodUpkeep"))),
				Cast<UStatDefinition>(Load(TEXT("/Game/DataAssets/Stats/DA_Stat_FoodConsumption"))) };
			SimulationRules = {
				Cast<USimulationRuleDefinition>(Load(TEXT("/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep"))) };
			EvaluationRules = {
				Cast<UEvaluationRuleDefinition>(Load(TEXT("/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel"))) };
			Territory = Cast<UTerritoryControlRulesDefinition>(
				Load(TEXT("/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default")));
			Scenario = Cast<UScenarioDefinition>(Load(TEXT("/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest")));

			return !Actions.Contains(nullptr) && Scenario && Territory && Units.Num() == 4 && !Units.Contains(nullptr) && !Stats.Contains(nullptr);
		}

		void Register(ULivingWorldSimSubsystem& Subsystem) const
		{
			Subsystem.SetSimulationDefinitions(Resources, Needs, Goals, Actions, Units, Stats,
				SimulationRules, Territory, EvaluationRules, 3);
		}
	};

	/**
	 * Fingerprint with each faction's resource, need, goal, and action arrays
	 * sorted by ID, so array order alone never counts as a difference.
	 */
	inline FString OrderInsensitiveFingerprint(const FLivingWorldSimulationState& InState)
	{
		FLivingWorldSimulationState State = InState;
		for (FFactionInstanceState& Faction : State.Factions)
		{
			Faction.Resources.Sort([](const FResourceState& A, const FResourceState& B) { return A.ResourceId.ToString() < B.ResourceId.ToString(); });
			Faction.Needs.Sort([](const FFactionNeedState& A, const FFactionNeedState& B) { return A.NeedId.ToString() < B.NeedId.ToString(); });
			Faction.Goals.Sort([](const FFactionGoalState& A, const FFactionGoalState& B) { return A.GoalId.ToString() < B.GoalId.ToString(); });
			Faction.Actions.Sort([](const FFactionActionState& A, const FFactionActionState& B) { return A.ActionId.ToString() < B.ActionId.ToString(); });
			// Active-action instance IDs are FGuid::NewGuid() values, unique per
			// run by design, so two otherwise identical runs never share them.
			for (FActiveFactionAction& Active : Faction.ActiveActions)
			{
				Active.ActionInstanceId.Invalidate();
			}
		}
		return FLivingWorldPlannerTestFixture::FingerprintSimulationState(State);
	}
}

#endif
