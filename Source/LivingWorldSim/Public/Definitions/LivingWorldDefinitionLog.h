#pragma once

#include "CoreMinimal.h"

/**
 * Dedicated log category for the definition loading and activation pipeline.
 *
 * Low-level validation (registry, Content Set graph) returns structured
 * diagnostics and never logs. Only the subsystem logs, once per completed
 * activation request.
 */
LIVINGWORLDSIM_API DECLARE_LOG_CATEGORY_EXTERN(LogLivingWorldDefinitions, Log, All);
