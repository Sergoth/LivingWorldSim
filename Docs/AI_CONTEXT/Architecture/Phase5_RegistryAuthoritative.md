# LivingWorldSim Phase 5: Registry Authoritative

**Migration stage:** Stage 5 of `PrimaryAssetDiscoveryArchitecture.md` section 11
**Date:** 2026-11-24
**Approved by:** Trevor, 2026-11-24 (strict manual mode; BP_SimRunner switch deferred to Stage 6)
**Standing rule (Trevor, 2026-11-24):** the simulation must never depend on registration or authoring order. Canonical (semantic ID) order is the baseline. The goal is a plugin that unfamiliar developers can use without order pitfalls.
**Backup taken before edits:** `Saved/Backups/Stage5_20261124-150141` (Source, Config, Docs/AI_CONTEXT).

## 1. What changed

The simulation now reads one active definition registry, whichever way content arrives.

| Entry point | Builds the registry from | On validation failure |
|---|---|---|
| `ActivateScenario(FPrimaryAssetId)` | Content Sets via Asset Manager (strict `AssetManagerActivation`) | Nothing changes; status `Failed` with diagnostics |
| `SetSimulationDefinitions(...)`, now documented as deprecated manual mode | The given arrays (strict `ExplicitResolvedObjects`, the same validation) | Nothing changes; one Error log line, details at Warning, diagnostics in `GetManualDefinitionDiagnostics()` |

- The latest successful call wins, in either direction. `GetActiveDefinitionSource()` (BlueprintPure) returns `None`, `ManualArrays`, or `ContentSets`.
- The subsystem's typed definition arrays are now a read cache refreshed from the active registry in canonical order on every install (`InstallDefinitionRegistry`). Nothing else writes them. All existing adapters (planner, executor, evaluation, rules, units/stats, territory, Scenario staging, `ValidateDefinitions`) read the cache and so read the registry. Their service interfaces are unchanged. Stage 6 removes the cache.
- The territory profile comes from the registry's selection: the Scenario's selected profile under Content Sets, or the runner's profile under manual mode.
- The Stage 4 legacy gate is removed: `ActivateScenario` no longer needs or compares manual arrays. Diagnostic code 36 `LegacyDefinitionsNotRegistered` is retired and must not be reused.
- Manual-mode details: empty array slots are skipped (the runner has one trailing empty Resource slot) and counted in the "Loaded Definitions" log line. Registering no definitions at all is an explicit clear (source `None`), as before, and is not an error.
- The `SetSimulationDefinitions` Blueprint signature is unchanged, so `BP_SimRunner` needed no edit.

## 2. Order-independence check

Before switching, `LivingWorldSim.Definitions.Order.SimulationIsIndependentOfRegistrationOrder` ran FiveRegionTest for 30 days from three registrations: the runner's order, alphabetical order, and reversed runner order. The full state fingerprint (per-faction arrays compared by ID) was identical after every day. **No order-dependent logic was found**, so no simulation code needed fixing. There is no random number use anywhere in the simulation.

The first run reported a difference on day 1. It was a test artifact, not order dependence: active-action instance IDs are fresh `FGuid::NewGuid()` values, so two runs never share them. The shared test fingerprint now clears them. The test now also guards the invariant permanently, because the cache is always canonical.

## 3. Behavior changes

- Simulation and Evaluation Rules now execute in registry order (`ExecutionPriority`, then `RuleId`) in manual mode too, instead of runner array order. FiveRegion has one of each, so nothing changes today.
- Per-faction Resources, Needs, Goals, and Actions are created in canonical order in both modes.
- Invalid manual content is rejected as a whole instead of being partly used.

## 4. Files

New: `Private/Tests/LivingWorldOrderIndependenceTests.cpp`, `Private/Tests/LivingWorldPhase3BContent.h` (shared real-content test helpers extracted from the Stage 4 tests).

Changed: `Public/Definitions/LivingWorldDefinitionActivationTypes.h` (`ELivingWorldDefinitionSource`), `Public/Definitions/LivingWorldDefinitionDiagnostics.h` (code 36 retired), `Public/Subsystems/LivingWorldSimSubsystem.h`, `Private/Subsystems/LivingWorldSimSubsystem.cpp`, `Private/Subsystems/Subsystem_ScenarioActivation.cpp`, `Private/Tests/LivingWorldScenarioActivationTests.cpp`.

## 5. Verification

| Run | Result |
|---|---|
| Order check on Stage 4 code (before the switch) | 30 days identical in all three orders |
| First full run after the switch | 121 / 122. `Planning.Horizon.EmptyPlanIsSafe` registers no definitions, which strict mode first rejected. Fixed by treating an all-empty registration as an explicit clear |
| **Final** | **Build succeeded; 122 / 122 passed** |
| Simulate-in-Editor of `SimTest` through the placed `BP_SimRunner` (via Unreal MCP) | Manual registration accepted (27 definitions, 1 empty slot ignored); Scenario loaded with 4 factions; shadow parity MATCH; no new errors |

New or replaced automation:

- `LivingWorldSim.Definitions.Order.SimulationIsIndependentOfRegistrationOrder` (above).
- `LivingWorldSim.Scenario.Activation.RunsWithoutManualArraysAndMatchesManualMode`: with no manual arrays, activation succeeds, source is `ContentSets`, and 30 days match a manual-mode run day by day. Then manual registration replaces it and a new activation replaces that.
- `LivingWorldSim.Definitions.ManualMode.StrictValidationKeepsPreviousDefinitions`: runner arrays accepted with the empty slot ignored; arrays missing Food are rejected with `MissingDependency`, and the previous definitions and state are untouched.
- Removed: Stage 4 `RequiresMatchingLegacyArrays` (its gate no longer exists).

## 6. Next: Stage 6

- Switch `BP_SimRunner` from `SetSimulationDefinitions` + `LoadScenarioDefinition` to `ActivateScenario` and its completion event (Blueprint edit, spec open question 9), then remove the runner's definition arrays.
- Remove the subsystem's definition cache and read registry views directly.
- Retire or narrow `SetSimulationDefinitions`, keeping a non-Blueprint resolved-input seam for tests.
- Retire the Stage 3 shadow comparison once nothing registers manual arrays.
- Packaged/cook verification once the cook policy (open question 7) is decided.
