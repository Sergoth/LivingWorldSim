#include "Simulation/UnitModel.h"

const UUnitDefinition* FUnitModel::FindUnitDefinition(
	TConstArrayView<TObjectPtr<UUnitDefinition>> Definitions,
	const FName& UnitTypeId
)
{
	for (const UUnitDefinition* UnitDef : Definitions)
	{
		if (UnitDef && UnitDef->UnitTypeId == UnitTypeId)
		{
			return UnitDef;
		}
	}

	return nullptr;
}

const UStatDefinition* FUnitModel::FindStatDefinition(
	TConstArrayView<TObjectPtr<UStatDefinition>> Definitions,
	const FName& StatId
)
{
	if (StatId == NAME_None)
	{
		return nullptr;
	}

	for (const UStatDefinition* StatDef : Definitions)
	{
		if (StatDef && StatDef->StatId == StatId)
		{
			return StatDef;
		}
	}

	return nullptr;
}

float FUnitModel::GetUnitStatValue(
	const UUnitDefinition* UnitDef,
	const UStatDefinition* StatDef
)
{
	if (!UnitDef || !StatDef)
	{
		return 0.f;
	}

	for (const FStatValue& StatValue : UnitDef->UnitStats)
	{
		if (StatValue.Stat == StatDef)
		{
			return StatValue.Value;
		}

		if (
			StatValue.Stat &&
			StatValue.Stat->StatId != NAME_None &&
			StatValue.Stat->StatId == StatDef->StatId
		)
		{
			return StatValue.Value;
		}
	}

	return 0.f;
}

float FUnitModel::GetUnitStatValueById(
	TConstArrayView<TObjectPtr<UStatDefinition>> Definitions,
	const UUnitDefinition* UnitDef,
	const FName& StatId
)
{
	return GetUnitStatValue(
		UnitDef,
		FindStatDefinition(Definitions, StatId)
	);
}

void FUnitModel::RecalculateUnitGroupStats(
	FWorldUnitGroupState& Group,
	TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
	TConstArrayView<TObjectPtr<UStatDefinition>> StatDefinitions
)
{
	const UUnitDefinition* UnitDef =
		FindUnitDefinition(UnitDefinitions, Group.UnitTypeId);

	if (!UnitDef)
	{
		Group.bCanAttack = false;
		Group.AttackStrength = 0.f;
		Group.DefenseStrength = 0.f;
		return;
	}

	const float AttackPerUnit =
		GetUnitStatValueById(StatDefinitions, UnitDef, TEXT("Attack"));
	const float DefensePerUnit =
		GetUnitStatValueById(StatDefinitions, UnitDef, TEXT("Defense"));

	Group.bCanAttack = UnitDef->bCanAttack;
	Group.AttackStrength = Group.Count * AttackPerUnit;
	Group.DefenseStrength = Group.Count * DefensePerUnit;
}

bool FUnitModel::AssignUnitsToGroups(
	const FName& FactionId,
	TArray<FWorldUnitGroupState>& AvailableGroups,
	const UActionDefinition* ActionDef,
	TArray<FAssignedUnitAmount>& OutAssignedUnits,
	TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
	TConstArrayView<TObjectPtr<UStatDefinition>> StatDefinitions
)
{
	if (!ActionDef)
	{
		return false;
	}

	TArray<FAssignedUnitAmount> AssignedUnits;

	auto Recalculate =
		[UnitDefinitions, StatDefinitions](FWorldUnitGroupState& Group)
		{
			RecalculateUnitGroupStats(
				Group,
				UnitDefinitions,
				StatDefinitions
			);
		};

	auto RestoreAssignedUnits =
		[FactionId, &AvailableGroups, &Recalculate](
			const TArray<FAssignedUnitAmount>& UnitsToRestore
		)
		{
			for (const FAssignedUnitAmount& AssignedUnit : UnitsToRestore)
			{
				if (AssignedUnit.Count <= 0.f)
				{
					continue;
				}

				bool bMerged = false;

				for (FWorldUnitGroupState& Group : AvailableGroups)
				{
					if (
						Group.OwningFactionId == FactionId &&
						Group.UnitTypeId == AssignedUnit.UnitTypeId &&
						Group.CurrentSiteId == AssignedUnit.SiteId
					)
					{
						Group.Count += AssignedUnit.Count;
						Recalculate(Group);
						bMerged = true;
						break;
					}
				}

				if (!bMerged)
				{
					FWorldUnitGroupState RestoredGroup;
					RestoredGroup.GroupId = AssignedUnit.GroupId;
					RestoredGroup.OwningFactionId = FactionId;
					RestoredGroup.UnitTypeId = AssignedUnit.UnitTypeId;
					RestoredGroup.Count = AssignedUnit.Count;
					RestoredGroup.CurrentSiteId = AssignedUnit.SiteId;
					Recalculate(RestoredGroup);
					AvailableGroups.Add(RestoredGroup);
				}
			}
		};

	auto TakeUnitsByType =
		[
			FactionId,
			&AvailableGroups,
			&AssignedUnits,
			&Recalculate
		](
			const FName& SourceUnitTypeId,
			float Count,
			const FName& ConversionTargetUnitTypeId
		)
		{
			float RemainingCount = Count;

			AvailableGroups.Sort(
				[](
					const FWorldUnitGroupState& Left,
					const FWorldUnitGroupState& Right
				)
				{
					if (Left.UnitTypeId != Right.UnitTypeId)
					{
						return Left.UnitTypeId.ToString() <
							Right.UnitTypeId.ToString();
					}

					return Left.GroupId.ToString() < Right.GroupId.ToString();
				}
			);

			for (int32 Index = AvailableGroups.Num() - 1; Index >= 0; --Index)
			{
				FWorldUnitGroupState& Group = AvailableGroups[Index];

				if (
					Group.OwningFactionId != FactionId ||
					Group.UnitTypeId != SourceUnitTypeId ||
					Group.Count <= 0.f
				)
				{
					continue;
				}

				const float TakenCount =
					FMath::Min(Group.Count, RemainingCount);

				if (TakenCount <= 0.f)
				{
					continue;
				}

				FAssignedUnitAmount AssignedUnit;
				AssignedUnit.GroupId = Group.GroupId;
				AssignedUnit.UnitTypeId = Group.UnitTypeId;
				AssignedUnit.SiteId = Group.CurrentSiteId;
				AssignedUnit.Count = TakenCount;
				AssignedUnit.bConvertOnCompletion = true;
				AssignedUnit.ConversionTargetUnitTypeId =
					ConversionTargetUnitTypeId;
				AssignedUnits.Add(AssignedUnit);

				Group.Count -= TakenCount;
				RemainingCount -= TakenCount;

				if (Group.Count <= KINDA_SMALL_NUMBER)
				{
					AvailableGroups.RemoveAt(Index);
				}
				else
				{
					Recalculate(Group);
				}

				if (RemainingCount <= KINDA_SMALL_NUMBER)
				{
					return true;
				}
			}

			return false;
		};

	for (const FUnitConversionAmount& Conversion : ActionDef->UnitConversions)
	{
		if (!Conversion.FromUnit || !Conversion.ToUnit || Conversion.Count <= 0.f)
		{
			continue;
		}

		if (!TakeUnitsByType(
			Conversion.FromUnit->UnitTypeId,
			Conversion.Count,
			Conversion.ToUnit->UnitTypeId
		))
		{
			RestoreAssignedUnits(AssignedUnits);
			return false;
		}
	}

	for (const FUnitStatRequirement& Requirement : ActionDef->UnitStatRequirements)
	{
		if (!Requirement.RequiredStat || Requirement.RequiredAmount <= 0.f)
		{
			continue;
		}

		float AssignedContribution = 0.f;

		for (const FAssignedUnitAmount& AssignedUnit : AssignedUnits)
		{
			const UUnitDefinition* UnitDef =
				FindUnitDefinition(UnitDefinitions, AssignedUnit.UnitTypeId);

			if (!UnitDef)
			{
				continue;
			}

			if (
				!Requirement.RequiredUnitTags.IsEmpty() &&
				!UnitDef->UnitTags.HasAll(Requirement.RequiredUnitTags)
			)
			{
				continue;
			}

			AssignedContribution +=
				AssignedUnit.Count *
				GetUnitStatValue(UnitDef, Requirement.RequiredStat);
		}

		while (
			AssignedContribution + KINDA_SMALL_NUMBER <
			Requirement.RequiredAmount
		)
		{
			int32 BestGroupIndex = INDEX_NONE;
			float BestUnitStatValue = 0.f;
			bool bBestOverfills = false;
			const float RemainingRequirement =
				Requirement.RequiredAmount - AssignedContribution;

			for (int32 Index = 0; Index < AvailableGroups.Num(); ++Index)
			{
				const FWorldUnitGroupState& Group = AvailableGroups[Index];

				if (Group.OwningFactionId != FactionId || Group.Count <= 0.f)
				{
					continue;
				}

				const UUnitDefinition* UnitDef =
					FindUnitDefinition(UnitDefinitions, Group.UnitTypeId);

				if (!UnitDef)
				{
					continue;
				}

				if (
					!Requirement.RequiredUnitTags.IsEmpty() &&
					!UnitDef->UnitTags.HasAll(Requirement.RequiredUnitTags)
				)
				{
					continue;
				}

				const float UnitStatValue =
					GetUnitStatValue(UnitDef, Requirement.RequiredStat);

				if (UnitStatValue <= 0.f)
				{
					continue;
				}

				const bool bCandidateOverfills =
					UnitStatValue >= RemainingRequirement;
				bool bChooseCandidate = BestGroupIndex == INDEX_NONE;

				if (!bChooseCandidate)
				{
					if (bCandidateOverfills && !bBestOverfills)
					{
						bChooseCandidate = true;
					}
					else if (bCandidateOverfills == bBestOverfills)
					{
						bChooseCandidate = bCandidateOverfills
							? UnitStatValue < BestUnitStatValue
							: UnitStatValue > BestUnitStatValue;

						if (
							FMath::IsNearlyEqual(
								UnitStatValue,
								BestUnitStatValue
							)
						)
						{
							const FWorldUnitGroupState& BestGroup =
								AvailableGroups[BestGroupIndex];

							if (
								Group.UnitTypeId.ToString() <
									BestGroup.UnitTypeId.ToString() ||
								(
									Group.UnitTypeId == BestGroup.UnitTypeId &&
									Group.GroupId.ToString() <
										BestGroup.GroupId.ToString()
								)
							)
							{
								bChooseCandidate = true;
							}
						}
					}
				}

				if (bChooseCandidate)
				{
					BestGroupIndex = Index;
					BestUnitStatValue = UnitStatValue;
					bBestOverfills = bCandidateOverfills;
				}
			}

			if (BestGroupIndex == INDEX_NONE)
			{
				RestoreAssignedUnits(AssignedUnits);
				return false;
			}

			FWorldUnitGroupState& BestGroup = AvailableGroups[BestGroupIndex];
			const float AssignedCount = FMath::Min(1.f, BestGroup.Count);

			FAssignedUnitAmount AssignedUnit;
			AssignedUnit.GroupId = BestGroup.GroupId;
			AssignedUnit.UnitTypeId = BestGroup.UnitTypeId;
			AssignedUnit.SiteId = BestGroup.CurrentSiteId;
			AssignedUnit.Count = AssignedCount;
			AssignedUnit.RequiredStatId = Requirement.RequiredStat->StatId;
			AssignedUnit.ContributedAmount =
				AssignedCount * BestUnitStatValue;
			AssignedUnits.Add(AssignedUnit);

			BestGroup.Count -= AssignedCount;
			AssignedContribution += AssignedUnit.ContributedAmount;

			if (BestGroup.Count <= KINDA_SMALL_NUMBER)
			{
				AvailableGroups.RemoveAt(BestGroupIndex);
			}
			else
			{
				Recalculate(BestGroup);
			}
		}
	}

	OutAssignedUnits.Append(AssignedUnits);
	return true;
}

bool FUnitModel::UnitDefinitionHasTag(
	const UUnitDefinition* UnitDef,
	const FGameplayTag& UnitTag
)
{
	return UnitDef && UnitTag.IsValid() && UnitDef->UnitTags.HasTag(UnitTag);
}

float FUnitModel::EvaluateDerivedStatFromUnits(
	TConstArrayView<FWorldUnitGroupState> UnitGroups,
	TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
	const FName& FactionId,
	const FDerivedStatRule& Rule
)
{
	if (Rule.SourceScope != EDerivedStatSourceScope::Units || !Rule.SourceStat)
	{
		return 0.f;
	}

	float Total = 0.f;
	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId != FactionId)
		{
			continue;
		}
		const UUnitDefinition* Unit =
			FindUnitDefinition(UnitDefinitions, Group.UnitTypeId);
		if (!Unit ||
			(!Rule.RequiredUnitTags.IsEmpty() &&
			 !Unit->UnitTags.HasAll(Rule.RequiredUnitTags)))
		{
			continue;
		}
		Total += Group.Count * GetUnitStatValue(Unit, Rule.SourceStat) * Rule.Weight;
	}
	return Total;
}

float FUnitModel::GetFactionUnitCountByTag(
	TConstArrayView<FWorldUnitGroupState> UnitGroups,
	TConstArrayView<TObjectPtr<UUnitDefinition>> UnitDefinitions,
	const FName& FactionId,
	const FGameplayTag& UnitTag,
	const FName& SiteId
)
{
	float Total = 0.f;
	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId != FactionId ||
			(!SiteId.IsNone() && Group.CurrentSiteId != SiteId))
		{
			continue;
		}
		if (UnitDefinitionHasTag(
			FindUnitDefinition(UnitDefinitions, Group.UnitTypeId),
			UnitTag
		))
		{
			Total += Group.Count;
		}
	}
	return Total;
}

float FUnitModel::GetFactionAttackStrength(
	TConstArrayView<FWorldUnitGroupState> UnitGroups,
	const FName& FactionId,
	const FName& SiteId
)
{
	float Total = 0.f;
	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId == FactionId &&
			(SiteId.IsNone() || Group.CurrentSiteId == SiteId))
		{
			Total += Group.AttackStrength;
		}
	}
	return Total;
}

float FUnitModel::GetFactionDefenseStrength(
	TConstArrayView<FWorldUnitGroupState> UnitGroups,
	const FName& FactionId,
	const FName& SiteId
)
{
	float Total = 0.f;
	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId == FactionId &&
			(SiteId.IsNone() || Group.CurrentSiteId == SiteId))
		{
			Total += Group.DefenseStrength;
		}
	}
	return Total;
}

FWorldUnitGroupState* FUnitModel::FindCompatibleUnitGroup(
	TArrayView<FWorldUnitGroupState> UnitGroups,
	const FName& FactionId,
	const FName& UnitTypeId,
	const FName& SiteId
)
{
	for (FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId == FactionId &&
			Group.UnitTypeId == UnitTypeId &&
			Group.CurrentSiteId == SiteId)
		{
			return &Group;
		}
	}
	return nullptr;
}

FName FUnitModel::ChooseUnitOutputSite(
	const FName& FactionId,
	const TArray<FAssignedUnitAmount>& AssignedUnits,
	TConstArrayView<FWorldUnitGroupState> UnitGroups
)
{
	for (const FAssignedUnitAmount& Assigned : AssignedUnits)
	{
		if (Assigned.SiteId != NAME_None)
		{
			return Assigned.SiteId;
		}
	}

	TMap<FName, float> CountsBySite;

	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		if (Group.OwningFactionId == FactionId && Group.Count > 0.f)
		{
			CountsBySite.FindOrAdd(Group.CurrentSiteId) += Group.Count;
		}
	}

	FName BestSite = NAME_None;
	float BestCount = 0.f;

	for (const TPair<FName, float>& Entry : CountsBySite)
	{
		// Ties go to the lexically smaller site id so the choice is deterministic.
		if (
			Entry.Value > BestCount + KINDA_SMALL_NUMBER ||
			(FMath::IsNearlyEqual(Entry.Value, BestCount) && Entry.Key.LexicalLess(BestSite))
		)
		{
			BestSite = Entry.Key;
			BestCount = Entry.Value;
		}
	}

	return BestSite;
}
