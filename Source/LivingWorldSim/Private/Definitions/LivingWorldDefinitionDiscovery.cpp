#include "Definitions/LivingWorldDefinitionDiscovery.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/LivingWorldContentSetDefinition.h"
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
#include "Data/WorldGeographyDefinition.h"
#include "Definitions/LivingWorldDefinitionIdentity.h"
#include "Engine/AssetManager.h"

namespace
{
	using FContract = FLivingWorldPrimaryAssetTypeContract;

	const TArray<FContract>& GetContractStorage()
	{
		static const TArray<FContract> Contracts = {
			{ ELivingWorldDefinitionCategory::Resource, TEXT("ResourceDefinition"), UResourceDefinition::StaticClass(), TEXT("/Game/DataAssets/Resources") },
			{ ELivingWorldDefinitionCategory::Need, TEXT("NeedDefinition"), UNeedDefinition::StaticClass(), TEXT("/Game/DataAssets/Needs") },
			{ ELivingWorldDefinitionCategory::Goal, TEXT("GoalDefinition"), UGoalDefinition::StaticClass(), TEXT("/Game/DataAssets/Goals") },
			{ ELivingWorldDefinitionCategory::Action, TEXT("ActionDefinition"), UActionDefinition::StaticClass(), TEXT("/Game/DataAssets/Actions") },
			{ ELivingWorldDefinitionCategory::Unit, TEXT("UnitDefinition"), UUnitDefinition::StaticClass(), TEXT("/Game/DataAssets/Units") },
			{ ELivingWorldDefinitionCategory::Stat, TEXT("StatDefinition"), UStatDefinition::StaticClass(), TEXT("/Game/DataAssets/Stats") },
			{ ELivingWorldDefinitionCategory::SimulationRule, TEXT("SimulationRuleDefinition"), USimulationRuleDefinition::StaticClass(), TEXT("/Game/DataAssets/Rules/SimRules") },
			{ ELivingWorldDefinitionCategory::EvaluationRule, TEXT("EvaluationRuleDefinition"), UEvaluationRuleDefinition::StaticClass(), TEXT("/Game/DataAssets/Rules/EvaluationRules") },
			{ ELivingWorldDefinitionCategory::TerritoryRules, TEXT("TerritoryControlRulesDefinition"), UTerritoryControlRulesDefinition::StaticClass(), TEXT("/Game/DataAssets/Rules/TerritoryRules") },
			{ ELivingWorldDefinitionCategory::Scenario, TEXT("ScenarioDefinition"), UScenarioDefinition::StaticClass(), TEXT("/Game/DataAssets/Scenarios") },
			{ ELivingWorldDefinitionCategory::Geography, TEXT("WorldGeographyDefinition"), UWorldGeographyDefinition::StaticClass(), TEXT("/Game/DataAssets/Geography") },
			{ ELivingWorldDefinitionCategory::ContentSet, TEXT("LivingWorldContentSetDefinition"), ULivingWorldContentSetDefinition::StaticClass(), TEXT("/Game/DataAssets/ContentSets") },
			{ ELivingWorldDefinitionCategory::Trait, TEXT("TraitDefinition"), UTraitDefinition::StaticClass(), TEXT("/Game/DataAssets/Traits") },
			{ ELivingWorldDefinitionCategory::TraitPackage, TEXT("TraitPackageDefinition"), UTraitPackageDefinition::StaticClass(), TEXT("/Game/DataAssets/TraitPackages") },
			{ ELivingWorldDefinitionCategory::TraitRule, TEXT("TraitRuleDefinition"), UTraitRuleDefinition::StaticClass(), TEXT("/Game/DataAssets/TraitRules") }
		};
		return Contracts;
	}

	FLivingWorldDefinitionDiagnostic MakeDiagnostic(
		ELivingWorldDefinitionDiagnosticCode Code,
		const FContract& Contract,
		const FString& Message,
		const FPrimaryAssetId& SubjectId = FPrimaryAssetId(),
		const FSoftObjectPath& SubjectPath = FSoftObjectPath()
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.DefinitionCategory = Contract.Category;
		Diagnostic.ExpectedPrimaryAssetType = Contract.PrimaryAssetType;
		Diagnostic.SubjectPrimaryAssetId = SubjectId;
		Diagnostic.SubjectPath = SubjectPath;
		Diagnostic.Message = Message;
		return Diagnostic;
	}

	const FContract* FindContract(FPrimaryAssetType Type)
	{
		return GetContractStorage().FindByPredicate(
			[Type](const FContract& Contract)
			{
				return Contract.PrimaryAssetType == Type;
			}
		);
	}

	bool IsUnderRoot(const FSoftObjectPath& ObjectPath, const FString& Root)
	{
		const FString PackageName = ObjectPath.GetLongPackageName();
		return PackageName == Root || PackageName.StartsWith(Root + TEXT("/"));
	}
}

TArray<FPrimaryAssetId> FLivingWorldDefinitionDiscoveryInventory::GetIds(
	FPrimaryAssetType Type
) const
{
	TArray<FPrimaryAssetId> Result;
	for (const FLivingWorldDiscoveredPrimaryAsset& Asset : Assets)
	{
		if (Asset.PrimaryAssetId.PrimaryAssetType == Type)
		{
			Result.Add(Asset.PrimaryAssetId);
		}
	}
	FLivingWorldDefinitionDiscovery::SortPrimaryAssetIds(Result);
	return Result;
}

bool FLivingWorldDefinitionDiscoveryInventory::Contains(
	const FPrimaryAssetId& PrimaryAssetId
) const
{
	return Assets.ContainsByPredicate(
		[&PrimaryAssetId](const FLivingWorldDiscoveredPrimaryAsset& Asset)
		{
			return Asset.PrimaryAssetId == PrimaryAssetId;
		}
	);
}

TConstArrayView<FContract> FLivingWorldDefinitionDiscovery::GetContracts()
{
	return GetContractStorage();
}

bool FLivingWorldDefinitionDiscovery::AuditConfiguration(
	TConstArrayView<FPrimaryAssetTypeInfo> TypeInfos,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	for (const FContract& Contract : GetContractStorage())
	{
		TArray<const FPrimaryAssetTypeInfo*> Matches;
		for (const FPrimaryAssetTypeInfo& Info : TypeInfos)
		{
			if (Info.PrimaryAssetType == Contract.PrimaryAssetType)
			{
				Matches.Add(&Info);
			}
		}

		if (Matches.Num() != 1)
		{
			OutDiagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::MissingPrimaryAssetTypeConfiguration,
				Contract,
				FString::Printf(TEXT("Expected exactly one configuration entry for %s; found %d."), *Contract.PrimaryAssetType.ToString(), Matches.Num())
			));
			continue;
		}

		const FPrimaryAssetTypeInfo& Info = *Matches[0];
		const TArray<FDirectoryPath>& Directories = Info.GetDirectories();
		const bool bExpectedRoot = Directories.Num() == 1
			&& Directories[0].Path == Contract.ScanRoot;
		const bool bExpectedClass = Info.GetAssetBaseClass().ToSoftObjectPath()
			== FSoftObjectPath(Contract.AssetBaseClass);
		const bool bExpectedFlags = !Info.bHasBlueprintClasses
			&& !Info.bIsEditorOnly
			&& Info.GetSpecificAssets().IsEmpty()
			&& Info.Rules.CookRule == EPrimaryAssetCookRule::Unknown;
		if (!bExpectedRoot || !bExpectedClass || !bExpectedFlags)
		{
			OutDiagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::InvalidPrimaryAssetScanRoot,
				Contract,
				FString::Printf(TEXT("Configuration for %s must use base class %s, only root %s, non-Blueprint scanning, runtime availability, no specific assets, and CookRule=Unknown."), *Contract.PrimaryAssetType.ToString(), *Contract.AssetBaseClass->GetPathName(), *Contract.ScanRoot)
			));
		}
	}

	SortDiagnostics(OutDiagnostics);
	return !OutDiagnostics.ContainsByPredicate(
		[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity
				== ELivingWorldDefinitionDiagnosticSeverity::Error;
		}
	);
}

bool FLivingWorldDefinitionDiscovery::Discover(
	UAssetManager& AssetManager,
	FLivingWorldDefinitionDiscoveryInventory& OutInventory,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	OutInventory = FLivingWorldDefinitionDiscoveryInventory();
	TMap<FPrimaryAssetId, FSoftObjectPath> SeenIds;

	for (const FContract& Contract : GetContractStorage())
	{
		TArray<FPrimaryAssetId> Ids;
		AssetManager.GetPrimaryAssetIdList(Contract.PrimaryAssetType, Ids);
		SortPrimaryAssetIds(Ids);

		for (const FPrimaryAssetId& Id : Ids)
		{
			FAssetData AssetData;
			if (!AssetManager.GetPrimaryAssetData(Id, AssetData))
			{
				OutDiagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered,
					Contract,
					FString::Printf(TEXT("Asset Manager listed %s but returned no metadata."), *Id.ToString()),
					Id
				));
				continue;
			}

			const FSoftObjectPath ObjectPath = AssetData.GetSoftObjectPath();
			if (const FSoftObjectPath* ExistingPath = SeenIds.Find(Id))
			{
				if (*ExistingPath != ObjectPath)
				{
					OutDiagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::DuplicatePrimaryAssetId,
						Contract,
						FString::Printf(TEXT("Primary Asset ID %s resolves to both %s and %s."), *Id.ToString(), *ExistingPath->ToString(), *ObjectPath.ToString()),
						Id,
						ObjectPath
					));
				}
				continue;
			}

			SeenIds.Add(Id, ObjectPath);
			if (!VerifyAssetData(AssetData, Contract, Id, OutDiagnostics))
			{
				continue;
			}

			FLivingWorldDiscoveredPrimaryAsset& Record = OutInventory.Assets.AddDefaulted_GetRef();
			Record.Category = Contract.Category;
			Record.PrimaryAssetId = Id;
			Record.ObjectPath = ObjectPath;
			Record.AssetClassPath = AssetData.AssetClassPath;
		}

		TArray<FAssetData> RootAssets;
		AssetManager.GetAssetRegistry().GetAssetsByPath(
			FName(*Contract.ScanRoot),
			RootAssets,
			true
		);
		for (const FAssetData& RootAsset : RootAssets)
		{
			if (RootAsset.IsRedirector())
			{
				OutInventory.RedirectorPaths.AddUnique(
					RootAsset.GetSoftObjectPath()
				);
			}
		}
	}

	OutInventory.Assets.Sort(
		[](const FLivingWorldDiscoveredPrimaryAsset& Left, const FLivingWorldDiscoveredPrimaryAsset& Right)
		{
			return Left.PrimaryAssetId.ToString() < Right.PrimaryAssetId.ToString();
		}
	);
	OutInventory.RedirectorPaths.Sort(
		[](const FSoftObjectPath& Left, const FSoftObjectPath& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);
	SortDiagnostics(OutDiagnostics);
	return !OutDiagnostics.ContainsByPredicate(
		[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity
				== ELivingWorldDefinitionDiagnosticSeverity::Error;
		}
	);
}

bool FLivingWorldDefinitionDiscovery::VerifyRequiredAssets(
	const FLivingWorldDefinitionDiscoveryInventory& Inventory,
	TConstArrayView<FPrimaryAssetId> RequiredIds,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	for (const FPrimaryAssetId& RequiredId : RequiredIds)
	{
		if (!Inventory.Contains(RequiredId))
		{
			const FContract* Contract = FindContract(RequiredId.PrimaryAssetType);
			if (Contract)
			{
				OutDiagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::PrimaryAssetNotDiscovered,
					*Contract,
					FString::Printf(TEXT("Required Primary Asset %s was not discovered."), *RequiredId.ToString()),
					RequiredId
				));
			}
		}
	}
	SortDiagnostics(OutDiagnostics);
	return OutDiagnostics.IsEmpty();
}

bool FLivingWorldDefinitionDiscovery::VerifyAssetData(
	const FAssetData& AssetData,
	const FContract& Contract,
	const FPrimaryAssetId& PrimaryAssetId,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	const FSoftObjectPath ObjectPath = AssetData.GetSoftObjectPath();
	if (PrimaryAssetId.PrimaryAssetType != Contract.PrimaryAssetType
		|| !AssetData.IsInstanceOf(Contract.AssetBaseClass, EResolveClass::Yes)
		|| !IsUnderRoot(ObjectPath, Contract.ScanRoot))
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::UnexpectedDiscoveredClass,
			Contract,
			FString::Printf(TEXT("Discovered asset %s has class %s, type %s, or path outside expected root %s."), *ObjectPath.ToString(), *AssetData.AssetClassPath.ToString(), *PrimaryAssetId.PrimaryAssetType.ToString(), *Contract.ScanRoot),
			PrimaryAssetId,
			ObjectPath
		));
		return false;
	}
	return true;
}

bool FLivingWorldDefinitionDiscovery::GetCanonicalBundleMembers(
	UAssetManager& AssetManager,
	const FPrimaryAssetId& ScopeId,
	FName BundleName,
	TArray<FSoftObjectPath>& OutMembers
)
{
	OutMembers.Reset();
	const FAssetBundleEntry Entry = AssetManager.GetAssetBundleEntry(
		ScopeId,
		BundleName
	);
	for (const FTopLevelAssetPath& AssetPath : Entry.AssetPaths)
	{
		OutMembers.Add(FSoftObjectPath(AssetPath));
	}
	OutMembers.Sort(
		[](const FSoftObjectPath& Left, const FSoftObjectPath& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);
	return Entry.BundleName == BundleName;
}

bool FLivingWorldDefinitionDiscovery::VerifyBundleMembers(
	UAssetManager& AssetManager,
	const FPrimaryAssetId& ScopeId,
	FName BundleName,
	TConstArrayView<FSoftObjectPath> ExpectedMembers,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	TArray<FSoftObjectPath> Actual;
	GetCanonicalBundleMembers(AssetManager, ScopeId, BundleName, Actual);
	TArray<FSoftObjectPath> Expected(ExpectedMembers);
	Expected.Sort(
		[](const FSoftObjectPath& Left, const FSoftObjectPath& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);

	if (Actual != Expected)
	{
		const FContract* Contract = FindContract(ScopeId.PrimaryAssetType);
		if (Contract)
		{
			OutDiagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::AssetBundleMismatch,
				*Contract,
				FString::Printf(TEXT("Bundle %s on %s has %d members; expected %d."), *BundleName.ToString(), *ScopeId.ToString(), Actual.Num(), Expected.Num()),
				ScopeId,
				AssetManager.GetPrimaryAssetPath(ScopeId)
			));
		}
		SortDiagnostics(OutDiagnostics);
		return false;
	}
	return true;
}

void FLivingWorldDefinitionDiscovery::SortPrimaryAssetIds(
	TArray<FPrimaryAssetId>& Ids
)
{
	Ids.Sort(
		[](const FPrimaryAssetId& Left, const FPrimaryAssetId& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);
}

void FLivingWorldDefinitionDiscovery::SortDiagnostics(
	TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
)
{
	Diagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
}
