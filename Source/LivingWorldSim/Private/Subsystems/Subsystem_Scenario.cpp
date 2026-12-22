#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Simulation/ScenarioModel.h"

bool ULivingWorldSimSubsystem::LoadScenarioDefinition(
	const UScenarioDefinition* ScenarioDefinition
)
{
	if (!IsValid(ScenarioDefinition))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("LoadScenarioDefinition failed: ScenarioDefinition is invalid.")
		);

		return false;
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Loading scenario definition '%s'."),
		*ScenarioDefinition->GetName()
	);

	// Stage 4: build the whole Scenario start in a copy of the current state and
	// commit only if every step succeeds. A failure leaves geography, factions,
	// units, and claims exactly as they were.
	FLivingWorldSimulationState StagedState = SimulationState;
	int32 AppliedStartingSiteClaims = 0;
	TArray<FLivingWorldDefinitionDiagnostic> StagingDiagnostics;
	const bool bStaged = FScenarioModel::StageScenarioState(
		*ScenarioDefinition,
		MakeLegacyStagingDefinitions(),
		StagedState,
		AppliedStartingSiteClaims,
		StagingDiagnostics
	);

	for (const FLivingWorldDefinitionDiagnostic& Diagnostic : StagingDiagnostics)
	{
		if (Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error)
		{
			UE_LOG(LogTemp, Error, TEXT("LoadScenarioDefinition failed: %s"), *Diagnostic.Message);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("LoadScenarioDefinition warning: %s"), *Diagnostic.Message);
		}
	}

	if (!bStaged)
	{
		return false;
	}

	SimulationState = MoveTemp(StagedState);
	RememberScenario(*ScenarioDefinition);
	ClearPlanCommitments();
	StartScenarioTraits(*ScenarioDefinition);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Scenario '%s' loaded geography '%s' and initialized %d scenario factions."),
		*ScenarioDefinition->GetName(),
		*ScenarioDefinition->AuthoredGeography->GetName(),
		SimulationState.Factions.Num()
	);

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("  Scenario Faction | Id='%s' | Type='%s' | Name='%s' | Resources=%d | Needs=%d | Goals=%d | Actions=%d"),
			*Faction.FactionId.ToString(),
			*Faction.FactionType.ToString(),
			*Faction.FactionName,
			Faction.Resources.Num(),
			Faction.Needs.Num(),
			Faction.Goals.Num(),
			Faction.Actions.Num()
		);

		for (const FResourceState& ResourceState : Faction.Resources)
		{
			if (ResourceState.CurrentAmount != 0.0f)
			{
				UE_LOG(
					LogTemp,
					Log,
					TEXT("    Starting Resource | ResourceId='%s' | CurrentAmount=%.1f"),
					*ResourceState.ResourceId.ToString(),
					ResourceState.CurrentAmount
				);
			}
		}

		for (const FWorldUnitGroupState& UnitGroup : SimulationState.UnitGroups)
		{
			if (UnitGroup.OwningFactionId != Faction.FactionId)
			{
				continue;
			}

			UE_LOG(
				LogTemp,
				Log,
				TEXT("    Starting UnitGroup | GroupId='%s' | UnitTypeId='%s' | Count=%.1f | SiteId='%s' | CanAttack=%s | Attack=%.1f | Defense=%.1f"),
				*UnitGroup.GroupId.ToString(),
				*UnitGroup.UnitTypeId.ToString(),
				UnitGroup.Count,
				*UnitGroup.CurrentSiteId.ToString(),
				UnitGroup.bCanAttack ? TEXT("true") : TEXT("false"),
				UnitGroup.AttackStrength,
				UnitGroup.DefenseStrength
			);
		}

		const FScenarioFactionStart* MatchingFactionStart =
			ScenarioDefinition->FactionStarts.FindByPredicate(
				[&Faction](const FScenarioFactionStart& FactionStart)
				{
					return FactionStart.FactionId == Faction.FactionId;
				}
			);

		if (MatchingFactionStart)
		{
			const FSiteState* StartingSite = FindSite(MatchingFactionStart->StartingSiteId);

			if (StartingSite)
			{
				UE_LOG(
					LogTemp,
					Log,
					TEXT("    Starting Site | SiteId='%s' | ClaimsSite=%s | Owner='%s' | Control=%.1f | Cleared=%s | Threat=%.1f"),
					*StartingSite->SiteId.ToString(),
					MatchingFactionStart->bClaimsStartingSite ? TEXT("true") : TEXT("false"),
					*StartingSite->OwningFactionId.ToString(),
					StartingSite->ControlPercent,
					StartingSite->bIsCleared ? TEXT("true") : TEXT("false"),
					StartingSite->ThreatLevel
				);
			}
		}
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Scenario starting unit groups initialized. UnitGroups=%d."),
		SimulationState.UnitGroups.Num()
	);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Scenario starting site claims applied. ClaimedSites=%d."),
		AppliedStartingSiteClaims
	);

	return true;
}

void ULivingWorldSimSubsystem::LogScenarioStartSummary() const
{
	auto FindFactionById = [this](FName FactionId) -> const FFactionInstanceState*
		{
			return SimulationState.Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Faction)
				{
					return Faction.FactionId == FactionId;
				}
			);
		};

	auto FindSiteByIdLocal = [this](FName SiteId) -> const FSiteState*
		{
			return SimulationState.Sites.FindByPredicate(
				[SiteId](const FSiteState& Site)
				{
					return Site.SiteId == SiteId;
				}
			);
		};

	UE_LOG(LogTemp, Log, TEXT("========== Scenario Start Summary =========="));
	UE_LOG(
		LogTemp,
		Log,
		TEXT("Factions=%d | Sites=%d | UnitGroups=%d"),
		SimulationState.Factions.Num(),
		SimulationState.Sites.Num(),
		SimulationState.UnitGroups.Num()
	);

	UE_LOG(LogTemp, Log, TEXT("---- Owned Starting Sites / Footholds ----"));

	int32 OwnedSiteCount = 0;

	for (const FSiteState& Site : SimulationState.Sites)
	{
		if (Site.OwningFactionId.IsNone())
		{
			continue;
		}

		const FFactionInstanceState* OwningFaction = FindFactionById(Site.OwningFactionId);

		UE_LOG(
			LogTemp,
			Log,
			TEXT("  Site='%s' | Name='%s' | Owner='%s' | OwnerName='%s' | Control=%.1f | Cleared=%s | Threat=%.1f"),
			*Site.SiteId.ToString(),
			*Site.DisplayName.ToString(),
			*Site.OwningFactionId.ToString(),
			OwningFaction ? *OwningFaction->FactionName : TEXT("Unknown"),
			Site.ControlPercent,
			Site.bIsCleared ? TEXT("true") : TEXT("false"),
			Site.ThreatLevel
		);

		++OwnedSiteCount;
	}

	if (OwnedSiteCount == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("  None"));
	}

	UE_LOG(LogTemp, Log, TEXT("---- Faction Unit Groups ----"));

	for (const FFactionInstanceState& Faction : SimulationState.Factions)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("  Faction='%s' | Type='%s' | Name='%s'"),
			*Faction.FactionId.ToString(),
			*Faction.FactionType.ToString(),
			*Faction.FactionName
		);

		int32 FactionUnitGroupCount = 0;

		for (const FWorldUnitGroupState& UnitGroup : SimulationState.UnitGroups)
		{
			if (UnitGroup.OwningFactionId != Faction.FactionId)
			{
				continue;
			}

			const FSiteState* CurrentSite = FindSiteByIdLocal(UnitGroup.CurrentSiteId);

			UE_LOG(
				LogTemp,
				Log,
				TEXT("    Group='%s' | UnitType='%s' | Count=%.1f | Site='%s' | SiteName='%s' | CanAttack=%s | Attack=%.1f | Defense=%.1f"),
				*UnitGroup.GroupId.ToString(),
				*UnitGroup.UnitTypeId.ToString(),
				UnitGroup.Count,
				*UnitGroup.CurrentSiteId.ToString(),
				CurrentSite ? *CurrentSite->DisplayName.ToString() : TEXT("Unknown"),
				UnitGroup.bCanAttack ? TEXT("true") : TEXT("false"),
				UnitGroup.AttackStrength,
				UnitGroup.DefenseStrength
			);

			++FactionUnitGroupCount;
		}

		if (FactionUnitGroupCount == 0)
		{
			UE_LOG(LogTemp, Log, TEXT("    No unit groups."));
		}
	}

	UE_LOG(LogTemp, Log, TEXT("---- Mobile Threats / Non-Owner Hostiles ----"));

	int32 MobileThreatCount = 0;

	for (const FWorldUnitGroupState& UnitGroup : SimulationState.UnitGroups)
	{
		const FFactionInstanceState* OwningFaction = FindFactionById(UnitGroup.OwningFactionId);

		if (!OwningFaction)
		{
			continue;
		}

		if (OwningFaction->FactionType != FName(TEXT("Threat")))
		{
			continue;
		}

		const FSiteState* CurrentSite = FindSiteByIdLocal(UnitGroup.CurrentSiteId);

		const bool bOwnsCurrentSite =
			CurrentSite
			&& CurrentSite->OwningFactionId == UnitGroup.OwningFactionId;

		UE_LOG(
			LogTemp,
			Log,
			TEXT("  ThreatFaction='%s' | Name='%s' | Group='%s' | UnitType='%s' | Count=%.1f | Site='%s' | SiteName='%s' | OwnsSite=%s | Attack=%.1f | Defense=%.1f"),
			*OwningFaction->FactionId.ToString(),
			*OwningFaction->FactionName,
			*UnitGroup.GroupId.ToString(),
			*UnitGroup.UnitTypeId.ToString(),
			UnitGroup.Count,
			*UnitGroup.CurrentSiteId.ToString(),
			CurrentSite ? *CurrentSite->DisplayName.ToString() : TEXT("Unknown"),
			bOwnsCurrentSite ? TEXT("true") : TEXT("false"),
			UnitGroup.AttackStrength,
			UnitGroup.DefenseStrength
		);

		++MobileThreatCount;
	}

	if (MobileThreatCount == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("  None"));
	}

	UE_LOG(LogTemp, Log, TEXT("============================================"));
}
