# LivingWorldSim Architectural Refactor Changelog

**Completed:** July 27, 2026  
**Scope:** Refactor phases 1 through 8

## Summary

This refactor changed LivingWorldSim from a subsystem-centered implementation
into a layered architecture:

1. `ULivingWorldSimSubsystem` provides the Unreal and Blueprint-facing facade.
2. Plain C++ services own simulation algorithms and operation ordering.
3. `FLivingWorldSimulationState` owns authoritative mutable runtime state.
4. Data Assets remain read-only definitions and designer-authored
   configuration.

The refactor was intended to establish ownership boundaries and test seams
without redesigning current simulation behavior.

## Phase 1 - Baseline and Characterization

### Added

* Established a repeatable Unreal Editor C++ build command.
* Established headless automation testing through
  `UnrealEditor-Cmd.exe`.
* Added reusable transient test fixtures for definitions, factions, units,
  scenarios, planning, execution, and state fingerprints.
* Added characterization tests around current horizon-planner behavior.

### Purpose

The baseline made later structural changes measurable. Characterization tests
recorded both intended behavior and known limitations before moving ownership.

## Phase 2 - Focused Type Headers

### Changed

Split the original shared type surface into focused domain headers:

* `FactionTypes.h`
* `GeographyTypes.h`
* `PlanningTypes.h`
* `ResourceTypes.h`
* `TerritoryTypes.h`
* `UnitTypes.h`

`LivingWorldSimTypes.h` remains as a compatibility umbrella for existing
consumers. New code should include only the focused headers it directly uses.

### Naming

Domain files use concise names such as `ResourceTypes.h` rather than repeating
the `LivingWorld` module name.

## Phase 3 - Authoritative Simulation-State Aggregate

### Added

Added `FLivingWorldSimulationState` in `Types/SimulationState.h`.

The aggregate now owns:

* World state
* Regions
* Districts
* Sites
* Site connections
* Factions
* Unit groups
* Faction-type ID counters
* Region, district, site, and unit-group ID counters

### Changed

* Migrated scattered subsystem runtime collections and counters into the
  aggregate.
* Added read-only aggregate access through `GetSimulationState()`.
* Updated scenario loading and test initialization to replace aggregate state
  predictably.
* Removed direct ownership ambiguity between subsystem properties.

## Phase 4 - Horizon Planning

### Added

* `FHorizonPlanner`
* `FPlanningModel`
* Direct planner test inputs and outputs
* Direct-planner versus subsystem-facade parity coverage

### Changed

* Moved horizon search out of `ULivingWorldSimSubsystem`.
* Made planner dependencies explicit through input data and settings.
* Kept planning non-authoritative: planning works on snapshots and does not
  mutate live simulation state.
* Retained subsystem planning methods as Unreal-facing adapters.

### Characterized limitations

Tests explicitly record current horizon-planner limitations:

* Delayed enabling chains are not yet constructed.
* `BaseUtilityWeight` is not yet incorporated into horizon selection.
* Goal minimum activation score is not yet incorporated.
* `SuccessChance` is not yet incorporated.

These tests describe known behavior; they do not mark those behaviors as the
desired final planner design.

## Phase 5 - Action Execution and Shared Unit Rules

### Added

* `FActionEffects`
* `FActionExecutor`
* `FUnitModel`
* Direct authoritative execution fixtures
* Direct-executor versus subsystem-facade parity coverage

### Changed

* Moved affordability, costs, reservations, and outputs into
  `FActionEffects`.
* Replaced the old planning-resource implementation with the shared action
  effect policy.
* Moved authoritative plan execution and active-action progression into
  `FActionExecutor`.
* Moved unit lookup, stat evaluation, deterministic assignment, and derived
  stat rules into `FUnitModel`.
* Preserved authoritative `GroupN` unit-group ID allocation during
  conversions.
* Kept `ActionExecution.cpp` as a thin subsystem adapter.

### Added tests

Execution coverage includes:

* Instant actions
* Atomic rejection of unaffordable actions
* Prevention of resource double spending
* Multi-day action completion
* Unit conversion
* Authoritative unit-group ID format
* Direct-service versus facade parity

## Phase 6 - Daily Simulation Runner

### Added

Added `FDailySimulationRunner` and explicit
`FDailySimulationOperations`.

### Changed

The runner now owns daily operation ordering independently of the subsystem:

1. Regenerate site resources.
2. Synchronize derived resources.
3. Reset planning scores.
4. Apply start-of-day rules.
5. Refresh renewable capacity.
6. Evaluate world rules and planning inputs.
7. Generate a horizon plan.
8. Execute the plan.
9. Progress active actions.
10. Apply end-of-day rules.
11. Re-synchronize derived state at authoritative mutation boundaries.

The subsystem supplies adapters for each operation but no longer embeds the
schedule itself.

### Added tests

Added a direct orchestration-order test to prevent accidental tick
reordering.

## Phase 7 - Domain Services

### Added

* `FResourceModel`
* `FSimulationIdGenerator`
* `FGeographyModel`
* `FTerritoryModel`
* `FScenarioModel`
* Expanded authoritative operations in `FUnitModel`

### Changed

#### Resources and IDs

* Moved faction-resource lookup, creation, clamping, pressure access, and
  mutation into `FResourceModel`.
* Moved deterministic runtime ID generation into
  `FSimulationIdGenerator`.
* ID counters remain part of the authoritative state aggregate.

#### Geography

* Moved directed adjacency queries into `FGeographyModel`.
* Moved hop-distance calculation into `FGeographyModel`.
* Moved weighted shortest-path routing into `FGeographyModel`.
* Disabled and one-way connections retain their existing runtime meaning.

#### Territory and sites

* Moved region, district, site, and site-resource lookup into
  `FTerritoryModel`.
* Moved renewable site-resource regeneration and mutation into the model.
* Moved site usability and claimability rules into the model.
* Moved district and region control calculations into the model.

#### Units

* Expanded `FUnitModel` to own unit-tag counts, attack and defense aggregation,
  compatible-group lookup, and derived-stat evaluation.

#### Scenarios

* Moved authored faction-start conversion into `FScenarioModel`.
* Moved authoritative starting-site claim application into the model.
* Kept asset loading, validation logging, and Unreal integration in the
  subsystem adapter.

### Added tests

Added direct coverage for:

* Aggregate-backed ID counters
* Directed and weighted geography queries
* Territory-control calculation

## Phase 8 - Facade and Package Hardening

### Changed

* Made subsystem state, definitions, planner settings, and logging settings
  private.
* Removed direct Blueprint mutability of internal subsystem properties.
* Retained explicit Blueprint-callable facade methods for supported
  operations.
* Made `RefreshDailyCapacityResources` an internal operation rather than a
  public Blueprint entry point.
* Split subsystem action-effect wrappers into
  `ActionEffectsFacade.cpp`, leaving `ActionEffects.cpp` subsystem-independent.
* Audited plain planners, models, runners, executors, and effect policies for
  subsystem and `UWorld` dependencies.
* Updated `AI_CONTEXT` with the implementation architecture, dependency
  direction, test boundaries, file ownership, and naming rules.

### Dependency rule

The required dependency direction is:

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

Plain simulation services must not include
`Subsystems/LivingWorldSimSubsystem.h`, retrieve the subsystem globally, or
depend on `UWorld`.

## Compatibility Impact

### Preserved

* Existing Blueprint-callable simulation, scenario, geography, planning, and
  diagnostic facade functions remain available unless specifically noted.
* Current scenario loading, planning, execution, resource, unit, geography,
  and territory behavior remains routed through the subsystem facade.
* `LivingWorldSimTypes.h` remains available as a compatibility include.

### Intentionally restricted

* Internal subsystem properties are no longer directly Blueprint-readable or
  Blueprint-writable.
* `RefreshDailyCapacityResources` is no longer a public Blueprint function.
* New C++ code should call focused services or explicit facade functions
  rather than reaching into subsystem state.

The final project-wide Blueprint compile found no existing assets that were
broken by these changes.

## Tests and Verification

Final verification results:

* Unreal Editor C++ target: passed.
* Project-wide Blueprint compilation: 0 errors, 0 warnings, and 0 assets
  failed to load.
* Automation suite, final pass 1: 37 of 37 passed.
* Automation suite, final pass 2: 37 of 37 passed.
* Core-service subsystem/world dependency audit: passed.
* Subsystem state-encapsulation audit: passed.
* Obsolete planning ownership audit: passed.

## Known Unchanged Diagnostics

The following were present before the later refactor phases and were not part
of this structural change:

* Unreal reports an error-level member-initialization diagnostic for
  `FActiveFactionAction::ActionInstanceId`.
* The local environment reports Zen and Derived Data Cache path warnings and
  falls back to memory caching.

Neither diagnostic caused an automation or Blueprint compilation failure
during final verification.

## Current Extension Rule

New simulation algorithms should be added to a focused plain C++ owner under
`Public/Simulation` and `Private/Simulation`. The subsystem should grow only
when Unreal lifecycle integration, reflection, Blueprint adaptation, asset
loading, or diagnostics genuinely require it.
