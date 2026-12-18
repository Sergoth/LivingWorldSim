# LivingWorldSim Phase 6: Manual Registration Removed

**Migration stage:** Stage 6 of `PrimaryAssetDiscoveryArchitecture.md` section 11
**Dates:** 2026-11-24 (Blueprint and map) and 2026-11-25 (C++ cleanup)
**Approved by:** Trevor, 2026-11-24 (asset dropdown; manual APIs C++-only; packaged check deferred until the cook policy is set)
**Backup taken before edits:** `Saved/Backups/Stage6_20261124-151957` (Source, Config, Docs/AI_CONTEXT, `BP_SimRunner.uasset`, the SimTest map and its external actors).

## 1. What changed

### Blueprint: `BP_SimRunner`

Edited through the Unreal MCP, compiled with warnings as errors (clean), and saved with the editor's Save All. Save All wrote only `/Game/Blueprints/BP_SimRunner` and the placed runner's external actor package.

New BeginPlay flow:

1. Get the Living World Sim subsystem.
2. `SetHorizonPlannerSettings` from the runner's planner variables (unchanged).
3. Bind `OnScenarioActivationCompleted` to the custom event `OnScenarioActivationCompleted_Event (ScenarioId, Status)`.
4. `Activate Scenario (Asset)` with the new instance-editable **Scenario** variable (a `ScenarioDefinition` asset dropdown, default and placed value `DA_Scenario_FiveRegionTest`).

The completion event switches on `Status`:

- **Succeeded:** `LogScenarioStartSummary`, `LogSiteGraphSummary`, `ValidateWorldGeography`, then "Geography Valid" and `RefreshVisualization` on the visualizer, or "Geography Invalid".
- **Failed:** prints "Scenario activation failed: " plus `GetFirstScenarioActivationError`.

Removed: the nine definition variables (`ResourceDefinitions`, `NeedDefinitions`, `GoalDefinitions`, `ActionDefinitions`, `UnitDefinitions`, `StatDefinitions`, `SimulationRuleDefinitions`, `EvaluationRuleDefinitions`, `TerritoryControlRulesDefinition`) and the `SetSimulationDefinitions` / `LoadScenarioDefinition` calls.

Note: the Scenario variable is a hard object reference, because the MCP cannot create soft-reference Blueprint variables. The graph converts it with Make Soft Reference. The Scenario and its directly referenced geography/start assets therefore load with the map; Content Sets and definitions still load asynchronously through activation.

### C++

- **New Blueprint API:** `ActivateScenarioAsset(TSoftObjectPtr<UScenarioDefinition>)` (shown as "Activate Scenario (Asset)") and `GetFirstScenarioActivationError()`. A missing or undiscovered asset fails synchronously with `PrimaryAssetNotDiscovered` and a readable message.
- **C++ only now:** `SetSimulationDefinitions` and `LoadScenarioDefinition`. They keep their behavior for tests and tools. Blueprints have one way to start a world.
- **Shadow mode removed:** `RequestShadowDefinitionActivation`, the shadow status/diagnostics/parity queries, the shadow registry, `StartShadowActivationForScenario`, `Subsystem_DefinitionShadow.cpp`, the `bEnableShadowDefinitionActivation` project setting, and its subsystem test. `Deinitialize` moved to `Subsystem_ScenarioActivation.cpp` and cancels an in-flight activation. `FLivingWorldDefinitionShadowComparison` remains as a test utility for the loader parity test.
- **Definition cache hidden:** the subsystem's typed definition arrays are now `UPROPERTY(Transient)` (no longer `EditAnywhere`) and are written only by `InstallDefinitionRegistry`.

### Blueprint API after Stage 6 (definitions and Scenario)

`Activate Scenario (Asset)`, `ActivateScenario` (by ID), `CancelScenarioActivation`, `GetScenarioActivationStatus`, `GetScenarioActivationDiagnostics`, `GetFirstScenarioActivationError`, `HasActiveScenarioRegistry`, `GetActiveScenarioId`, `GetActiveDefinitionSource`, `GetManualDefinitionDiagnostics`, and the `OnScenarioActivationCompleted` event.

## 2. Verification

| Check | Result |
|---|---|
| Blueprint compile (warnings as errors) | Clean |
| Simulate-in-Editor before saving, phase A binaries | Activation via Content Sets with no arrays: 4 factions, 8 unit groups, 3 claims, geography valid, "Geography Valid" printed |
| Build after the C++ cleanup | Succeeded |
| **Full suite** | **122 / 122 passed** (one shadow test removed, one asset-flow test added) |
| Simulate-in-Editor on the final build | Same result as above; no Blueprint load or compile errors; no content files written |

New test: `LivingWorldSim.Scenario.Activation.AssetPickerFlowLikeBPSimRunner` covers an empty selection (synchronous failure, readable first error, nothing installed) and the real asset (success, Content Sets source, four factions, valid geography).

## 3. Not done

- **Packaged/cook verification** is deferred until the cook policy (spec open question 7) is decided. Until then, activation has been verified in the editor and headless automation only.
- The private `MakeLegacyStagingDefinitions` helper and the manual-mode path remain for C++ callers and tests.

## 4. Operational notes

- MCP `BlueprintTools.read_graph_dsl` and `get_node_type_pins` can mark a Blueprint dirty or leave probe nodes behind; inspect the graph before saving.
- Desktop control `open_application "Unreal Editor 5.8"` starts a new project-browser instance even when the editor is open; such strays hold Live Coding and block builds.
