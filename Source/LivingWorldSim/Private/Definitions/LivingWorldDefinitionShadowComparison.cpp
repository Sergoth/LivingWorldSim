#include "Definitions/LivingWorldDefinitionShadowComparison.h"

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Data/TraitRuleDefinition.h"
#include "Data/UnitDefinition.h"
#include "Definitions/LivingWorldDefinitionRegistry.h"

namespace LivingWorldDefinitionShadowComparison
{
	using namespace LivingWorldDefinitionIdentity;

	void AddDifference(
		FLivingWorldDefinitionShadowReport& Report,
		ELivingWorldDefinitionCategory Category,
		const UObject* Subject,
		FName Property,
		int32 ElementIndex,
		const FString& Message
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = ELivingWorldDefinitionDiagnosticSeverity::Error;
		Diagnostic.Code = ELivingWorldDefinitionDiagnosticCode::ShadowParityMismatch;
		Diagnostic.DefinitionCategory = Category;
		Diagnostic.ExpectedPrimaryAssetType = GetExpectedPrimaryAssetType(Category);
		Diagnostic.SubjectPrimaryAssetId = Subject ? Subject->GetPrimaryAssetId() : FPrimaryAssetId();
		Diagnostic.SubjectPath = Subject ? FSoftObjectPath(Subject) : FSoftObjectPath();
		Diagnostic.ReferringProperty = Property;
		Diagnostic.ReferringPropertyPath = Property.ToString();
		Diagnostic.ElementIndex = ElementIndex;
		Diagnostic.Message = Message;
		Report.Differences.Add(MoveTemp(Diagnostic));
	}

	FString Describe(const UObject* Object)
	{
		return Object ? Object->GetPathName() : FString(TEXT("None"));
	}

	template <typename TDefinition>
	void CompareCategory(
		TLivingWorldConstDefinitionView<TDefinition> RegistryView,
		const TArray<const TDefinition*>& LegacyArray,
		ELivingWorldDefinitionCategory Category,
		FName LegacyProperty,
		bool bOrderIsBehavior,
		FLivingWorldDefinitionShadowReport& Report
	)
	{
		TArray<const TDefinition*> LegacyUnique;
		for (int32 Index = 0; Index < LegacyArray.Num(); ++Index)
		{
			const TDefinition* Definition = LegacyArray[Index];
			if (!Definition)
			{
				++Report.IgnoredLegacyNullCount;
				continue;
			}
			if (LegacyUnique.Contains(Definition))
			{
				AddDifference(Report, Category, Definition, LegacyProperty, Index,
					FString::Printf(TEXT("Legacy %s[%d] registers %s more than once; the registry activates it once."), *LegacyProperty.ToString(), Index, *Describe(Definition)));
				continue;
			}
			LegacyUnique.Add(Definition);
		}
		Report.ComparedLegacyDefinitionCount += LegacyUnique.Num();

		TArray<const TDefinition*> RegistryOrder;
		for (const TDefinition* Definition : RegistryView)
		{
			RegistryOrder.Add(Definition);
		}

		for (int32 Index = 0; Index < LegacyArray.Num(); ++Index)
		{
			const TDefinition* Definition = LegacyArray[Index];
			if (Definition && !RegistryOrder.Contains(Definition)
				&& LegacyArray.IndexOfByKey(Definition) == Index)
			{
				AddDifference(Report, Category, Definition, LegacyProperty, Index,
					FString::Printf(TEXT("%s is registered by legacy %s[%d] but is not active in the Content Set registry."), *Describe(Definition), *LegacyProperty.ToString(), Index));
			}
		}

		for (int32 Index = 0; Index < RegistryOrder.Num(); ++Index)
		{
			if (!LegacyUnique.Contains(RegistryOrder[Index]))
			{
				AddDifference(Report, Category, RegistryOrder[Index], LegacyProperty, INDEX_NONE,
					FString::Printf(TEXT("%s is active in the Content Set registry but not registered by legacy %s."), *Describe(RegistryOrder[Index]), *LegacyProperty.ToString()));
			}
		}

		if (!bOrderIsBehavior)
		{
			return;
		}

		// Compare relative order of the shared members only, so a membership
		// difference is not double-reported as an order difference.
		TArray<const TDefinition*> SharedLegacy = LegacyUnique.FilterByPredicate(
			[&RegistryOrder](const TDefinition* Definition) { return RegistryOrder.Contains(Definition); });
		TArray<const TDefinition*> SharedRegistry = RegistryOrder.FilterByPredicate(
			[&LegacyUnique](const TDefinition* Definition) { return LegacyUnique.Contains(Definition); });
		for (int32 Index = 0; Index < SharedLegacy.Num(); ++Index)
		{
			if (SharedLegacy[Index] != SharedRegistry[Index])
			{
				AddDifference(Report, Category, SharedRegistry[Index], LegacyProperty, Index,
					FString::Printf(TEXT("Execution order differs at shared position %d: legacy runs %s, registry priority order runs %s."), Index, *Describe(SharedLegacy[Index]), *Describe(SharedRegistry[Index])));
				break;
			}
		}
	}
}

FLivingWorldDefinitionShadowReport FLivingWorldDefinitionShadowComparison::Compare(
	const FLivingWorldDefinitionRegistry& Registry,
	const FLivingWorldLegacyDefinitionSnapshot& Legacy
)
{
	using namespace LivingWorldDefinitionShadowComparison;
	using ECategory = ELivingWorldDefinitionCategory;

	FLivingWorldDefinitionShadowReport Report;
	if (!Registry.IsValid())
	{
		AddDifference(Report, ECategory::None, nullptr, NAME_None, INDEX_NONE,
			TEXT("The candidate registry is not valid, so parity cannot be established."));
		Report.Differences.Sort(FLivingWorldDefinitionDiagnostic::Less);
		return Report;
	}

	CompareCategory(Registry.GetResourceDefinitions(), Legacy.Resources, ECategory::Resource, TEXT("ResourceDefinitions"), false, Report);
	CompareCategory(Registry.GetNeedDefinitions(), Legacy.Needs, ECategory::Need, TEXT("NeedDefinitions"), false, Report);
	CompareCategory(Registry.GetGoalDefinitions(), Legacy.Goals, ECategory::Goal, TEXT("GoalDefinitions"), false, Report);
	CompareCategory(Registry.GetActionDefinitions(), Legacy.Actions, ECategory::Action, TEXT("ActionDefinitions"), false, Report);
	CompareCategory(Registry.GetUnitDefinitions(), Legacy.Units, ECategory::Unit, TEXT("UnitDefinitions"), false, Report);
	CompareCategory(Registry.GetStatDefinitions(), Legacy.Stats, ECategory::Stat, TEXT("StatDefinitions"), false, Report);
	CompareCategory(Registry.GetSimulationRuleDefinitions(), Legacy.SimulationRules, ECategory::SimulationRule, TEXT("SimulationRuleDefinitions"), true, Report);
	CompareCategory(Registry.GetEvaluationRuleDefinitions(), Legacy.EvaluationRules, ECategory::EvaluationRule, TEXT("EvaluationRuleDefinitions"), true, Report);
	CompareCategory(Registry.GetTraitDefinitions(), Legacy.Traits, ECategory::Trait, TEXT("TraitDefinitions"), false, Report);
	CompareCategory(Registry.GetTraitPackageDefinitions(), Legacy.TraitPackages, ECategory::TraitPackage, TEXT("TraitPackageDefinitions"), false, Report);
	CompareCategory(Registry.GetTraitRuleDefinitions(), Legacy.TraitRules, ECategory::TraitRule, TEXT("TraitRuleDefinitions"), false, Report);

	const UTerritoryControlRulesDefinition* RegistryTerritory = Registry.GetSelectedTerritoryRules();
	if (RegistryTerritory != Legacy.TerritoryRules)
	{
		AddDifference(Report, ECategory::TerritoryRules, RegistryTerritory, TEXT("TerritoryControlRules"), INDEX_NONE,
			FString::Printf(TEXT("Territory profile differs: legacy uses %s, registry selects %s."), *Describe(Legacy.TerritoryRules), *Describe(RegistryTerritory)));
	}
	if (Legacy.TerritoryRules)
	{
		++Report.ComparedLegacyDefinitionCount;
	}

	if (Legacy.Scenario && Legacy.Scenario != Registry.GetActiveScenario())
	{
		AddDifference(Report, ECategory::Scenario, Registry.GetActiveScenario(), TEXT("Scenario"), INDEX_NONE,
			FString::Printf(TEXT("Scenario differs: legacy loaded %s, registry activated %s."), *Describe(Legacy.Scenario), *Describe(Registry.GetActiveScenario())));
	}

	Report.Differences.Sort(FLivingWorldDefinitionDiagnostic::Less);
	Report.bMatches = Report.Differences.IsEmpty();
	return Report;
}
