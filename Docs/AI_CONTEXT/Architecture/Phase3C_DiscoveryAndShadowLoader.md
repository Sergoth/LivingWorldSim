# LivingWorldSim Phase 3C: Discovery and Shadow Loader

**Migration stage:** Stage 3 of `PrimaryAssetDiscoveryArchitecture.md` section 11
**Date:** 2026-11-24
**Runtime authority:** unchanged. `ULivingWorldSimSubsystem::SetSimulationDefinitions(...)` and the placed `BP_SimRunner` arrays still drive simulation.
**Backup taken before edits:** `Saved/Backups/Stage3_20261124-124357` (Source, Config, Docs/AI_CONTEXT, .uproject). The project is not under version control.

Stage 3 configures Asset Manager discovery and adds an asynchronous loader that builds a strict candidate registry from Content Sets. In this stage the loader runs only in shadow mode beside the manual arrays and reports parity.

## 1. Scope

In scope:

- Narrow `PrimaryAssetTypesToScan` configuration for the 12 definition types.
- Metadata-only discovery inventory and configuration audit.
- Content Set graph resolution: roots, nesting, cycles, broken refs, wrong types, deduplication, provenance.
- Asynchronous loader feeding the existing registry `Build()` in strict `AssetManagerActivation` mode.
- Shadow activation in the subsystem plus parity comparison against the manual arrays.
- Automation for all of the above.

Out of scope, unchanged:

- Blueprint graphs, maps, the placed runner, and every Data Asset. No `.uasset` was edited by this phase.
- Planner, executor, scenario, and rule adapters. They still read the manual arrays.
- Transactional Scenario activation (Stage 4) and registry authority (Stage 5).
- Final cook rules (see section 6).

## 2. Discovery configuration

`Config/DefaultGame.ini` `[/Script/Engine.AssetManagerSettings]` has one entry per type, each with exactly one root, a native base class, `bHasBlueprintClasses=False`, `bIsEditorOnly=False`, no specific assets, and `CookRule=Unknown`:

| Primary Asset type | Root |
|---|---|
| `ResourceDefinition` | `/Game/DataAssets/Resources` |
| `NeedDefinition` | `/Game/DataAssets/Needs` |
| `GoalDefinition` | `/Game/DataAssets/Goals` |
| `ActionDefinition` | `/Game/DataAssets/Actions` |
| `UnitDefinition` | `/Game/DataAssets/Units` |
| `StatDefinition` | `/Game/DataAssets/Stats` |
| `SimulationRuleDefinition` | `/Game/DataAssets/Rules/SimRules` |
| `EvaluationRuleDefinition` | `/Game/DataAssets/Rules/EvaluationRules` |
| `TerritoryControlRulesDefinition` | `/Game/DataAssets/Rules/TerritoryRules` |
| `ScenarioDefinition` | `/Game/DataAssets/Scenarios` |
| `WorldGeographyDefinition` | `/Game/DataAssets/Geography` |
| `LivingWorldContentSetDefinition` | `/Game/DataAssets/ContentSets` |

`FLivingWorldDefinitionDiscovery` (`Private/Definitions`) holds the same contract table, audits configuration, and builds a metadata-only inventory (32 canonical assets, plus the two known redirectors recorded separately). Discovery never decides activation. This part was written on 2026-08-01 but was never compiled until this phase, because the editor's Live Coding blocked the build. It compiled cleanly and its 15 tests passed on 2026-11-24 before any other change.

## 3. As-built design

### 3.1 Content Set graph (`FLivingWorldContentSetGraph`)

Pure C++ over Primary Asset IDs. It has no Asset Manager calls and no loading.

- **Input:** roots (each tagged `ProjectDefault` or `Scenario`) and a map of loaded nodes. Each node lists its resolved `IncludedContentSets` and typed members with their property name and element index.
- **Traversal:** roots sorted by source (project defaults first), then by Primary Asset ID. Children are visited in Primary Asset ID order. Authored array order never matters.
- **Cycles:** depth-first search with an in-progress stack. Each cycle is reported once with its full path (`A -> B -> C -> A`) and its member IDs in `ContributingContentSetIds`.
- **Errors:** an empty slot or undiscovered reference gives `BrokenContentSetReference`. A non-Content-Set root or include gives `UnexpectedPrimaryAssetType`. A member of the wrong type gives `UnexpectedContentSetMemberType`. One ID resolving to two paths gives `DuplicatePrimaryAssetId`.
- **Warning:** a set with no members and no includes gives `EmptyContentSet`. It does not block activation.
- **Output:** active Content Set IDs (sorted) and the deduplicated members, each with every contributing set (sorted). Unreachable nodes and undiscovered inventory never become active.

`MakeNode` converts a loaded `ULivingWorldContentSetDefinition` into a node through an injected path-to-ID resolver. The loader passes Asset Manager lookup; tests pass a fixed map.

### 3.2 Loader (`FLivingWorldDefinitionLoader`)

Game-thread, one request per instance, completion delegate fires exactly once.

1. **Preflight.** All 12 types are known to Asset Manager. The Scenario ID is valid, has type `ScenarioDefinition`, and is discovered. Failure completes synchronously.
2. **Wave 0.** Load the Scenario, its `Definitions` bundle (its Content Set roots), and each valid project-default set with its `Definitions` bundle.
3. **Later waves.** Load newly reached nested sets with their `Definitions` bundles until none remain. Each set is requested once.
4. **Graph resolution** as in 3.1. A Scenario and defaults with no roots at all give `MissingActivationRoot`.
5. **Member wave.** Any member that stale bundle metadata missed is loaded once.
6. **Registry.** Each resolved object is checked: it must have loaded, report the expected Primary Asset ID, and be of the category's class. It is then passed with its provenance to `FLivingWorldDefinitionRegistry::Build` in strict `AssetManagerActivation` mode. There is no second validator.

Loading uses `UAssetManager::GetStreamableManager().RequestAsyncLoad` with handles private to the loader. It does not use `LoadPrimaryAssets`, so it never changes Asset Manager's own primary-asset load state, and it never calls `GetPrimaryAssetIdList` for membership. Handles are held until the completion delegate returns. Consumers copy the registry into a `UPROPERTY` inside the callback. `Cancel()` cancels handles and reports `Cancelled` synchronously. Wave callbacks carry their wave index, so stale or duplicate callbacks are ignored.

### 3.3 Shadow comparison (`FLivingWorldDefinitionShadowComparison`)

Compares a valid candidate registry with a snapshot of the manual arrays.

- **Explained (not reported):** null legacy slots, and non-rule collection order. The registry sorts by semantic ID; legacy order is authored and carries no behavior.
- **Reported as `ShadowParityMismatch`:** a definition on only one side, a duplicated legacy entry, a different relative order of Simulation or Evaluation Rules (execution order), a different territory profile, or a different Scenario. An invalid registry never matches.

### 3.4 Subsystem integration

`Subsystem_DefinitionShadow.cpp`:

- `RequestShadowDefinitionActivation(FPrimaryAssetId)` (BlueprintCallable). It resolves project defaults from settings and supersedes any unfinished request. The new token is set before the old loader is cancelled, so the old result is ignored.
- `LoadScenarioDefinition` calls `StartShadowActivationForScenario` right after its validity check. The call is skipped when `bEnableShadowDefinitionActivation` is false or the Scenario is not a persisted, discovered Primary Asset (for example transient test fixtures).
- On success the registry is copied into the private `UPROPERTY(Transient) ShadowDefinitionRegistry` and compared against the current arrays. On failure the previous shadow registry is kept.
- Read-only queries: `GetShadowDefinitionActivationStatus`, `GetShadowDefinitionDiagnostics`, `DoesShadowDefinitionRegistryMatchLegacy` (Blueprint), and `GetShadowDefinitionRegistry` (C++).
- One summary per completed request on the new `LogLivingWorldDefinitions` category. Match logs at Display. Failures and differences log at Warning, never Error, because the legacy path is still authoritative.
- `Deinitialize` cancels any in-flight request.

### 3.5 New and changed files

New:

- `Private/Definitions/LivingWorldContentSetGraph.{h,cpp}`
- `Private/Definitions/LivingWorldDefinitionLoader.{h,cpp}` (also defines `LogLivingWorldDefinitions`)
- `Private/Definitions/LivingWorldDefinitionShadowComparison.{h,cpp}`
- `Private/Subsystems/Subsystem_DefinitionShadow.cpp`
- `Public/Definitions/LivingWorldDefinitionActivationTypes.h` (`ELivingWorldDefinitionActivationStatus`)
- `Public/Definitions/LivingWorldDefinitionLog.h`
- `Private/Tests/LivingWorldContentSetGraphTests.cpp`
- `Private/Tests/LivingWorldDefinitionLoaderTests.cpp`

Changed:

- `Public/Definitions/LivingWorldDefinitionDiagnostics.h`: appended codes 24-30 (`ContentSetInclusionCycle`, `BrokenContentSetReference`, `UnexpectedContentSetMemberType`, `EmptyContentSet`, `DefinitionLoadFailed`, `DefinitionLoadCancelled`, `ShadowParityMismatch`). Existing values are unchanged.
- `Public/Settings/LivingWorldDefinitionDiscoverySettings.h`: added `bEnableShadowDefinitionActivation` (default true). `ProjectDefaultContentSets` is now read by the shadow loader.
- `Public/Subsystems/LivingWorldSimSubsystem.h`: shadow API, private shadow state, and `Deinitialize`.
- `Private/Subsystems/Subsystem_Scenario.cpp`: one call to start shadow activation.

From the 2026-08-01 partial work, compiled for the first time in this phase: `Config/DefaultGame.ini`, `Private/Definitions/LivingWorldDefinitionDiscovery.{h,cpp}`, and `Private/Tests/LivingWorldDefinitionDiscoveryTests.cpp`.

## 4. Finding: invalid empty cost slot in live content

The first real asynchronous load of `Scenario.FiveRegionTest` resolved the full graph correctly: Five Region → Core, 27 members, no cycles, broken references, or wrong types. Strict registry construction then rejected one entry:

```text
MissingDependency: '/Game/DataAssets/Actions/DA_Action_BasicTrainWarrior.DA_Action_BasicTrainWarrior'
property 'ResourceCosts[1].Resource' references Resource 'None', which is not active.
```

`ResourceCosts[1]` is an empty slot. The legacy `FActionEffects` path skips null cost resources, so the slot has no runtime effect and never surfaced in Phase 3B PIE. Phase 3B's audit did not run the strict registry against live content. Spec section 9 requires every Action cost to reference an active Resource, so strict activation correctly fails.

Disposition (Trevor, 2026-11-24): the slot was a missing default, not an unwanted entry. Trevor edited the asset in the editor so that `DA_Action_BasicTrainWarrior` now has a single `ResourceCosts` entry of 5 `DA_Resource_Food`. **This is a deliberate gameplay change: training a warrior now costs food.** No existing test pinned this action's costs. A backup of the pre-edit asset is in `Saved/Backups/Stage3_20261124-124357/Content/DataAssets/Actions/`. Registry validation was not relaxed.

### 4.1 Correction to the Phase 3B canonical order

Phase 3B section 5 listed Stats with `LAborOutput` before `LaborCapacity`. That assumed case-sensitive comparison. The registry's lexical comparator uses `FString` ordering, which is case-insensitive, so the actual canonical order is `Attack, Defense, FoodConsumption, FoodUpkeep, LaborCapacity, LAborOutput, MilitaryStrength`. The comparator is deterministic, because FNames that differ only in case are the same FName. The loader test asserts the corrected order, and Phase 3B section 5 now carries a note.

### 4.2 Stat typo corrections (Trevor, 2026-11-24)

These changes were made through the editor's Unreal MCP server (`http://127.0.0.1:8000/mcp`). Pre-edit backups are in `Saved/Backups/Stage3_20261124-124357/Content/`.

- `DA_Stat_LaborOutput`: `StatId` changed from `LAborOutput` to `LaborOutput`. FNames compare case-insensitively, so lookups and canonical order are unaffected.
- `DA_Stat_MilitaryStength` was renamed to `DA_Stat_MilitaryStrength`. Its Primary Asset ID is now `StatDefinition:DA_Stat_MilitaryStrength`, and its semantic `StatId=MilitaryStrength` is unchanged. `DA_ContentSet_CoreSimulation` was re-saved to reference the new path.
- Redirector cleanup (at Trevor's request): the placed `BP_SimRunner` external actor in `SimTest` was re-pointed to `DA_Stat_MilitaryStrength` and re-saved through the editor's Save All. The MCP toolset cannot save one-file-per-actor packages. The redirector at `/Game/DataAssets/Stats/DA_Stat_MilitaryStength` was then deleted once nothing referenced it. The pre-save actor and the redirector are backed up. The two older Phase 3B redirectors are unchanged.
- After the cleanup: 116 / 116 passed, and shadow parity MATCH.

The Phase 3B tables in sections 1.5, 3 and 5 still record the asset and ID names as they were captured at that time.

## 5. Verification

Environment: `Build.bat LivingWorldSimEditor Win64 Development` with the editor closed, then `UnrealEditor-Cmd ... -ExecCmds="Automation RunTests LivingWorldSim; Quit" -unattended -nullrhi -DDC-ForceMemoryCache`.

| Run | Result |
|---|---|
| Pre-change baseline (discovery code compiled for the first time) | 100 / 100 passed |
| Stage 3 build | Succeeded, no warnings in project code |
| Stage 3 suite, before the content fix | 112 / 116. All 4 failures were the content finding in section 4 |
| After the content fix, first run | Exposed two test-only bugs: the stat-order expectation (section 4.1) and a self-referencing `TArray::Add` in a negative case that asserted. Both fixed in the tests; no production code changed |
| **Final (2026-11-24)** | **Build succeeded; 116 / 116 passed** |
| After the stat typo corrections (section 4.2) | Build succeeded; 116 / 116 passed; shadow parity MATCH |

In the final run the subsystem test logged, on `LogLivingWorldDefinitions`: "Shadow activation for ScenarioDefinition:DA_Scenario_FiveRegionTest succeeded: 27 definitions from 2 Content Set(s). Parity with manual arrays: MATCH (27 legacy definitions compared)."

New automation (16 tests):

- `LivingWorldSim.Definitions.ContentSetGraph.*` (11, pure): root union, transitive nesting, diamond dedupe with all sources, self-cycle, multi-node cycle with stable path reported once, broken references, wrong types, unreachable sets stay inactive, authored order has no effect, empty set is warning-only, `MakeNode` reads typed soft references.
- `LivingWorldSim.Definitions.Loader.*` (4, real content, latent async): exact Phase 3B section 5 canonical order, IDs, priorities, territory, geography, active sets, and Core provenance for all 27 definitions, with SmokeTest geography and both redirectors inactive; shadow parity with the exact `BP_SimRunner` arrays including the trailing null, plus negative cases; cancellation and supersede; preflight rejection.
- `LivingWorldSim.Definitions.Shadow.SubsystemRunsBesideLegacyArrays` (1): the real legacy registration plus `LoadScenarioDefinition` starts shadow mode, a superseding explicit request wins, the shadow registry matches, and the simulation-state fingerprint is unchanged.

Pre-existing diagnostics, unchanged: `FActiveFactionAction::ActionInstanceId` member-initialization error, local Zen/DDC fallback warnings.

## 6. Decisions and deviations

- **Cook rules stay `CookRule=Unknown`** (approved 2026-11-24). All current content is still test/sample content, and spec open question 7 (the production/development split) is undecided. `AlwaysCook` over this mixed root would violate spec section 7.
- **Shadow trigger:** automatic from `LoadScenarioDefinition` behind a project setting that defaults to on (approved 2026-11-24). No Blueprint edit was required.
- **Private streamable handles instead of `LoadPrimaryAssets`** keep shadow loads from altering Asset Manager's global primary-asset state. Bundle membership is still taken from Asset Manager bundle metadata, and actual graph edges come from the loaded objects.
- **Not done:** packaged/cook verification (needs a cook policy), plugin-mount discovery (no plugin fixture exists), and clean PIE through `BP_SimRunner` (the editor/MCP was not available to this session).

## 7. Next stage

Stage 4 (transactional Scenario activation) can reuse the loader unchanged. It should stage geography, factions, units, and claims against a temporary aggregate from the candidate registry and commit atomically. It should start only after shadow parity is clean on live content.
