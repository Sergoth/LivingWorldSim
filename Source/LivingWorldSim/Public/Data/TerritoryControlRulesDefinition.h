#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerritoryControlRulesDefinition.generated.h"

USTRUCT(BlueprintType)
struct FTerritoryLayerControlRules
{
	GENERATED_BODY()

	// Minimum percentage needed to control territory when only one faction has any meaningful stake.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory Control", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float UnopposedControlThreshold = 0.5f;

	// Minimum percentage a faction must have before its stake counts as meaningful contesting presence.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory Control", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float MinimumStakeToContest = 0.15f;

	// Minimum percentage needed to control territory when multiple factions have meaningful stakes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory Control", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float ContestedControlThreshold = 0.7f;
};

UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UTerritoryControlRulesDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable simulation identity; distinct from the Primary Asset ID. */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category = "Territory Control|Identity",
		meta = (ToolTip = "Stable semantic ID used by LivingWorldSim. This is not the Primary Asset ID and is never inferred from the asset name.")
	)
	FName TerritoryRulesId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "District Control")
	FTerritoryLayerControlRules DistrictRules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region Control")
	FTerritoryLayerControlRules RegionRules;
};
