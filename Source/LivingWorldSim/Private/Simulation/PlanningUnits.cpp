#include "Simulation/PlanningModel.h"
#include "Simulation/UnitModel.h"

bool FPlanningModel::MeetsUnitRequirements(
	const FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef
) const
{
	if (!ActionDef)
	{
		return false;
	}

	if (ActionDef->RequiredUnitTags.IsEmpty())
	{
		return true;
	}

	for (const FGameplayTag& RequiredTag : ActionDef->RequiredUnitTags)
	{
		float MatchingUnitCount = 0.f;

		for (const FWorldUnitGroupState& Group : PlanningState.UnitGroups)
		{
			if (Group.Count <= 0.f)
			{
				continue;
			}

			const UUnitDefinition* UnitDef =
				FUnitModel::FindUnitDefinition(Data.UnitDefinitions, Group.UnitTypeId);

			if (UnitDef && UnitDef->UnitTags.HasTag(RequiredTag))
			{
				MatchingUnitCount += Group.Count;
			}
		}

		if (MatchingUnitCount <= 0.f)
		{
			return false;
		}
	}

	return true;
}

bool FPlanningModel::CanApplyUnitConversions(
	const FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef
) const
{
	if (!ActionDef)
	{
		return false;
	}

	for (const FUnitConversionAmount& Conversion : ActionDef->UnitConversions)
	{
		if (!Conversion.FromUnit || !Conversion.ToUnit || Conversion.Count <= 0.f)
		{
			continue;
		}

		float AvailableCount = 0.f;

		for (const FWorldUnitGroupState& Group : PlanningState.UnitGroups)
		{
			if (Group.UnitTypeId == Conversion.FromUnit->UnitTypeId)
			{
				AvailableCount += Group.Count;
			}
		}

		if (AvailableCount < Conversion.Count)
		{
			return false;
		}
	}

	return true;
}

bool FPlanningModel::AssignUnits(
	FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef,
	TArray<FAssignedUnitAmount>& OutAssignedUnits
) const
{
	return FUnitModel::AssignUnitsToGroups(
		PlanningState.FactionId,
		PlanningState.UnitGroups,
		ActionDef,
		OutAssignedUnits,
		Data.UnitDefinitions,
		Data.StatDefinitions
	);
}

void FPlanningModel::ReleaseAssignedUnits(
	FFactionPlanningState& PlanningState,
	const TArray<FAssignedUnitAmount>& AssignedUnits
) const
{
	for (const FAssignedUnitAmount& AssignedUnit : AssignedUnits)
	{
		if (AssignedUnit.bConvertOnCompletion || AssignedUnit.Count <= 0.f)
		{
			continue;
		}

		bool bMerged = false;

		for (FWorldUnitGroupState& Group : PlanningState.UnitGroups)
		{
			if (
				Group.UnitTypeId == AssignedUnit.UnitTypeId &&
				Group.CurrentSiteId == AssignedUnit.SiteId
			)
			{
				Group.Count += AssignedUnit.Count;
				FUnitModel::RecalculateUnitGroupStats(
					Group,
					Data.UnitDefinitions,
					Data.StatDefinitions
				);
				bMerged = true;
				break;
			}
		}

		if (!bMerged)
		{
			FWorldUnitGroupState RestoredGroup;
			RestoredGroup.GroupId = AssignedUnit.GroupId;
			RestoredGroup.OwningFactionId = PlanningState.FactionId;
			RestoredGroup.UnitTypeId = AssignedUnit.UnitTypeId;
			RestoredGroup.Count = AssignedUnit.Count;
			RestoredGroup.CurrentSiteId = AssignedUnit.SiteId;
			FUnitModel::RecalculateUnitGroupStats(
				RestoredGroup,
				Data.UnitDefinitions,
				Data.StatDefinitions
			);
			PlanningState.UnitGroups.Add(RestoredGroup);
		}
	}
}

void FPlanningModel::ApplyAssignedUnitConversions(
	FFactionPlanningState& PlanningState,
	const TArray<FAssignedUnitAmount>& AssignedUnits
) const
{
	for (const FAssignedUnitAmount& AssignedUnit : AssignedUnits)
	{
		if (
			!AssignedUnit.bConvertOnCompletion ||
			AssignedUnit.ConversionTargetUnitTypeId == NAME_None ||
			AssignedUnit.Count <= 0.f
		)
		{
			continue;
		}

		bool bMerged = false;

		for (FWorldUnitGroupState& Group : PlanningState.UnitGroups)
		{
			if (
				Group.UnitTypeId ==
					AssignedUnit.ConversionTargetUnitTypeId &&
				Group.CurrentSiteId == AssignedUnit.SiteId
			)
			{
				Group.Count += AssignedUnit.Count;
				FUnitModel::RecalculateUnitGroupStats(
					Group,
					Data.UnitDefinitions,
					Data.StatDefinitions
				);
				bMerged = true;
				break;
			}
		}

		if (!bMerged)
		{
			FWorldUnitGroupState ConvertedGroup;
			ConvertedGroup.GroupId = FName(*FString::Printf(
				TEXT("Planning_%s_%s"),
				*PlanningState.FactionId.ToString(),
				*AssignedUnit.ConversionTargetUnitTypeId.ToString()
			));
			ConvertedGroup.OwningFactionId = PlanningState.FactionId;
			ConvertedGroup.UnitTypeId =
				AssignedUnit.ConversionTargetUnitTypeId;
			ConvertedGroup.Count = AssignedUnit.Count;
			ConvertedGroup.CurrentSiteId = AssignedUnit.SiteId;
			FUnitModel::RecalculateUnitGroupStats(
				ConvertedGroup,
				Data.UnitDefinitions,
				Data.StatDefinitions
			);
			PlanningState.UnitGroups.Add(ConvertedGroup);
		}
	}
}

void FPlanningModel::ApplyUnitOutputs(
	FFactionPlanningState& PlanningState,
	const UActionDefinition* ActionDef,
	const TArray<FAssignedUnitAmount>& AssignedUnits
) const
{
	if (!ActionDef || ActionDef->UnitOutputs.IsEmpty())
	{
		return;
	}

	const FName SiteId = FUnitModel::ChooseUnitOutputSite(
		PlanningState.FactionId,
		AssignedUnits,
		PlanningState.UnitGroups
	);

	for (const FUnitOutputAmount& Output : ActionDef->UnitOutputs)
	{
		if (!Output.Unit || Output.Count <= 0.f)
		{
			continue;
		}

		const FName UnitTypeId = Output.Unit->UnitTypeId;
		bool bMerged = false;

		for (FWorldUnitGroupState& Group : PlanningState.UnitGroups)
		{
			if (Group.UnitTypeId == UnitTypeId && Group.CurrentSiteId == SiteId)
			{
				Group.Count += Output.Count;
				FUnitModel::RecalculateUnitGroupStats(
					Group,
					Data.UnitDefinitions,
					Data.StatDefinitions
				);
				bMerged = true;
				break;
			}
		}

		if (!bMerged)
		{
			FWorldUnitGroupState NewGroup;
			NewGroup.GroupId = FName(*FString::Printf(
				TEXT("Planning_%s_%s"),
				*PlanningState.FactionId.ToString(),
				*UnitTypeId.ToString()
			));
			NewGroup.OwningFactionId = PlanningState.FactionId;
			NewGroup.UnitTypeId = UnitTypeId;
			NewGroup.Count = Output.Count;
			NewGroup.CurrentSiteId = SiteId;
			FUnitModel::RecalculateUnitGroupStats(
				NewGroup,
				Data.UnitDefinitions,
				Data.StatDefinitions
			);
			PlanningState.UnitGroups.Add(NewGroup);
		}
	}
}
