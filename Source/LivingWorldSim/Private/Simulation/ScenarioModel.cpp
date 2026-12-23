#include "Simulation/ScenarioModel.h"

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Simulation/ActorTraits.h"
#include "Simulation/GeographyModel.h"
#include "Simulation/IdGenerator.h"
#include "Simulation/KnowledgeExploration.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"
#include "Simulation/TerritoryModel.h"
#include "Simulation/UnitModel.h"

namespace LivingWorldScenarioStaging
{
	static bool Fail(
		const UScenarioDefinition& Scenario,
		ELivingWorldDefinitionDiagnosticCode Code,
		const FString& Message,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics,
		FName SemanticId = NAME_None
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = ELivingWorldDefinitionDiagnosticSeverity::Error;
		Diagnostic.Code = Code;
		Diagnostic.Message = FString::Printf(
			TEXT("Scenario '%s': %s"), *Scenario.GetName(), *Message);
		Diagnostic.SubjectPrimaryAssetId = Scenario.GetPrimaryAssetId();
		Diagnostic.SubjectPath = FSoftObjectPath(&Scenario);
		Diagnostic.SemanticId = SemanticId;
		OutDiagnostics.Add(MoveTemp(Diagnostic));
		return false;
	}

	static void Warn(
		const UScenarioDefinition& Scenario,
		ELivingWorldDefinitionDiagnosticCode Code,
		const FString& Message,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics,
		FName SemanticId = NAME_None
	)
	{
		Fail(Scenario, Code, Message, OutDiagnostics, SemanticId);
		OutDiagnostics.Last().Severity = ELivingWorldDefinitionDiagnosticSeverity::Warning;
	}

	/** State-targeting equivalent of ULivingWorldSimSubsystem::AddOrMergeUnitGroup. */
	static bool AddOrMergeUnitGroup(
		FLivingWorldSimulationState& State,
		const FScenarioStagingDefinitions& Definitions,
		const FName& FactionId,
		const FName& UnitTypeId,
		float Count,
		const FName& SiteId
	)
	{
		if (FactionId.IsNone() || UnitTypeId.IsNone() || SiteId.IsNone() || Count <= 0.f)
		{
			return false;
		}

		if (!FUnitModel::FindUnitDefinition(Definitions.Units, UnitTypeId))
		{
			return false;
		}

		if (FWorldUnitGroupState* Existing = FUnitModel::FindCompatibleUnitGroup(
			State.UnitGroups, FactionId, UnitTypeId, SiteId))
		{
			Existing->Count += Count;
			FUnitModel::RecalculateUnitGroupStats(*Existing, Definitions.Units, Definitions.Stats);
			return true;
		}

		FWorldUnitGroupState Group;
		Group.GroupId = FSimulationIdGenerator::GenerateUnitGroupId(State);
		Group.OwningFactionId = FactionId;
		Group.UnitTypeId = UnitTypeId;
		Group.Count = Count;
		Group.CurrentSiteId = SiteId;
		FUnitModel::RecalculateUnitGroupStats(Group, Definitions.Units, Definitions.Stats);
		State.UnitGroups.Add(Group);
		return true;
	}

	/** State-targeting equivalent of ULivingWorldSimSubsystem::SyncDerivedStatsToFactionResources. */
	static void SyncDerivedStatsToFactionResources(
		const FLivingWorldSimulationState& State,
		const FScenarioStagingDefinitions& Definitions,
		FFactionInstanceState& Faction
	)
	{
		for (FResourceState& Resource : Faction.Resources)
		{
			const UStatDefinition* MatchingStat =
				FUnitModel::FindStatDefinition(Definitions.Stats, Resource.ResourceId);
			if (!MatchingStat || MatchingStat->DerivedRules.IsEmpty())
			{
				continue;
			}

			float DerivedTotal = 0.f;
			for (const FDerivedStatRule& Rule : MatchingStat->DerivedRules)
			{
				DerivedTotal += FUnitModel::EvaluateDerivedStatFromUnits(
					State.UnitGroups, Definitions.Units, Faction.FactionId, Rule);
			}

			float ReservedAmount = 0.f;
			for (const FActiveFactionAction& ActiveAction : Faction.ActiveActions)
			{
				for (const FResourceState& Reserved : ActiveAction.ReservedResources)
				{
					if (Reserved.ResourceId == Resource.ResourceId)
					{
						ReservedAmount += Reserved.CurrentAmount;
					}
				}
			}

			Resource.CurrentAmount = FMath::Max(0.f, DerivedTotal - ReservedAmount);
		}
	}
}

bool FScenarioModel::StageScenarioState(
	const UScenarioDefinition& Scenario,
	const FScenarioStagingDefinitions& Definitions,
	FLivingWorldSimulationState& State,
	int32& OutAppliedClaims,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	using namespace LivingWorldScenarioStaging;
	using ECode = ELivingWorldDefinitionDiagnosticCode;

	OutAppliedClaims = 0;

	// Validation order matches the legacy LoadScenarioDefinition so the first
	// reported problem is the same one it used to log.
	if (!IsValid(Scenario.AuthoredGeography))
	{
		return Fail(Scenario, ECode::InvalidScenarioReference,
			TEXT("has no valid AuthoredGeography."), OutDiagnostics);
	}

	TSet<FName> FactionIds;
	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		if (Start.FactionId.IsNone())
		{
			return Fail(Scenario, ECode::InvalidScenarioFactionStart,
				TEXT("contains a faction start with None FactionId."), OutDiagnostics);
		}
		if (FactionIds.Contains(Start.FactionId))
		{
			return Fail(Scenario, ECode::InvalidScenarioFactionStart,
				FString::Printf(TEXT("contains duplicate FactionId '%s'."), *Start.FactionId.ToString()),
				OutDiagnostics, Start.FactionId);
		}
		if (Start.FactionType.IsNone())
		{
			return Fail(Scenario, ECode::InvalidScenarioFactionStart,
				FString::Printf(TEXT("FactionStart '%s' has None FactionType."), *Start.FactionId.ToString()),
				OutDiagnostics, Start.FactionId);
		}
		if (Start.FactionName.IsEmpty())
		{
			Warn(Scenario, ECode::InvalidScenarioFactionStart,
				FString::Printf(TEXT("FactionStart '%s' has an empty FactionName."), *Start.FactionId.ToString()),
				OutDiagnostics, Start.FactionId);
		}

		TSet<FName> ResourceIds;
		for (const FScenarioFactionResourceStart& ResourceStart : Start.StartingResources)
		{
			if (!IsValid(ResourceStart.ResourceDefinition))
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' contains an invalid starting ResourceDefinition."), *Start.FactionId.ToString()),
					OutDiagnostics, Start.FactionId);
			}
			const FName ResourceId = ResourceStart.ResourceDefinition->ResourceId;
			if (ResourceId.IsNone())
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' contains ResourceDefinition '%s' with None ResourceId."),
						*Start.FactionId.ToString(), *ResourceStart.ResourceDefinition->GetName()),
					OutDiagnostics, Start.FactionId);
			}
			if (ResourceIds.Contains(ResourceId))
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' has duplicate starting resource '%s'."),
						*Start.FactionId.ToString(), *ResourceId.ToString()),
					OutDiagnostics, ResourceId);
			}
			ResourceIds.Add(ResourceId);
		}

		TSet<FName> UnitTypeIds;
		for (const FScenarioUnitStart& UnitStart : Start.StartingUnits)
		{
			if (!IsValid(UnitStart.UnitDefinition))
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' contains an invalid starting UnitDefinition."), *Start.FactionId.ToString()),
					OutDiagnostics, Start.FactionId);
			}
			const FName UnitTypeId = UnitStart.UnitDefinition->UnitTypeId;
			if (UnitTypeId.IsNone())
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' contains UnitDefinition '%s' with None UnitTypeId."),
						*Start.FactionId.ToString(), *UnitStart.UnitDefinition->GetName()),
					OutDiagnostics, Start.FactionId);
			}
			if (UnitStart.StartingCount <= 0.0f)
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' contains UnitTypeId '%s' with non-positive StartingCount %.2f."),
						*Start.FactionId.ToString(), *UnitTypeId.ToString(), UnitStart.StartingCount),
					OutDiagnostics, UnitTypeId);
			}
			if (UnitTypeIds.Contains(UnitTypeId))
			{
				return Fail(Scenario, ECode::InvalidScenarioFactionStart,
					FString::Printf(TEXT("FactionStart '%s' has duplicate starting unit type '%s'."),
						*Start.FactionId.ToString(), *UnitTypeId.ToString()),
					OutDiagnostics, UnitTypeId);
			}
			if (!FUnitModel::FindUnitDefinition(Definitions.Units, UnitTypeId))
			{
				return Fail(Scenario, ECode::InvalidScenarioReference,
					FString::Printf(TEXT("FactionStart '%s' references UnitTypeId '%s', but that unit type is not an active definition."),
						*Start.FactionId.ToString(), *UnitTypeId.ToString()),
					OutDiagnostics, UnitTypeId);
			}
			UnitTypeIds.Add(UnitTypeId);
		}

		FactionIds.Add(Start.FactionId);
	}

	// Geography goes into the staged copy only.
	if (!FGeographyModel::ImportGeography(Scenario.AuthoredGeography->Geography, State))
	{
		return Fail(Scenario, ECode::GeographyValidationFailed,
			FString::Printf(TEXT("could not import AuthoredGeography '%s'. See the geography log for the first problem."),
				*Scenario.AuthoredGeography->GetName()),
			OutDiagnostics);
	}
	if (!FGeographyModel::ValidateGeographyState(State))
	{
		return Fail(Scenario, ECode::GeographyValidationFailed,
			FString::Printf(TEXT("AuthoredGeography '%s' failed runtime geography validation."),
				*Scenario.AuthoredGeography->GetName()),
			OutDiagnostics);
	}

	TSet<FName> ClaimedSiteIds;
	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		if (Start.StartingSiteId.IsNone())
		{
			return Fail(Scenario, ECode::MissingStartingSite,
				FString::Printf(TEXT("FactionStart '%s' has None StartingSiteId."), *Start.FactionId.ToString()),
				OutDiagnostics, Start.FactionId);
		}
		if (!FTerritoryModel::FindSite(static_cast<const FLivingWorldSimulationState&>(State), Start.StartingSiteId))
		{
			return Fail(Scenario, ECode::MissingStartingSite,
				FString::Printf(TEXT("FactionStart '%s' references StartingSiteId '%s', which does not exist in the geography."),
					*Start.FactionId.ToString(), *Start.StartingSiteId.ToString()),
				OutDiagnostics, Start.StartingSiteId);
		}
		if (!Start.bClaimsStartingSite)
		{
			continue;
		}
		if (Start.StartingControlPercent <= 0.0f || Start.StartingControlPercent > 100.0f)
		{
			return Fail(Scenario, ECode::InvalidScenarioFactionStart,
				FString::Printf(TEXT("FactionStart '%s' claims StartingSiteId '%s' but has invalid StartingControlPercent %.2f."),
					*Start.FactionId.ToString(), *Start.StartingSiteId.ToString(), Start.StartingControlPercent),
				OutDiagnostics, Start.StartingSiteId);
		}
		if (ClaimedSiteIds.Contains(Start.StartingSiteId))
		{
			return Fail(Scenario, ECode::DuplicateStartingSiteClaim,
				FString::Printf(TEXT("multiple faction starts claim StartingSiteId '%s'."), *Start.StartingSiteId.ToString()),
				OutDiagnostics, Start.StartingSiteId);
		}
		ClaimedSiteIds.Add(Start.StartingSiteId);
	}

	TArray<FFactionInstanceState> NewFactions;
	FString Error;
	if (!BuildFactions(Scenario, Definitions.Resources, Definitions.Needs,
		Definitions.Goals, Definitions.Actions, NewFactions, Error))
	{
		return Fail(Scenario, ECode::InvalidScenarioReference, Error, OutDiagnostics);
	}

	State.Factions = MoveTemp(NewFactions);
	State.UnitGroups.Reset();
	State.NextUnitGroupIdNumber = 1;
	State.FactionTypeCounters.Empty();
	State.SimulatedDayCount = 0;

	// State is a copy of the running simulation, and none of its traits may stay.
	if (!FActorTraits::StageStart(Scenario, Definitions.Traits, Definitions.TraitPackages, Definitions.TraitRules, State, Error))
	{
		return Fail(Scenario, ECode::InvalidTraitConfiguration, Error, OutDiagnostics);
	}

	if (!FKnowledgeModel::InitializeWorld(Scenario, Definitions.Resources,
		Definitions.Stats, Definitions.EvaluationRules, State, Error))
	{
		return Fail(Scenario, ECode::InvalidKnowledgeConfiguration, Error, OutDiagnostics);
	}

	if (State.Knowledge.bEnabled && !FKnowledgeExploration::ValidateSetup(Scenario, Definitions, Error))
	{
		return Fail(Scenario, ECode::InvalidKnowledgeConfiguration, Error, OutDiagnostics);
	}

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		for (const FScenarioUnitStart& UnitStart : Start.StartingUnits)
		{
			const FName UnitTypeId = UnitStart.UnitDefinition->UnitTypeId;
			if (!AddOrMergeUnitGroup(State, Definitions, Start.FactionId,
				UnitTypeId, UnitStart.StartingCount, Start.StartingSiteId))
			{
				return Fail(Scenario, ECode::ScenarioStagingFailed,
					FString::Printf(TEXT("could not add starting unit group. FactionId='%s' | UnitTypeId='%s' | Count=%.2f | SiteId='%s'"),
						*Start.FactionId.ToString(), *UnitTypeId.ToString(),
						UnitStart.StartingCount, *Start.StartingSiteId.ToString()),
					OutDiagnostics, UnitTypeId);
			}
		}
	}

	for (FFactionInstanceState& Faction : State.Factions)
	{
		SyncDerivedStatsToFactionResources(State, Definitions, Faction);
	}

	if (!ApplyStartingSiteClaims(Scenario, State, OutAppliedClaims, Error))
	{
		return Fail(Scenario, ECode::DuplicateStartingSiteClaim, Error, OutDiagnostics);
	}

	const FTerritoryLayerControlRules DistrictRules = Definitions.TerritoryRules
		? Definitions.TerritoryRules->DistrictRules
		: FTerritoryLayerControlRules();
	const FTerritoryLayerControlRules RegionRules = Definitions.TerritoryRules
		? Definitions.TerritoryRules->RegionRules
		: FTerritoryLayerControlRules();
	for (FDistrictState& District : State.Districts)
	{
		FTerritoryModel::RecalculateDistrictControl(State, District, DistrictRules);
	}
	for (FRegionState& Region : State.Regions)
	{
		FTerritoryModel::RecalculateRegionControl(State, Region, RegionRules);
	}

	// Last, so factions see the finished start: everybody's units and claims.
	if (State.Knowledge.bEnabled)
	{
		FKnowledgeObservation::ObserveScenarioStart(
			Scenario, Definitions.Units, Definitions.Stats, State);
	}

	return true;
}

bool FScenarioModel::BuildFactions(
	const UScenarioDefinition& Scenario,
	TConstArrayView<TObjectPtr<UResourceDefinition>> ResourceDefinitions,
	TConstArrayView<TObjectPtr<UNeedDefinition>> NeedDefinitions,
	TConstArrayView<TObjectPtr<UGoalDefinition>> GoalDefinitions,
	TConstArrayView<TObjectPtr<UActionDefinition>> ActionDefinitions,
	TArray<FFactionInstanceState>& OutFactions,
	FString& OutError
)
{
	OutFactions.Reset();
	OutError.Reset();

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		FFactionInstanceState Faction;
		Faction.FactionId = Start.FactionId;
		Faction.FactionType = Start.FactionType;
		Faction.FactionName = Start.FactionName;
		Faction.Curiosity = Start.Curiosity;

		for (UResourceDefinition* Definition : ResourceDefinitions)
		{
			if (!Definition)
			{
				continue;
			}
			FResourceState Resource;
			Resource.Resource = Definition;
			Resource.ResourceId = Definition->ResourceId;
			Faction.Resources.Add(Resource);
		}

		for (UNeedDefinition* Definition : NeedDefinitions)
		{
			// Without books there is nothing to find out, so nobody wants to.
			if (Definition && (Scenario.bEnableKnowledge || !FKnowledgeExploration::IsKnowledgeNeed(Definition)))
			{
				FFactionNeedState Need;
				Need.NeedId = Definition->NeedId;
				Faction.Needs.Add(Need);
			}
		}

		for (UGoalDefinition* Definition : GoalDefinitions)
		{
			if (Definition)
			{
				FFactionGoalState Goal;
				Goal.GoalId = Definition->GoalId;
				Faction.Goals.Add(Goal);
			}
		}

		for (UActionDefinition* Definition : ActionDefinitions)
		{
			if (!Definition || (!Scenario.bEnableKnowledge && FKnowledgeExploration::IsKnowledgeAction(Definition)))
			{
				continue;
			}
			FFactionActionState Action;
			Action.ActionId = Definition->ActionId;
			Action.LinkedGoalId =
				Definition->LinkedGoal
					? Definition->LinkedGoal->GoalId
					: NAME_None;

			for (const FActionGoalInfluence& Influence : Definition->GoalInfluences)
			{
				if (!Influence.Goal)
				{
					continue;
				}
				FFactionActionGoalInfluenceState State;
				State.GoalId = Influence.Goal->GoalId;
				State.Weight = Influence.Weight;
				Action.GoalInfluences.Add(State);
			}
			if (Action.GoalInfluences.IsEmpty() && Definition->LinkedGoal)
			{
				FFactionActionGoalInfluenceState State;
				State.GoalId = Definition->LinkedGoal->GoalId;
				State.Weight = 1.f;
				Action.GoalInfluences.Add(State);
			}
			Faction.Actions.Add(Action);
		}

		for (const FScenarioFactionResourceStart& ResourceStart :
			Start.StartingResources)
		{
			const FName ResourceId = ResourceStart.ResourceDefinition
				? ResourceStart.ResourceDefinition->ResourceId
				: NAME_None;
			FResourceState* Resource = Faction.Resources.FindByPredicate(
				[ResourceId](const FResourceState& State)
				{
					return State.ResourceId == ResourceId;
				}
			);
			if (!Resource)
			{
				OutError = FString::Printf(
					TEXT("FactionStart '%s' references starting resource '%s', but it was not loaded in Simulation Definitions."),
					*Start.FactionId.ToString(),
					*ResourceId.ToString()
				);
				OutFactions.Reset();
				return false;
			}
			Resource->CurrentAmount = ResourceStart.StartingAmount;
		}

		Faction.ActiveActions.Reset();
		OutFactions.Add(MoveTemp(Faction));
	}
	return true;
}

bool FScenarioModel::ApplyStartingSiteClaims(
	const UScenarioDefinition& Scenario,
	FLivingWorldSimulationState& State,
	int32& OutAppliedClaims,
	FString& OutError
)
{
	OutAppliedClaims = 0;
	OutError.Reset();
	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		if (!Start.bClaimsStartingSite)
		{
			continue;
		}
		FSiteState* Site =
			FTerritoryModel::FindSite(State, Start.StartingSiteId);
		if (!Site)
		{
			OutError = FString::Printf(
				TEXT("StartingSiteId '%s' was not found while applying ownership."),
				*Start.StartingSiteId.ToString()
			);
			return false;
		}
		if (!Site->OwningFactionId.IsNone() &&
			Site->OwningFactionId != Start.FactionId)
		{
			OutError = FString::Printf(
				TEXT("StartingSiteId '%s' is already owned by '%s' and cannot also be claimed by '%s'."),
				*Start.StartingSiteId.ToString(),
				*Site->OwningFactionId.ToString(),
				*Start.FactionId.ToString()
			);
			return false;
		}

		Site->OwningFactionId = Start.FactionId;
		Site->ControlPercent =
			FMath::Clamp(Start.StartingControlPercent, 0.f, 100.f);
		Site->bIsCleared = true;
		Site->ThreatLevel = 0.f;
		++OutAppliedClaims;
	}
	return true;
}
