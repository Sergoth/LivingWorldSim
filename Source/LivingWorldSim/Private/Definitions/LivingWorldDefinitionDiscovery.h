#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "Engine/AssetManagerTypes.h"

class UAssetManager;

/** Checked-in discovery contract for one LivingWorldSim Primary Asset type. */
struct FLivingWorldPrimaryAssetTypeContract
{
	ELivingWorldDefinitionCategory Category =
		ELivingWorldDefinitionCategory::None;
	FPrimaryAssetType PrimaryAssetType;
	UClass* AssetBaseClass = nullptr;
	FString ScanRoot;
};

/** Metadata-only record for one Asset Manager-discovered asset. */
struct FLivingWorldDiscoveredPrimaryAsset
{
	ELivingWorldDefinitionCategory Category =
		ELivingWorldDefinitionCategory::None;
	FPrimaryAssetId PrimaryAssetId;
	FSoftObjectPath ObjectPath;
	FTopLevelAssetPath AssetClassPath;
};

/** Discovery inventory is deliberately separate from activation membership. */
struct FLivingWorldDefinitionDiscoveryInventory
{
	TArray<FLivingWorldDiscoveredPrimaryAsset> Assets;
	TArray<FSoftObjectPath> RedirectorPaths;

	TArray<FPrimaryAssetId> GetIds(FPrimaryAssetType Type) const;
	bool Contains(const FPrimaryAssetId& PrimaryAssetId) const;
};

/**
 * Unreal-facing, metadata-only discovery proof shared by Phase 3C tests and
 * the future loader preflight. It never chooses or activates definitions.
 */
class FLivingWorldDefinitionDiscovery
{
public:
	static TConstArrayView<FLivingWorldPrimaryAssetTypeContract> GetContracts();

	static bool AuditConfiguration(
		TConstArrayView<FPrimaryAssetTypeInfo> TypeInfos,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

	static bool Discover(
		UAssetManager& AssetManager,
		FLivingWorldDefinitionDiscoveryInventory& OutInventory,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

	static bool VerifyRequiredAssets(
		const FLivingWorldDefinitionDiscoveryInventory& Inventory,
		TConstArrayView<FPrimaryAssetId> RequiredIds,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

	static bool VerifyAssetData(
		const FAssetData& AssetData,
		const FLivingWorldPrimaryAssetTypeContract& Contract,
		const FPrimaryAssetId& PrimaryAssetId,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

	static bool GetCanonicalBundleMembers(
		UAssetManager& AssetManager,
		const FPrimaryAssetId& ScopeId,
		FName BundleName,
		TArray<FSoftObjectPath>& OutMembers
	);

	static bool VerifyBundleMembers(
		UAssetManager& AssetManager,
		const FPrimaryAssetId& ScopeId,
		FName BundleName,
		TConstArrayView<FSoftObjectPath> ExpectedMembers,
		TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
	);

	static void SortPrimaryAssetIds(TArray<FPrimaryAssetId>& Ids);
	static void SortDiagnostics(
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	);
};
