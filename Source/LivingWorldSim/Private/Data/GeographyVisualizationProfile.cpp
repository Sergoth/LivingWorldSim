#include "Data/GeographyVisualizationProfile.h"

ULivingWorldGeographyVisualizationProfile::ULivingWorldGeographyVisualizationProfile()
{
	NeutralSiteColor = FLinearColor(0.45f, 0.45f, 0.45f, 1.0f);
	DefaultClaimedSiteColor = FLinearColor(0.9f, 0.9f, 0.9f, 1.0f);
	ConnectionColor = FLinearColor(0.7f, 0.7f, 0.7f, 1.0f);
	LabelColor = FLinearColor::White;
	GraphScale = 100.0f;
	NodeRadius = 40.0f;
	ConnectionThickness = 3.0f;
	bShowSiteIdInLabels = true;
	bShowSiteDisplayNameInLabels = false;
	bShowOwningFactionIdInLabels = true;
	LabelHeightOffset = 75.0f;

	FactionColorOverrides =
	{
		{ FName(TEXT("Human1")), FLinearColor::Blue },
		{ FName(TEXT("Orc1")), FLinearColor::Green },
		{ FName(TEXT("Goblin1")), FLinearColor::Yellow },
		{ FName(TEXT("Threat1")), FLinearColor::Red }
	};
}

FLinearColor ULivingWorldGeographyVisualizationProfile::GetSiteColorForFaction(
	FName FactionId
) const
{
	if (FactionId.IsNone())
	{
		return NeutralSiteColor;
	}

	for (const FLivingWorldFactionVisualizationColor& Override : FactionColorOverrides)
	{
		if (Override.FactionId == FactionId)
		{
			return Override.Color;
		}
	}

	return DefaultClaimedSiteColor;
}
