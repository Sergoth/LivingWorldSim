#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/ActionDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "UObject/StrongObjectPtr.h"

/**
 * In-memory fixture for planner automation tests.
 *
 * Definitions are transient objects owned by the transient subsystem. Tests do
 * not load maps, project assets, Blueprints, or PIE worlds.
 */
class FLivingWorldPlannerTestFixture
{
public:
	FLivingWorldPlannerTestFixture();

	UResourceDefinition* AddResource(
		FName ResourceId,
		float MinValue = 0.0f,
		float MaxValue = 1000.0f
	);

	UNeedDefinition* AddNeed(
		FName NeedId,
		UResourceDefinition* TrackedResource,
		UResourceDefinition* BaselineResource,
		float DesiredCoverageRatio = 1.0f,
		float NeedScoreScale = 100.0f
	);

	UGoalDefinition* AddGoal(
		FName GoalId,
		UNeedDefinition* RelevantNeed,
		float UtilityWeight = 1.0f
	);

	UActionDefinition* AddAction(
		FName ActionId,
		UGoalDefinition* Goal,
		int32 DurationDays = 0
	);

	UStatDefinition* AddStat(FName StatId);

	UUnitDefinition* AddUnit(
		FName UnitTypeId,
		UStatDefinition* Stat,
		float StatValue
	);

	void AddCost(
		UActionDefinition* Action,
		UResourceDefinition* Resource,
		float Amount
	);

	void AddReservation(
		UActionDefinition* Action,
		UResourceDefinition* Resource,
		float Amount
	);

	void AddOutput(
		UActionDefinition* Action,
		UResourceDefinition* Resource,
		float Amount
	);

	void AddUnitStatRequirement(
		UActionDefinition* Action,
		UStatDefinition* Stat,
		float RequiredAmount
	);

	void CommitDefinitions(
		int32 HorizonTicks = 3,
		int32 MaxCandidatePlans = 64,
		int32 MaxBranchingActions = 4,
		int32 MaxActionsPerPlan = 3
	);

	FFactionInstanceState MakeFaction(FName FactionId = TEXT("TestFaction")) const;

	void AddResourceState(
		FFactionInstanceState& Faction,
		UResourceDefinition* Resource,
		float CurrentAmount
	) const;

	void AddMotivationState(
		FFactionInstanceState& Faction,
		UNeedDefinition* Need,
		UGoalDefinition* Goal,
		UActionDefinition* Action
	) const;

	void AddActionState(
		FFactionInstanceState& Faction,
		UGoalDefinition* Goal,
		UActionDefinition* Action
	) const;

	bool SeedUnitsThroughScenario(
		FName FactionId,
		UUnitDefinition* Unit,
		float Count
	);

	FFactionActionPlan GeneratePlan(const FFactionInstanceState& Faction) const;

	/** Planner settings matching CommitDefinitions, for tests that tweak them. */
	FHorizonPlannerSettings MakePlannerSettings() const;

	FFactionActionPlan GeneratePlan(
		const FFactionInstanceState& Faction,
		const FHorizonPlannerSettings& Settings,
		FHorizonPlanCommitment* Commitment = nullptr,
		const TArray<FHorizonConversionMemory>& ConversionMemory = {}
	) const;
	FFactionActionPlan GenerateFacadePlan(
		const FFactionInstanceState& Faction
	) const;

	void ExecutePlanDirect(
		FFactionInstanceState& Faction,
		const FFactionActionPlan& Plan,
		TArray<FWorldUnitGroupState>& UnitGroups
	) const;

	void ProgressActionsDirect(
		FFactionInstanceState& Faction,
		TArray<FWorldUnitGroupState>& UnitGroups
	) const;

	void ExecutePlanFacade(
		FFactionInstanceState& Faction,
		const FFactionActionPlan& Plan
	) const;

	const ULivingWorldSimSubsystem& GetSubsystem() const;
	const FLivingWorldSimulationState& GetState() const;

	static FString DescribePlan(const FFactionActionPlan& Plan);
	static FString FingerprintPlan(const FFactionActionPlan& Plan);
	static FString FingerprintFaction(const FFactionInstanceState& Faction);
	static FString FingerprintSimulationState(
		const FLivingWorldSimulationState& State
	);
	static FString FingerprintExecutionState(
		const FFactionInstanceState& Faction,
		const TArray<FWorldUnitGroupState>& UnitGroups
	);

private:
	TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem;
	mutable int32 ExecutionNextUnitGroupIdNumber = 1;
	TArray<UResourceDefinition*> Resources;
	TArray<UNeedDefinition*> Needs;
	TArray<UGoalDefinition*> Goals;
	TArray<UActionDefinition*> Actions;
	TArray<UUnitDefinition*> Units;
	TArray<UStatDefinition*> Stats;
	int32 HorizonTicks = 3;
	int32 MaxCandidatePlans = 64;
	int32 MaxBranchingActions = 4;
	int32 MaxActionsPerPlan = 3;
};

#endif
