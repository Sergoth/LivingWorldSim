# LivingWorldSim Phase 4: Transactional Scenario Activation

**Migration stage:** Stage 4 of `PrimaryAssetDiscoveryArchitecture.md` section 11
**Date:** 2026-11-24
**Approved by:** Trevor, 2026-11-24 (option A, plus order-insensitive Stage 4 parity)
**Runtime authority:** unchanged. The daily tick, planner, executor, and rule adapters still read the manual arrays registered by `SetSimulationDefinitions`. Switching them to the registry is Stage 5.
**Backup taken before edits:** `Saved/Backups/Stage4_20261124-144401` (Source, Config, Docs/AI_CONTEXT, .uproject). The project is not under version control.

## 1. Scope

In scope:

- A Primary-Asset-based asynchronous activation facade, `ActivateScenario`, with status, diagnostics, and a completion event.
- Staging the complete Scenario start (geography, factions, units, derived-stat resources, claims, territory control) in a copy of the state, then committing registry and state together.
- Making geography import and validation target an explicit state.
- Routing the legacy `LoadScenarioDefinition` through the same staging, so it is transactional too.
- New diagnostic codes and automation.

Out of scope, unchanged:

- Blueprint graphs, maps, the placed runner, and every Data Asset. No `.uasset` was edited.
- Planner, executor, scenario, unit/stat/resource, and rule adapters (Stage 5).
- Cook rules (still `CookRule=Unknown`, spec open question 7).

## 2. Approved decisions

1. **Option A, legacy gate.** Until Stage 5 the daily tick reads the manual arrays. `ActivateScenario` therefore requires those arrays to be registered and to match the candidate registry exactly (the Stage 3 shadow comparison). With no arrays it fails with `LegacyDefinitionsNotRegistered`; with different arrays it fails with `ShadowParityMismatch` differences. It never refills the arrays and never falls back to them.
2. **Order of per-faction arrays.** Staging from the registry builds each faction's Resources, Needs, Goals, and Actions in canonical (semantic ID) order. The legacy path keeps runner order. Stage 4 parity compares state with those four arrays sorted. Exact order parity is a Stage 5 gate, before any adapter reads the registry.

## 3. As-built design

### 3.1 Geography (`FGeographyModel`)

`Private/Simulation/GeographyImport.cpp` holds the import and full validation as plain functions over an explicit state. They were extracted mechanically from `Subsystem_Geography.cpp`; logic and log text are unchanged.

- `ImportGeography(const FWorldGeographyData&, FLivingWorldSimulationState& Target)` builds into temporaries and writes the five geography fields only when the whole payload converts.
- `ValidateGeographyState(const FLivingWorldSimulationState&)` is the former `ValidateWorldGeography` body.
- The subsystem's `LoadGeographyData` and `ValidateWorldGeography` now delegate to them. Their behavior is unchanged, including validation running after the import commit.

### 3.2 Scenario staging (`FScenarioModel::StageScenarioState`)

Inputs: the Scenario, an `FScenarioStagingDefinitions` view set (resources, needs, goals, actions, units, stats, optional territory profile), and a copy of the current state. In order:

1. All existing faction-start checks from the legacy `LoadScenarioDefinition`, in the same order, including "starting unit is an active definition".
2. Geography import and full validation into the copy.
3. Starting-site existence, claim control range, and duplicate claims.
4. `BuildFactions`, then the same field resets as the legacy path (unit groups, unit-group counter, faction-type counters).
5. Starting unit groups, through a state-targeting equivalent of `AddOrMergeUnitGroup` (`FUnitModel` + `FSimulationIdGenerator`).
6. Derived-stat resource sync, through a state-targeting equivalent of `SyncDerivedStatsToFactionResources`.
7. `ApplyStartingSiteClaims`, then district and region control with the given territory profile (or the built-in default).

Each failure adds a structured Error diagnostic and returns false. The caller discards the copy. Staging does no logging of its own beyond the geography functions' existing log lines.

### 3.3 Legacy path

`LoadScenarioDefinition(const UScenarioDefinition*)` keeps its signature, its shadow-activation trigger, and its success logging. It now stages against the manual arrays and commits with one assignment. Staging diagnostics are logged as before ("LoadScenarioDefinition failed: ..."). **Behavior change, failures only:** a failed load no longer leaves partial state. Before, a failure after the geography step left the new geography with the old factions, and a geography that failed full validation stayed committed.

### 3.4 Activation facade (`Subsystem_ScenarioActivation.cpp`)

| Member | Purpose |
|---|---|
| `ActivateScenario(FPrimaryAssetId)` (BlueprintCallable) | Starts a request. A newer request supersedes an unfinished one; the superseded result is ignored. |
| `CancelScenarioActivation()` (BlueprintCallable) | Cancels an unfinished request. Reports `Cancelled` synchronously. Installed state is kept. |
| `GetScenarioActivationStatus()` / `GetScenarioActivationDiagnostics()` (BlueprintPure) | Latest status and sorted diagnostics. |
| `HasActiveScenarioRegistry()` / `GetActiveScenarioId()` (BlueprintPure) | Whether a registry has been committed, and for which Scenario. |
| `GetActiveDefinitionRegistry()` (C++) | Read-only committed registry. |
| `OnScenarioActivationCompleted(ScenarioId, Status)` (BlueprintAssignable) | Fires once per request that reaches a final status. A superseded request does not fire. |

Completion flow: loader result (Stage 3 loader, unchanged) → legacy gate (section 2.1) → stage from registry views with the Scenario's selected territory profile → commit `ActiveDefinitionRegistry` and `SimulationState` together → status `Succeeded`, one Display log line, event. Any failure: status `Failed` or `Cancelled`, Warning logs on `LogLivingWorldDefinitions`, event, and nothing committed. On a first-ever failure the subsystem stays without an active registry. `Deinitialize` cancels an in-flight request silently.

The Stage 3 shadow path is unchanged apart from sharing `MakeLegacyDefinitionSnapshot()`.

### 3.5 Diagnostic codes (appended; existing values unchanged)

31 `InvalidScenarioFactionStart`, 32 `MissingStartingSite`, 33 `DuplicateStartingSiteClaim`, 34 `GeographyValidationFailed`, 35 `ScenarioStagingFailed`, 36 `LegacyDefinitionsNotRegistered`. A missing geography or an inactive starting unit/resource uses the existing 7 `InvalidScenarioReference`.

### 3.6 Files

New: `Private/Simulation/GeographyImport.cpp`, `Private/Subsystems/Subsystem_ScenarioActivation.cpp`, `Private/Tests/LivingWorldScenarioActivationTests.cpp`.

Changed: `Public/Simulation/GeographyModel.h`, `Public/Simulation/ScenarioModel.h`, `Private/Simulation/ScenarioModel.cpp`, `Private/Subsystems/Subsystem_Geography.cpp`, `Private/Subsystems/Subsystem_Scenario.cpp`, `Private/Subsystems/Subsystem_DefinitionShadow.cpp`, `Public/Subsystems/LivingWorldSimSubsystem.h`, `Public/Definitions/LivingWorldDefinitionDiagnostics.h`.

## 4. Verification

Build: `Build.bat LivingWorldSimEditor Win64 Development` with the editor closed. Tests: `UnrealEditor-Cmd ... -ExecCmds="Automation RunTests LivingWorldSim; Quit" -unattended -nullrhi -DDC-ForceMemoryCache`.

| Run | Result |
|---|---|
| After the geography/staging refactor, before new tests | Build succeeded; 116 / 116 passed |
| **Final, with Stage 4 tests** | **Build succeeded; 120 / 120 passed** |
| Editor Simulate-in-Editor of `SimTest` through the placed `BP_SimRunner` (via Unreal MCP) | Legacy load succeeded: 4 factions, 8 unit groups, 3 claims, geography valid (5/15/60/112); shadow parity MATCH (27 definitions, 2 Content Sets) |

New automation (4 tests, real content, latent where asynchronous):

- `LivingWorldSim.Scenario.Activation.MatchesLegacyLoadAndReplacesCleanly`: activation is asynchronous and leaves state untouched while loading; on success the registry is committed with both Content Sets and the state matches the legacy load (order-insensitive per section 2.2); a second activation reproduces the first state exactly.
- `LivingWorldSim.Scenario.Activation.RequiresMatchingLegacyArrays`: no arrays gives `LegacyDefinitionsNotRegistered`; arrays missing one action give `ShadowParityMismatch`; neither commits a registry or changes state.
- `LivingWorldSim.Scenario.Activation.CancelAndSupersedeNeverInstallStale`: synchronous cancel installs nothing; of two back-to-back requests only the newest completes; cancelling a later request keeps the installed registry and state exactly.
- `LivingWorldSim.Scenario.Staging.LateFailuresLeaveStateUnchanged`: four broken Scenario copies (None faction type; inactive starting unit; different geography plus missing starting site; different geography plus duplicate claim). Each gives its expected code from `StageScenarioState`, and the legacy load fails with the state fingerprint unchanged. The altered geography's world ID never leaks.

Pre-existing diagnostics, unchanged: the `FActiveFactionAction::ActionInstanceId` member-initialization error and local DDC write warnings.

## 5. Not done / next stage

- No Blueprint uses `ActivateScenario` yet. `BP_SimRunner` still calls `SetSimulationDefinitions` and `LoadScenarioDefinition`. Moving the runner to the async facade is a Blueprint change for Stage 5 or 6 (spec open question 9).
- Packaged/cook activation is still unverified (needs the cook policy).
- **Stage 5 gate:** before adapters read the registry, prove exact per-faction array order parity (or approve canonical order as the new baseline), then switch planner, executor, scenario, unit/stat/resource, and rule adapters to registry getters.
