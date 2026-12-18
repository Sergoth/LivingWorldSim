#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/UnitModel.h"

UUnitDefinition* ULivingWorldSimSubsystem::FindUnitDefinitionById(const FName& UnitTypeId) const
{
	return const_cast<UUnitDefinition*>(
		FUnitModel::FindUnitDefinition(UnitDefinitions, UnitTypeId)
	);
}

bool ULivingWorldSimSubsystem::UnitDefinitionHasTag(
	const UUnitDefinition* UnitDef,
	const FGameplayTag& UnitTag
) const
{
	return FUnitModel::UnitDefinitionHasTag(UnitDef, UnitTag);
}

const UStatDefinition* ULivingWorldSimSubsystem::FindStatDefinitionById(
	const FName& StatId
) const
{
	return FUnitModel::FindStatDefinition(StatDefinitions, StatId);
}

float ULivingWorldSimSubsystem::GetUnitStatValue(
	const UUnitDefinition* UnitDef,
	const UStatDefinition* StatDef
) const
{
	return FUnitModel::GetUnitStatValue(UnitDef, StatDef);
}

float ULivingWorldSimSubsystem::GetUnitStatValueById(
	const UUnitDefinition* UnitDef,
	const FName& StatId
) const
{
	return FUnitModel::GetUnitStatValueById(
		StatDefinitions,
		UnitDef,
		StatId
	);
}

float ULivingWorldSimSubsystem::EvaluateDerivedStatFromUnits(
	const FName& FactionId,
	const FDerivedStatRule& Rule
) const
{
	return FUnitModel::EvaluateDerivedStatFromUnits(
		SimulationState.UnitGroups,
		UnitDefinitions,
		FactionId,
		Rule
	);
}

float ULivingWorldSimSubsystem::EvaluateFactionDerivedStat(
	const FName& FactionId,
	const UStatDefinition* StatDef
) const
{
	if (!StatDef)
	{
		return 0.f;
	}

	if (StatDef->DerivedRules.IsEmpty())
	{
		return 0.f;
	}

	float TotalValue = 0.f;

	for (const FDerivedStatRule& Rule : StatDef->DerivedRules)
	{
		TotalValue +=
			EvaluateDerivedStatFromUnits(
				FactionId,
				Rule
			);
	}

	return TotalValue;
}

bool ULivingWorldSimSubsystem::DoesResourceHaveDerivedStat(
	const FName& ResourceId
) const
{
	const UStatDefinition* StatDef =
		FindStatDefinitionById(ResourceId);

	return StatDef && !StatDef->DerivedRules.IsEmpty();
}

void ULivingWorldSimSubsystem::SyncDerivedStatsToFactionResources(
	FFactionInstanceState& Faction
)
{
	for (FResourceState& Resource : Faction.Resources)
	{
		const UStatDefinition* MatchingStat =
			FindStatDefinitionById(Resource.ResourceId);

		if (!MatchingStat || MatchingStat->DerivedRules.IsEmpty())
		{
			continue;
		}

		const float OldAmount = Resource.CurrentAmount;

		const float DerivedTotal =
			EvaluateFactionDerivedStat(
				Faction.FactionId,
				MatchingStat
			);

		const float ReservedAmount =
			GetReservedResourceAmountForFaction(
				Faction,
				Resource.ResourceId
			);

		Resource.CurrentAmount =
			FMath::Max(
				0.f,
				DerivedTotal - ReservedAmount
			);

		if (bLogResourceDetails)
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

float ULivingWorldSimSubsystem::GetReservedResourceAmountForFaction(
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

void ULivingWorldSimSubsystem::RecalculateUnitGroupStats(
	FWorldUnitGroupState& Group
)
{
	FUnitModel::RecalculateUnitGroupStats(
		Group,
		UnitDefinitions,
		StatDefinitions
	);
}

bool ULivingWorldSimSubsystem::DoesFactionMeetUnitRequirements(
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
		if (bLogPlanningDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Requirement Debug | Action %s has no RequiredUnitTags, passing by default."),
				*ActionDef->ActionId.ToString()
			);
		}

		return true;
	}

	for (const FGameplayTag& RequiredTag : ActionDef->RequiredUnitTags)
	{
		const float MatchingUnitCount = GetFactionUnitCountByTag(
			Faction.FactionId,
			RequiredTag
		);

		if (MatchingUnitCount <= 0.f)
		{
			return false;
		}
	}

	return true;
}

bool ULivingWorldSimSubsystem::CanFactionApplyUnitConversions(
	const FFactionInstanceState& Faction,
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

		for (const FWorldUnitGroupState& Group : SimulationState.UnitGroups)
		{
			if (Group.OwningFactionId == Faction.FactionId &&
				Group.UnitTypeId == Conversion.FromUnit->UnitTypeId)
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

bool ULivingWorldSimSubsystem::AssignUnitsForActionToUnitGroups(
	const FName& FactionId,
	TArray<FWorldUnitGroupState>& AvailableGroups,
	const UActionDefinition* ActionDef,
	TArray<FAssignedUnitAmount>& OutAssignedUnits
)
{
	return FUnitModel::AssignUnitsToGroups(
		FactionId,
		AvailableGroups,
		ActionDef,
		OutAssignedUnits,
		UnitDefinitions,
		StatDefinitions
	);
}
bool ULivingWorldSimSubsystem::AssignUnitsForAction(
	FFactionInstanceState& Faction,
	const UActionDefinition* ActionDef,
	TArray<FAssignedUnitAmount>& OutAssignedUnits
)
{
	return AssignUnitsForActionToUnitGroups(
		Faction.FactionId,
		SimulationState.UnitGroups,
		ActionDef,
		OutAssignedUnits
	);
}

void ULivingWorldSimSubsystem::ReleaseAssignedUnits(
	const FName& FactionId,
	const TArray<FAssignedUnitAmount>& AssignedUnits
)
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
			AssignedUnit.SiteId
		);
	}
}

void ULivingWorldSimSubsystem::ApplyAssignedUnitConversions(
	const FName& FactionId,
	const TArray<FAssignedUnitAmount>& AssignedUnits
)
{
	for (const FAssignedUnitAmount& AssignedUnit : AssignedUnits)
	{
		if (!AssignedUnit.bConvertOnCompletion ||
			AssignedUnit.ConversionTargetUnitTypeId == NAME_None ||
			AssignedUnit.Count <= 0.f)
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

float ULivingWorldSimSubsystem::GetFactionUnitCountByTag(
	const FName& FactionId,
	const FGameplayTag& UnitTag
) const
{
	return FUnitModel::GetFactionUnitCountByTag(
		SimulationState.UnitGroups,
		UnitDefinitions,
		FactionId,
		UnitTag
	);
}

float ULivingWorldSimSubsystem::GetFactionUnitCountAtSiteByTag(
	const FName& FactionId,
	const FName& SiteId,
	const FGameplayTag& UnitTag
) const
{
	return FUnitModel::GetFactionUnitCountByTag(
		SimulationState.UnitGroups,
		UnitDefinitions,
		FactionId,
		UnitTag,
		SiteId
	);
}

float ULivingWorldSimSubsystem::GetFactionAttackStrength(
	const FName& FactionId
) const
{
	return FUnitModel::GetFactionAttackStrength(
		SimulationState.UnitGroups,
		FactionId
	);
}

float ULivingWorldSimSubsystem::GetFactionDefenseStrength(
	const FName& FactionId
) const
{
	return FUnitModel::GetFactionDefenseStrength(
		SimulationState.UnitGroups,
		FactionId
	);
}

float ULivingWorldSimSubsystem::GetFactionAttackStrengthAtSite(
	const FName& FactionId,
	const FName& SiteId
) const
{
	return FUnitModel::GetFactionAttackStrength(
		SimulationState.UnitGroups,
		FactionId,
		SiteId
	);
}

float ULivingWorldSimSubsystem::GetFactionDefenseStrengthAtSite(
	const FName& FactionId,
	const FName& SiteId
) const
{
	return FUnitModel::GetFactionDefenseStrength(
		SimulationState.UnitGroups,
		FactionId,
		SiteId
	);
}

FWorldUnitGroupState ULivingWorldSimSubsystem::CreateUnitGroup(
	const FName& OwningFactionId,
	const FName& UnitTypeId,
	float Count,
	const FName& CurrentSiteId
)
{
	FWorldUnitGroupState Group;

	Group.GroupId = GenerateUnitGroupId();
	Group.OwningFactionId = OwningFactionId;
	Group.UnitTypeId = UnitTypeId;
	Group.Count = Count;
	Group.CurrentSiteId = CurrentSiteId;

	RecalculateUnitGroupStats(Group);

	if (!FindUnitDefinitionById(UnitTypeId))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("CreateUnitGroup warning: Unit definition %s was not found."),
			*UnitTypeId.ToString()
		);
	}

	return Group;
}

FWorldUnitGroupState* ULivingWorldSimSubsystem::FindCompatibleUnitGroup(
	const FName& FactionId,
	const FName& UnitTypeId,
	const FName& SiteId
)
{
	return FUnitModel::FindCompatibleUnitGroup(
		SimulationState.UnitGroups,
		FactionId,
		UnitTypeId,
		SiteId
	);
}

bool ULivingWorldSimSubsystem::AddOrMergeUnitGroup(
	const FName& FactionId,
	const FName& UnitTypeId,
	float Count,
	const FName& SiteId
)
{
	if (FactionId == NAME_None || UnitTypeId == NAME_None || SiteId == NAME_None || Count <= 0.f)
	{
		return false;
	}

	if (!FindUnitDefinitionById(UnitTypeId))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("AddOrMergeUnitGroup failed: missing UnitDefinition for %s"),
			*UnitTypeId.ToString()
		);

		return false;
	}

	FWorldUnitGroupState* ExistingGroup =
		FindCompatibleUnitGroup(FactionId, UnitTypeId, SiteId);

	if (ExistingGroup)
	{
		const float OldCount = ExistingGroup->Count;
		ExistingGroup->Count += Count;
		RecalculateUnitGroupStats(*ExistingGroup);

		if (bLogResourceDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Merged unit group | Faction: %s | Unit: %s | Site: %s | %.1f -> %.1f"),
				*FactionId.ToString(),
				*UnitTypeId.ToString(),
				*SiteId.ToString(),
				OldCount,
				ExistingGroup->Count
			);
		}

		return true;
	}

	FWorldUnitGroupState NewGroup =
		CreateUnitGroup(FactionId, UnitTypeId, Count, SiteId);

	SimulationState.UnitGroups.Add(NewGroup);

	if (bLogResourceDetails)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Created unit group | Group: %s | Faction: %s | Unit: %s | Count: %.1f | Site: %s"),
			*NewGroup.GroupId.ToString(),
			*FactionId.ToString(),
			*UnitTypeId.ToString(),
			Count,
			*SiteId.ToString()
		);
	}

	return true;
}

bool ULivingWorldSimSubsystem::RemoveFactionUnitsByType(
	const FName& FactionId,
	const FName& UnitTypeId,
	float Count
)
{
	if (FactionId == NAME_None || UnitTypeId == NAME_None || Count <= 0.f)
	{
		return false;
	}

	float RemainingToRemove = Count;

	for (int32 Index = SimulationState.UnitGroups.Num() - 1; Index >= 0; --Index)
	{
		FWorldUnitGroupState& Group = SimulationState.UnitGroups[Index];

		if (Group.OwningFactionId != FactionId || Group.UnitTypeId != UnitTypeId)
		{
			continue;
		}

		const float RemovedFromThisGroup =
			FMath::Min(Group.Count, RemainingToRemove);

		const float OldCount = Group.Count;
		Group.Count -= RemovedFromThisGroup;
		RemainingToRemove -= RemovedFromThisGroup;

		if (bLogResourceDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Removed units | Faction: %s | Unit: %s | Group: %s | %.1f -> %.1f"),
				*FactionId.ToString(),
				*UnitTypeId.ToString(),
				*Group.GroupId.ToString(),
				OldCount,
				Group.Count
			);
		}

		if (Group.Count <= 0.f)
		{
			SimulationState.UnitGroups.RemoveAt(Index);
		}
		else
		{
			RecalculateUnitGroupStats(Group);
		}

		if (RemainingToRemove <= 0.f)
		{
			return true;
		}
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("RemoveFactionUnitsByType partially failed | Faction: %s | Unit: %s | Requested: %.1f | Missing: %.1f"),
		*FactionId.ToString(),
		*UnitTypeId.ToString(),
		Count,
		RemainingToRemove
	);

	return false;
}

bool ULivingWorldSimSubsystem::ConvertFactionUnits(
	const FName& FactionId,
	const FName& FromUnitTypeId,
	const FName& ToUnitTypeId,
	float Count
)
{
	if (FactionId == NAME_None ||
		FromUnitTypeId == NAME_None ||
		ToUnitTypeId == NAME_None ||
		Count <= 0.f)
	{
		return false;
	}

	if (!FindUnitDefinitionById(FromUnitTypeId) || !FindUnitDefinitionById(ToUnitTypeId))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ConvertFactionUnits failed: missing unit definition. From: %s | To: %s"),
			*FromUnitTypeId.ToString(),
			*ToUnitTypeId.ToString()
		);

		return false;
	}

	float RemainingToConvert = Count;
	bool bConvertedAny = false;

	for (int32 Index = SimulationState.UnitGroups.Num() - 1; Index >= 0; --Index)
	{
		FWorldUnitGroupState& SourceGroup = SimulationState.UnitGroups[Index];

		if (SourceGroup.OwningFactionId != FactionId ||
			SourceGroup.UnitTypeId != FromUnitTypeId)
		{
			continue;
		}

		const float ConvertedFromThisGroup =
			FMath::Min(SourceGroup.Count, RemainingToConvert);

		if (ConvertedFromThisGroup <= 0.f)
		{
			continue;
		}

		const FName SourceSiteId = SourceGroup.CurrentSiteId;
		const float OldSourceCount = SourceGroup.Count;

		SourceGroup.Count -= ConvertedFromThisGroup;
		RemainingToConvert -= ConvertedFromThisGroup;
		bConvertedAny = true;

		if (bLogResourceDetails)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Converted units source | Faction: %s | From: %s | Group: %s | Site: %s | %.1f -> %.1f"),
				*FactionId.ToString(),
				*FromUnitTypeId.ToString(),
				*SourceGroup.GroupId.ToString(),
				*SourceSiteId.ToString(),
				OldSourceCount,
				SourceGroup.Count
			);
		}

		if (SourceGroup.Count <= 0.f)
		{
			SimulationState.UnitGroups.RemoveAt(Index);
		}
		else
		{
			RecalculateUnitGroupStats(SourceGroup);
		}

		AddOrMergeUnitGroup(
			FactionId,
			ToUnitTypeId,
			ConvertedFromThisGroup,
			SourceSiteId
		);

		if (RemainingToConvert <= 0.f)
		{
			break;
		}
	}

	if (!bConvertedAny)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ConvertFactionUnits failed | Faction: %s | No units of type %s found."),
			*FactionId.ToString(),
			*FromUnitTypeId.ToString()
		);

		return false;
	}

	if (RemainingToConvert > 0.f)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ConvertFactionUnits partial success | Faction: %s | Converted %.1f / %.1f from %s to %s"),
			*FactionId.ToString(),
			Count - RemainingToConvert,
			Count,
			*FromUnitTypeId.ToString(),
			*ToUnitTypeId.ToString()
		);

		return false;
	}

	if (bLogResourceDetails)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ConvertFactionUnits success | Faction: %s | %.1f %s -> %s"),
			*FactionId.ToString(),
			Count,
			*FromUnitTypeId.ToString(),
			*ToUnitTypeId.ToString()
		);
	}

	return true;
}

void ULivingWorldSimSubsystem::InitializeTestUnitGroups()
{
	SimulationState.UnitGroups.Empty();
	SimulationState.NextUnitGroupIdNumber = 1;

	FName Orc1Id = NAME_None;
	FName Orc2Id = NAME_None;
	FName Human1Id = NAME_None;
	FName SmaugId = NAME_None;

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		if (Faction.FactionId == "Orc1")
		{
			Orc1Id = Faction.FactionId;
		}
		else if (Faction.FactionId == "Orc2")
		{
			Orc2Id = Faction.FactionId;
		}
		else if (Faction.FactionId == "Human1")
		{
			Human1Id = Faction.FactionId;
		}
		else if (Faction.FactionName == "Smaug")
		{
			SmaugId = Faction.FactionId;
		}
	}

	const FName MarketSquareId = "Site1";
	const FName CityHallId = "Site4";
	const FName ColdStorageId = "Site7";
	const FName FishingDockId = "Site10";

	SimulationState.UnitGroups.Add(CreateUnitGroup(Orc1Id, "Warrior", 8.f, MarketSquareId));
	SimulationState.UnitGroups.Add(CreateUnitGroup(Human1Id, "Worker", 5.f, FishingDockId));
	SimulationState.UnitGroups.Add(CreateUnitGroup(Human1Id, "Scout", 2.f, CityHallId));
	SimulationState.UnitGroups.Add(CreateUnitGroup(Orc2Id, "Warrior", 6.f, ColdStorageId));

	if (SmaugId != NAME_None)
	{
		SimulationState.UnitGroups.Add(CreateUnitGroup(SmaugId, "Drake", 1.f, MarketSquareId));
	}
	else
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("InitializeTestUnitGroups could not add Drake: Smaug faction was not found.")
		);
	}

	LogUnitGroupSummary();

	//Temp Test Logging

	//End Test Logging
}

void ULivingWorldSimSubsystem::LogFactionUnitSummary(
	const FFactionInstanceState& Faction
) const
{
	TMap<FName, float> UnitCountsByType;
	float TotalAttack = 0.f;
	float TotalDefense = 0.f;

	for (const FWorldUnitGroupState& Group : SimulationState.UnitGroups)
	{
		if (Group.OwningFactionId != Faction.FactionId)
		{
			continue;
		}

		UnitCountsByType.FindOrAdd(Group.UnitTypeId) += Group.Count;
		TotalAttack += Group.AttackStrength;
		TotalDefense += Group.DefenseStrength;
	}

	if (UnitCountsByType.Num() == 0)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s beginning units | none"),
			*Faction.FactionName
		);

		return;
	}

	TArray<FName> UnitTypes;
	UnitCountsByType.GetKeys(UnitTypes);
	UnitTypes.Sort(
		[](const FName& Left, const FName& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);

	FString UnitSummary;

	for (const FName& UnitType : UnitTypes)
	{
		const float* Count = UnitCountsByType.Find(UnitType);

		if (!Count)
		{
			continue;
		}

		if (!UnitSummary.IsEmpty())
		{
			UnitSummary += TEXT(", ");
		}

		UnitSummary += FString::Printf(
			TEXT("%s: %.1f"),
			*UnitType.ToString(),
			*Count
		);
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s beginning units | %s | Attack: %.1f | Defense: %.1f"),
		*Faction.FactionName,
		*UnitSummary,
		TotalAttack,
		TotalDefense
	);
}

void ULivingWorldSimSubsystem::LogUnitGroupSummary() const
{
	if (!bLogWorldStateSummaries)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("----- Unit Group Summary -----"));

	for (const FWorldUnitGroupState& Group : SimulationState.UnitGroups)
	{
		const FSiteState* Site = FindSite(Group.CurrentSiteId);

		const FString SiteName = Site
			? Site->DisplayName.ToString()
			: FString(TEXT("Unknown Site"));

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Group %s | Faction: %s | Unit: %s | Count: %.1f | Site: %s (%s) | CanAttack: %s | Attack: %.1f | Defense: %.1f"),
			*Group.GroupId.ToString(),
			*Group.OwningFactionId.ToString(),
			*Group.UnitTypeId.ToString(),
			Group.Count,
			*SiteName,
			*Group.CurrentSiteId.ToString(),
			Group.bCanAttack ? TEXT("true") : TEXT("false"),
			Group.AttackStrength,
			Group.DefenseStrength
		);
	}
	UE_LOG(LogTemp, Warning, TEXT("----- END Unit Group Summary -----"));
}