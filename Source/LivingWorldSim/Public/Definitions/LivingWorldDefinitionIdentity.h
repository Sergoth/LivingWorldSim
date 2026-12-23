#pragma once

#include "CoreMinimal.h"
#include "UObject/PrimaryAssetId.h"
#include "LivingWorldDefinitionIdentity.generated.h"

/** Stable typed categories used by definition identity and diagnostics. */
UENUM(BlueprintType)
enum class ELivingWorldDefinitionCategory : uint8
{
	None = 0,
	Resource = 1,
	Need = 2,
	Goal = 3,
	Action = 4,
	Unit = 5,
	Stat = 6,
	SimulationRule = 7,
	EvaluationRule = 8,
	TerritoryRules = 9,
	Scenario = 10,
	Geography = 11,
	ContentSet = 12,
	Trait = 13,
	TraitPackage = 14,
	TraitRule = 15
};

/** Shared Primary Asset type contract for every supported definition category. */
namespace LivingWorldDefinitionIdentity
{
	inline FPrimaryAssetType GetExpectedPrimaryAssetType(
		ELivingWorldDefinitionCategory Category
	)
	{
		switch (Category)
		{
		case ELivingWorldDefinitionCategory::Resource:
			return FPrimaryAssetType(TEXT("ResourceDefinition"));
		case ELivingWorldDefinitionCategory::Need:
			return FPrimaryAssetType(TEXT("NeedDefinition"));
		case ELivingWorldDefinitionCategory::Goal:
			return FPrimaryAssetType(TEXT("GoalDefinition"));
		case ELivingWorldDefinitionCategory::Action:
			return FPrimaryAssetType(TEXT("ActionDefinition"));
		case ELivingWorldDefinitionCategory::Unit:
			return FPrimaryAssetType(TEXT("UnitDefinition"));
		case ELivingWorldDefinitionCategory::Stat:
			return FPrimaryAssetType(TEXT("StatDefinition"));
		case ELivingWorldDefinitionCategory::SimulationRule:
			return FPrimaryAssetType(TEXT("SimulationRuleDefinition"));
		case ELivingWorldDefinitionCategory::EvaluationRule:
			return FPrimaryAssetType(TEXT("EvaluationRuleDefinition"));
		case ELivingWorldDefinitionCategory::TerritoryRules:
			return FPrimaryAssetType(TEXT("TerritoryControlRulesDefinition"));
		case ELivingWorldDefinitionCategory::Scenario:
			return FPrimaryAssetType(TEXT("ScenarioDefinition"));
		case ELivingWorldDefinitionCategory::Geography:
			return FPrimaryAssetType(TEXT("WorldGeographyDefinition"));
		case ELivingWorldDefinitionCategory::ContentSet:
			return FPrimaryAssetType(TEXT("LivingWorldContentSetDefinition"));
		case ELivingWorldDefinitionCategory::Trait:
			return FPrimaryAssetType(TEXT("TraitDefinition"));
		case ELivingWorldDefinitionCategory::TraitPackage:
			return FPrimaryAssetType(TEXT("TraitPackageDefinition"));
		case ELivingWorldDefinitionCategory::TraitRule:
			return FPrimaryAssetType(TEXT("TraitRuleDefinition"));
		default:
			return FPrimaryAssetType();
		}
	}

	inline bool HasExpectedPrimaryAssetType(
		const FPrimaryAssetId& PrimaryAssetId,
		ELivingWorldDefinitionCategory Category
	)
	{
		return PrimaryAssetId.IsValid()
			&& PrimaryAssetId.PrimaryAssetType
				== GetExpectedPrimaryAssetType(Category);
	}

	inline FName GetCategoryName(ELivingWorldDefinitionCategory Category)
	{
		switch (Category)
		{
		case ELivingWorldDefinitionCategory::Resource:
			return TEXT("Resource");
		case ELivingWorldDefinitionCategory::Need:
			return TEXT("Need");
		case ELivingWorldDefinitionCategory::Goal:
			return TEXT("Goal");
		case ELivingWorldDefinitionCategory::Action:
			return TEXT("Action");
		case ELivingWorldDefinitionCategory::Unit:
			return TEXT("Unit");
		case ELivingWorldDefinitionCategory::Stat:
			return TEXT("Stat");
		case ELivingWorldDefinitionCategory::SimulationRule:
			return TEXT("SimulationRule");
		case ELivingWorldDefinitionCategory::EvaluationRule:
			return TEXT("EvaluationRule");
		case ELivingWorldDefinitionCategory::TerritoryRules:
			return TEXT("TerritoryRules");
		case ELivingWorldDefinitionCategory::Scenario:
			return TEXT("Scenario");
		case ELivingWorldDefinitionCategory::Geography:
			return TEXT("Geography");
		case ELivingWorldDefinitionCategory::ContentSet:
			return TEXT("ContentSet");
		case ELivingWorldDefinitionCategory::Trait:
			return TEXT("Trait");
		case ELivingWorldDefinitionCategory::TraitPackage:
			return TEXT("TraitPackage");
		case ELivingWorldDefinitionCategory::TraitRule:
			return TEXT("TraitRule");
		default:
			return NAME_None;
		}
	}
}
