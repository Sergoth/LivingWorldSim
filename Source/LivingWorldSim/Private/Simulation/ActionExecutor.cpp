#include "Simulation/ActionExecutor.h"

#include "Simulation/ActionEffects.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/UnitModel.h"

FActionExecutor::FActionExecutor(const FActionExecutionData& InData)
	: Data(InData)
{
}

const UActionDefinition* FActionExecutor::FindActionDefinition(
	const FName& ActionId
) const
{
	for (const UActionDefinition* ActionDef : Data.ActionDefinitions)
	{
		if (ActionDef && ActionDef->ActionId == ActionId)
		{
			return ActionDef;
		}
	}

	return nullptr;
}

bool FActionExecutor::MeetsUnitRequirements(
	const FFactionInstanceState& Faction,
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

	if (!Data.UnitGroups)
	{
		return false;
	}

	for (const FGameplayTag& RequiredTag : ActionDef->RequiredUnitTags)
	{
		float MatchingUnitCount = 0.f;

		for (const FWorldUnitGroupState& Group : *Data.UnitGroups)
		{
			if (
				Group.OwningFactionId != Faction.FactionId ||
				Group.Count <= 0.f
			)
			{
				continue;
			}

			const UUnitDefinition* UnitDef =
				FUnitModel::FindUnitDefinition(
					Data.UnitDefinitions,
					Group.UnitTypeId
				);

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

bool FActionExecutor::CanApplyUnitConversions(
	const FFactionInstanceState& Faction,
	const UActionDefinition* ActionDef
) const
{
	if (!ActionDef || !Data.UnitGroups)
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

		for (const FWorldUnitGroupState& Group : *Data.UnitGroups)
		{
			if (
				Group.OwningFactionId == Faction.FactionId &&
				Group.UnitTypeId == Conversion.FromUnit->UnitTypeId
			)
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

bool FActionExecutor::AssignUnits(
	const FFactionInstanceState& Faction,
	const UActionDefinition* ActionDef,
	TArray<FAssignedUnitAmount>& OutAssignedUnits
) const
{
	if (!Data.UnitGroups)
	{
		return false;
	}

	return FUnitModel::AssignUnitsToGroups(
		Faction.FactionId,
		*Data.UnitGroups,
		ActionDef,
		OutAssignedUnits,
		Data.UnitDefinitions,
		Data.StatDefinitions
	);
}

void FActionExecutor::AddOrMergeUnitGroup(
	const FName& FactionId,
	const FName& UnitTypeId,
	float Count,
	const FName& SiteId,
	const FName& PreferredGroupId
) const
{
	if (!Data.UnitGroups || Count <= 0.f)
	{
		return;
	}

	for (FWorldUnitGroupState& Group : *Data.UnitGroups)
	{
		if (
			Group.OwningFactionId == FactionId &&
			Group.UnitTypeId == UnitTypeId &&
			Group.CurrentSiteId == SiteId
		)
		{
			Group.Count += Count;
			FUnitModel::RecalculateUnitGroupStats(
				Group,
				Data.UnitDefinitions,
				Data.StatDefinitions
			);
			return;
		}
	}

	FWorldUnitGroupState NewGroup;
	NewGroup.GroupId = PreferredGroupId != NAME_None
		? PreferredGroupId
		: FName(*FString::Printf(
			TEXT("Group%d"),
			Data.NextUnitGroupIdNumber
				? (*Data.NextUnitGroupIdNumber)++
				: Data.UnitGroups->Num() + 1
		));
	NewGroup.OwningFactionId = FactionId;
	NewGroup.UnitTypeId = UnitTypeId;
	NewGroup.Count = Count;
	NewGroup.CurrentSiteId = SiteId;
	FUnitModel::RecalculateUnitGroupStats(
		NewGroup,
		Data.UnitDefinitions,
		Data.StatDefinitions
	);
	Data.UnitGroups->Add(NewGroup);
}

void FActionExecutor::ApplyUnitOutputs(
	const FName& FactionId,
	const UActionDefinition* ActionDef,
	const TArray<FAssignedUnitAmount>& AssignedUnits
) const
{
	if (!ActionDef || ActionDef->UnitOutputs.IsEmpty() || !Data.UnitGroups)
	{
		return;
	}

	const FName SiteId = FUnitModel::ChooseUnitOutputSite(
		FactionId,
		AssignedUnits,
		*Data.UnitGroups
	);

	for (const FUnitOutputAmount& Output : ActionDef->UnitOutputs)
	{
		if (Output.Unit && Output.Count > 0.f)
		{
			AddOrMergeUnitGroup(FactionId, Output.Unit->UnitTypeId, Output.Count, SiteId);
		}
	}
}

void FActionExecutor::ReleaseAssignedUnits(
	const FName& FactionId,
	const TArray<FAssignedUnitAmount>& AssignedUnits
) const
{
	for (const FAssignedUnitAmount& AssignedUnit : AssignedUnits)
	{
		if (AssignedUnit.bConvertOnCompletion || AssignedUnit.Count <= 0.f)
		{
			continue;
		}

		AddOrMergeUnitGroup(
			FactionId,
			AssignedUnit.UnitTypeId,
			AssignedUnit.Count,
			AssignedUnit.SiteId,
			AssignedUnit.GroupId
		);
	}
}

void FActionExecutor::ApplyAssignedUnitConversions(
	const FName& FactionId,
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

		AddOrMergeUnitGroup(
			FactionId,
			AssignedUnit.ConversionTargetUnitTypeId,
			AssignedUnit.Count,
			AssignedUnit.SiteId
		);
	}
}

float FActionExecutor::EvaluateDerivedStatFromUnits(
	const FName& FactionId,
	const FDerivedStatRule& Rule
) const
{
	if (
		!Data.UnitGroups ||
		Rule.SourceScope != EDerivedStatSourceScope::Units ||
		!Rule.SourceStat
	)
	{
		return 0.f;
	}

	float TotalValue = 0.f;

	for (const FWorldUnitGroupState& Group : *Data.UnitGroups)
	{
		if (Group.OwningFactionId != FactionId)
		{
			continue;
		}

		const UUnitDefinition* UnitDef =
			FUnitModel::FindUnitDefinition(
				Data.UnitDefinitions,
				Group.UnitTypeId
			);

		if (!UnitDef)
		{
			continue;
		}

		if (
			!Rule.RequiredUnitTags.IsEmpty() &&
			!UnitDef->UnitTags.HasAll(Rule.RequiredUnitTags)
		)
		{
			continue;
		}

		TotalValue +=
			Group.Count *
			FUnitModel::GetUnitStatValue(UnitDef, Rule.SourceStat) *
			Rule.Weight;
	}

	return TotalValue;
}

float FActionExecutor::GetReservedResourceAmount(
	const FFactionInstanceState& Faction,
	const FName& ResourceId
) const
{
	float ReservedAmount = 0.f;

	for (const FActiveFactionAction& ActiveAction : Faction.ActiveActions)
	{
		for (const FResourceState& ReservedResource : ActiveAction.ReservedResources)
		{
			if (ReservedResource.ResourceId == ResourceId)
			{
				ReservedAmount += ReservedResource.CurrentAmount;
			}
		}
	}

	return ReservedAmount;
}

void FActionExecutor::SyncDerivedStats(
	FFactionInstanceState& Faction
) const
{
	for (FResourceState& Resource : Faction.Resources)
	{
		const UStatDefinition* StatDef =
			FUnitModel::FindStatDefinition(
				Data.StatDefinitions,
				Resource.ResourceId
			);

		if (!StatDef || StatDef->DerivedRules.IsEmpty())
		{
			continue;
		}

		float DerivedTotal = 0.f;

		for (const FDerivedStatRule& Rule : StatDef->DerivedRules)
		{
			DerivedTotal += EvaluateDerivedStatFromUnits(
				Faction.FactionId,
				Rule
			);
		}

		const float OldAmount = Resource.CurrentAmount;
		const float ReservedAmount =
			GetReservedResourceAmount(Faction, Resource.ResourceId);
		Resource.CurrentAmount =
			FMath::Max(0.f, DerivedTotal - ReservedAmount);

		if (Data.bLogResourceDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Synced derived faction resource | Faction: %s | Resource: %s | Derived: %.1f | Reserved: %.1f | %.1f -> %.1f"),
				*Faction.FactionName,
				*Resource.ResourceId.ToString(),
				DerivedTotal,
				ReservedAmount,
				OldAmount,
				Resource.CurrentAmount
			);
		}
	}
}

void FActionExecutor::ExecutePlan(
	FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan
) const
{
	for (const FPlannedFactionAction& PlannedAction : Plan.Actions)
	{
		SyncDerivedStats(Faction);

		const UActionDefinition* ActionDef =
			FindActionDefinition(PlannedAction.ActionId);

		if (!ActionDef)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could not execute planned action %s: missing ActionDefinition."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		// Checked before anything is paid. Nothing is chosen anew here.
		if (FKnowledgeExploration::IsKnowledgeAction(ActionDef) && (
			!PlannedAction.KnowledgeJob.IsSet() ||
			PlannedAction.KnowledgeJob.FactId != FKnowledgeExploration::GetSoughtFact(ActionDef->KnowledgeEffect) ||
			ActionDef->DurationDays < 1 ||
			Faction.ActiveActions.ContainsByPredicate([&PlannedAction](const FActiveFactionAction& Active)
			{
				return Active.KnowledgeJob.IsSet() && Active.KnowledgeJob.IsSameWork(PlannedAction.KnowledgeJob);
			})))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could not execute planned action %s: it has nothing of its own to look at, or no duration."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		if (!MeetsUnitRequirements(Faction, ActionDef))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could not execute planned action %s: missing required unit tags."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		if (!CanApplyUnitConversions(Faction, ActionDef))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could not execute planned action %s: insufficient source units for conversion."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		if (!FActionEffects::CanAfford(ActionDef, Faction.Resources))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could no longer afford planned action %s during execution."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		TArray<FAssignedUnitAmount> AssignedUnits;

		if (!AssignUnits(Faction, ActionDef, AssignedUnits))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s could not execute planned action %s: insufficient assignable unit stat contribution."),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
			continue;
		}

		if (ActionDef->DurationDays > 0)
		{
			FActiveFactionAction ActiveAction;
			ActiveAction.ActionId = ActionDef->ActionId;
			ActiveAction.RemainingDays = ActionDef->DurationDays;
			ActiveAction.AssignedUnits = AssignedUnits;
			ActiveAction.KnowledgeJob = PlannedAction.KnowledgeJob;

			for (
				const FResourceAmount& Reservation :
				ActionDef->ResourceReservations
			)
			{
				if (!Reservation.Resource)
				{
					continue;
				}

				FResourceState ReservedResource;
				ReservedResource.Resource = Reservation.Resource;
				ReservedResource.ResourceId = Reservation.Resource->ResourceId;
				ReservedResource.CurrentAmount = Reservation.Amount;
				ReservedResource.DesiredAmount = Reservation.Amount;
				ActiveAction.ReservedResources.Add(ReservedResource);
			}

			FActionEffects::ApplyCosts(
				ActionDef,
				Faction.Resources,
				true,
				Data.bLogResourceDetails
			);
			FActionEffects::ApplyReservations(
				ActionDef,
				Faction.Resources,
				true,
				Data.bLogResourceDetails
			);
			Faction.ActiveActions.Add(ActiveAction);
			SyncDerivedStats(Faction);

			if (Data.bLogPlanningSummary)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("%s started multi-day action %s lasting %d days."),
					*Faction.FactionName,
					*ActionDef->ActionId.ToString(),
					ActionDef->DurationDays
				);
			}

			continue;
		}

		if (Data.bLogPlanningSummary)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s executing planned action %s"),
				*Faction.FactionName,
				*PlannedAction.ActionId.ToString()
			);
		}

		FActionEffects::ApplyCosts(
			ActionDef,
			Faction.Resources,
			true,
			Data.bLogResourceDetails
		);
		FActionEffects::ApplyReservations(
			ActionDef,
			Faction.Resources,
			true,
			Data.bLogResourceDetails
		);
		FActionEffects::ApplyOutputs(
			ActionDef,
			Faction.Resources,
			true,
			Data.bLogResourceDetails
		);
		ApplyAssignedUnitConversions(Faction.FactionId, AssignedUnits);
		ApplyUnitOutputs(Faction.FactionId, ActionDef, AssignedUnits);
		ReleaseAssignedUnits(Faction.FactionId, AssignedUnits);
		SyncDerivedStats(Faction);
	}
}

void FActionExecutor::ProgressActiveActions(
	FFactionInstanceState& Faction
) const
{
	for (int32 Index = Faction.ActiveActions.Num() - 1; Index >= 0; --Index)
	{
		FActiveFactionAction& ActiveAction = Faction.ActiveActions[Index];
		ActiveAction.RemainingDays--;

		if (Data.bLogPlanningDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s progressed active action %s. Remaining Days: %d"),
				*Faction.FactionName,
				*ActiveAction.ActionId.ToString(),
				ActiveAction.RemainingDays
			);
		}

		if (ActiveAction.RemainingDays > 0)
		{
			continue;
		}

		const UActionDefinition* ActionDef =
			FindActionDefinition(ActiveAction.ActionId);

		if (ActionDef)
		{
			// Nothing is looked at yet, or what a faction learns would depend on
			// whose turn came first.
			if (Data.PendingObservations && ActiveAction.KnowledgeJob.IsSet())
			{
				FPendingObservation& Pending = Data.PendingObservations->AddDefaulted_GetRef();
				Pending.ObserverId = Faction.FactionId;
				Pending.ActionId = ActionDef->ActionId;
				Pending.DueDay = Data.Day + 1;
				Pending.Effect = ActionDef->KnowledgeEffect;
				Pending.Job = ActiveAction.KnowledgeJob;
			}

			FActionEffects::ApplyOutputs(
				ActionDef,
				Faction.Resources,
				true,
				Data.bLogResourceDetails
			);
			ApplyAssignedUnitConversions(
				Faction.FactionId,
				ActiveAction.AssignedUnits
			);
			ApplyUnitOutputs(
				Faction.FactionId,
				ActionDef,
				ActiveAction.AssignedUnits
			);
			ReleaseAssignedUnits(
				Faction.FactionId,
				ActiveAction.AssignedUnits
			);
			SyncDerivedStats(Faction);

			if (Data.bLogPlanningSummary)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("%s completed active action %s."),
					*Faction.FactionName,
					*ActiveAction.ActionId.ToString()
				);
			}
		}

		Faction.ActiveActions.RemoveAt(Index);
	}
}
