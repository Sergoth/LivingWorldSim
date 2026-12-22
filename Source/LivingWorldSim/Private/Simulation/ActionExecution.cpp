#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ActionExecutor.h"

namespace LivingWorldActionExecution
{
	FActionExecutionData MakeExecutionData(
		const TArray<TObjectPtr<UActionDefinition>>& ActionDefinitions,
		const TArray<TObjectPtr<UUnitDefinition>>& UnitDefinitions,
		const TArray<TObjectPtr<UStatDefinition>>& StatDefinitions,
		TArray<FWorldUnitGroupState>& UnitGroups,
		int32& NextUnitGroupIdNumber,
		bool bLogPlanningSummary,
		bool bLogPlanningDetails,
		bool bLogResourceDetails
	)
	{
		FActionExecutionData Data;
		Data.ActionDefinitions = ActionDefinitions;
		Data.UnitDefinitions = UnitDefinitions;
		Data.StatDefinitions = StatDefinitions;
		Data.UnitGroups = &UnitGroups;
		Data.NextUnitGroupIdNumber = &NextUnitGroupIdNumber;
		Data.bLogPlanningSummary = bLogPlanningSummary;
		Data.bLogPlanningDetails = bLogPlanningDetails;
		Data.bLogResourceDetails = bLogResourceDetails;
		return Data;
	}
}

void ULivingWorldSimSubsystem::ExecuteActionPlan(
	FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan
)
{
	const FActionExecutionData Data =
		LivingWorldActionExecution::MakeExecutionData(
			ActionDefinitions,
			UnitDefinitions,
			StatDefinitions,
			SimulationState.UnitGroups,
			SimulationState.NextUnitGroupIdNumber,
			bLogPlanningSummary,
			bLogPlanningDetails,
			bLogResourceDetails
		);
	FActionExecutor(Data).ExecutePlan(Faction, Plan);
}

void ULivingWorldSimSubsystem::ProgressActiveActionsForFaction(
	FFactionInstanceState& Faction
)
{
	FActionExecutionData Data =
		LivingWorldActionExecution::MakeExecutionData(
			ActionDefinitions,
			UnitDefinitions,
			StatDefinitions,
			SimulationState.UnitGroups,
			SimulationState.NextUnitGroupIdNumber,
			bLogPlanningSummary,
			bLogPlanningDetails,
			bLogResourceDetails
		);
	Data.PendingObservations = &SimulationState.Knowledge.PendingObservations;
	Data.Day = SimulationState.SimulatedDayCount;
	FActionExecutor(Data).ProgressActiveActions(Faction);
}
