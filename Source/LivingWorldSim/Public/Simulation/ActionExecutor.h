#pragma once

#include "CoreMinimal.h"
#include "Data/ActionDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Types/PlanningTypes.h"

/**
 * Mutable state and read-only definitions required for authoritative action
 * execution.
 */
struct LIVINGWORLDSIM_API FActionExecutionData
{
	TArray<TObjectPtr<UActionDefinition>> ActionDefinitions;
	TArray<TObjectPtr<UUnitDefinition>> UnitDefinitions;
	TArray<TObjectPtr<UStatDefinition>> StatDefinitions;
	TArray<FWorldUnitGroupState>* UnitGroups = nullptr;
	int32* NextUnitGroupIdNumber = nullptr;

	/** Receives what completed surveys are to look at tomorrow morning. Null drops it. */
	TArray<FPendingObservation>* PendingObservations = nullptr;

	/** The day being simulated. Used only to date the above. */
	int32 Day = 0;

	bool bLogPlanningSummary = false;
	bool bLogPlanningDetails = false;
	bool bLogResourceDetails = false;
};

/**
 * Plain C++ service that applies selected plans to authoritative faction and
 * unit state.
 *
 * Unlike the planner, this service intentionally mutates the state supplied in
 * FActionExecutionData. It does not own that state and has no subsystem or
 * world dependency.
 */
class LIVINGWORLDSIM_API FActionExecutor
{
public:
	explicit FActionExecutor(const FActionExecutionData& InData);

	void ExecutePlan(
		FFactionInstanceState& Faction,
		const FFactionActionPlan& Plan
	) const;

	void ProgressActiveActions(
		FFactionInstanceState& Faction
	) const;

private:
	const FActionExecutionData& Data;

	const UActionDefinition* FindActionDefinition(
		const FName& ActionId
	) const;

	bool MeetsUnitRequirements(
		const FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef
	) const;

	bool CanApplyUnitConversions(
		const FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef
	) const;

	bool AssignUnits(
		const FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef,
		TArray<FAssignedUnitAmount>& OutAssignedUnits
	) const;

	void ReleaseAssignedUnits(
		const FName& FactionId,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;

	void ApplyAssignedUnitConversions(
		const FName& FactionId,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;

	void ApplyUnitOutputs(
		const FName& FactionId,
		const UActionDefinition* ActionDef,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	) const;

	void AddOrMergeUnitGroup(
		const FName& FactionId,
		const FName& UnitTypeId,
		float Count,
		const FName& SiteId,
		const FName& PreferredGroupId = NAME_None
	) const;

	float EvaluateDerivedStatFromUnits(
		const FName& FactionId,
		const FDerivedStatRule& Rule
	) const;

	void SyncDerivedStats(FFactionInstanceState& Faction) const;

	float GetReservedResourceAmount(
		const FFactionInstanceState& Faction,
		const FName& ResourceId
	) const;
};
