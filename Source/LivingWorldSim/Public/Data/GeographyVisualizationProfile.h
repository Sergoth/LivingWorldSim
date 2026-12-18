#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GeographyVisualizationProfile.generated.h"

/**
 * Per-faction visual color override for geography visualization.
 *
 * FactionId is the runtime faction identity, not faction species/type.
 */
USTRUCT(BlueprintType)
struct FLivingWorldFactionVisualizationColor
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Faction")
	FName FactionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Faction")
	FLinearColor Color = FLinearColor::White;
};

/**
 * Read-only display settings for world-space geography visualization.
 *
 * This asset controls how runtime geography state is drawn. It does not own,
 * mutate, or replace simulation claim data.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API ULivingWorldGeographyVisualizationProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	ULivingWorldGeographyVisualizationProfile();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor NeutralSiteColor = FLinearColor(0.45f, 0.45f, 0.45f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor DefaultClaimedSiteColor = FLinearColor(0.9f, 0.9f, 0.9f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor ConnectionColor = FLinearColor(0.7f, 0.7f, 0.7f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor LabelColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	TArray<FLivingWorldFactionVisualizationColor> FactionColorOverrides;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ClampMin = "1.0", UIMin = "1.0"))
	float GraphScale = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drawing", meta = (ClampMin = "1.0", UIMin = "1.0"))
	float NodeRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drawing", meta = (ClampMin = "0.1", UIMin = "0.1"))
	float ConnectionThickness = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Labels")
	bool bShowSiteIdInLabels = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Labels")
	bool bShowSiteDisplayNameInLabels = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Labels")
	bool bShowOwningFactionIdInLabels = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Labels", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float LabelHeightOffset = 75.0f;

	FLinearColor GetSiteColorForFaction(FName FactionId) const;
};
