#include "Visualization/LivingWorldGeographyVisualizerActor.h"

#include "Data/GeographyVisualizationProfile.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Subsystems/LivingWorldSimSubsystem.h"

ALivingWorldGeographyVisualizerActor::ALivingWorldGeographyVisualizerActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
}

void ALivingWorldGeographyVisualizerActor::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoRefreshOnBeginPlay)
	{
		RefreshVisualization();
	}
}

void ALivingWorldGeographyVisualizerActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bHasVisualizationSnapshot)
	{
		DrawVisualizationSnapshot();
	}
}

void ALivingWorldGeographyVisualizerActor::RefreshVisualization()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		ClearVisualization();
		return;
	}

	ULivingWorldSimSubsystem* SimSubsystem =
		World->GetSubsystem<ULivingWorldSimSubsystem>();

	if (!SimSubsystem)
	{
		ClearVisualization();
		return;
	}

	CachedSites = SimSubsystem->GetWorldSites();
	CachedSiteConnections = SimSubsystem->GetSiteConnections();
	bHasVisualizationSnapshot = true;
}

void ALivingWorldGeographyVisualizerActor::ClearVisualization()
{
	CachedSites.Reset();
	CachedSiteConnections.Reset();
	bHasVisualizationSnapshot = false;
}

const ULivingWorldGeographyVisualizationProfile*
ALivingWorldGeographyVisualizerActor::GetActiveProfile() const
{
	return VisualizationProfile
		? VisualizationProfile.Get()
		: GetDefault<ULivingWorldGeographyVisualizationProfile>();
}

FVector ALivingWorldGeographyVisualizerActor::GetWorldLocationForSite(
	const FSiteState& Site
) const
{
	const ULivingWorldGeographyVisualizationProfile* Profile = GetActiveProfile();
	const float GraphScale = Profile ? Profile->GraphScale : 100.0f;

	const FVector LocalOffset(
		Site.GraphPosition.X * GraphScale,
		Site.GraphPosition.Y * GraphScale,
		0.0f
	);

	return GetActorLocation() + LocalOffset;
}

const FSiteState* ALivingWorldGeographyVisualizerActor::FindCachedSite(
	FName SiteId
) const
{
	for (const FSiteState& Site : CachedSites)
	{
		if (Site.SiteId == SiteId)
		{
			return &Site;
		}
	}

	return nullptr;
}

FString ALivingWorldGeographyVisualizerActor::BuildSiteLabel(
	const FSiteState& Site
) const
{
	const ULivingWorldGeographyVisualizationProfile* Profile = GetActiveProfile();
	if (!Profile)
	{
		return Site.SiteId.ToString();
	}

	TArray<FString> LabelParts;

	if (Profile->bShowSiteIdInLabels)
	{
		LabelParts.Add(Site.SiteId.ToString());
	}

	if (Profile->bShowSiteDisplayNameInLabels)
	{
		LabelParts.Add(Site.DisplayName.ToString());
	}

	if (Profile->bShowOwningFactionIdInLabels)
	{
		LabelParts.Add(FString::Printf(
			TEXT("Owner: %s"),
			Site.OwningFactionId.IsNone()
				? TEXT("Unclaimed")
				: *Site.OwningFactionId.ToString()
		));
	}

	if (LabelParts.IsEmpty())
	{
		return FString();
	}

	return FString::Join(LabelParts, TEXT("\n"));
}

void ALivingWorldGeographyVisualizerActor::DrawVisualizationSnapshot() const
{
	UWorld* World = GetWorld();
	const ULivingWorldGeographyVisualizationProfile* Profile = GetActiveProfile();

	if (!World || !Profile)
	{
		return;
	}

	constexpr bool bPersistentLines = false;
	constexpr float Lifetime = 0.0f;
	constexpr uint8 DepthPriority = 0;

	if (bDrawConnections)
	{
		const FColor ConnectionColor = Profile->ConnectionColor.ToFColor(true);

		for (const FSiteConnectionState& Connection : CachedSiteConnections)
		{
			if (!Connection.bEnabled)
			{
				continue;
			}

			const FSiteState* FromSite = FindCachedSite(Connection.FromSiteId);
			const FSiteState* ToSite = FindCachedSite(Connection.ToSiteId);

			if (!FromSite || !ToSite)
			{
				continue;
			}

			DrawDebugLine(
				World,
				GetWorldLocationForSite(*FromSite),
				GetWorldLocationForSite(*ToSite),
				ConnectionColor,
				bPersistentLines,
				Lifetime,
				DepthPriority,
				Profile->ConnectionThickness
			);
		}
	}

	if (!bDrawSites)
	{
		return;
	}

	for (const FSiteState& Site : CachedSites)
	{
		const FVector SiteLocation = GetWorldLocationForSite(Site);
		const FColor SiteColor =
			Profile->GetSiteColorForFaction(Site.OwningFactionId).ToFColor(true);

		DrawDebugSphere(
			World,
			SiteLocation,
			Profile->NodeRadius,
			16,
			SiteColor,
			bPersistentLines,
			Lifetime,
			DepthPriority,
			2.0f
		);

		if (!bShowLabels)
		{
			continue;
		}

		const FString Label = BuildSiteLabel(Site);
		if (Label.IsEmpty())
		{
			continue;
		}

		DrawDebugString(
			World,
			SiteLocation + FVector(0.0f, 0.0f, Profile->LabelHeightOffset),
			Label,
			nullptr,
			Profile->LabelColor.ToFColor(true),
			Lifetime,
			false
		);
	}
}
