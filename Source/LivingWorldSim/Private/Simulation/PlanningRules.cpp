#include "Simulation/PlanningModel.h"

void FPlanningModel::ApplySimulationRules(
	FFactionPlanningState& PlanningState
) const
{
	for (const USimulationRuleDefinition* RuleDef : Data.SimulationRuleDefinitions)
	{
		if (
			!RuleDef ||
			RuleDef->RuleType != ESimulationRuleType::ResourceUpkeep ||
			RuleDef->Timing != ESimulationRuleTiming::StartOfDay ||
			!RuleDef->DriverResource ||
			!RuleDef->AffectedResource
		)
		{
			continue;
		}

		float DriverResourceAmount = 0.f;

		for (const FResourceState& ResourceState : PlanningState.Resources)
		{
			if (
				ResourceState.ResourceId ==
				RuleDef->DriverResource->ResourceId
			)
			{
				DriverResourceAmount = ResourceState.CurrentAmount;
				break;
			}
		}

		if (DriverResourceAmount <= 0.f)
		{
			continue;
		}

		float DriverUnits = 0.f;

		if (RuleDef->DriverAmount > 0.f)
		{
			DriverUnits = DriverResourceAmount / RuleDef->DriverAmount;
		}

		if (RuleDef->bUseFloor)
		{
			DriverUnits = FMath::FloorToFloat(DriverUnits);
		}

		const float ResourceDelta =
			DriverUnits * RuleDef->AffectedAmountPerDriverUnit;

		for (FResourceState& ResourceState : PlanningState.Resources)
		{
			if (
				ResourceState.ResourceId ==
				RuleDef->AffectedResource->ResourceId
			)
			{
				ResourceState.CurrentAmount = FMath::Max(
					0.f,
					ResourceState.CurrentAmount + ResourceDelta
				);
				break;
			}
		}
	}

	SyncDerivedStats(PlanningState);
}