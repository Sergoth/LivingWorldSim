#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LivingWorldDefinitionDiscoverySettings.generated.h"

class ULivingWorldContentSetDefinition;

/** Project-level roots for future LivingWorldSim definition activation. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Living World Definition Discovery"))
class LIVINGWORLDSIM_API ULivingWorldDefinitionDiscoverySettings
	: public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override;

	/**
	 * Content Sets that participate in every activation, in addition to the
	 * Scenario's own Content Sets.
	 *
	 * ActivateScenario reads this. Discovery does not imply activation, and
	 * array order has no precedence.
	 */
	UPROPERTY(
		Config,
		EditAnywhere,
		Category = "Definition Discovery",
		meta = (
			ToolTip = "Default Content Sets added to every Scenario activation alongside the Scenario's own Content Sets. Array order establishes no precedence."
		)
	)
	TArray<TSoftObjectPtr<ULivingWorldContentSetDefinition>> ProjectDefaultContentSets;
};
