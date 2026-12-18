#pragma once

#include "CoreMinimal.h"
#include "Types/TerritoryTypes.h"
#include "GeographyTypes.generated.h"

UENUM(BlueprintType)
enum class ESiteResourceType : uint8
{
	Finite UMETA(DisplayName = "Finite"),
	Renewable UMETA(DisplayName = "Renewable")
};

/**
 * Describes the broad type of relationship between two sites.
 *
 * For the first geography milestone, this is mostly descriptive/debug data.
 * Pathfinding will use TravelCost directly, not the enum value.
 */
UENUM(BlueprintType)
enum class ESiteConnectionType : uint8
{
	Path UMETA(DisplayName = "Path"),
	Road UMETA(DisplayName = "Road"),
	Trail UMETA(DisplayName = "Trail"),
	Crossing UMETA(DisplayName = "Crossing"),
	Tunnel UMETA(DisplayName = "Tunnel"),
	Portal UMETA(DisplayName = "Portal")
};

USTRUCT(BlueprintType)
struct FSiteResourceState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ResourceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ESiteResourceType ResourceType = ESiteResourceType::Finite;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Amount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MaxAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float RenewalRateInTicks = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float RenewalAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> AvailableActionIds;
};

USTRUCT(BlueprintType)
struct FWorldState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName WorldId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> RegionIds;
};

USTRUCT(BlueprintType)
struct FSiteConnectionState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName FromSiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ToSiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ESiteConnectionType ConnectionType = ESiteConnectionType::Path;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01", UIMin = "0.01"))
	float TravelCost = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bBidirectional = true;

	/**
	 * Runtime switch for blocked/destroyed/disabled routes.
	 *
	 * Authored geography definitions do not need this yet, but runtime graph
	 * state should support temporarily disabling an edge.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bEnabled = true;
};

USTRUCT(BlueprintType)
struct FSiteState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName SiteId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ParentDistrictId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector2D GraphPosition = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName OwningFactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ControlPercent = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ThreatLevel = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsCleared = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FSiteResourceState> LocalResources;
};

USTRUCT(BlueprintType)
struct FDistrictState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName DistrictId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ParentRegionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 TotalSubsections = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName OwningFactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ETerritoryControlStatus ControlStatus = ETerritoryControlStatus::Unowned;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionTerritoryStake> FactionStakes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> SiteIds;
};

USTRUCT(BlueprintType)
struct FRegionState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName RegionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ParentWorldId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 TotalSubsections = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName OwningFactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ETerritoryControlStatus ControlStatus = ETerritoryControlStatus::Unowned;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FFactionTerritoryStake> FactionStakes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> DistrictIds;
};
