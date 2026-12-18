#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Types/GeographyTypes.h"
#include "Components/SceneComponent.h"
#include "LivingWorldGeographyVisualizerActor.generated.h"

class ULivingWorldGeographyVisualizationProfile;
class USceneComponent;

/**
 * World-space debug visualizer for loaded LivingWorldSim geography.
 *
 * The actor reads snapshot copies from ULivingWorldSimSubsystem and never writes
 * back to simulation state. RefreshVisualization() captures the current runtime
 * sites and connections; Tick redraws that cached snapshot with non-persistent
 * debug primitives so ClearVisualization() does not clear unrelated debug lines.
 */
UCLASS(BlueprintType, Blueprintable)
class LIVINGWORLDSIM_API ALivingWorldGeographyVisualizerActor : public AActor
{
	GENERATED_BODY()

public:

	ALivingWorldGeographyVisualizerActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Living World Sim|Visualization", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> SceneRoot = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Living World Sim|Visualization")
	TObjectPtr<ULivingWorldGeographyVisualizationProfile> VisualizationProfile = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Living World Sim|Visualization")
	bool bDrawSites = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Living World Sim|Visualization")
	bool bDrawConnections = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Living World Sim|Visualization")
	bool bShowLabels = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Living World Sim|Visualization")
	bool bAutoRefreshOnBeginPlay = true;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Visualization")
	void RefreshVisualization();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Visualization")
	void ClearVisualization();

private:

	UPROPERTY(Transient)
	TArray<FSiteState> CachedSites;

	UPROPERTY(Transient)
	TArray<FSiteConnectionState> CachedSiteConnections;

	bool bHasVisualizationSnapshot = false;

	const ULivingWorldGeographyVisualizationProfile* GetActiveProfile() const;
	FVector GetWorldLocationForSite(const FSiteState& Site) const;
	const FSiteState* FindCachedSite(FName SiteId) const;
	FString BuildSiteLabel(const FSiteState& Site) const;
	void DrawVisualizationSnapshot() const;
};
