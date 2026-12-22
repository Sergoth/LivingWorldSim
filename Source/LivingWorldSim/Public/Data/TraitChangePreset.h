#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/TraitTypes.h"
#include "TraitChangePreset.generated.h"

/**
 * A way of fading or growing that several traits share. Changing it changes all of them, so
 * copy it to vary one. Saves never mention it: they hold strengths.
 */
UCLASS(BlueprintType)
class LIVINGWORLDSIM_API UTraitChangePreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Change", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Change", meta = (ShowOnlyInnerProperties))
	FTraitChange Change;

	/** The strength the preview starts with. */
	UPROPERTY(EditAnywhere, Transient, Category = "Preview", meta = (ClampMin = "0"))
	float PreviewStrength = 1.f;

	/** Prints the strength of the coming days to the log, without starting a game. */
	UFUNCTION(CallInEditor, Category = "Preview", meta = (DisplayName = "Preview in the log"))
	void PreviewChange() const;
};
