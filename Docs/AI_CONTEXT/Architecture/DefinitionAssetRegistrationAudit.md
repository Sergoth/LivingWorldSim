# LivingWorldSim Definition and Registration Audit

**Phase:** 1 - Definition and Registration Audit  
**Audit snapshot:** 2026-08-01  
**Scope:** Read-only architecture audit. No source, configuration, Blueprint, map, Data Asset, test, or other Unreal asset was changed.

This report is stored under `Docs/AI_CONTEXT/Architecture` because `Docs/AI_CONTEXT` is the repository's established architecture and AI-context location (`Docs/AI_CONTEXT/README_FOR_AI.md`). The requested top-level `AI_CONTEXT/Architecture` directory does not exist in this project.

## Audit basis and limitations

The audit inspected:

- all files under `Source/LivingWorldSim/Public/Data`, `Public/Simulation`, `Public/Types`, `Public/Subsystems`, and `Public/Visualization`;
- all implementations under `Source/LivingWorldSim/Private/Data`, `Private/Simulation`, `Private/Subsystems`, and `Private/Visualization`;
- every automation test and the shared transient fixture under `Source/LivingWorldSim/Private/Tests`;
- every project `.ini`, `LivingWorldSim.uproject`, module rules, and relevant architecture documents;
- filenames and source-accessible serialized metadata from `Content/DataAssets`, `Content/Blueprints/BP_SimRunner.uasset`, `Content/Maps/SimTest.umap`, and relevant World Partition external-actor packages.

Binary `.uasset` metadata can establish native class paths, hard-reference package paths, serialized property/function names, and the presence of Primary Asset registry tags. It cannot safely establish Blueprint graph control flow, array ordering, every inherited default, or all editor-visible validation results. Those gaps are marked exactly as:

> Requires UE5.8 MCP inspection

The workspace has no discoverable `.git` metadata at `U:/UE5Projects/LivingWorldSim_5_8`; `git status` and `git diff` report that it is not a Git repository. Therefore pre-existing uncommitted changes cannot be identified from source control in this checkout. A read-only SHA-256 baseline of `Source`, `Config`, `Content`, and `Scripts` was captured before this document was created for end-of-task verification.

## 1. Executive Summary

### Current definition-authoring model

LivingWorldSim currently has **12 designer-facing asset classes**. All 12 already inherit `UPrimaryDataAsset`; there are no remaining LivingWorldSim classes deriving from plain `UDataAsset` in the audited source. The source includes no `GetPrimaryAssetId()` override, `FPrimaryAssetId` use, Asset Manager loader, Asset Registry discovery, soft-object loading, or asset bundle declarations. In other words, the classes are primary **by inheritance and serialized metadata**, but they are not part of a functional Primary Asset discovery system.

Eleven classes describe simulation content or configuration:

- `UResourceDefinition`
- `UNeedDefinition`
- `UGoalDefinition`
- `UActionDefinition`
- `UUnitDefinition`
- `UStatDefinition`
- `USimulationRuleDefinition`
- `UEvaluationRuleDefinition`
- `UTerritoryControlRulesDefinition`
- `UWorldGeographyDefinition`
- `UScenarioDefinition`

`ULivingWorldGeographyVisualizationProfile` is designer-authored visualization configuration, not a simulation definition.

The project contains 33 visible direct native Data Asset instances under `/Game/DataAssets`. The class declarations are non-abstract and `BlueprintType`; `UResourceDefinition`, `UNeedDefinition`, `UGoalDefinition`, `UActionDefinition`, and `USimulationRuleDefinition` are also `Blueprintable`. The remaining seven classes are not declared `Blueprintable`.

Definitions contain read-only authored configuration. Authoritative mutation remains in `FLivingWorldSimulationState` (`Public/Types/SimulationState.h:15-53`) and its nested runtime structs. The audit found no definition field intentionally used as mutable runtime state.

### Current manual registration model

Runtime participation is controlled by hard references assembled in Blueprint and copied into private arrays on `ULivingWorldSimSubsystem`:

1. `BP_SimRunner` defines arrays named `ResourceDefinitions`, `NeedDefinitions`, `GoalDefinitions`, `ActionDefinitions`, `UnitDefinitions`, `StatDefinitions`, `SimulationRuleDefinitions`, and `EvaluationRuleDefinitions`, plus singular `TerritoryControlRulesDefinition` and `ScenarioDefinition` properties. These symbols and the calls `SetSimulationDefinitions`, `ValidateDefinitions`, and `LoadScenarioDefinition` are present in `Content/Blueprints/BP_SimRunner.uasset`.
2. The placed runner instance is serialized in `Content/__ExternalActors__/Maps/SimTest/2/4A/26IE4UK1A9W3K323WBZX5J.uasset`. Its hard references identify the manually selected resources, needs, goals, actions, units, stats, rules, and territory rules.
3. Blueprint calls `ULivingWorldSimSubsystem::SetSimulationDefinitions(...)` (`Public/Subsystems/LivingWorldSimSubsystem.h:110-122`). The implementation filters nulls, preserves the supplied arrays and their order, and copies them into private subsystem properties (`Private/Subsystems/LivingWorldSimSubsystem.cpp:12-116`).
4. `LoadScenarioDefinition` then uses those subsystem collections to build each faction's runtime resources, needs, goals, and actions (`Private/Subsystems/Subsystem_Scenario.cpp:308-329`; `Private/Simulation/ScenarioModel.cpp:22-123`).

The binary metadata contains a `ReceiveBeginPlay` graph name and the function references above, but exact Blueprint node wiring and execution order **Requires UE5.8 MCP inspection**.

### Main scalability and correctness problems

- **Silent exclusion:** an asset that is omitted from the Blueprint arrays does not participate. `DA_Action_BasicGatherFood.uasset` exists beside the registered actions but is not among the runner instance's exact package references. `DA_Geography_SmokeTest.uasset` is likewise not activated by the current scenario.
- **No discovery despite primary inheritance:** there are no `PrimaryAssetTypesToScan` entries and no code requesting primary assets.
- **Inconsistent duplicate validation:** `ValidateDefinitions()` checks duplicate resource, goal, and action semantic IDs, but does not fail registration. It declares `NeedIds` without using it and does not check duplicate need, unit, stat, simulation-rule, or evaluation-rule IDs (`Private/Subsystems/LivingWorldSimSubsystem.cpp:166-170`, `176-423`).
- **Concrete Primary Asset collision risk:** both `Content/DataAssets/Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep.uasset` and `Content/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep.uasset` serialize `/Script/LivingWorldSim.SimulationRuleDefinition`. With the inherited class-and-asset-name identity, scanning both roots is expected to produce the same type/name pair. Confirmation in Asset Manager tools **Requires UE5.8 MCP inspection**.
- **Ordering is implicit:** registration order is copied into runtime state. First-match lookups resolve duplicate semantic IDs according to that order. Rule arrays are executed sequentially; multiple evaluation rules writing the same output resource are last-writer-wins. Horizon action candidates are explicitly sorted by score and then `ActionId`, but other collection order is not canonicalized (`Private/Simulation/HorizonPlanner.cpp`; stable tie-break test at `Private/Tests/LivingWorldHorizonPlannerTests.cpp:512-559`).
- **Cooking currently depends on hard references:** `SimTest` is the game/default editor map (`Config/DefaultEngine.ini:2-5`), and the placed runner plus scenario and visualizer actors hard-reference the current content. Removing those arrays without scan/cook rules would remove the only direct cook roots for several definitions.
- **Scenario/content-set split is unresolved:** `UScenarioDefinition` owns geography and faction starts, but it does not own or select the resource/need/goal/action/stat/rule collections used to initialize those factions.

### Is Primary Data Asset conversion justified?

There is no conversion left to perform in the current source: all 12 audited classes already use `UPrimaryDataAsset`. The architectural question is now whether each class should **remain** a primary type and become discoverable.

Provisional evidence supports primary status for independently meaningful, reusable definitions: resources, needs, goals, actions, units, stats, simulation rules, evaluation rules, and world geographies. `UScenarioDefinition` is better treated as a **primary content-set/activation root** than as just another globally discovered definition.

Primary status is not justified by current evidence for `ULivingWorldGeographyVisualizationProfile`. `UTerritoryControlRulesDefinition` is also weak as an independently discovered primary definition: it has no semantic ID, is selected as a single subsystem policy, and falls back to an inline default struct. It is more naturally a secondary profile referenced by an activation asset, or a Developer Settings default if it is project-global.

### Major unresolved decisions

Before Phase 2, the project must decide:

- whether individual definitions, content sets, or both are discovery units;
- whether discovery means global activation or only availability for scenario/content-set selection;
- which project/plugin roots are production, test, or development-only;
- whether custom semantic IDs or `FPrimaryAssetId` are the stable cross-pack identity;
- how deterministic definition and rule ordering is established;
- whether Blueprint subclasses are supported for every definition category;
- how transient test definitions behave when primary identity becomes operational;
- which hard references can be removed without breaking cooking.

## 2. Current Architecture Diagram

```text
Designer creates direct Data Asset instances in /Game/DataAssets
        |
        | hard UObject references selected manually
        v
/Game/Blueprints/BP_SimRunner
  class/default: ScenarioDefinition
  placed SimTest instance:
    ResourceDefinitions[]
    NeedDefinitions[]
    GoalDefinitions[]
    ActionDefinitions[]
    UnitDefinitions[]
    StatDefinitions[]
    SimulationRuleDefinitions[]
    TerritoryControlRulesDefinition
    EvaluationRuleDefinitions[]
        |
        | Blueprint function calls (exact graph order requires UE5.8 MCP)
        v
ULivingWorldSimSubsystem facade
  SetSimulationDefinitions(...)
        -> private hard-reference arrays (authoritative runtime definition set)
  ValidateDefinitions()
        -> logging only; incomplete and non-blocking
  LoadScenarioDefinition(ScenarioDefinition)
        -> LoadGeographyDefinition(Scenario.AuthoredGeography)
        -> FScenarioModel::BuildFactions(..., subsystem definition arrays)
        -> FLivingWorldSimulationState (authoritative mutable runtime state)
        |
        | explicit resolved definition arrays/views and state references
        v
Plain C++ services
  FDailySimulationRunner
  FHorizonPlanner / FPlanningModel
  FActionEffects / FActionExecutor
  FResourceModel / FUnitModel / FTerritoryModel
  FGeographyModel / FScenarioModel / FSimulationIdGenerator

Separate visualization path:
/Game/DataAssets/Visualization/DA_GeographyVisualizationProfile_FiveRegionTest
        -> placed ALivingWorldGeographyVisualizerActor.VisualizationProfile
        -> reads snapshot copies from ULivingWorldSimSubsystem
```

No plain simulation service performs asset discovery. `FPlanningData` and `FActionExecutionData` receive resolved object pointers explicitly (`Public/Simulation/PlanningModel.h:17-35`; `Public/Simulation/ActionExecutor.h:12-25`). `FScenarioModel` likewise receives explicit definition views (`Public/Simulation/ScenarioModel.h:16-24`). This is the correct dependency direction to preserve.

## 3. Asset-Class Inventory

### Summary table

| Class | File | Current base | Created by designers | Current registration | Runtime consumer | Existing ID | Proposed classification | Confidence |
|---|---|---|---|---|---|---|---|---|
| `UResourceDefinition` | `Public/Data/ResourceDefinition.h:15-54` | `UPrimaryDataAsset` | Yes; 5 direct assets | Runner `ResourceDefinitions[]` -> subsystem array | `FScenarioModel`, `FPlanningModel`, `FActionEffects`, `FResourceModel`, rules, subsystem refresh | `ResourceId`; inherited primary ID | A - Primary definition candidate | High |
| `UNeedDefinition` | `Public/Data/NeedDefinition.h:9-47` | `UPrimaryDataAsset` | Yes; 2 direct assets | Runner `NeedDefinitions[]` -> subsystem array | `FScenarioModel`, `FPlanningModel::EvaluateNeeds` | `NeedId`; inherited primary ID | A - Primary definition candidate | High |
| `UGoalDefinition` | `Public/Data/GoalDefinition.h:10-40` | `UPrimaryDataAsset` | Yes; 2 direct assets | Runner `GoalDefinitions[]` -> subsystem array | `FScenarioModel`, `FPlanningModel::EvaluateGoals` | `GoalId`; inherited primary ID | A - Primary definition candidate | High |
| `UActionDefinition` | `Public/Data/ActionDefinition.h:81-140` | `UPrimaryDataAsset` | Yes; 5 direct assets | Runner `ActionDefinitions[]` -> subsystem array | planner, action effects/executor, unit assignment, scenario state creation | `ActionId`; inherited primary ID | A - Primary definition candidate | High |
| `UUnitDefinition` | `Public/Data/UnitDefinition.h:9-30` | `UPrimaryDataAsset` | Yes; 4 direct assets | Runner `UnitDefinitions[]` -> subsystem array; scenario start references | `FUnitModel`, planner, executor, scenario loader | `UnitTypeId`; inherited primary ID | A - Primary definition candidate | High |
| `UStatDefinition` | `Public/Data/StatDefinition.h:35-47` | `UPrimaryDataAsset` | Yes; 7 direct assets | Runner `StatDefinitions[]` -> subsystem array | `FUnitModel`, planner and executor derived-stat synchronization | `StatId`; inherited primary ID | A - Primary definition candidate | High |
| `USimulationRuleDefinition` | `Public/Data/SimulationRuleDefinition.h:24-64` | `UPrimaryDataAsset` | Yes; 2 visible direct assets | Runner `SimulationRuleDefinitions[]` -> subsystem array | subsystem daily rule application; `FPlanningModel` forecast rules | `RuleId`; inherited primary ID | A - Primary definition candidate, subject to activation policy | Medium-high |
| `UEvaluationRuleDefinition` | `Public/Data/EvaluationRuleDefinition.h:19-58` | `UPrimaryDataAsset` | Yes; 1 direct asset | Runner `EvaluationRuleDefinitions[]` -> subsystem array | subsystem world/faction evaluation pass | `RuleId`; inherited primary ID | A - Primary definition candidate, subject to activation policy | Medium-high |
| `UTerritoryControlRulesDefinition` | `Public/Data/TerritoryControlRulesDefinition.h:25-37` | `UPrimaryDataAsset` | Yes; 1 direct asset | Runner singular property -> subsystem pointer | subsystem adapter passes `DistrictRules`/`RegionRules` to `FTerritoryModel` | No semantic ID; inherited primary ID | C - Secondary profile, or H if global default | Medium |
| `UWorldGeographyDefinition` | `Public/Data/WorldGeographyDefinition.h:163-172` | `UPrimaryDataAsset` | Yes; 2 direct assets | Explicit scenario reference or `LoadGeographyDefinition` argument | subsystem importer; runtime graph services consume converted state | nested `Geography.WorldId`; inherited primary ID | A - Primary definition candidate | High |
| `UScenarioDefinition` | `Public/Data/ScenarioDefinition.h:158-181` | `UPrimaryDataAsset` | Yes; 1 direct asset | Runner `ScenarioDefinition` property -> explicit load call | subsystem validation/import and `FScenarioModel` | No scenario semantic ID; inherited primary ID | B - Primary content-set/manifest candidate | High |
| `ULivingWorldGeographyVisualizationProfile` | `Public/Data/GeographyVisualizationProfile.h:30-72`; `Private/Data/GeographyVisualizationProfile.cpp` | `UPrimaryDataAsset` | Yes; 1 direct asset | Explicit `ALivingWorldGeographyVisualizerActor::VisualizationProfile` property | visualizer only | No semantic ID; inherited primary ID | C - Secondary referenced asset | High |

### Detailed class records

All classes are non-abstract; none uses `UCLASS(Abstract)`. None overrides `GetPrimaryAssetId()`. No class implements `IsDataValid()`, `PostLoad()`, `PreSave()`, or editor validation hooks. Existing validation is performed by facade loading/diagnostic functions after objects are already loaded.

The definitions are intentionally header-heavy. `UResourceDefinition`, `UNeedDefinition`, `UGoalDefinition`, `UActionDefinition`, `UUnitDefinition`, `UStatDefinition`, `USimulationRuleDefinition`, `UTerritoryControlRulesDefinition`, `UWorldGeographyDefinition`, and `UScenarioDefinition` have no class-specific `.cpp`; their runtime interpretation is implemented in the subsystem/services cited below. `UEvaluationRuleDefinition` has an include-only `Private/Data/EvaluationRuleDefinition.cpp`; `ULivingWorldGeographyVisualizationProfile` has constructor defaults in `Private/Data/GeographyVisualizationProfile.cpp:3-23`.

| Class | Reflection/authoring | Major authored fields and ownership | References from other definitions | Mutable runtime data? | Validation and tags |
|---|---|---|---|---|---|
| `UResourceDefinition` | `BlueprintType, Blueprintable`; direct Data Asset creation supported | `ResourceId`, display name, min/max, behavior enum, daily refresh, decay | Need tracked/baseline; action costs/reservations/outputs; simulation/evaluation rules; scenario starts; runtime `FResourceState` keeps a pointer | No; amounts live in `FResourceState`/`FSiteResourceState` | `ValidateDefinitions` checks empty/duplicate `ResourceId`; no tags |
| `UNeedDefinition` | `BlueprintType, Blueprintable` | `NeedId`, display, tracked/baseline resource pointers, coverage ratio, score scale, relevance | `UGoalDefinition::RelevantNeeds` | No; value lives in `FFactionNeedState` | Warns on empty ID, missing resources, non-positive ratio/scale. A `NeedIds` set is declared but never used, so duplicate IDs are not detected. No tags. |
| `UGoalDefinition` | `BlueprintType, Blueprintable` | `GoalId`, display, relevant needs, utility weight, activation threshold, goal tags | Action `LinkedGoal` and `GoalInfluences` | No; utility lives in `FFactionGoalState` | Checks empty/duplicate ID and empty need list. Does not verify relevant needs are registered. `GoalTags` are authored but no current consumer was found. |
| `UActionDefinition` | `BlueprintType, Blueprintable` | `ActionId`, display, goal influences, target mode, utility/minimum score, resource costs/reservations/outputs, unit tags/conversions/stat requirements, success/duration/action tags | Runtime states refer by `ActionId`; site state may list `AvailableActionIds` | No; active action data lives in `FActiveFactionAction` | Checks empty/duplicate ID, presence of a goal influence, and outputs. Does not validate referenced registration, duration, chance, costs, conversions, or stat requirements. Unit/action tags are consumed for requirements; `ActionTags` has no current consumer. |
| `UUnitDefinition` | `BlueprintType`, not `Blueprintable` | `UnitTypeId`, display, attack flag, unit tags, stat-value array | Scenario starts and action conversions; actions indirectly select units via tags/stats | No; groups/counts/locations live in `FWorldUnitGroupState` | No general definition validation. Scenario loading validates referenced start unit ID, count, uniqueness within a faction, and registration. Tags are consumed by planner/executor/unit model. |
| `UStatDefinition` | `BlueprintType`, not `Blueprintable` | `StatId`, display, inline `FDerivedStatRule[]` referencing source stats and unit tags | Units hold `FStatValue[]`; actions hold `FUnitStatRequirement[]` | No; derived totals are written to resource/runtime group state | No definition validation or duplicate check. Derived-rule tags are consumed. |
| `USimulationRuleDefinition` | `BlueprintType, Blueprintable` | `RuleId`, timing/type enums, driver/affected resources and numeric transform, tags | None owns it; it is a globally registered rule | No | No `ValidateDefinitions` coverage. Null resources/type/timing are skipped at execution. `RuleTags` have no current consumer. |
| `UEvaluationRuleDefinition` | `BlueprintType`, not `Blueprintable` | `RuleId`, output/metric resources, aggregation mode, entity/relationship tag filters, known-only flag, min/scalar | None owns it; it is a globally registered rule | No | Warns for empty ID and missing resources; no duplicate check. Current evaluator reads aggregation/resources/scalar only; all tag filters and `bOnlyKnownEntities` are currently unused (`LivingWorldSimSubsystem.cpp:738-874`). |
| `UTerritoryControlRulesDefinition` | `BlueprintType`, not `Blueprintable` | two inline `FTerritoryLayerControlRules` values | No definition references it | No | No validation. Fields have editor clamps. Subsystem uses a default-constructed struct when the asset pointer is null (`Private/Simulation/Territory.cpp:491-513`). |
| `UWorldGeographyDefinition` | `BlueprintType`, not `Blueprintable` | one `FWorldGeographyData`: world identity, nested regions/districts/sites, connection list | `UScenarioDefinition::AuthoredGeography` | No; importer converts it to world/region/district/site/connection runtime state | `LoadGeographyData` validates world/region/district/site IDs, hierarchy, connections, costs, duplicates/conflicts, and connectivity; `ValidateWorldGeography` validates imported state (`Private/Subsystems/Subsystem_Geography.cpp:36-486`, `654-1186`). No tags. |
| `UScenarioDefinition` | `BlueprintType`, not `Blueprintable` | hard geography reference plus inline faction starts, starting resource refs/amounts, unit refs/counts, site claims | Runner selects it; it references geography/resources/units | No; it is initial-state input | `LoadScenarioDefinition` validates faction IDs/types, start resources/units, loaded-unit membership, geography/site references, claims, then replaces faction/unit state (`Subsystem_Scenario.cpp:5-522`). No tags and no scenario semantic ID. |
| `ULivingWorldGeographyVisualizationProfile` | `BlueprintType`, not `Blueprintable` | colors, faction-color overrides, graph/drawing/label settings | Visualizer actor only | No; cached sites/connections live on the actor as transient state | No validation; no tags. C++ constructor contains example faction IDs/colors (`GeographyVisualizationProfile.cpp:3-23`). |

### Known Content Browser instances visible from repository content

All listed assets are project content under `/Game/DataAssets`; the repository has no project `Plugins` directory containing LivingWorldSim content. Source-accessible native class strings indicate direct native Data Asset instances, not Blueprint-generated classes. A definitive Asset Registry class/subclass inventory still **Requires UE5.8 MCP inspection**.

| Class | Known instances |
|---|---|
| `UResourceDefinition` | `Resources/DA_Resource_Food`, `DA_Resource_FoodUpkeep`, `DA_Resource_LaborCapacity`, `DA_Resource_LargestPerceivedThreatLevel`, `DA_Resource_MilitaryStrength` |
| `UNeedDefinition` | `Needs/DA_Need_FoodSecurity`, `DA_Need_Security` |
| `UGoalDefinition` | `Goals/DA_Goal_ImproveSecurity`, `DA_Goal_IncreaseFoodSupply` |
| `UActionDefinition` | `Actions/DA_Action_BasicDemoteWarrior`, `DA_Action_BasicGatherFood`, `DA_Action_BasicGatherFoodMission`, `DA_Action_BasicScavengeFood`, `DA_Action_BasicTrainWarrior` |
| `UUnitDefinition` | `Units/DA_Unit_Drake`, `DA_Unit_Scout`, `DA_Unit_Warrior`, `DA_Unit_Worker` |
| `UStatDefinition` | `Stats/DA_Stat_Attack`, `DA_Stat_Defense`, `DA_Stat_FoodConsumption`, `DA_Stat_FoodUpkeep`, `DA_Stat_LaborCapacity`, `DA_Stat_LaborOutput`, `DA_Stat_MilitaryStength` (filename spelling as stored) |
| `USimulationRuleDefinition` | `Rules/SimRules/DA_Rule_FactionFoodUpkeep`; also a same-named asset under `Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep` whose serialized native class is still `SimulationRuleDefinition` |
| `UEvaluationRuleDefinition` | `Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel` |
| `UTerritoryControlRulesDefinition` | `Rules/TerritoryRules/DA_TerritoryControlRules_Default` |
| `UWorldGeographyDefinition` | `Geography/DA_Geography_FiveRegionTest`, `DA_Geography_SmokeTest` |
| `UScenarioDefinition` | `Scenarios/DA_Scenario_FiveRegionTest` |
| `ULivingWorldGeographyVisualizationProfile` | `Visualization/DA_GeographyVisualizationProfile_FiveRegionTest` |

The `FiveRegionTest` and `SmokeTest` names show that test/demo content is stored in the same production `/Game/DataAssets` root that a broad scan would likely target. There is no current directory-level production/test policy.

`DA_Scenario_FiveRegionTest` hard-references `DA_Geography_FiveRegionTest`, `DA_Resource_Food`, and all four unit definitions. It does not own the global needs, goals, actions, stats, or rules. The class comment explicitly states that the same geography may be reused by many scenarios (`Public/Data/ScenarioDefinition.h:145-156`), but only one scenario is visible, so actual cross-scenario reuse **Requires UE5.8 MCP inspection**.

No designer-authored definition collection, catalog, registry, content-pack manifest, faction definition, faction-start asset, or planner-settings/profile asset class exists in `Source/LivingWorldSim`. The closest content-set concept is `UScenarioDefinition`, whose faction starts remain inline structs and whose content coverage is currently incomplete. Planner limits and logging configuration remain properties of the subsystem/runner rather than assets. No test-only definition *class* exists; tests instantiate the production classes transiently.

## 4. Manual Registration Inventory

| Property/function | File | Definition types | Populated by | Consumed by | Failure mode if omitted | Blueprint involvement |
|---|---|---|---|---|---|---|
| Runner `ResourceDefinitions[]` | `Content/Blueprints/BP_SimRunner.uasset`; placed values in `Content/__ExternalActors__/Maps/SimTest/2/4A/26IE4UK1A9W3K323WBZX5J.uasset` | Resources | Designer on placed runner instance | Passed to `SetSimulationDefinitions`; later scenario/resource/rule systems | Omitted resource is absent from faction state; references may fail or rules/actions silently find no state | Yes; exact order/default-vs-instance status Requires UE5.8 MCP inspection |
| Runner `NeedDefinitions[]` | same | Needs | Designer | Scenario state creation and need evaluation | Omitted need never appears or scores | Yes |
| Runner `GoalDefinitions[]` | same | Goals | Designer | Scenario state creation and goal evaluation | Omitted goal never appears; actions referencing it may have no matching runtime goal | Yes |
| Runner `ActionDefinitions[]` | same | Actions | Designer | Scenario state creation, planner, executor | Omitted action cannot be planned/executed. Existing `DA_Action_BasicGatherFood` appears omitted. | Yes |
| Runner `UnitDefinitions[]` | same | Units | Designer | Scenario validation, unit model, planner/executor | Scenario load fails for an authored starting unit not in the array; other unit lookups return null | Yes |
| Runner `StatDefinitions[]` | same | Stats | Designer | Unit stat lookup and derived-resource synchronization | Derived stats and requirements resolve as zero/null; no registration failure | Yes |
| Runner `SimulationRuleDefinitions[]` | same | Simulation rules | Designer | authoritative and forecast daily rule loops | Omitted rule never runs | Yes |
| Runner `TerritoryControlRulesDefinition` | same | Territory rule profile | Designer | subsystem territory adapters | Omission is not fatal; code uses default `FTerritoryLayerControlRules` values | Yes |
| Runner `EvaluationRuleDefinitions[]` | same | Evaluation rules | Designer | `EvaluateFactionEvaluationRules` | Omitted derived evaluation never writes its output resource | Yes |
| Runner `ScenarioDefinition` | `Content/Blueprints/BP_SimRunner.uasset` | Scenario | Blueprint class/default metadata references `DA_Scenario_FiveRegionTest` | `LoadScenarioDefinition` | No scenario import; test initialization functions may still create hardcoded state if invoked | Yes; exact call path Requires UE5.8 MCP inspection |
| `ULivingWorldSimSubsystem::SetSimulationDefinitions` | `Public/Subsystems/LivingWorldSimSubsystem.h:110-122`; `Private/Subsystems/LivingWorldSimSubsystem.cpp:12-116` | Resources, needs, goals, actions, units, stats, simulation rules, territory rules, evaluation rules | Blueprint runner or C++ tests | Private subsystem collections | Nulls are filtered; omissions are otherwise accepted. No validation is called and no duplicate is rejected. | `BlueprintCallable`; authoritative runtime registration entry point |
| Private subsystem definition properties | `Public/Subsystems/LivingWorldSimSubsystem.h:162-188` | same | `SetSimulationDefinitions`; also marked `EditAnywhere` in C++ | facade adapters and explicit plain-service inputs | Empty arrays yield empty faction definition state and no planner content | Reflected but private; runtime authoritative collection |
| `ULivingWorldSimSubsystem::ValidateDefinitions` | header line 142; implementation lines 162-426 | Partial coverage of resources/needs/goals/actions/evaluation rules | Explicit caller | Diagnostics only | Logs and continues; return type is `void` | `BlueprintCallable`; serialized function reference exists in runner |
| `UScenarioDefinition::FactionStarts[]` | `Public/Data/ScenarioDefinition.h:57-151`; `Content/DataAssets/Scenarios/DA_Scenario_FiveRegionTest.uasset` | Inline faction starts, resource starts, unit starts | Scenario designer | scenario facade and `FScenarioModel` | Invalid references/duplicates fail scenario load; omitted starts omit factions | Data Asset property editing |
| `UScenarioDefinition::AuthoredGeography` | `ScenarioDefinition.h:168-174` | Geography | Scenario designer | `LoadScenarioDefinition` -> `LoadGeographyDefinition` | Invalid/missing reference fails scenario load | Data Asset property editing |
| `LoadGeographyDefinition` / `LoadGeographyData` | `LivingWorldSimSubsystem.h:72-76`; `Subsystem_Geography.cpp:36-486` | Geography asset or portable struct | Blueprint/game code/scenario loader/tests | authoritative geography state | Returns false on invalid data | Both are `BlueprintCallable`; direct struct path supports non-asset sources |
| `ALivingWorldGeographyVisualizerActor::VisualizationProfile` | `Public/Visualization/LivingWorldGeographyVisualizerActor.h:35-36`; placed actor `Content/__ExternalActors__/Maps/SimTest/5/E3/027A4JJNZ7R5YE0YUQ8VU5.uasset` | Visualization profile | Level designer | visualizer only | Falls back to the class default object | Reflected actor property |
| `FLivingWorldPlannerTestFixture` arrays and `CommitDefinitions` | `Private/Tests/LivingWorldTestFixtures.h:152-164`; `.cpp:218-251` | transient resources/needs/goals/actions/units/stats; empty rule arrays | C++ tests | subsystem plus direct planner/executor input structs | Tests control exact content explicitly | No Blueprint; test-only authoritative fixture |
| `InitializeTestFactions` | `LivingWorldSimSubsystem.h:39-40`; `LivingWorldSimSubsystem.cpp:430-574` | Reads registered resources/needs/goals/actions; creates runtime state | Blueprint/game caller; faction names/types and starting `Food`/`MilitaryStrength` IDs are hardcoded in C++ | `SimulationState.Factions` | Missing definitions silently produce incomplete faction state; missing hardcoded resource IDs leave their amounts at zero | `BlueprintCallable`, testing/compatibility path; not a definition authority |
| `InitializeTestWorldState` | `LivingWorldSimSubsystem.h:42-43`; `Private/Simulation/Territory.cpp:6-216` | No definition objects; hardcoded runtime geography, faction IDs, resource IDs, and action IDs | Blueprint/game caller; C++ literals | Runtime geography/territory state | Assumes faction IDs `Orc1`, `Orc2`, `Human1` and generated site numbering; unresolved IDs yield unowned/mismatched state rather than registration failure | `BlueprintCallable`, testing/compatibility path; not asset registration |
| `InitializeTestUnitGroups` | `LivingWorldSimSubsystem.h:45-46`; `Private/Simulation/Units.cpp:731-789` | Uses hardcoded unit type IDs and runtime faction/site IDs | Blueprint/game caller; C++ literals | `CreateUnitGroup` and `SimulationState.UnitGroups` | A missing unit definition only logs a warning and the group is still added with unresolved/zero recalculated stats (`Units.cpp:406-433`); missing Smaug logs and omits that group | `BlueprintCallable`, testing/compatibility path; not asset registration |

### Current placed-runner membership visible in binary metadata

The placed `BP_SimRunner` external actor hard-references:

- all five resources;
- both needs;
- both goals;
- four actions: `BasicDemoteWarrior`, `BasicGatherFoodMission`, `BasicScavengeFood`, and `BasicTrainWarrior`;
- all four units;
- all seven stats;
- `Rules/SimRules/DA_Rule_FactionFoodUpkeep`;
- `DA_TerritoryControlRules_Default`;
- `DA_Eval_LargestPerceivedThreatLevel`.

The exact serialized array order and whether any null/duplicate slots exist **Requires UE5.8 MCP inspection**. The hard-reference list does not include `Actions/DA_Action_BasicGatherFood`, `Geography/DA_Geography_SmokeTest`, or the misplaced same-named simulation-rule asset under `Rules/EvaluationRules`.

### Duplicate and ordering behavior

- `SetSimulationDefinitions` resets each subsystem array and appends each non-null input in input order. It performs no duplicate detection (`LivingWorldSimSubsystem.cpp:28-99`).
- `ValidateDefinitions` is compatibility/diagnostics only; it is not the registration authority and cannot prevent bad content because it returns `void`.
- `FPlanningModel::FindActionDefinition`, `FActionExecutor::FindActionDefinition`, `FUnitModel::FindUnitDefinition`, and `FindStatDefinition` use linear first-match lookup. Duplicate semantic IDs therefore make array order authoritative.
- `FScenarioModel::BuildFactions` creates runtime resources, needs, goals, and actions in registration order (`ScenarioModel.cpp:29-93`). This order appears in state fingerprints/logs and is copied into planning snapshots.
- Horizon candidates are sorted by score and then lexicographic `ActionId`; this intentionally reduces action-array order sensitivity for candidate selection (`HorizonPlanner.cpp`, tested at `LivingWorldHorizonPlannerTests.cpp:512-559`).
- Simulation rules execute in array order (`LivingWorldSimSubsystem.cpp:883-959`; forecast path `Private/Simulation/PlanningRules.cpp:3-65`). If one rule changes a resource used by a later rule, order can change results.
- Evaluation rules execute in array order and assign `OutputResource->CurrentAmount` (`LivingWorldSimSubsystem.cpp:742-859`). Multiple rules targeting one output are last-writer-wins.
- Scenario faction-start order becomes `SimulationState.Factions` order and therefore daily processing order (`ScenarioModel.cpp:22-123`; `DailySimulationRunner.cpp:58-143`).

## 5. Definition Loading and Consumption Traces

All current asset references are hard `TObjectPtr`/raw UObject pointers. No load is asynchronous. There is no `LoadObject`, `StaticLoadObject`, soft-object `LoadSynchronous`, streamable handle, Asset Registry query, or Asset Manager request in LivingWorldSim source.

### Resources

```text
Create UResourceDefinition Data Asset
  -> designer includes it in BP_SimRunner.ResourceDefinitions[]
  -> map loads placed runner and all hard references synchronously
  -> SetSimulationDefinitions copies pointer into subsystem.ResourceDefinitions
  -> optional ValidateDefinitions checks ResourceId empty/duplicate
  -> LoadScenarioDefinition passes array to FScenarioModel::BuildFactions
  -> one FResourceState per registered resource is created for every faction
     (pointer + ResourceId + mutable amounts)
  -> scenario starting-resource overrides set CurrentAmount by ResourceId
  -> FPlanningModel/FActionEffects/FResourceModel/rule evaluation consume
     resolved definitions and runtime state
```

Evidence: `ResourceDefinition.h:15-54`; `LivingWorldSimSubsystem.cpp:12-43`, `176-205`; `ScenarioModel.cpp:29-39`, `95-118`; `PlanningEvaluation.cpp:34-89`; `ActionEffects.cpp`; `ResourceModel.cpp`.

Omission is usually silent at registration. Scenario loading fails only when a scenario start references a resource not found in the built faction resource array (`ScenarioModel.cpp:107-115`). Definitions referenced only by actions/rules can remain absent from runtime state and then fail to apply meaningfully.

### Needs

```text
Create UNeedDefinition referencing tracked and baseline resources
  -> manually add to runner NeedDefinitions[]
  -> subsystem.NeedDefinitions
  -> optional warning-only validation
  -> FScenarioModel creates FFactionNeedState keyed by NeedId
  -> FPlanningModel::EvaluateNeeds finds first matching definition by NeedId
  -> reads referenced ResourceIds and writes mutable need value/resource desired amount
```

Evidence: `NeedDefinition.h:9-47`; `ScenarioModel.cpp:41-49`; `PlanningEvaluation.cpp:4-113`. Duplicate `NeedId` is not currently detected despite the unused set declaration.

### Goals

```text
Create UGoalDefinition referencing RelevantNeeds[]
  -> manually add to runner GoalDefinitions[]
  -> subsystem.GoalDefinitions
  -> optional empty/duplicate-ID and empty-needs diagnostics
  -> FScenarioModel creates FFactionGoalState keyed by GoalId
  -> FPlanningModel::EvaluateGoals resolves goal definition and NeedIds
  -> writes UtilityScore
```

Evidence: `GoalDefinition.h:10-40`; `ScenarioModel.cpp:51-59`; `PlanningEvaluation.cpp:116-162`. `GoalTags` are not currently used during planning.

### Actions

```text
Create UActionDefinition referencing goals/resources/units/stats
  -> manually add to runner ActionDefinitions[]
  -> subsystem.ActionDefinitions
  -> optional partial diagnostics
  -> FScenarioModel creates FFactionActionState keyed by ActionId and copies goal IDs
  -> facade builds FPlanningData with resolved action definitions
  -> FHorizonPlanner/FPlanningModel score and forecast
  -> facade builds FActionExecutionData with resolved action/unit/stat definitions
  -> FActionExecutor applies costs, reservations, outputs, unit assignments/conversions
  -> active runtime actions retain ActionId and instance FGuid, not an asset ID
```

Evidence: `ActionDefinition.h:13-140`; `ScenarioModel.cpp:61-93`; `Planning.cpp:7-58`; `HorizonPlanner.cpp`; `ActionExecution.cpp:5-67`; `ActionExecutor.cpp`. `LinkedGoal` is deprecated but retained as a serialized fallback when `GoalInfluences` is empty (`ActionDefinition.h:93-99`; `ScenarioModel.cpp:69-90`).

The planner sorts eligible candidates by score and `ActionId`, but action lookup is first-match by `ActionId`. Automatic discovery must not introduce duplicate IDs or change the active action set unintentionally.

### Units and stats

```text
Create UStatDefinition assets (some with inline FDerivedStatRule[])
  -> create UUnitDefinition assets referencing stats through FStatValue[]
  -> manually add both arrays to runner
  -> subsystem.UnitDefinitions / StatDefinitions
  -> scenario references unit assets for starting rosters
  -> LoadScenarioDefinition verifies referenced UnitTypeId is registered
  -> creates FWorldUnitGroupState keyed by generated GroupId + UnitTypeId
  -> FUnitModel resolves unit/stat definitions by semantic FName
  -> planner/executor use tags, stat requirements, conversions, derived stats
```

Evidence: `StatDefinition.h:17-62`; `UnitDefinition.h:9-30`; `ScenarioDefinition.h:40-50`, `133-139`; `Subsystem_Scenario.cpp:143-216`, `341-391`; `UnitModel.cpp:3-106`, `109-557`.

Omitting a unit referenced by the scenario causes a hard scenario-load failure. Omitting a stat generally causes lookup to return null/zero; no registration-time error is emitted.

### Rules

#### Simulation rules

```text
Create USimulationRuleDefinition referencing driver/affected resources
  -> manually add to runner SimulationRuleDefinitions[]
  -> subsystem.SimulationRuleDefinitions
  -> authoritative daily runner calls ApplySimulationRulesForFaction at timing
  -> planner receives the same resolved array in FPlanningData for forecasts
```

Evidence: `SimulationRuleDefinition.h:24-64`; `LivingWorldSimSubsystem.cpp:593-600`, `878-959`; `Planning.cpp:7-29`; `PlanningRules.cpp:3-65`.

No duplicate/ID/reference validation is run. Invalid rules are skipped. Ordering can be behavioral.

#### Evaluation rules

```text
Create UEvaluationRuleDefinition referencing metric/output resources
  -> manually add to runner EvaluationRuleDefinitions[]
  -> subsystem.EvaluationRuleDefinitions
  -> daily runner calls facade EvaluateFactionEvaluationRules
  -> facade scans other factions' runtime resources and writes output resource
```

Evidence: `EvaluationRuleDefinition.h:19-58`; `LivingWorldSimSubsystem.cpp:606-610`, `738-874`. This evaluation algorithm remains in the facade in the current snapshot; the definition audit does not redesign it. Declared tag filters and `bOnlyKnownEntities` are not consumed by the current implementation.

#### Territory rules

```text
Create UTerritoryControlRulesDefinition
  -> assign singular runner property
  -> subsystem.TerritoryControlRules
  -> facade selects DistrictRules / RegionRules or default struct values
  -> passes value structs to FTerritoryModel
```

Evidence: `TerritoryControlRulesDefinition.h:7-37`; `LivingWorldSimSubsystem.cpp:20-25`; `Territory.cpp:491-513`; `TerritoryModel.h:45-56`. This is clean resolved-data consumption; `FTerritoryModel` has no asset lookup.

### Scenarios

```text
Create UScenarioDefinition
  -> set AuthoredGeography hard reference
  -> author inline FactionStarts with resource/unit hard references
  -> assign runner ScenarioDefinition
  -> map loads scenario and dependencies synchronously
  -> LoadScenarioDefinition performs multi-pass validation
  -> LoadGeographyDefinition imports geography first
  -> FScenarioModel::BuildFactions consumes the subsystem's separately registered
     resources/needs/goals/actions
  -> facade creates starting unit groups and applies site claims
  -> replaces SimulationState factions/unit groups and recalculates territory
```

Evidence: `ScenarioDefinition.h:22-181`; `Subsystem_Scenario.cpp:5-522`; `ScenarioModel.cpp:9-170`.

The scenario is not currently a complete definition manifest. It selects geography, faction starts, some starting resources, and units, while the runner separately selects the global content universe.

### Geography

```text
Create UWorldGeographyDefinition with nested value structs
  -> reference it from a scenario, or pass it directly to LoadGeographyDefinition
  -> LoadGeographyDefinition forwards Geography payload to LoadGeographyData
  -> importer validates and converts all authored nodes/edges
  -> authoritative geography state replaces prior state
  -> FGeographyModel and FTerritoryModel consume runtime structs only
```

Evidence: `WorldGeographyDefinition.h:14-172`; `Subsystem_Geography.cpp:36-486`, `654-1186`; `GeographyModel.h`; `TerritoryModel.h`. The portable `FWorldGeographyData` route intentionally permits PCG, tests, save reconstruction, or other non-asset sources (`WorldGeographyDefinition.h:124-151`). Primary Asset loading must remain optional at this plain-data boundary.

### Visualization profile

```text
Create ULivingWorldGeographyVisualizationProfile
  -> explicitly assign placed visualizer actor property
  -> actor reads it directly, or uses class default object when null
  -> actor obtains runtime snapshots from subsystem and draws debug visuals
```

Evidence: `LivingWorldGeographyVisualizerActor.h:20-69`; `.cpp:43-72`; the placed external actor package listed in the inventory. It is unrelated to simulation content discovery.

### Authoritative collections, duplication, and cooking

The private arrays on `ULivingWorldSimSubsystem` are the authoritative runtime definition collection (`LivingWorldSimSubsystem.h:162-188`). Copies/views of those arrays are supplied to planners and executors. Definitions are also represented by:

- runner-side Blueprint arrays before registration;
- fixture-side raw-pointer arrays in tests;
- runtime semantic IDs in faction/planning/action/unit state;
- a resource definition pointer plus `ResourceId` in `FResourceState`;
- hard references inside other assets such as goals, actions, units, rules, and scenarios.

The scenario does not duplicate the global arrays, but it does repeat explicit resource/unit references for initial state. Tests deliberately duplicate their fixture arrays into subsystem arrays and separately assemble direct-service input arrays for facade-parity testing (`LivingWorldTestFixtures.cpp:233-251`, `367-406`, `416-469`).

Current hard references are synchronous and form cook dependencies. The default `SimTest` map references the placed runner and visualizer; the runner references definitions and scenario; the scenario and definitions reference dependencies. If manual arrays are removed before Asset Manager scan/cook rules exist, the following categories are especially at risk of no longer being cooked: needs, goals, actions, stats not reached transitively from an activated root, simulation/evaluation rules, and territory rules. Packaged behavior **Requires UE5.8 MCP inspection** and a packaged/commandlet test.

## 6. Current Identity Model

| Identity mechanism | Declaration/assignment | Lookup/use | Uniqueness validation | Persistence/role |
|---|---|---|---|---|
| Inherited `FPrimaryAssetId` | All 12 classes inherit `UPrimaryDataAsset`; visible assets serialize `PrimaryAssetType`/`PrimaryAssetName` tags | No LivingWorldSim code uses it | No project validation; likely collision for the two same-name simulation-rule assets | Loading/discovery identity exists nominally but is not operational in LivingWorldSim |
| Primary Asset type by native class | Serialized metadata shows types such as `ResourceDefinition`, `ActionDefinition`, etc. | Would be used by Asset Manager if configured | No configuration or tests | Type classification only at present |
| Asset name | Package object name; used through inherited primary identity and `GetName()` logs | Scenario/geography logs; Asset Registry metadata | Unreal package uniqueness only; same object name can exist in different directories | Editor/loading identity; rename-sensitive |
| Asset path | Hard references serialize `/Game/...` package/object paths | UObject loader resolves references while loading map/assets | Package path unique in mounted content | Current loading/cooking identity; not used as simulation semantic identity |
| Custom definition `FName` | `ResourceId`, `NeedId`, `GoalId`, `ActionId`, `UnitTypeId`, `StatId`, and two unrelated `RuleId` fields | Linear lookups, runtime state, planner/executor plans, logs | Partial only: resource/goal/action; scenario checks some unit/resource use. No cross-pack authority. | Semantic definition identity; copied into runtime state and likely future save data, though no save system exists |
| `WorldId`, `RegionId`, `DistrictId`, `SiteId` | Authored in nested geography structs; validated during import | Graph, territory, scenario starts, runtime hierarchy | Strong import/runtime validation within one geography payload | Semantic geographic identity and runtime references |
| Scenario `FactionId` | Authored inline per faction start | Runtime faction identity, ownership, unit groups, visualization overrides | Unique within scenario load | Runtime instance identity seeded by authored scenario; not a definition ID |
| `FactionType` | Authored `FName` in faction start or used by ID generator | Classification and generated faction-ID prefix/counter | No definition registry or uniqueness rule | Semantic classification, not asset loading identity |
| Generated runtime `FName` IDs | `FSimulationIdGenerator` uses counters in `FLivingWorldSimulationState` | Region/district/site/unit-group/faction runtime identity | Deterministic within aggregate counter state | Runtime-only instance identity |
| `FGuid ActionInstanceId` | `FActiveFactionAction` constructor calls `FGuid::NewGuid()` (`FactionTypes.h:61-89`) | Identifies an active action instance | GUID generation | Runtime instance identity, distinct from `ActionId` definition identity |
| Data Asset pointer | Authored relationships and `FResourceState::Resource` | Pointer equality plus semantic-ID fallback in some models | None | Editor-safe relationship and loaded-object handle; not stable save identity |
| Gameplay Tags | Goal/action/unit/simulation/evaluation/stat-rule fields | Unit requirements and derived stats consume unit tags; several other tag fields are currently unused | Gameplay Tags config validates tag namespace (`Config/DefaultGameplayTags.ini`) | Semantic classification/filtering, not loading identity |
| Class type | Native UObject class and optional Blueprint subclass | Inherited primary type and editor asset picker | Type system | Schema/behavior family, not instance identity |
| Display text/name | `DisplayName`/`FactionName` fields | UI and logs | None | Presentation only |

### Identity overlaps and ambiguities

1. **Asset identity versus semantic identity:** inherited primary IDs currently use class plus asset name, while simulation code uses custom `FName` IDs. Renaming/moving an asset can affect loading identity without changing semantic ID; duplicating an asset can create a new path/name while retaining a duplicate semantic ID.
2. **Rule namespaces:** both simulation and evaluation definitions use `RuleId`, but uniqueness scope is undefined. The Asset Manager type would distinguish classes, while a future unified semantic registry might not.
3. **World/site/faction IDs:** these identify authored or runtime entities, not definition assets. They must not be conflated with `FPrimaryAssetId`.
4. **Resource pointer plus ID:** `FResourceState` stores both. `FResourceModel` primarily compares IDs, while some authored/unit stat logic first compares pointers and then falls back to IDs (`UnitModel.cpp:40-66`). Future loading/unloading must define pointer lifetime without changing semantic identity.
5. **Gameplay Tags:** tags express categories and requirements. They are not unique identifiers and should not become asset-loading keys by accident.
6. **No save evidence:** runtime structs are reflected and therefore serializable, but no SaveGame implementation or asset-ID serialization exists in the repository. Save compatibility decisions remain open.

## 7. Asset Manager Status

### Configuration audit

- `Config/DefaultGame.ini` contains only Common UI and general project settings. It has no `/Script/Engine.AssetManagerSettings` section.
- `Config/DefaultEngine.ini` sets `GameDefaultMap` and `EditorStartupMap` to `/Game/Maps/SimTest.SimTest`; it has no Asset Manager scan, cook, or custom Asset Manager class entry.
- `DefaultEditor.ini` is empty.
- No other project `.ini` contains `PrimaryAssetTypesToScan`, scan directories, primary asset rules, cook rules, development-only rules, directories-to-always-cook, or directories-never-to-cook.
- No custom `UAssetManager` subclass exists.
- No source uses `UAssetManager`, `FPrimaryAssetType`, `FPrimaryAssetId`, `FAssetBundleData`, Asset Registry queries, streamable handles, or soft-object loading.
- The project has no LivingWorldSim content plugin or plugin-specific asset rules. All audited instances are project content.

### Functional status

**LivingWorldSim does not currently have functional Primary Asset discovery.**

The existing `.uasset` files contain `PrimaryAssetType` and `PrimaryAssetName` registry tags because their native classes inherit `UPrimaryDataAsset`. Those tags alone do not register scan roots, load assets, activate content, or ensure cooking. Current loading succeeds because hard references from the default map, runner, scenario, visualizer, and definition-to-definition relationships cause UObject packages to load synchronously.

The Asset Manager Project Settings UI and runtime Asset Manager debug output **Requires UE5.8 MCP inspection** to confirm there are no user/local overrides outside checked-in config. No checked-in configuration supports independent discovery.

## 8. Proposed Classification Matrix

These classifications are Phase 1 proposals, not implementation approval.

| Current class/type | Proposed role | Proposed Unreal representation | Reason | Migration risk | UE MCP work required |
|---|---|---|---|---|---|
| `UResourceDefinition` | A | Remain `UPrimaryDataAsset` if individual definitions are discoverable | Independent reusable content referenced by needs/actions/rules/scenarios and runtime state | Duplicate `ResourceId`; asset-name/semantic-ID drift; cooking | Inspect all assets, IDs, Blueprint subclasses, Asset Manager IDs |
| `UNeedDefinition` | A | Remain `UPrimaryDataAsset` | Reusable semantic definition referenced by goals and evaluated for every faction | Duplicate IDs currently unchecked; missing registered-resource closure | Inspect defaults/subclasses and reference closure |
| `UGoalDefinition` | A | Remain `UPrimaryDataAsset` | Reusable definition referenced by actions; customer-authored content unit | Auto-discovery can activate unused goals and change faction state; tags currently unused | Inspect assets/subclasses and desired tag strategy |
| `UActionDefinition` | A | Remain `UPrimaryDataAsset` | Independently meaningful customer content with many cross-definition references | Discovery would activate currently omitted `BasicGatherFood`; ordering/duplicate IDs affect planning | Inspect omitted asset intent, subclasses, IDs, arrays |
| `UUnitDefinition` | A | Remain `UPrimaryDataAsset` | Shared by scenarios/actions/stat systems and suited to content packs | Scenario registration closure; save/runtime UnitTypeId compatibility | Inspect subclasses and all scenario references |
| `UStatDefinition` | A | Remain `UPrimaryDataAsset` | Shared by many units/actions/derived rules; independently named schema | Duplicate ID and typo compatibility (`MilitaryStength` filename); derived cycles not validated | Inspect IDs/references and asset naming intent |
| `USimulationRuleDefinition` | A, activated through B | Remain `UPrimaryDataAsset`, but availability should not imply global execution | Independently authored/reusable rule; multiple packs may contribute rules | Same-name asset collision already likely; sequential order is behavioral; broad scan may enable stray copy | Inspect both `DA_Rule_FactionFoodUpkeep` assets and desired rule order |
| `UEvaluationRuleDefinition` | A, activated through B | Remain `UPrimaryDataAsset`, but activation should be explicit | Independently named reusable rule | Multiple writers are order-sensitive; authored tag fields are unimplemented | Inspect asset defaults and intended filter semantics |
| `UWorldGeographyDefinition` | A | Remain `UPrimaryDataAsset` | Independently meaningful, reusable by scenarios, plausible pack boundary | Large hard payload, scan-root policy, test geography discovery | Inspect actual reuse and asset sizes/dependencies |
| `UScenarioDefinition` | B | Remain `UPrimaryDataAsset`; evolve conceptually into activation/content-set root only after design approval | Coherent initial world/factions and natural inclusion/exclusion policy | Currently incomplete manifest; changing ownership changes cooking and behavior | Inspect scenario defaults, Blueprint flow, desired content selection |
| `UTerritoryControlRulesDefinition` | C or H | Prefer secondary `UDataAsset`/profile referenced by scenario/content set; if globally unique, use Developer Settings with inline `FTerritoryLayerControlRules` defaults | Singular policy, no semantic ID, not meaningful merely because discovered, code has inline fallback | Serialized inheritance change; deciding global vs scenario-specific ownership | Inspect whether multiple profiles are intended or reused |
| `ULivingWorldGeographyVisualizationProfile` | C | Secondary `UDataAsset` or explicit profile object referenced by visualizer; do not globally discover | Only meaningful to a visualizer actor; already explicitly owned | Serialized base-class compatibility; Blueprint actor defaults | Inspect all actor assignments and subclasses |
| `FScenarioFactionStart` | E | Keep inline `USTRUCT` in scenario | Scenario-owned value, not independently reusable in current model | Future faction-archetype requirements could outgrow struct | Inspect whether designers duplicate faction archetypes across scenarios |
| `FScenarioFactionResourceStart`, `FScenarioUnitStart` | E | Keep inline `USTRUCT` | Lightweight scenario-owned quantities referencing primary definitions | None beyond reference migration | Inspect scenario data |
| `FWorldGeographyData`, `FRegionDefinition`, `FDistrictDefinition`, `FSiteDefinition`, `FSiteConnectionDefinition` | E | Keep portable value structs nested in geography asset | Supports asset, PCG, tests, save reconstruction without asset-manager coupling | Very large payload/editor ergonomics may later motivate tables/tools, not current evidence | Inspect geography editing workflow and size |
| `FActionGoalInfluence`, `FResourceAmount`, `FUnitConversionAmount`, `FUnitStatRequirement` | E | Keep inline value structs | Definition-owned fixed-schema values; no Blueprint behavior subclassing needed | Schema serialization changes | Inspect action authoring UX |
| `FDerivedStatRule`, `FStatValue`, `FTerritoryLayerControlRules`, `FLivingWorldFactionVisualizationColor` | E | Keep inline value structs | Lightweight configuration values owned by parent definitions/profiles | Derived-rule cycle/reference validation | Inspect authoring pain points |
| Planner limit fields (`PlanningHorizonTicks`, max candidates/branches/actions) | H, or C named profile if scenario-specific | Developer Settings for project defaults; optional secondary profile/content-set override | Currently scalar subsystem/runner configuration, not content definitions | Moving Blueprint defaults changes behavior | Inspect runner defaults and whether scenarios need distinct profiles |
| Logging fields and future scan roots | H | Developer Settings/configuration | Project/plugin diagnostics and scan policy are global configuration | Config precedence and packaged defaults | Inspect Project Settings/local overrides |
| `FLivingWorldSimulationState` and nested mutable state (`FFactionInstanceState`, resource/need/goal/action state, unit groups, territory/geography state, active actions) | I | Keep structs/runtime aggregate | Authoritative mutable runtime state; explicitly not definitions | Accidental discovery/serialization coupling | No asset work; preserve current boundary |
| Future reusable faction archetype | J | Undecided: possibly a new primary definition, while `FScenarioFactionStart` remains inline instance start | No current `UFactionDefinition` exists; code only provides `FactionType` and scenario starts | Premature class creation would invent requirements | Requires UE5.8 MCP inspection plus explicit design decision |

### Representations not currently justified

- **D - Instanced UObject:** no current definition-owned polymorphic evaluator/effect/requirement UObject exists. Existing action effects, requirements, and derived rules are fixed structs/enums. Introduce instanced UObjects only if Blueprint-polymorphic behavior is approved later.
- **F - Data Table:** no current class is a strong conversion candidate. Resources and stats are homogeneous, but they are cross-referenced as UObject assets and are plausible independent content-pack units. A Data Table would be a separate authoring/identity decision, not an automatic optimization.
- **G - Curve/Curve Table:** no authored numeric response curve exists. Current mappings are scalar ratios, weights, thresholds, and amounts. Curves may become appropriate for future utility/normalization functions but are not evidenced by the current schema.

## 9. Blueprint and UE Editor Work Required

The following work cannot be completed reliably through generic binary/source inspection and must not be guessed:

1. **Inspect Blueprint default arrays - Requires UE5.8 MCP inspection.** Open `BP_SimRunner`, record class defaults versus placed-instance overrides, exact array order, nulls, duplicates, categories/tooltips, and the `BeginPlay` execution sequence.
2. **Find Blueprint subclasses - Requires UE5.8 MCP inspection.** Query Asset Registry derived classes for the five `Blueprintable` definition classes and any indirect Blueprint-generated assets. Source-visible metadata suggests the 33 listed assets are direct native instances, but this is not a full editor query.
3. **Inspect placed actors - Requires UE5.8 MCP inspection.** Confirm the external actor package corresponds to the active runner, and inspect the visualizer profile assignment in `SimTest`.
4. **Content Browser inventory - Requires UE5.8 MCP inspection.** Include redirectors, unloaded plugin mounts, developer folders, engine/plugin content visibility, hidden test content, and duplicate names.
5. **Primary Asset IDs - Requires UE5.8 MCP inspection.** Use Asset Audit/Asset Manager tools to record the actual type/name for every asset and confirm the expected collision between the two same-name simulation-rule assets.
6. **Asset Manager Project Settings - Requires UE5.8 MCP inspection.** Confirm no editor/user override exists beyond checked-in `.ini` files.
7. **Reference Viewer and Size Map - Requires UE5.8 MCP inspection.** Establish exact hard/soft dependency closure and current cook roots before removing arrays.
8. **Blueprint compilation - Requires UE5.8 MCP inspection.** A later inheritance/configuration migration must compile `BP_SimRunner`, any definition subclasses, map actors, and all project Blueprints.
9. **Resave assets - Requires UE5.8 MCP inspection.** Any future inheritance, property, redirect, or ID changes require controlled resave/migration. No asset was resaved in this audit.
10. **Packaged discovery - Requires UE5.8 MCP inspection.** Validate commandlet and packaged builds, not only editor Asset Registry results.
11. **Scenario/geography reuse - Requires UE5.8 MCP inspection.** Only one scenario is visible, so actual designer intent for geography/rule/profile reuse cannot be proven.

## 10. Test Impact

### Existing tests likely affected by a later migration

The shared fixture is the main impact point. `FLivingWorldPlannerTestFixture` creates primary definition objects with `NewObject<T>(Outer, NAME_None, RF_Transient)` and never loads maps, assets, Blueprints, or PIE worlds (`LivingWorldTestFixtures.h:14-18`; `.cpp:10-24`). It manually stores definitions and calls `SetSimulationDefinitions` (`.h:152-164`; `.cpp:218-251`).

Affected groups:

- **All horizon planner tests** in `LivingWorldHorizonPlannerTests.cpp` use transient resources/needs/goals/actions and manual arrays. The deterministic and stable-`ActionId` tests are especially important if discovery ordering changes.
- **All action executor tests** in `LivingWorldActionExecutorTests.cpp` use transient resources/actions/units and direct/subsystem definition arrays.
- **Simulation state scenario tests** `LivingWorldSim.State.ScenarioPopulatesAggregate` and `RepeatedScenarioLoadReplacesAggregate` create transient `UWorldGeographyDefinition` and `UScenarioDefinition` assets through `SeedUnitsThroughScenario` (`LivingWorldTestFixtures.cpp:313-364`).
- **Facade parity tests** for planner and executor depend on the same manually assembled definitions being passed to direct services and the subsystem facade.
- **State fingerprint tests** are sensitive to array ordering because fingerprints iterate state arrays in stored order (`LivingWorldTestFixtures.cpp:513-697`).
- **Daily operation order test** `LivingWorldSim.Orchestration.PreservesDailyOperationOrder` does not load assets, but it remains a regression guard against changing simulation ordering while integrating loading.
- **Territory domain test** uses value rules directly; it could be affected only if `FTerritoryLayerControlRules` representation changes.
- **Core resource pressure and direct geography/ID tests** have low direct migration impact because they operate on state structs.

Current test names were enumerated from all six `*Tests.cpp` files. None performs Asset Manager discovery, asset loading by primary ID, Blueprint compilation, real Content Browser asset validation, map loading, cooking, packaging, or commandlet execution.

### Missing tests a later migration should add

1. Exact expected primary type/name for saved native assets.
2. Characterization of `GetPrimaryAssetId()` for transient `UPrimaryDataAsset` test objects created with `NAME_None`.
3. Duplicate Primary Asset ID detection, including the two `DA_Rule_FactionFoodUpkeep` packages.
4. Duplicate semantic ID validation for every definition category and cross-content-pack scope.
5. Scan inventory by project root, plugin root, test/developer root, and Blueprint subclass.
6. Content-set/scenario activation: discovered-but-inactive assets must not alter simulation state.
7. Deterministic definition/rule ordering independent of Asset Registry enumeration order.
8. Dependency closure: every referenced resource/need/goal/unit/stat/rule required by an activated set resolves before services run.
9. Compatibility test proving transient fixtures can bypass discovery and provide explicit resolved definitions to plain services.
10. Existing `.uasset` load and Blueprint compile after any base/property/redirect change.
11. Map/PIE smoke test for `BP_SimRunner` during the compatibility period.
12. Packaged and commandlet discovery/cooking test with manual runner arrays removed.
13. Development/test content exclusion test so `SmokeTest`, `FiveRegionTest`, and stray assets are not globally activated unintentionally.
14. Hard-reference removal test using Reference Viewer/cook manifests.
15. Stable save/reference identity test across asset rename/move, once save identity is designed.

### Transient primary-asset risk

No current test asks a transient definition for `GetPrimaryAssetId()`. Tests rely only on object pointers and custom semantic `FName` IDs. If Phase 2 makes primary IDs mandatory in registries or runtime state, these fixtures may gain unstable/generated object-name behavior or invalid IDs and fail for reasons unrelated to simulation algorithms. Preserve an explicit-definition injection seam for tests and characterize UE 5.8 transient identity before changing fixtures.

## 11. Risks and Open Decisions

### Individual definitions versus content sets

Individual assets are independently reusable, but enabling every discovered definition is not equivalent to making it available. `DA_Action_BasicGatherFood` is visible but omitted today; automatic global activation would change the action set. Decide whether individual assets are merely discoverable inventory and a `UScenarioDefinition`/new manifest selects activation, or whether every scanned asset is active.

### Global discovery versus scenario activation

The current scenario activates geography/factions while the runner activates the definition universe. A future design must choose one authority. Options include scenario-owned content sets, project-wide defaults plus scenario deltas, or explicit pack manifests. The current code does not justify silent global activation.

### Project and plugin scan roots

Only `/Game/DataAssets` exists today. Marketplace/content-pack goals imply future plugin mounts, but no naming, mount, or precedence policy exists. Decide exact roots per primary type, whether plugins opt in through manifests, and how project content overrides or extends plugin content.

### Test/development content filtering

`FiveRegionTest` and `SmokeTest` assets share the likely production root. A broad recursive scan would discover them alongside production content. Decide directory, label, cook-rule, manifest, or asset metadata policy for development-only content.

### Stable identity rules

Custom semantic IDs drive simulation; inherited primary IDs drive nominal asset identity. Decide whether:

- primary ID type/name is the stable external identifier;
- custom semantic ID remains stable and primary ID is only a load handle;
- primary IDs are overridden to use semantic IDs;
- semantic IDs are scoped by type/content pack;
- renames/moves require redirects or compatibility maps.

Do not remove any current ID until actual save/network/content-pack responsibilities are approved.

### Duplicate identity

The two same-named `SimulationRuleDefinition` assets are a concrete pre-Phase-2 blocker for broad scanning. Separately, current duplicate semantic validation is incomplete and non-blocking. Decide whether duplicate primary or semantic IDs fail startup, fail content-set activation, choose precedence, or are namespaced.

### Definition ordering

Define a canonical order before replacing arrays. Candidate keys include explicit priority plus stable semantic ID, manifest order, or content-pack order. Asset Registry enumeration order must not become simulation behavior. Preserve the horizon planner's explicit `ActionId` tie-break and characterize rule/faction ordering.

### Cooking behavior

Current hard references likely cook the active content transitively from `SimTest`. Asset Manager rules must deliberately replace that behavior. Decide `AlwaysCook`/production rules, on-demand chunks if any, plugin pack cooking, and development exclusions. Verify with actual cook manifests and a packaged build.

### Blueprint extension strategy

Five definition classes are `Blueprintable`; seven are not. No Blueprint subclasses are visible from source metadata, but only Asset Registry inspection can confirm. Decide per class whether Blueprints may add behavior, only override data defaults, or are prohibited. If future polymorphic evaluators/effects are desired, prefer definition-owned instanced UObjects rather than forcing behavior into every primary definition.

### Compatibility with transient test assets

Tests deliberately construct transient primary objects and inject explicit arrays. Asset discovery must remain in the facade/loading layer and must not become a prerequisite for `FHorizonPlanner`, `FPlanningModel`, `FActionExecutor`, or other plain services. Decide whether the subsystem registry accepts explicit transient definitions alongside Asset Manager-loaded ones and how identity validation treats them.

### Serialized asset compatibility

The source has already changed all audited asset classes to `UPrimaryDataAsset`, and existing packages serialize primary metadata. Some packages show different saved engine versions in binary metadata. Any future reclassification back to secondary assets, custom ID override, Blueprint base change, or property move requires editor migration/resave and redirect planning.

### Existing hard references

Manual arrays, scenario references, definition-to-definition pointers, and placed actor profile references all participate in loading/cooking. Decide which remain intentional dependencies after discovery. Primary discovery does not imply every relationship should become soft.

### Automatic discovery altering behavior

The current active set is a hand-selected subset of visible content. Discovery can change:

- definition counts in every newly loaded faction;
- action candidates and plan results;
- rule execution and last-writer behavior;
- state/fingerprint ordering;
- cook contents and startup load size;
- duplicate resolution;
- whether test/demo assets execute in production.

Phase 2 must begin from a captured active-set baseline from `BP_SimRunner`, not from the assumption that all 33 assets are intended to run.

## 12. Recommended Phase 2 Inputs

Identity design and any further class-representation work should not begin until the following exact decisions are approved:

1. **Discovery unit:** Are resources, needs, goals, actions, units, stats, and rules individually discoverable, and is `UScenarioDefinition` the activation/content-set root?
2. **Activation authority:** Does a scenario/manifest select the active definition set, or are discovered assets globally active? Define project defaults and scenario overrides.
3. **Primary class list:** Confirm that resources, needs, goals, actions, units, stats, simulation rules, evaluation rules, and world geography remain primary; confirm scenario as category B; decide secondary/settings status for territory rules and visualization profiles.
4. **Stable identity:** Choose the authoritative persistent ID for each primary type (`FPrimaryAssetId`, custom semantic `FName`, or a defined mapping), including rename/move behavior and save-data representation.
5. **Uniqueness scope and failure policy:** Define namespaces across project/plugin packs and whether duplicates block scan, activation, or startup. Resolve the two same-name `DA_Rule_FactionFoodUpkeep` assets before broad scanning.
6. **Ordering contract:** Define deterministic ordering for definitions, rules, content packs, and scenario factions. Specify tie-breaks and whether manifest order is meaningful.
7. **Scan roots:** Approve exact `/Game` and future plugin mount roots per type. Do not use a blanket root without production/test filtering.
8. **Development/test policy:** Decide how `FiveRegionTest`, `SmokeTest`, automation assets, developer folders, and sample content are excluded from production activation/cooking.
9. **Cooking/loading policy:** Choose hard versus soft dependencies, synchronous versus asynchronous activation, cook rules, chunking expectations, and packaged-build verification.
10. **Blueprint policy:** Decide which definition types support Blueprint subclasses and whether subclass discovery is included. Record existing subclasses through UE5.8 MCP first.
11. **Transient/test compatibility:** Preserve explicit resolved-definition injection for plain services and define how transient objects receive or bypass registry identity validation.
12. **Content closure:** Define whether a content set lists every definition explicitly or computes dependency closure from referenced assets, and how missing dependencies fail.
13. **Compatibility window:** Decide whether `SetSimulationDefinitions` and runner arrays remain an authoritative legacy path, a temporary compatibility adapter, or are removed only after parity tests and packaged cooking pass.
14. **Editor migration plan:** Approve Asset Manager settings, asset resaves, redirect strategy, Blueprint compilation, Asset Audit checks, and content ownership changes as a separate implementation phase.

Until these decisions are made, the current facade/state/service boundaries should remain unchanged and no automatic discovery should be enabled.
