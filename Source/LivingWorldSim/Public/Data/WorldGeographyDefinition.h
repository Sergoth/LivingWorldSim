#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/GeographyTypes.h"
#include "WorldGeographyDefinition.generated.h"

/**
 * Author-time definition for a single site.
 *
 * Sites are the initial graph nodes for the simulation.
 * Regions and districts are organizational containers.
 */
USTRUCT(BlueprintType)
struct FSiteDefinition
{
	GENERATED_BODY()

	/**
	 * Stable authored ID.
	 *
	 * Example:
	 * Site.Northwild.HillCountry.HillShrine
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName SiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	/**
	 * Abstract 2D debug/map position.
	 *
	 * This is for visualization/layout only.
	 * It is not Unreal world-space and should not be used as travel distance.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visualization")
	FVector2D GraphPosition = FVector2D::ZeroVector;
};

/**
 * Author-time definition for a district.
 *
 * District parentage is derived from nesting inside a region.
 */
USTRUCT(BlueprintType)
struct FDistrictDefinition
{
	GENERATED_BODY()

	/**
	 * Stable authored ID.
	 *
	 * Example:
	 * District.Northwild.HillCountry
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName DistrictId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FSiteDefinition> Sites;
};

/**
 * Author-time definition for a region.
 *
 * Region parentage is derived from nesting inside the world geography asset.
 */
USTRUCT(BlueprintType)
struct FRegionDefinition
{
	GENERATED_BODY()

	/**
	 * Stable authored ID.
	 *
	 * Example:
	 * Region.Northwild
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName RegionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FDistrictDefinition> Districts;
};

/**
 * Author-time definition for a connection between two sites.
 *
 * Connections are stored separately from sites because edges have their own
 * metadata: type, cost, directionality, and eventually blocked/disabled state.
 */
USTRUCT(BlueprintType)
struct FSiteConnectionDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connection")
	FName FromSiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connection")
	FName ToSiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connection")
	ESiteConnectionType ConnectionType = ESiteConnectionType::Path;

	/**
	 * Explicit graph traversal cost.
	 *
	 * Local district links may be 1.0, inter-district links 1.25,
	 * central-to-outer links 1.5, etc.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connection", meta = (ClampMin = "0.01", UIMin = "0.01"))
	float TravelCost = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connection")
	bool bBidirectional = true;
};

/**
 * Portable geography payload.
 *
 * This is the shared contract that authored assets, PCG generators, save games,
 * or automated test builders can all produce.
 */
USTRUCT(BlueprintType)
struct FWorldGeographyData
{
	GENERATED_BODY()

	/**
	 * Stable authored world ID.
	 *
	 * Example:
	 * World.FiveRegionTest
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName WorldId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FRegionDefinition> Regions;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geography")
	TArray<FSiteConnectionDefinition> SiteConnections;
};

/**
 * Blueprint/editor asset used to author a complete geography definition.
 *
 * This asset is definition data only. It should not contain mutable simulation
 * state such as faction ownership, exploration, resources, active threats, or
 * unit locations.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UWorldGeographyDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Geography")
	FWorldGeographyData Geography;
};
