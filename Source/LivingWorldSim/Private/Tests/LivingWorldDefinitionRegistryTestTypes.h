#pragma once

#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "LivingWorldDefinitionRegistryTestTypes.generated.h"

/** Native subclasses used to prove strict Primary Asset type rejection. */
UCLASS()
class UWrongTypeResourceDefinition final : public UResourceDefinition
{
	GENERATED_BODY()
};

UCLASS()
class UWrongTypeScenarioDefinition final : public UScenarioDefinition
{
	GENERATED_BODY()
};

UCLASS()
class UWrongTypeGeographyDefinition final : public UWorldGeographyDefinition
{
	GENERATED_BODY()
};
