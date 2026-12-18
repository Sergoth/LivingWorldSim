# LivingWorldSim Primary Asset Discovery Architecture

**Phase:** 2 - Primary Asset Discovery Architecture Specification  
**Status:** Design contract. Stages 0-6 implemented (Stage 3 = Phase 3C shadow loader; Stage 4 = transactional Scenario activation; Stage 5 = registry authoritative; Stage 6 = manual registration removed; 2026-11-24/25). Packaged verification pending the cook policy  
**Snapshot:** 2026-08-01  
**Scope:** Documentation only. This phase does not change C++, configuration, Blueprints, Data Assets, maps, tests, or runtime behavior.

This specification is stored under `Docs/AI_CONTEXT/Architecture` because `Docs/AI_CONTEXT` is the repository's established architecture and AI-context location. It translates the approved Primary Asset architecture into a repository-specific implementation contract. It does not authorize implementation.

Primary evidence:

- `Docs/AI_CONTEXT/Architecture/DefinitionAssetRegistrationAudit.md`
- `Docs/AI_CONTEXT/04_ImplementationArchitecture.md`
- `Source/LivingWorldSim/Public/Data/*.h`
- `Source/LivingWorldSim/Public/Subsystems/LivingWorldSimSubsystem.h`
- `Source/LivingWorldSim/Public/Simulation/*.h`
- `Source/LivingWorldSim/Private/Subsystems/*.cpp`
- `Source/LivingWorldSim/Private/Simulation/*.cpp`
- `Source/LivingWorldSim/Private/Tests/*`
- checked-in project configuration and source-visible Content metadata

## Contract decisions at a glance

The following decisions are part of this specification:

1. The existing major definition classes remain `UPrimaryDataAsset`. Geography is confirmed as a Primary Asset because `UWorldGeographyDefinition` is independently authored, is referenced by `UScenarioDefinition`, and already supports reusable source-agnostic `FWorldGeographyData`.
2. `UTerritoryControlRulesDefinition` remains primary, as required by the approved architecture. A Content Set makes territory profiles available; a Scenario may select one active profile.
3. Discovery supplies an inventory. Only project-default and Scenario-referenced Content Sets activate definitions.
4. Content Sets and Scenario-to-Content-Set edges use typed soft references. Existing hard references between definitions and the Scenario's geography/start data remain hard in the first implementation and are validated against the activated set.
5. Primary Asset IDs remain load identities and existing semantic `FName` fields remain simulation identities. Current native instances keep their existing type/name IDs. If Blueprint-derived authoring would produce a different type, native classes normalize only the Primary Asset **type** to the table in Section 8; no override may substitute a semantic ID for the asset name.
6. Semantic-ID uniqueness is enforced per definition type. Re-including the same Primary Asset is harmless; two different assets of the same type with the same semantic ID are fatal.
7. The registry is a GC-visible `USTRUCT` value owned privately by `ULivingWorldSimSubsystem`. It is constructed off to the side, installed as a complete value, and exposed only through const APIs.
8. Runtime Asset Manager loading is asynchronous. Transient tests and the migration compatibility path use a separate resolved-object registry-construction seam and do not require Asset Manager discovery.
9. Registry and scenario activation are transactional. A failed load or validation leaves the previously installed registry and simulation state untouched.
10. Registry collections use canonical ordering. Asset Registry enumeration order, `TMap` iteration order, and Content Set inclusion order never control simulation behavior.

---

## 1. Executive Summary

LivingWorldSim already has the correct runtime layering for Primary Asset integration:

```text
Blueprint or game code
        |
        v
ULivingWorldSimSubsystem
        |
        v
Plain C++ services
        |
        v
Definition objects and state structs
```

The implementation gap is not asset inheritance. The audited resource, need, goal, action, unit, stat, simulation-rule, evaluation-rule, territory-rule, scenario, and geography classes already derive from `UPrimaryDataAsset`. The gap is that the default `SimTest` runner still supplies hand-authored arrays to `ULivingWorldSimSubsystem::SetSimulationDefinitions`, the subsystem stores those arrays directly, and no checked-in Asset Manager scan configuration or loader exists (`LivingWorldSimSubsystem.h:110-122`, `157-188`; `LivingWorldSimSubsystem.cpp:12-116`; `Config/DefaultGame.ini`; `Config/DefaultEngine.ini`).

The target architecture adds three concepts without changing the simulation algorithms:

- `ULivingWorldContentSetDefinition` defines a reusable activation package of simulation vocabulary.
- `FLivingWorldDefinitionLoader` resolves project-default plus Scenario Content Sets through Unreal's Asset Manager, validates their closure, and builds a result.
- `FLivingWorldDefinitionRegistry` stores the resolved, validated, canonically ordered definition snapshot used by the subsystem and passed into existing services.

`UScenarioDefinition` remains initial-world configuration. It selects geography, faction starts, claims, units, resources, scenario configuration, and one or more Content Sets. It does not become a list of every available definition. `ULivingWorldSimSubsystem` remains the lifecycle and Blueprint facade and owns both `FLivingWorldSimulationState` and the installed registry. `FPlanningModel`, `FHorizonPlanner`, `FActionExecutor`, `FScenarioModel`, `FUnitModel`, and other plain services continue receiving explicit resolved definitions. None may query `UAssetManager`, the subsystem, `UWorld`, Blueprints, or the Asset Registry.

The implementation must preserve activation behavior during migration. The placed `BP_SimRunner` currently activates a subset of the 33 visible definition assets; notably `DA_Action_BasicGatherFood` is visible but not referenced by the placed runner. Automatic discovery must not add it to planning. The same-name `SimulationRuleDefinition` assets under `Rules/SimRules` and `Rules/EvaluationRules` must also be resolved before both directories can be scanned because inherited Primary Asset identity uses type plus asset name.

---

## 2. Layer Diagram

```text
Checked-in UAssetManagerSettings
  - Primary Asset types and scan roots
  - Cook rules
  - Project and opted-in plugin mounts
                 |
                 v
UAssetManager: discovered inventory
  - knows what assets exist
  - does not decide what participates
                 |
                 v
Activation roots
  ULivingWorldDefinitionDiscoverySettings::ProjectDefaultContentSets
                          +
  UScenarioDefinition::ContentSets
                 |
                 v
ULivingWorldContentSetDefinition graph
  - typed soft definition references
  - typed soft nested Content Set references
                 |
                 v
FLivingWorldDefinitionLoader                  [Unreal-facing]
  - resolves graph and loads assets
  - detects cycles and broken references
  - validates activation/dependency closure
  - creates deterministic diagnostics
                 |
                 v
FLivingWorldDefinitionRegistry                [no loading]
  - typed resolved collections
  - typed semantic-ID indexes
  - deterministic ordering
  - immutable after construction
                 |
                 v
ULivingWorldSimSubsystem                      [owner/facade]
  - installs registry transactionally
  - builds/replaces FLivingWorldSimulationState
  - adapts registry views into existing service inputs
                 |
                 v
Plain simulation services
  FScenarioModel / FPlanningModel / FHorizonPlanner
  FActionExecutor / FUnitModel / FResourceModel
  FDailySimulationRunner / FGeographyModel / FTerritoryModel
```

Failure does not flow downward. Loader, registry, or scenario-validation failure produces diagnostics and leaves the last valid registry/state installed. On first activation, failure leaves the subsystem unready.

---

## 3. Responsibilities

| Component | Owns | Must do | Must not do | Repository evidence/integration |
|---|---|---|---|---|
| Asset Manager | Discoverable Primary Asset metadata, async load handles, cook rules | Scan approved roots; resolve `FPrimaryAssetId`; load requested assets/bundles | Decide the active simulation vocabulary | No current Asset Manager calls or configuration exist; every major definition already inherits `UPrimaryDataAsset` |
| Content Set | Reusable vocabulary membership and nested inclusion | List available definitions by typed soft reference; compose other sets | Initialize geography, factions, claims, units, resources, or simulation state | New `ULivingWorldContentSetDefinition`; Scenario currently owns initialization in `ScenarioDefinition.h:10-179` |
| Scenario | One world start and scenario-specific configuration | Reference Content Sets, geography, faction/resource/unit starts, claims, and selected territory profile | Enumerate the entire vocabulary or discover assets | Existing `UScenarioDefinition`, `FScenarioFactionStart`, and `LoadScenarioDefinition` |
| Definition Loader | One in-flight activation operation | Load scenario/set/definition packages, traverse nested sets, validate loaded graph and activation closure, construct registry input/result, produce diagnostics | Own mutable simulation state; run planner/simulation; perform lookups during simulation | New Unreal-facing helper invoked only by subsystem; existing loading/validation is currently embedded in subsystem adapters |
| Definition Registry | One validated active definition snapshot | Hold typed arrays/maps, validate semantic identity, deduplicate, sort, provide const lookup/views | Load assets, consult global systems, mutate after installation, own simulation state | Replaces direct use of private arrays at `LivingWorldSimSubsystem.h:162-188` |
| Subsystem | World lifetime, installed registry, authoritative state, activation status | Read project defaults, start/cancel loader, stage scenario state, atomically install registry/state, adapt views to services, expose Blueprint diagnostics/status | Reimplement planner/model algorithms; let services discover assets | Existing facade and state owner at `LivingWorldSimSubsystem.h:21-160` |
| Simulation services | Algorithms and explicit operation order | Consume arrays/views or resolved pointers supplied by caller | Depend on Asset Manager, loader, registry ownership, subsystem, `UWorld`, or Blueprints | `FPlanningData`, `FActionExecutionData`, and `FScenarioModel::BuildFactions` already accept explicit definitions |
| Planner | Snapshot search only | Use registry-derived `FPlanningData`; retain deterministic candidate behavior | Load/discover content or mutate authoritative registry/state | `PlanningModel.h:17-35`; existing horizon determinism tests |

### Ownership rules

- The subsystem owns the only installed registry for its `UWorld`.
- The loader owns temporary load handles and temporary resolved objects until completion or cancellation.
- The registry owns strong reflected references to activated definitions after installation.
- The subsystem owns the active Scenario and geography through the installed registry, then owns their converted runtime state in `FLivingWorldSimulationState`.
- Content Set assets do not own loaded runtime objects; their soft references describe activation.
- Plain services borrow registry views for the duration of a synchronous operation. They never retain the registry or initiate loads.

---

## 4. Class Inventory

The names and locations below are the implementation contract. File creation and modification occur only in later approved phases.

### New types

| Type | Purpose | Owner/lifetime | Major fields | Major functions | Dependencies | Expected file |
|---|---|---|---|---|---|---|
| `ULivingWorldContentSetDefinition` | Primary Asset activation package | Asset Manager/package lifetime | display metadata; soft nested sets; typed soft arrays for resources, needs, goals, actions, units, stats, simulation rules, evaluation rules, territory rules; future typed planning facts | Data-only; inherited `GetPrimaryAssetId()` | Data definition classes, soft object pointers | `Public/Data/LivingWorldContentSetDefinition.h` |
| `ULivingWorldDefinitionDiscoverySettings` | Project-wide default activation roots | Default object for project lifetime | `ProjectDefaultContentSets` as typed soft references | `GetCategoryName`; no loading | `UDeveloperSettings`, Content Set type | `Public/Settings/LivingWorldDefinitionDiscoverySettings.h`; `Private/Settings/LivingWorldDefinitionDiscoverySettings.cpp` |
| `ELivingWorldDefinitionDiagnosticSeverity` | Stable severity vocabulary | Value type | `Info`, `Warning`, `Error` | None | Core | `Public/Definitions/LivingWorldDefinitionDiagnostics.h` |
| `ELivingWorldDefinitionDiagnosticCode` | Machine-testable diagnostic category | Value type | identity, load, content-set, dependency, rule, scenario, registry, compatibility codes | None | Core | same file |
| `FLivingWorldDefinitionDiagnostic` | One structured loader/registry problem | Per load result | severity, code, message, subject Primary Asset ID/path, referring asset/property, semantic ID | deterministic comparison/formatting helper | `FPrimaryAssetId`, `FSoftObjectPath` | same file |
| `ELivingWorldDefinitionRegistryBuildMode` | Distinguishes production Asset Manager identity from explicit/transient construction | Registry build input value | `AssetManagerActivation`, `ExplicitResolvedObjects` | None | Core | `Public/Definitions/LivingWorldDefinitionRegistry.h` |
| `FLivingWorldDefinitionRegistryInput` | Resolved-object construction seam shared by loader, legacy adapter, and transient tests | Temporary stack/result value | build mode; typed resolved arrays; active Scenario/geography; available and selected territory rules; source Content Set IDs | No loading; input only | Existing definition classes | same file |
| `FLivingWorldDefinitionRegistry` | Immutable active definition snapshot | Reflected private member of subsystem; replaced atomically | typed ordered arrays; typed semantic maps; Primary Asset provenance map; active Scenario/geography/territory profile; active Content Set IDs; built/valid flag | `Build`; typed `Get...Definitions`; typed `Find...ById`; active-root getters; no mutable getters | CoreUObject and existing definitions; no Asset Manager | same header; `Private/Definitions/LivingWorldDefinitionRegistry.cpp` |
| `FLivingWorldDefinitionLoadRequest` | One activation request | Owned by in-flight loader operation | Scenario Primary Asset ID; ordered project-default Content Set IDs; request token | Validation only | `FPrimaryAssetId` | `Private/Definitions/LivingWorldDefinitionLoader.h` |
| `FLivingWorldDefinitionLoadResult` | Transactional loader output | Moved to subsystem callback | success/cancel state; built registry; diagnostics; requested Scenario ID | Result only | registry and diagnostics | same file |
| `FLivingWorldDefinitionLoader` | Dedicated Unreal-facing asynchronous loader | `TUniquePtr` owned by subsystem; one active request per subsystem | injected `UAssetManager`; current request token; streamable handles; temporary set graph and definitions | request load, cancel, resolve graph, collect definitions, validate closure, complete | `UAssetManager`, streamable handles, Content Sets, registry builder | private header above; `Private/Definitions/LivingWorldDefinitionLoader.cpp` |
| `ELivingWorldDefinitionLoadState` | Subsystem lifecycle status | Subsystem value | `Uninitialized`, `Loading`, `Ready`, `Failed` | None | Core | `Public/Definitions/LivingWorldDefinitionDiagnostics.h` or subsystem header |

`FLivingWorldDefinitionLoader` is intentionally an `F` type, not a second subsystem. It has no independent global lifetime and receives `UAssetManager` from `ULivingWorldSimSubsystem`. It does not receive the subsystem or `UWorld`.

### Existing types modified in later phases

| Existing type | Contracted change | Reason/evidence |
|---|---|---|
| `UScenarioDefinition` | Add `ScenarioId`; add soft `ContentSets`; retain hard `AuthoredGeography`; add optional hard selected `TerritoryControlRules` | Scenario currently owns only geography and starts (`ScenarioDefinition.h:158-179`); it must become the activation root without becoming a vocabulary manifest. Retaining explicit hard initialization references minimizes serialized migration and guarantees their package dependency. |
| `UTerritoryControlRulesDefinition` | Add `TerritoryRulesId` | It is an approved primary definition but currently has no semantic ID (`TerritoryControlRulesDefinition.h:25-37`) |
| `USimulationRuleDefinition` | Add explicit `ExecutionPriority` | Rules currently execute sequentially in runner array order |
| `UEvaluationRuleDefinition` | Add explicit `ExecutionPriority` | Evaluation rules are sequential and assignments to the same output are currently last-writer-wins |
| All supported Primary definition classes | Preserve the Section 8 Primary Asset type for native and approved Blueprint-authored assets; add type-normalizing `GetPrimaryAssetId()` overrides only where UE5.8 hierarchy inspection proves necessary | UE5.8 inherited type selection can use a Blueprint ancestor; semantic IDs must not be used as load IDs |
| `ULivingWorldSimSubsystem` | Own registry, loader, load state, diagnostics, active request; expose read-only registry/status; add scenario activation facade; adapt existing services from registry | It already owns lifecycle/state and adapts explicit definition arrays to services |
| `FScenarioModel` | Reuse it for Scenario-to-state conversion with registry-derived views; extend only as needed to stage a complete temporary state | Existing `BuildFactions` and `ApplyStartingSiteClaims` already own plain conversion/claim logic |
| `FPlanningData` and `FActionExecutionData` | No discovery dependency; continue receiving copied arrays/views populated from registry getters | Their existing explicit contracts are the boundary to preserve |
| `LivingWorldSim.Build.cs` | Add only the module dependency required by `UDeveloperSettings`; Asset Manager remains available through `Engine` | Current public dependencies are `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, and `GameplayTags` |

### Types not introduced

- No custom `UAssetManager` subclass is required. Project scan rules and the dedicated loader are sufficient.
- No new Unreal subsystem is required. `ULivingWorldSimSubsystem` remains the owner.
- No planner registry, global singleton, service locator, or UObject lookup service is introduced.
- No generic `ULivingWorldDefinitionBase` is required in the first implementation. Existing typed classes and semantic fields are retained.
- No planning-fact class is invented before the Planning Facts schema exists. When that approved future definition exists, Content Set and registry gain a typed array/map; they must not use an untyped `UPrimaryDataAsset` catch-all.
- No new geography algorithm service is required for discovery. Scenario staging should reuse `FScenarioModel` and extract a state-output form of the existing geography import/validation code rather than duplicating it.
- `ULivingWorldGeographyVisualizationProfile` is not added to Content Sets or the simulation registry. It remains an explicitly referenced visualizer profile under `ALivingWorldGeographyVisualizerActor`; its current `UPrimaryDataAsset` inheritance is not changed by this phase and it does not receive a discovery scan rule unless a separate visualization-tooling requirement is approved.

---

## 5. Content Set Design

### Asset role

`ULivingWorldContentSetDefinition` is an independently discoverable `UPrimaryDataAsset`. Its default inherited Primary Asset type is `LivingWorldContentSetDefinition`. It represents a reusable vocabulary package such as Core Simulation, Lorebound, an expansion, or test content.

It answers only:

> Which definitions are available to this activation?

It does not answer:

> Which world, factions, claims, units, or starting quantities should be created?

Those remain Scenario responsibilities.

### Fields

| Field | Type | Required behavior |
|---|---|---|
| `DisplayName` | `FText` | Designer-facing label; not identity |
| `Description` | `FText` | Designer-facing intent and dependency notes |
| `ContentTags` | `FGameplayTagContainer` | Optional classification/search metadata; must not activate content implicitly |
| `IncludedContentSets` | `TArray<TSoftObjectPtr<ULivingWorldContentSetDefinition>>` | Nested reusable sets; cycles are fatal; duplicates deduplicate |
| `Resources` | `TArray<TSoftObjectPtr<UResourceDefinition>>` | Available resources |
| `Needs` | `TArray<TSoftObjectPtr<UNeedDefinition>>` | Available needs |
| `Goals` | `TArray<TSoftObjectPtr<UGoalDefinition>>` | Available goals |
| `Actions` | `TArray<TSoftObjectPtr<UActionDefinition>>` | Available actions |
| `Units` | `TArray<TSoftObjectPtr<UUnitDefinition>>` | Available units |
| `Stats` | `TArray<TSoftObjectPtr<UStatDefinition>>` | Available stats |
| `SimulationRules` | `TArray<TSoftObjectPtr<USimulationRuleDefinition>>` | Available sequential simulation rules |
| `EvaluationRules` | `TArray<TSoftObjectPtr<UEvaluationRuleDefinition>>` | Available evaluation rules |
| `TerritoryRules` | `TArray<TSoftObjectPtr<UTerritoryControlRulesDefinition>>` | Available profiles; Scenario selects at most one active profile |
| Future `PlanningFacts` | Typed soft array once its class exists | Approved extension; no untyped placeholder field |

All activation references are soft. Asset bundle metadata should place nested sets and definitions in a named runtime bundle such as `Definitions`; the exact bundle name must be one module constant and one test expectation, not repeated string literals.

### Why outer references are soft and inner references remain hard

Content Set membership/nesting and Scenario `ContentSets` are loading policy, so they are soft. This lets Asset Manager discover packages without loading the entire vocabulary at startup and supports project/plugin content packs. The Scenario's existing hard geography, starting Resource, and starting Unit references remain explicit initialization dependencies; the new selected territory profile is also hard. Loading the Scenario therefore loads those direct dependencies, while validation still requires vocabulary references to be active through Content Sets.

Current definition dependency edges are authored relationships and remain hard initially:

- need -> tracked/baseline resources;
- goal -> relevant needs;
- action -> goals, resources, units, and stats;
- unit -> stats;
- stat -> source stats;
- simulation/evaluation rule -> resources;
- Scenario starts -> resources and units during the compatibility window.

Changing all of those edges to soft pointers would spread loading concerns into definition consumers and is not required for activation. The loader must instead verify that every hard-referenced definition belongs to the active registry. A hard reference can make a package loadable/cookable, but it does not make that definition active.

### Nested inclusion and deduplication

1. Project-default roots and Scenario roots form one graph.
2. Nodes are identified by valid `FPrimaryAssetId`; path is retained for diagnostics.
3. Graph traversal uses a visiting/visited state per node. Re-entering a visiting node is a fatal cycle and reports the entire cycle chain.
4. Reaching a visited node is normal duplicate inclusion.
5. Definition references deduplicate by Primary Asset ID before semantic validation.
6. The same asset included through multiple sets is accepted and records all contributing sets for diagnostics.
7. Different assets that produce the same per-type semantic ID are fatal. No root or inclusion order wins.

### Expected editor workflow

1. A designer creates individual definition assets in a scanned type-specific folder.
2. The designer adds those definitions to one or more Content Set assets.
3. The designer composes larger sets through `IncludedContentSets` rather than duplicating long arrays.
4. A project developer selects project-default Content Sets in LivingWorldSim Project Settings.
5. A Scenario designer adds Scenario-specific Content Sets, selects geography and optionally a territory profile, then authors starts.
6. Editor validation displays errors before runtime activation. Runtime activation repeats all fatal validation because cooked content cannot rely on editor validation alone.
7. Discovery/audit tools may list unreferenced definitions, but unreferenced assets remain inactive.

The existing `DA_Action_BasicGatherFood` is the repository proof for this distinction: it may be discoverable while remaining absent from the active Content Set until its intent is confirmed.

### Future extension points

- Add typed arrays for Planning Facts and later approved definition categories.
- Add content-pack metadata such as publisher/version only when packaging requirements exist; it must not change semantic lookup.
- Add editor-only dependency visualization and â€œvalidate this Content Setâ€ actions.
- Add optional asset bundles/chunks without changing registry or service APIs.
- Runtime Content Set overrides remain explicitly out of the initial implementation.
- Future versions may support layered Content Set inheritance. Initial implementation uses composition through inclusion only.

---

## 6. Registry Design

### Representation and ownership

`FLivingWorldDefinitionRegistry` is a non-Blueprint `USTRUCT` stored as a private `UPROPERTY(Transient)` member of `ULivingWorldSimSubsystem`. Its UObject collections are private `UPROPERTY(Transient)` `TArray<TObjectPtr<...>>` and `TMap<FName, TObjectPtr<...>>` values so Unreal's garbage collector can see every activated definition.

The registry is a value snapshot, not a mutable UObject manager. Construction writes a temporary registry. The subsystem moves that complete value into place only after loader validation and Scenario-state staging succeed.

### Stored collections

| Category | Ordered collection | Semantic index |
|---|---|---|
| Resources | `ResourceDefinitions` | `ResourcesById` using `ResourceId` |
| Needs | `NeedDefinitions` | `NeedsById` using `NeedId` |
| Goals | `GoalDefinitions` | `GoalsById` using `GoalId` |
| Actions | `ActionDefinitions` | `ActionsById` using `ActionId` |
| Units | `UnitDefinitions` | `UnitsById` using `UnitTypeId` |
| Stats | `StatDefinitions` | `StatsById` using `StatId` |
| Simulation rules | `SimulationRuleDefinitions` | `SimulationRulesById` using `RuleId` |
| Evaluation rules | `EvaluationRuleDefinitions` | `EvaluationRulesById` using `RuleId` |
| Territory profiles | `TerritoryRuleDefinitions` | `TerritoryRulesById` using new `TerritoryRulesId` |
| Future Planning Facts | Typed collection | Typed semantic index defined with the future schema |

The registry also stores:

- the active `UScenarioDefinition`;
- its active `UWorldGeographyDefinition`;
- the selected active `UTerritoryControlRulesDefinition`, or null for the existing built-in `FTerritoryLayerControlRules` fallback;
- canonical active Content Set Primary Asset IDs;
- a Primary Asset ID -> definition pointer/provenance index for diagnostics;
- a built/valid flag that is false for a default-constructed registry.
- the registry should also be able to store resolved dependency graphs to mitigate repeat queries like "What Actions satisfy this Goal?" that have previously been answered.

Scenario and geography are retained for ownership/provenance but are not part of the reusable vocabulary arrays passed to planners.
They are required for `AssetManagerActivation`. They may be null in a vocabulary-only `ExplicitResolvedObjects` registry used by the current manual adapter or focused tests; such a registry cannot be presented as a successfully activated Scenario.

### Public API shape

The public API is read-only:

- `IsValid()` / `IsEmpty()`
- `GetResourceDefinitions()`, `GetNeedDefinitions()`, `GetGoalDefinitions()`, `GetActionDefinitions()`, `GetUnitDefinitions()`, `GetStatDefinitions()`, `GetSimulationRuleDefinitions()`, `GetEvaluationRuleDefinitions()`, and `GetTerritoryRuleDefinitions()` as const views
- `FindResourceById`, `FindNeedById`, `FindGoalById`, `FindActionById`, `FindUnitById`, `FindStatById`, and typed rule/profile lookups returning const pointers
- `GetScenarioDefinition`, `GetGeographyDefinition`, `GetActiveTerritoryRules`, and `GetActiveContentSetIds`
- one construction entry point that accepts `FLivingWorldDefinitionRegistryInput` and returns success plus structured diagnostics

There are no public `Add`, `Remove`, mutable array, or mutable map APIs. Construction helpers remain private or implementation-local. `ULivingWorldSimSubsystem::GetDefinitionRegistry()` returns `const FLivingWorldDefinitionRegistry&` for C++ inspection; Blueprint receives targeted read-only queries/status rather than a mutable registry struct.

### Construction

Registry construction performs these steps without loading:

1. Reject invalid required roots and null entries.
2. Canonically deduplicate the same object/Primary Asset ID.
3. Validate Primary Asset and semantic identity.
4. Populate typed semantic maps and detect conflicts.
5. Validate all cross-definition references against those maps.
6. Validate Scenario references against the candidate maps/geography.
7. Sort every collection using the rules in Section 10.
8. Populate provenance and active-root metadata.
9. Mark the registry valid only when no error diagnostic exists.

The loader and transient tests both call this same construction path. The loader is not allowed to maintain a second validation implementation.

`AssetManagerActivation` requires valid, correctly typed Primary Asset IDs and provenance for every loaded asset. `ExplicitResolvedObjects` exists only for the legacy/manual adapter and transient automation; it enforces the same semantic, dependency, conflict, and ordering rules but permits objects with invalid Primary Asset IDs and omits them from the Primary Asset provenance index. The subsystem must never install an `ExplicitResolvedObjects` registry as the result of a declared Content Set activation.

### Service adaptation

The subsystem replaces current direct array reads with registry getters when the registry path becomes authoritative:

- `Planning.cpp` populates `FPlanningData` from registry need/goal/action/unit/stat/simulation-rule collections.
- `ActionExecution.cpp` populates `FActionExecutionData` from registry action/unit/stat collections.
- `Subsystem_Scenario.cpp` supplies registry resource/need/goal/action views to `FScenarioModel::BuildFactions`.
- unit/stat/resource/rule facade adapters use typed registry lookup or arrays.
- territory adapters use `GetActiveTerritoryRules()` and preserve the current default-struct fallback when null (`Territory.cpp:491-513`).

No plain service takes `FLivingWorldDefinitionRegistry&` unless it needs the full set. Prefer its existing focused arrays/views so loading/integration concepts do not spread into simulation code.

### Thread safety

The first implementation is game-thread-only:

- Asset Manager callbacks, registry construction, installation, Scenario conversion, and UObject lookup occur on the game thread.
- The installed registry is logically immutable but contains UObject pointers, so immutability alone does not make it safe for arbitrary worker-thread UObject access.
- Current planner/executor calls are synchronous and may borrow registry views on the game thread.
- A future background planner must receive a compiled POD/value snapshot, not the UObject registry.

---

## 7. Loader Design

### Input

`FLivingWorldDefinitionLoadRequest` contains:

- one valid Scenario `FPrimaryAssetId`;
- project-default Content Set Primary Asset IDs read by the subsystem from `ULivingWorldDefinitionDiscoverySettings`;
- a monotonically increasing request token used to ignore stale callbacks.

Scenario Content Sets are not duplicated in the request. The loader reads them from the loaded Scenario. Runtime override sets are absent by design.

The existing pointer-based `LoadScenarioDefinition(const UScenarioDefinition*)` remains available during migration. A new Primary-Asset-based activation facade is required because its current synchronous `bool` return cannot represent asynchronous loading.

### Output

`FLivingWorldDefinitionLoadResult` contains:

- success, failure, or cancellation state;
- the request token and Scenario Primary Asset ID;
- a fully built candidate `FLivingWorldDefinitionRegistry` on success;
- deterministic structured diagnostics on every outcome.

It does not contain or mutate live simulation state.

### Loading sequence

1. **Preflight:** verify required Asset Manager types are configured and the requested Scenario ID has the expected `ScenarioDefinition` type.
2. **Load Scenario:** request the Scenario and its activation bundle asynchronously. Validate class and Primary Asset ID after load.
3. **Gather roots:** combine project-default Content Set IDs with the Scenario's soft `ContentSets`; retain their source category for diagnostics.
4. **Resolve Content Set graph:** load roots, then nested sets, traversing children in canonical Primary Asset ID order. Detect broken references and cycles.
5. **Collect activation members:** collect and deduplicate every typed soft definition reference by Primary Asset ID. A global Asset Manager inventory is never appended.
6. **Load definitions:** request unique Primary Assets through the configured bundle/load API. Validate that each resolved object has the expected class/type and that no request resolved to a redirector or wrong asset.
7. **Resolve Scenario dependencies:** load geography and the optional selected territory profile. Existing hard start references are already package dependencies during migration but still undergo active-set validation.
8. **Build registry:** populate `FLivingWorldDefinitionRegistryInput` with resolved objects and call the registry's single construction/validation path.
9. **Complete:** return the candidate registry plus diagnostics to the subsystem on the game thread.
10. **Stage Scenario state:** the subsystem uses the candidate registry, Scenario, geography, existing geography validation, and `FScenarioModel` to build a temporary `FLivingWorldSimulationState`.
11. **Commit atomically:** only if both registry construction and Scenario staging succeed does the subsystem replace its installed registry and `SimulationState`, set status `Ready`, and release temporary load handles.

The current `LoadScenarioDefinition` mutates geography before every later Scenario validation has completed (`Subsystem_Scenario.cpp:222-327`) and then mutates factions/units/claims in stages (`329-418`). The migration must stage these operations against a temporary aggregate so a failed activation cannot leave geography from one Scenario and factions from another. This is an integration correction, not a new simulation architecture.

### Asset Manager interactions

- Use `UAssetManager` only inside the loader and subsystem initialization adapter.
- Obtain Primary Asset data/paths from Asset Manager; do not enumerate filesystem directories at runtime.
- Use asynchronous Primary Asset/bundle load handles for packaged runtime activation.
- Retain handles until registry construction and Scenario staging finish. Installed registry `UPROPERTY` references then keep active assets alive.
- Cancellation releases handles and emits a cancelled result; it never clears the installed registry/state.
- Editor-only discovery/audit tooling may enumerate a type, but runtime activation may not call `GetPrimaryAssetIdList` and treat all results as active.

### Asset Manager configuration contract

The later configuration phase should add one `PrimaryAssetTypesToScan` entry per simulation Primary Asset type and use the narrowest existing content directory. It must not scan all of `/Game` as one undifferentiated root.

| Primary Asset type | Initial project scan root |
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
| `LivingWorldContentSetDefinition` | `/Game/DataAssets/ContentSets` (new) |

Future content plugins opt in by adding their own mount paths to these same type entries; plugin mounting does not create new semantic namespaces. Exact plugin mounts, Blueprint-class scan flags, and production/development cook rules require the MCP decisions in Sections 12 and 14. Do not use blanket `AlwaysCook` rules over the current mixed test/production root. Production cooking must follow approved Scenario/Content Set bundles or explicit per-pack rules and be verified from cook manifests.

`ULivingWorldGeographyVisualizationProfile` is intentionally absent from this table because it is not simulation vocabulary and remains an explicit actor dependency. The misplaced `SimulationRuleDefinition` under `Rules/EvaluationRules` falls outside the narrow simulation-rule root; its duplicate name still must be resolved rather than relying on directory omission as a permanent fix.

### Diagnostics

Every diagnostic includes a stable code suitable for automation assertions. Messages identify:

- the subject Primary Asset ID and soft path;
- the referring Content Set/Scenario and property/category;
- semantic type and ID when applicable;
- the cycle path or conflict pair when applicable.

Diagnostics are sorted by severity, code, Primary Asset ID/path, semantic ID, and referring asset before display/logging. The loader logs once at completion through a dedicated LivingWorldSim log category; validation helpers do not emit ad hoc `LogTemp` messages. Blueprint-facing diagnostics expose summary counts and formatted messages without mutable access.

### Failure handling

- Any error diagnostic makes the load result unsuccessful.
- Warnings do not block activation unless later promoted by an approved policy.
- No partial registry is exposed.
- No discovered-but-unlisted asset is used to repair missing activation membership.
- No automatic fallback to manual arrays occurs when a Scenario declares Content Sets and loading fails.
- During the compatibility window, legacy arrays are used only by an explicit legacy path for Scenarios/projects with no configured Content Set activation roots.
- A newer request cancels or supersedes the older token; late callbacks from the older request are ignored.

---

## 8. Identity Model

### Primary Asset identity

Primary Asset ID is the load/discovery/cooking identity. Current direct native Data Asset instances use native class-derived type plus asset name. The installed UE5.8 source documents that `UPrimaryDataAsset` chooses the first native class or highest-level Blueprint class for type derivation (`Engine/Classes/Engine/DataAsset.h:41-44`; `Engine/Private/DataAsset.cpp:73-121`). The architectural contract is therefore the stable type table below for every supported authoring form, not whatever type an uninspected Blueprint hierarchy happens to derive.

| Class | Required Primary Asset type |
|---|---|
| `UResourceDefinition` | `ResourceDefinition` |
| `UNeedDefinition` | `NeedDefinition` |
| `UGoalDefinition` | `GoalDefinition` |
| `UActionDefinition` | `ActionDefinition` |
| `UUnitDefinition` | `UnitDefinition` |
| `UStatDefinition` | `StatDefinition` |
| `USimulationRuleDefinition` | `SimulationRuleDefinition` |
| `UEvaluationRuleDefinition` | `EvaluationRuleDefinition` |
| `UTerritoryControlRulesDefinition` | `TerritoryControlRulesDefinition` |
| `UScenarioDefinition` | `ScenarioDefinition` |
| `UWorldGeographyDefinition` | `WorldGeographyDefinition` |
| `ULivingWorldContentSetDefinition` | `LivingWorldContentSetDefinition` |
| Future Planning Fact class | Its approved native class name |

No class may override `GetPrimaryAssetId()` to return its semantic ID. If UE5.8 MCP confirms supported Blueprint subclasses would derive a type outside this table, the corresponding native definition class should override only enough behavior to return the fixed table type plus the asset/package short name. Asset rename therefore changes Primary Asset ID and requires Asset Manager redirect/migration handling; changing a semantic ID changes simulation identity and requires separate compatibility handling.

Because the Primary Asset name component is not path-qualified, asset names must be unique within a Primary Asset type across all scanned project and plugin roots. The two source-visible `DA_Rule_FactionFoodUpkeep` assets both serialize as `SimulationRuleDefinition`; they are a concrete collision to resolve before broad scanning.

### Semantic definition identity

Semantic IDs are typed simulation lookup keys:

| Definition | Semantic field | Current use |
|---|---|---|
| Resource | `ResourceId` | runtime resource state and resource lookup |
| Need | `NeedId` | faction need state and evaluation |
| Goal | `GoalId` | faction goal state and action influences |
| Action | `ActionId` | plans, active actions, site availability, planner tie-break |
| Unit | `UnitTypeId` | runtime groups, conversions, Scenario starts |
| Stat | `StatId` | unit values, requirements, derived rules |
| Simulation rule | `RuleId` | typed rule identity |
| Evaluation rule | `RuleId` | typed rule identity |
| Territory rules | new `TerritoryRulesId` | typed profile lookup/Scenario selection validation |
| Scenario | new `ScenarioId` | Scenario semantic provenance and future save/reference contract |
| Geography | existing `Geography.WorldId` | authored world identity copied into runtime world state |

Uniqueness is per concrete semantic type. For example, a Resource and an Action may both use the text `Food` without colliding, while two Resources with `ResourceId=Food` are fatal. Simulation and Evaluation rule IDs are separate typed namespaces because their schemas and execution paths are distinct.

Semantic ID is never inferred from display name, asset name, folder, or pointer. `NAME_None` is fatal for every active semantic definition.

### Content Set identity

A Content Set uses its Primary Asset ID for inclusion, loading, diagnostics, and deduplication. It does not need a second simulation semantic ID because Content Sets are activation packages and never appear in planner/runtime instance state.

### Gameplay Tags

Gameplay Tags remain classification/filtering data, not load identity:

- unit tags are consumed by requirements and derived stats;
- action required-unit tags are consumed by planner/executor;
- goal/action/rule tags and evaluation filter tags remain authored extension data, with several currently unconsumed fields documented by the Phase 1 audit;
- Content Set tags support editor classification only in the first implementation.

Tags do not replace semantic IDs, do not select Content Sets implicitly, and do not resolve asset paths.

### Runtime identities

Runtime `FactionId`, region/district/site IDs, generated group IDs, and active-action `FGuid` values remain in `FLivingWorldSimulationState`. They are instance identity, not Primary Asset identity. `FactionType` remains semantic classification, not a definition load key. No current save-game system exists, so future persistence must explicitly record which Primary Asset and semantic identities are serialized rather than relying on UObject pointers.

---

## 9. Validation Rules

All rules run on every runtime activation. Editor validation may call the same functions but is not the authority. â€œFatalâ€ means no registry/state commit.

### Identity validation

1. In `AssetManagerActivation` mode, the requested Scenario and every Content Set/definition have valid Primary Asset IDs. `ExplicitResolvedObjects` mode permits invalid Primary Asset IDs only for the legacy/transient seam and still requires all semantic identity.
2. Loaded object class matches the configured Primary Asset type and typed property.
3. Asset Manager resolves each Primary Asset ID to exactly one package/object.
4. Same Primary Asset included more than once deduplicates before other validation.
5. Same Primary Asset ID resolving to different paths/objects is fatal.
6. Every semantic field in Section 8 is non-`None`.
7. Semantic IDs are unique within each definition type.
8. Same type/semantic ID and same object is duplicate inclusion and accepted.
9. Same type/semantic ID and different object is a conflicting definition and fatal.
10. Scenario `ScenarioId`, territory `TerritoryRulesId`, and geography `WorldId` are non-`None` once those assets participate.

### Content Set validation

1. Root soft references are non-null and resolve to `ULivingWorldContentSetDefinition`.
2. Every nested reference resolves to a registered Content Set Primary Asset.
3. Circular inclusion is fatal and reports the full cycle.
4. Empty Content Sets are warnings unless deliberately marked/documented as composition-only.
5. Every typed member resolves to its exact expected definition class/type.
6. A definition included through multiple sets deduplicates safely and records all sources.
7. Scenario roots extend project-default roots; neither silently overrides the other.
8. Content Set array order has no activation precedence.
9. Content Sets may not reference Scenarios or geography as vocabulary members.

### Loading validation

1. Every required Primary Asset type is present in checked-in Asset Manager settings.
2. Every requested Primary Asset is found in a configured scan root in editor and packaged builds.
3. Redirects resolve to the intended final asset and are reported for migration cleanup.
4. Null, unloaded, wrong-class, or failed package loads are fatal.
5. A cancelled or superseded request never commits.
6. The loader retains required packages through construction/staging.
7. Development/test assets obey approved cook rules; production activation cannot reference an uncooked asset.

### Dependency-closure validation

1. A Need's `TrackedResource` and `BaselineResource` are active Resources.
2. Every Goal `RelevantNeeds` entry is an active Need.
3. Every Action `GoalInfluence.Goal` is active. Deprecated `LinkedGoal` is validated when it is the fallback source.
4. Every Action resource cost, reservation, and output references an active Resource.
5. Every Action unit conversion references active `FromUnit` and `ToUnit` definitions.
6. Every Action unit stat requirement references an active Stat.
7. Every Unit `FStatValue::Stat` references an active Stat; duplicate stat entries on one Unit are fatal.
8. Every derived Stat rule's `SourceStat` is active. Self-reference or a cycle in derived-stat dependencies is fatal.
9. Every Simulation Rule driver/affected resource is active.
10. Every Evaluation Rule output/metric resource is active.
11. A Scenario starting Resource and Unit are active in the combined registry.
12. A Scenario-selected territory profile is active in the combined registry.
13. A hard reference loading an otherwise inactive dependency does not satisfy closure; it must be activated by a Content Set.

### Registry validation

1. Every typed collection contains only non-null, correctly typed objects.
2. Every semantic map count equals its corresponding unique collection count.
3. Canonical sort keys are non-empty and stable.
4. The selected territory profile is null or is a member of `TerritoryRuleDefinitions`.
5. Active Content Set IDs are unique and canonically sorted.
6. No error diagnostic exists when `IsValid()` becomes true.
7. Registry construction is repeatable: the same logical input in any input order produces identical ordered Primary Asset/semantic ID sequences.

### Scenario validation

The existing `LoadScenarioDefinition` checks are retained and moved into the transactional path:

1. Scenario, geography, and required references are valid.
2. `ScenarioId` and geography `WorldId` are non-`None`.
3. Faction IDs are non-`None` and unique; faction types are non-`None`.
4. Empty faction display names remain warnings.
5. Starting Resource definitions are active and unique per faction.
6. Starting Unit definitions are active, have positive counts, and are unique per faction.
7. Starting site IDs exist in the selected geography.
8. Claimed sites have control in `(0, 100]` and are not claimed by multiple starts.
9. Full existing geography validation is reused: unique world/region/district/site identity, valid hierarchy, valid connection endpoints/costs/directions, and connectivity policy (`Subsystem_Geography.cpp`).
10. Scenario faction array order remains authored initial-state/daily-processing order.
11. Scenario conversion must succeed against a temporary state before commit.

### Rule validation

1. Rule IDs are non-`None` and unique in their typed namespace.
2. `ExecutionPriority` participates in ordering but is not identity.
3. Simulation rule timing/type is supported; required resources and numeric inputs are valid.
4. Evaluation rule aggregation mode is supported and required resources are valid.
5. Two Evaluation Rules writing the same output resource are fatal until an explicit combining policy exists; current last-writer-wins behavior is not a valid content-set conflict policy.
6. Simulation Rules at the same timing/priority that affect the same resource produce a conflict diagnostic. Before registry activation, assign distinct priorities where clamping/order can change results.
7. Unsupported authored tag-filter behavior is reported as a warning until its evaluator semantics exist; it is not silently represented as implemented.

### Existing value validation retained

Current meaningful checks remain part of the unified diagnostics: resource ID/ranges, Need resource/ratio/scale validity, Goal references/weights, Action influences/costs/reservations/outputs/duration/chance/conversions/requirements, positive Scenario counts, and territory threshold ranges. The current `ValidateDefinitions()` logs only partial non-blocking diagnostics (`LivingWorldSimSubsystem.cpp:162-426`); it becomes a compatibility facade over registry validation rather than a second ruleset.

---

## 10. Deterministic Ordering

### Canonical comparisons

- Never order by UObject address, `FName` comparison index, Asset Registry enumeration, `TSet`, or `TMap` iteration.
- Compare semantic IDs by their lexical string representation using one shared comparator.
- Compare Primary Asset IDs by Primary Asset type string, then name string.
- Sort diagnostics with the stable key described in Section 7.

### Collection order

| Collection | Canonical order |
|---|---|
| Content Set roots for traversal/diagnostics | source group (`ProjectDefault` before `Scenario`), then Primary Asset ID |
| Nested Content Set children | Primary Asset ID; authored array order has no precedence |
| Active Content Set IDs | Primary Asset ID |
| Resources, Needs, Goals, Actions, Units, Stats, Territory profiles | semantic ID, then Primary Asset ID as defensive tie-break |
| Simulation Rules | `ExecutionPriority` ascending, `RuleId`, then Primary Asset ID |
| Evaluation Rules | `ExecutionPriority` ascending, `RuleId`, then Primary Asset ID |
| Scenario faction starts | authored Scenario array order |
| Geography regions/districts/sites/connections | existing authored order during import unless geography validation later defines a different explicit contract |

Duplicate semantic IDs never reach tie-break conflict resolution; they fail construction. Primary Asset ID tie-break exists only for deterministic diagnostics and invalid-input reporting.

### Rule priority migration

Current Simulation and Evaluation Rules run in runner-array order (`LivingWorldSimSubsystem.cpp:742-959`; `PlanningRules.cpp:3-65`). Before the registry becomes authoritative:

1. Inspect the exact placed runner order through UE5.8 MCP.
2. Assign explicit priorities that reproduce that order.
3. Add parity tests for authoritative and forecast rule execution.
4. Only then switch adapters to registry-sorted rule arrays.

Priority ties are allowed only when the operations are proven independent/commutative. A semantic-ID tie-break makes execution reproducible but does not make an order-dependent rule set correct.

### Deduplication and conflicts

- Same Primary Asset through many Content Sets: keep once.
- Same object exposed through a redirect and canonical ID: normalize and keep once, with a redirect warning.
- Different assets with same typed semantic ID: fatal.
- Different assets with same Primary Asset ID: fatal before semantic resolution.
- No â€œlast set wins,â€ project-overrides-plugin, or Scenario-overrides-default behavior exists in the initial architecture.

---

## 11. Migration Plan

Each step is a separate implementation checkpoint requiring review, build, Blueprint compilation where applicable, focused automation, and source-control inspection.

### Stage 0 - Capture the authoritative legacy baseline

- Use UE5.8 MCP to record `BP_SimRunner` class defaults, placed-instance overrides, exact array order, nulls, duplicates, BeginPlay call order, and active Scenario.
- Export the exact active semantic/Primary Asset ID set and rule order.
- Confirm why `DA_Action_BasicGatherFood` is omitted.
- Resolve intent for the duplicate same-name simulation-rule package.
- Record Reference Viewer/cook dependencies and current packaged contents.

No migration proceeds from inferred binary hard references alone.

### Stage 1 - Add data-independent registry foundations

- Add diagnostics, registry input, registry, and transient unit tests.
- Build registries directly from transient fixture objects; do not add Asset Manager configuration yet.
- Keep current subsystem arrays authoritative and runtime behavior unchanged.
- Allow a shadow registry to be built from `SetSimulationDefinitions` input for validation/parity only.
- Preserve the existing `FPlanningData`, `FActionExecutionData`, and `FScenarioModel` interfaces.

### Stage 2 - Add Content Set and project-default schemas

- Add `ULivingWorldContentSetDefinition` and `ULivingWorldDefinitionDiscoverySettings`.
- Add Scenario Content Set and Scenario ID fields plus the selected territory-profile field; retain the existing hard geography/start references.
- Add territory semantic ID and explicit rule priorities.
- Compile C++ before asset work; then migrate/resave assets through Unreal Editor.
- Create Content Set assets that reproduce the recorded runner active set exactly.
- Do not change which path drives simulation yet.

### Stage 3 - Configure discovery and implement loader in shadow mode

- Add type-specific Asset Manager scan settings and cook rules.
- Implement asynchronous loader and graph/closure validation.
- Load the chosen Scenario/Content Sets and build a candidate registry, but continue running simulation from manual arrays.
- Compare candidate registry membership/order against the captured legacy set and fail tests on unexplained differences.
- Verify the visible-but-omitted action stays inactive and test/sample content does not leak into production activation.

> **Implementation status (2026-11-24):** implemented as Phase 3C. See `Phase3C_DiscoveryAndShadowLoader.md` for the as-built design, deviations, and verification. Cook rules intentionally remain `CookRule=Unknown` pending open question 7.

### Stage 4 - Transactional Scenario activation

- Add the Primary-Asset-based async Scenario activation facade and status/diagnostics.
- Stage geography, factions, units, claims, registry, and state before atomic commit.
- Reuse `FScenarioModel`; make existing geography import capable of targeting a temporary state.
- Keep pointer-based `LoadScenarioDefinition` and runner arrays as explicit legacy compatibility.
- Do not silently fall back to arrays when a configured Content Set activation fails.

> **Implementation status (2026-11-24):** implemented. See `Phase4_TransactionalScenarioActivation.md`. Until Stage 5, `ActivateScenario` requires the registered manual arrays to match the registry (approved option A).

### Stage 5 - Make registry authoritative

- Populate planner, executor, scenario, unit/stat/resource, and rule adapters from registry getters.
- Switch only after active membership, order, state fingerprints, plans, execution, and rule results match the approved baseline.
- For legacy Scenarios with no project-default or Scenario Content Set roots, retain an explicit deprecated manual mode.
- Keep transient tests using direct `FLivingWorldDefinitionRegistryInput`; they must not need Asset Manager identity.

> **Implementation status (2026-11-24):** implemented. See `Phase5_RegistryAuthoritative.md`. Standing rule: the simulation must never depend on registration order; canonical order is the baseline.

### Stage 6 - Remove designer manual registration

- Remove runner definition arrays and their BeginPlay registration wiring only after Blueprint compilation, map/PIE parity, cook manifests, and packaged activation pass.
- Remove private subsystem mirror arrays after every adapter reads the registry.
- Retire or narrow `SetSimulationDefinitions`; retain a non-Blueprint resolved-input construction seam for automation.
- Remove legacy fallback only after all production Scenarios reference valid Content Sets.
- Update architecture/current-state documentation in that implementation phase.

> **Implementation status (2026-11-25):** implemented except packaged verification (deferred until open question 7 is decided). See `Phase6_ManualRegistrationRemoved.md`. The Stage 3 shadow mode is retired.

### Expected later change surface

| Area | Expected changes |
|---|---|
| C++ | New files in `Data`, `Definitions`, and `Settings`; subsystem integration; Scenario/territory/rule fields; registry-backed adapters; tests |
| Configuration | `UAssetManagerSettings` Primary Asset types/scan roots/cook rules; LivingWorldSim project-default settings |
| Blueprint | `BP_SimRunner` activation flow and eventual removal of nine manual definition inputs plus singular territory input |
| Data Assets | Content Set creation; Scenario Content Set/territory references; IDs/priorities; duplicate rule resolution; controlled resaves |
| Maps | Placed runner instance after Blueprint property migration |
| Tests | Registry/loader/content-set tests plus existing fixture compatibility and 37-test regression suite |
| Packaging | Cook rules, plugin scan roots, asset bundle loading, commandlet and packaged smoke tests |

---

## 12. UE5.8 MCP Tasks

These tasks require Unreal Editor/MCP inspection or controlled asset editing in later approved phases:

1. Inspect `BP_SimRunner` class defaults and the placed external actor in `SimTest`; record exact arrays, order, nulls, duplicates, and BeginPlay flow.
2. Query Asset Registry derived classes to find Blueprint subclasses for all definition classes, especially the five currently `Blueprintable` types.
3. Record actual `FPrimaryAssetId` values for all 33 visible definition assets and confirm the same-name simulation-rule collision.
4. Inspect Asset Manager Project Settings and any editor/user overrides not represented in checked-in `.ini` files.
5. Use Reference Viewer and Size Map to capture current hard dependency/cooking closure.
6. Decide whether current `/Game/DataAssets` content is production Core content, test/sample content, or a mixture before assigning Content Sets and cook rules.
7. Create and populate Content Set assets from the verified active runner set; do not populate them from â€œall discovered assets.â€
8. Add/migrate `ScenarioId`, Scenario Content Sets, selected territory rules, territory ID, and rule priorities; retain hard geography/start references and resave through UE5.8.
9. Resolve/rename/remove the unintended duplicate `DA_Rule_FactionFoodUpkeep` package with redirect handling.
10. Move or label test/development content if required by the approved scan/cook policy.
11. Compile every Blueprint after C++ schema changes; include runner, map actors, and any definition Blueprint subclasses.
12. Validate Primary Asset bundles and loaded/unloaded states through Asset Audit.
13. Run map/PIE activation from a clean editor session with no assets preloaded.
14. Run cook/package/commandlet validation and confirm project and future plugin Content Sets discover and load correctly.
15. Resave maps/external actors only when their Blueprint/property migration phase is explicitly approved.

No task in this list is performed by this design phase.

---

## 13. Test Plan

### New pure/transient automation

Add focused files under `Source/LivingWorldSim/Private/Tests`:

- `LivingWorldDefinitionRegistryTests.cpp`
- `LivingWorldContentSetTests.cpp`
- `LivingWorldDefinitionLoaderTests.cpp` for loader orchestration with already resolved transient inputs where possible

Required registry tests:

1. Empty/invalid input fails with stable diagnostics.
2. Valid transient definitions build typed arrays/maps.
3. Same asset included twice deduplicates.
4. Same asset included through nested sets deduplicates.
5. Different assets with the same typed semantic ID fail.
6. Same text in different semantic type namespaces is accepted.
7. `NAME_None` fails for every definition type.
8. Shuffled input produces identical ordered sequences.
9. Typed find APIs return exact objects and missing IDs return null.
10. Missing/inactive dependency tests for every edge listed in Section 9.
11. Derived-stat cycle detection, including self-cycle.
12. Multiple Evaluation Rule writers fail.
13. Territory selected/not-available fails; null selection preserves fallback.
14. Transient `UPrimaryDataAsset` objects can use the resolved-input test seam without valid Asset Manager identity.

Required Content Set graph tests:

1. Project-default plus Scenario roots union correctly.
2. Nested sets resolve transitively.
3. Diamond inclusion deduplicates.
4. Direct and multi-node cycles report the full stable cycle.
5. Broken/wrong-type soft references fail.
6. Unlisted discovered assets remain inactive.
7. Root and nested array shuffling does not change registry order.

### Asset Manager/editor integration tests

1. Every configured Primary Asset type is discoverable at the expected root.
2. Exact saved Primary Asset IDs match the type table in Section 8.
3. Duplicate Primary Asset IDs are rejected, including the current duplicate-rule case before it is resolved.
4. Native Data Asset instances and approved Blueprint subclasses both load.
5. Asset bundle load brings nested Content Sets and definitions in from an unloaded editor state.
6. Test/development content obeys scan/cook rules.
7. Plugin-mounted Content Set discovery works once a plugin test fixture exists.
8. Cancellation and superseded request callbacks do not install stale registries.

### Scenario and compatibility tests

1. Candidate registry plus Scenario builds a complete temporary state and commits atomically.
2. Any late Scenario/geography/claim/unit failure preserves the prior registry/state fingerprint.
3. Project defaults are present when Scenario sets are empty.
4. Scenario sets extend, rather than replace, project defaults.
5. Scenario reference to inactive Resource/Unit/territory profile fails.
6. Legacy manual mode reproduces current membership and ordering during migration.
7. Shadow registry matches the exact `BP_SimRunner` baseline.
8. `DA_Action_BasicGatherFood` remains inactive unless explicitly placed in an active Content Set.
9. There is no fallback to manual arrays after a declared Content Set load fails.
10. Repeated activation replaces registry/state without retaining definitions or state from the prior Scenario.

### Existing regression suite

All current 37 tests remain required. Particular guards are:

- `LivingWorldSim.Planning.Horizon.IsDeterministic`
- `LivingWorldSim.Planning.Horizon.Characterization.UsesStableActionIdTieBreak`
- planner and executor facade/direct parity tests
- `LivingWorldSim.Orchestration.PreservesDailyOperationOrder`
- Scenario population/replacement tests
- state fingerprint and input-immutability coverage in the shared fixture

`FLivingWorldPlannerTestFixture` currently creates transient Primary Data Assets with `NewObject(..., RF_Transient)` and calls `SetSimulationDefinitions`. Migrate it to `FLivingWorldDefinitionRegistryInput` only after registry parity is established. Do not force transient planner/executor tests through Asset Manager loading.

### Blueprint and packaged verification

At each schema/migration checkpoint:

1. Build `LivingWorldSimEditor`.
2. Compile all project Blueprints with zero errors and inspect load failures.
3. Run focused new automation, then the full LivingWorldSim suite.
4. Load `SimTest` from a clean process and activate its Scenario.
5. Compare registry membership/order and state fingerprints to baseline.
6. Cook/package with the intended production rules.
7. Launch the packaged build and activate the Scenario with no editor-only registry state.
8. Inspect cook manifests to ensure active dependencies are present and inactive development content follows policy.

Headless automation in this checkout should continue using `-DDC-ForceMemoryCache`, as documented by the architectural refactor validation. No compile or test is required for this documentation-only phase.

---

## 14. Open Questions

These are repository-specific implementation inputs. They do not reopen the approved architecture.

1. **Current content ownership:** Which of the current runner-selected definitions belong in a project-default Core Content Set, and which belong only in a `SimTest`/Test Content Set? The current `/Game/DataAssets` layout mixes `FiveRegionTest`/`SmokeTest` naming with general definitions.
2. **Omitted action intent:** Is `DA_Action_BasicGatherFood` intentionally inactive, obsolete, or intended for a different Content Set? It must not be activated merely because it is discovered.
3. **Duplicate rule intent:** Which `DA_Rule_FactionFoodUpkeep` package is authoritative, and should the other be renamed, redirected, or removed? Both currently serialize as `SimulationRuleDefinition`.
4. **Exact legacy order:** What are the authoritative placed-runner orders for definitions, Simulation Rules, and Evaluation Rules? Binary hard-reference evidence cannot recover array slot order.
5. **Initial rule priorities:** Which explicit priority values reproduce the approved current execution order, and are any same-target rules intentionally cumulative?
6. **Territory selection:** Should `DA_TerritoryControlRules_Default` be selected by every current Scenario, or should null continue to mean the C++ default struct? The contract supports both but existing asset intent requires editor inspection.
7. **Scan/cook ownership:** What exact current directories are production, development-only, or sample content, and which future plugin mount names will opt into each Primary Asset type?
8. **Blueprint subclasses:** Do any unloaded/hidden Blueprint subclasses exist, and which types are intentionally permitted to use Blueprint behavior versus data-only instances?
9. **Activation UI:** Which Blueprint-facing completion/status presentation should replace the current synchronous BeginPlay chain once async loading is introduced? The subsystem contract requires async status/diagnostics, but the current graph must be inspected before choosing nodes/events.
10. **Scenario semantic persistence:** No save system exists yet. Confirm whether new `ScenarioId` is serialized in the first save format alongside, rather than instead of, Scenario Primary Asset ID.

Until these questions are answered and the staged implementation is separately approved, the runner arrays remain authoritative and no Asset Manager discovery or automatic activation should be enabled.
