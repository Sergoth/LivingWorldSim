# LivingWorldSim Implementation Architecture

This document describes the concrete runtime boundaries in the current C++
codebase. It complements the conceptual pillars in
`02_CurrentArchitecture.md`.

For the phase-by-phase history of how these boundaries were established, see
`ArchitecturalRefactorChangelog.md`.

## Architectural Shape

The runtime is split into three layers:

1. Unreal-facing façade
2. Plain C++ simulation services
3. Data definitions and authoritative state

### Unreal-facing façade

`ULivingWorldSimSubsystem` is the public integration boundary.

It owns:

* `UWorldSubsystem` lifecycle integration
* Blueprint-callable entry points
* Definition and logging configuration
* The authoritative `FLivingWorldSimulationState` aggregate
* Adaptation between Unreal object references and explicit service inputs
* Diagnostic logging and test/demo entry points

Its state and configuration properties are private. External mutation must go
through explicit façade methods. Read-only runtime inspection is available
through `GetSimulationState()`.

### Plain C++ simulation services

These types are independent of `ULivingWorldSimSubsystem` and `UWorld`:

| Owner | Responsibility |
|---|---|
| `FHorizonPlanner` | Searches candidate action sequences without mutating authoritative state |
| `FPlanningModel` | Shared planning evaluation and forecast rules |
| `FActionEffects` | Resource affordability, costs, reservations, and outputs |
| `FActionExecutor` | Applies plans and progresses active actions against authoritative state |
| `FDailySimulationRunner` | Owns the order of operations in a daily simulation tick |
| `FUnitModel` | Unit definition lookup, derived stats, assignment, counts, and strength queries |
| `FResourceModel` | Faction resource lookup and mutation |
| `FSimulationIdGenerator` | Deterministic IDs stored in the authoritative aggregate |
| `FGeographyModel` | Directed adjacency, hop distance, and weighted shortest-path queries |
| `FTerritoryModel` | Site/resource lookup, regeneration, access, and territory-control rules |
| `FScenarioModel` | Converts authored scenario starts into faction state and starting claims |

The subsystem methods in the older implementation files remain useful as
stable API adapters, but extracted rules delegate to the owners above.

### Definitions and state

Data Assets describe reusable content and rules. They are configuration, not
runtime state.

`FLivingWorldSimulationState` is the authoritative mutable aggregate. It owns:

* World, region, district, site, and connection state
* Faction state
* Unit-group state
* Runtime ID counters

Planning receives snapshots of relevant state. Authoritative executors and
domain models receive explicit mutable state.

### Progressive Complexity in new systems

[Progressive Complexity](00_ProjectDoctrine.md#progressive-complexity) guides future authoring and runtime boundaries. Keep defaults, reusable presets and designer overrides in configuration. Resolve equivalent configurations through the same validation and simulation rules. Keep mutable results, such as an actor's accumulated experience, in authoritative state.

Expose the effective settings and their sources for designer inspection. Keep that diagnostic information separate from the evidence available to simulated actors. A planning forecast must remain a copy and must never grant real experience.

### Definition activation schema foundations (Phase 3B)

The data-independent foundation for the approved Primary Asset discovery
architecture now exists, but it is not integrated with runtime simulation:

* `FLivingWorldDefinitionDiagnostic` provides structured, deterministically
  ordered definition-validation results.
* `FLivingWorldDefinitionRegistryInput` accepts already-resolved definition
  objects. It performs no lookup or loading. Its fail-safe default is strict
  `AssetManagerActivation`; compatibility callers and transient tests must
  explicitly select `ExplicitResolvedObjects`.
* `FLivingWorldDefinitionRegistry` transactionally validates, deduplicates,
  canonically orders, retains, and exposes immutable typed definition views.
  Invalid semantic and Primary Asset identity groups have no winning member,
  so dependency closure and structured diagnostics do not depend on input
  order.
* Strict activation requires persisted, correctly typed Primary Asset identity
  for every active definition and requires Scenario and Geography roots.
  Explicit resolved-object construction permits vocabulary-only transient
  graphs and never treats synthesized transient IDs as load identity.
* Registry provenance records canonical definition paths, usable Primary Asset
  IDs, and sorted contributing Content Set IDs. Collection iteration and typed
  lookup expose const definition pointees.
* `ULivingWorldContentSetDefinition` is the typed soft-reference schema for a
  reusable vocabulary package. Its UHT-required `Definitions` metadata literal
  is guarded by reflection tests against
  `LivingWorldDefinitionBundles::Definitions`. Content Sets are traversed by
  the Stage 3 shadow loader only; they do not yet drive activation.
* `ULivingWorldDefinitionDiscoverySettings` declares project-default Content
  Set roots (read only by the Stage 3 shadow loader) and the shadow-mode
  switch. The settings property intentionally carries no ineffective Asset
  Bundle metadata.
* `UScenarioDefinition` now declares a stable `ScenarioId`, typed soft
  `ContentSets` activation roots in the shared `Definitions` bundle, and an
  optional hard `TerritoryControlRules` selection. Null territory selection
  preserves the existing native fallback.
* `UTerritoryControlRulesDefinition` now declares the required semantic
  `TerritoryRulesId`; registry lookup, conflicts, and canonical ordering use
  this value rather than asset or object name.
* Simulation and Evaluation Rule definitions now expose
  `ExecutionPriority`. Registry order is ascending priority, then lexical
  `RuleId`, then stable Primary Asset identity/path. Priority is ordering
  metadata and never replaces `RuleId` identity. Multiple Evaluation Rule
  writers remain invalid regardless of priority.
* Registry construction validates `ScenarioId` whenever a Scenario is
  supplied and validates a Scenario-selected territory profile against the
  active territory collection. It records but does not resolve or traverse
  Scenario Content Set soft references.

`ULivingWorldSimSubsystem::SetSimulationDefinitions` and its private arrays
remain the authoritative execution path. Phase 3B (editor migration) populated
Scenario and territory IDs, Content Sets, the selected territory profile, and
rule priorities; see `Architecture/Phase3B_EditorMigrationBaseline.md`.

### Discovery and shadow loading (Phase 3C / migration Stage 3)

Stage 3 adds Asset Manager discovery and an asynchronous loader that runs in
shadow mode beside the manual arrays. Simulation still reads only the arrays.
Details and verification are in
`Architecture/Phase3C_DiscoveryAndShadowLoader.md`.

| Owner | Responsibility |
|---|---|
| `Config/DefaultGame.ini` | One narrow `PrimaryAssetTypesToScan` entry per definition type; `CookRule=Unknown` until the production/test content split is decided |
| `FLivingWorldDefinitionDiscovery` (Private) | Metadata-only inventory and configuration audit. Never decides activation |
| `FLivingWorldContentSetGraph` (Private) | Pure ID-level resolution of project-default plus Scenario roots and nested sets: canonical traversal, cycle/broken/wrong-type diagnostics, member union and provenance |
| `FLivingWorldDefinitionLoader` (Private) | Async waves through the streamable manager with private handles; feeds resolved objects to `FLivingWorldDefinitionRegistry::Build` in strict `AssetManagerActivation` mode; cancel/supersede by token |
| `FLivingWorldDefinitionShadowComparison` (Private) | Parity between a candidate registry and the manual arrays |
| `ULivingWorldSimSubsystem` (`Subsystem_DefinitionShadow.cpp`) | Owns the shadow registry, status, and diagnostics; logs once per completed request on `LogLivingWorldDefinitions` |

`LoadScenarioDefinition` starts shadow activation automatically for discovered
Scenario assets when `ULivingWorldDefinitionDiscoverySettings::bEnableShadowDefinitionActivation`
is true (the default). Transient Scenarios are skipped. Shadow results never
change simulation state or the definitions the simulation uses, and a failed
shadow load keeps the previous shadow registry.

The loader does not call `GetPrimaryAssetIdList` to decide membership and does
not use `UAssetManager::LoadPrimaryAssets`, so it never changes Asset Manager
primary-asset load state.

Current runtime rule execution continues using the manually registered array
order. Registry priority order is compared against it in shadow mode only.

Registry validation is the future authoritative structured definition path.
The legacy `ULivingWorldSimSubsystem::ValidateDefinitions()` path remains
unchanged for runtime compatibility until shadow-mode parity is established.
A future loader must construct the registry and consume its diagnostics; it
must not introduce a second dependency validator. Validation consolidation is
deferred until that parity work is complete.

## Required Dependency Direction

The intended dependency direction is:

```text
Blueprint or game code
        |
        v
ULivingWorldSimSubsystem facade
        |
        v
Plain C++ runner, planner, executor, and domain models
        |
        v
Definition objects and state structs
```

Plain simulation services must not include
`Subsystems/LivingWorldSimSubsystem.h`, access `UWorld`, or retrieve the
subsystem globally.

Domain models may depend on definition `UObject` types as read-only data. They
must not own those objects or rely on Unreal world lifecycle behavior.

## Daily Tick Order

`FDailySimulationRunner` owns and tests this sequence:

1. Regenerate site resources.
2. Synchronize derived resources.
3. Move traits on by one day: ends, fading and growth.
4. Calculate base values with the scenario's formulas.
5. Record circumstances, then let trait rules count and give traits.
6. Let every faction observe.
7. Reset transient planning scores for each faction.
8. Apply start-of-day rules.
9. Refresh renewable non-derived capacity.
10. Evaluate world rules, needs, goals, and actions.
11. Generate a horizon plan.
12. Execute the plan.
13. Progress active multi-day actions.
14. Apply end-of-day rules.
15. Synchronize derived resources after each authoritative mutation boundary.

Changing this order is a behavioral change and requires an explicit test
update.

## Test Boundaries

Automation tests live in `Private/Tests`.

The suite covers:

* Aggregate defaults, copies, and scenario replacement
* Horizon-planner determinism, resource reservation, unit assignment, and
  characterized known limitations
* Direct planner versus subsystem-façade parity
* Authoritative action execution, atomic rejection, multi-day completion,
  conversion, and ID allocation
* Daily tick operation order
* Direct geography, territory, and ID domain behavior

Prefer direct service tests for algorithm work. Add façade-parity tests where
an Unreal adapter is capable of changing inputs or outputs.

## Refactor Status

The architectural refactor phases are complete:

1. Baseline build and behavior characterization
2. Shared type separation
3. Authoritative simulation-state aggregate
4. Horizon planner and planning model extraction
5. Action effects, executor, and shared unit-rule extraction
6. Daily runner extraction
7. Geography, territory, unit, resource, ID, and scenario domain boundaries
8. Private subsystem state, dependency audit, package map, and documentation

The large subsystem implementation files now contain API adaptation,
asset-loading validation, diagnostics, and compatibility wrappers. New
algorithmic behavior should be added to a focused plain C++ owner rather than
growing those files.

## Naming

Simulation types use concise domain names such as `ResourceModel.h`,
`ActionExecutor.h`, and `GeographyModel.h`. Do not prefix new types or files
with `LivingWorld` unless the name would otherwise collide at module scope.
