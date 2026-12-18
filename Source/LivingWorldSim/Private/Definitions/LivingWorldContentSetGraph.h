#pragma once

#include "CoreMinimal.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "Definitions/LivingWorldDefinitionIdentity.h"
#include "Templates/Function.h"
#include "UObject/PrimaryAssetId.h"
#include "UObject/SoftObjectPath.h"

class ULivingWorldContentSetDefinition;

/** Where an activation root came from. Project defaults sort before Scenario roots. */
enum class ELivingWorldContentSetRootSource : uint8
{
	ProjectDefault = 0,
	Scenario = 1
};

/**
 * One authored Content Set activation root.
 *
 * Id is the caller-resolved Primary Asset ID for Path. An invalid Id with a
 * non-null Path means the soft reference did not resolve to a discovered asset.
 */
struct FLivingWorldContentSetRoot
{
	FPrimaryAssetId Id;
	FSoftObjectPath Path;
	ELivingWorldContentSetRootSource Source =
		ELivingWorldContentSetRootSource::Scenario;
	FPrimaryAssetId ReferringId;
	FSoftObjectPath ReferringPath;
	int32 ElementIndex = INDEX_NONE;
};

/** One authored IncludedContentSets entry, already resolved to an ID. */
struct FLivingWorldContentSetReference
{
	FPrimaryAssetId TargetId;
	FSoftObjectPath TargetPath;
	int32 ElementIndex = INDEX_NONE;
};

/** One authored typed definition member, already resolved to an ID. */
struct FLivingWorldContentSetMemberReference
{
	ELivingWorldDefinitionCategory ExpectedCategory =
		ELivingWorldDefinitionCategory::None;
	FPrimaryAssetId DefinitionId;
	FSoftObjectPath DefinitionPath;
	FName Property = NAME_None;
	int32 ElementIndex = INDEX_NONE;
};

/**
 * Identity-only view of one loaded Content Set.
 *
 * The graph works on IDs rather than UObjects so traversal, cycle detection,
 * and deduplication are deterministic and testable without Asset Manager.
 */
struct FLivingWorldContentSetNode
{
	FPrimaryAssetId Id;
	FSoftObjectPath Path;
	TArray<FLivingWorldContentSetReference> IncludedSets;
	TArray<FLivingWorldContentSetMemberReference> Members;
};

/** Complete input to one graph resolution. */
struct FLivingWorldContentSetGraphInput
{
	TArray<FLivingWorldContentSetRoot> Roots;

	/** Every Content Set the caller loaded. Unreachable nodes stay inactive. */
	TMap<FPrimaryAssetId, FLivingWorldContentSetNode> Nodes;
};

/** One deduplicated active definition and every set that contributed it. */
struct FLivingWorldActiveDefinitionMember
{
	ELivingWorldDefinitionCategory Category =
		ELivingWorldDefinitionCategory::None;
	FPrimaryAssetId DefinitionId;
	FSoftObjectPath DefinitionPath;

	/** Sorted by Primary Asset ID. */
	TArray<FPrimaryAssetId> ContributingContentSetIds;
};

/** Result of resolving the activation graph. */
struct FLivingWorldContentSetGraphResult
{
	bool bSucceeded = false;

	/** Every reachable Content Set, sorted by Primary Asset ID. */
	TArray<FPrimaryAssetId> ActiveContentSetIds;

	/** Sorted by category, then Primary Asset ID. */
	TArray<FLivingWorldActiveDefinitionMember> Members;

	/** Sorted with FLivingWorldDefinitionDiagnostic::Less. */
	TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
};

/**
 * Resolves project-default plus Scenario Content Set roots into one
 * deduplicated activation membership.
 *
 * Responsibilities:
 * - traverse roots and nested sets in canonical Primary Asset ID order;
 * - report broken references, wrong types, and inclusion cycles;
 * - union and deduplicate typed members, recording contributing sets.
 *
 * It never loads, never consults Asset Manager inventory, and never activates
 * a discovered asset that no reachable set lists. Authored array order has no
 * effect on the result.
 */
class FLivingWorldContentSetGraph
{
public:
	static bool Resolve(
		const FLivingWorldContentSetGraphInput& Input,
		FLivingWorldContentSetGraphResult& OutResult
	);

	/**
	 * Converts a loaded Content Set into a node. ResolveId maps an authored soft
	 * path to its Primary Asset ID (invalid when not discovered); the loader
	 * passes Asset Manager lookup and tests pass a fixed map.
	 */
	static FLivingWorldContentSetNode MakeNode(
		const ULivingWorldContentSetDefinition& ContentSet,
		const FPrimaryAssetId& ContentSetId,
		TFunctionRef<FPrimaryAssetId(const FSoftObjectPath&)> ResolveId
	);
};
