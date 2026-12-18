# LivingWorldSim Phase 3B Editor Migration Baseline

**Migration:** Phase 3B Unreal Editor Migration and Legacy Baseline Capture  
**Editor:** Unreal Engine 5.8 live editor, local MCP server  
**Capture date:** 2026-08-01  
**Runtime authority:** `ULivingWorldSimSubsystem::SetSimulationDefinitions(...)` and the placed `BP_SimRunner` arrays

This report begins with the live editor state captured before any Phase 3B asset change. Later sections record the controlled migration and validation results. Content Sets and execution priorities remain inert metadata in this phase.

## 1. Pre-migration baseline

### 1.1 Active map and runner ownership

- Current editor level: `/Game/Maps/SimTest`.
- Runner count: one active `BP_SimRunner`.
- Actor label: `BP_SimRunner`.
- Actor object path: `/Game/Maps/SimTest.SimTest:PersistentLevel.BP_SimRunner_C_UAID_841B77D073A129DE02_1367668143`.
- Actor GUID: `EDD84014-40AB-1D45-7D1A-95832ACE2781`.
- Serialized external-actor package: `/Game/__ExternalActors__/Maps/SimTest/2/4A/26IE4UK1A9W3K323WBZX5J`.
- The actor is enabled, visible, not editor-only, and has no alternate runner competing for startup authority.
- All definition arrays are empty on the Blueprint class default object. The active registration vocabulary comes from placed-instance overrides.

### 1.2 `BP_SimRunner` class defaults

| Property | Class-default value |
|---|---|
| `DaysToSim` | `5` |
| `PlanningHorizonTicks` | `3` |
| `MaxCandidatePlans` | `64` |
| `MaxBranchingActions` | `5` |
| `MaxActionsPerPlan` | `20` |
| `ResourceDefinitions` | empty |
| `NeedDefinitions` | empty |
| `GoalDefinitions` | empty |
| `ActionDefinitions` | empty |
| `UnitDefinitions` | empty |
| `StatDefinitions` | empty |
| `SimulationRuleDefinitions` | empty |
| `EvaluationRuleDefinitions` | empty |
| `TerritoryControlRulesDefinition` | null |
| Logging flags | all false |
| `VisualCompiler` | null |

The Scenario is not a Blueprint variable. It is a literal asset reference in the Event Graph.

### 1.3 Placed-instance configuration overrides

The placed actor overrides `DaysToSim` to `1`, enables all six logging flags, supplies the visualizer actor, and supplies every definition value below. Planner settings remain `3 / 64 / 5 / 20` and therefore match the class defaults.

#### Resources

| Index | Asset/object path | Class | Primary Asset ID | Source |
|---:|---|---|---|---|
| 0 | `/Game/DataAssets/Resources/DA_Resource_Food.DA_Resource_Food` | `ResourceDefinition` | `ResourceDefinition:DA_Resource_Food` | placed override |
| 1 | `/Game/DataAssets/Resources/DA_Resource_MilitaryStrength.DA_Resource_MilitaryStrength` | `ResourceDefinition` | `ResourceDefinition:DA_Resource_MilitaryStrength` | placed override |
| 2 | `/Game/DataAssets/Resources/DA_Resource_LaborCapacity.DA_Resource_LaborCapacity` | `ResourceDefinition` | `ResourceDefinition:DA_Resource_LaborCapacity` | placed override |
| 3 | `/Game/DataAssets/Resources/DA_Resource_FoodUpkeep.DA_Resource_FoodUpkeep` | `ResourceDefinition` | `ResourceDefinition:DA_Resource_FoodUpkeep` | placed override |
| 4 | `/Game/DataAssets/Resources/DA_Resource_LargestPerceivedThreatLevel.DA_Resource_LargestPerceivedThreatLevel` | `ResourceDefinition` | `ResourceDefinition:DA_Resource_LargestPerceivedThreatLevel` | placed override |
| 5 | null | n/a | invalid | placed override |

The trailing null is an original serialized baseline defect. It is not removed by this migration unless validation proves it blocks the approved work.

#### Needs

| Index | Asset/object path | Class | Primary Asset ID | Source |
|---:|---|---|---|---|
| 0 | `/Game/DataAssets/Needs/DA_Need_FoodSecurity.DA_Need_FoodSecurity` | `NeedDefinition` | `NeedDefinition:DA_Need_FoodSecurity` | placed override |
| 1 | `/Game/DataAssets/Needs/DA_Need_Security.DA_Need_Security` | `NeedDefinition` | `NeedDefinition:DA_Need_Security` | placed override |

#### Goals

| Index | Asset/object path | Class | Primary Asset ID | Source |
|---:|---|---|---|---|
| 0 | `/Game/DataAssets/Goals/DA_Goal_IncreaseFoodSupply.DA_Goal_IncreaseFoodSupply` | `GoalDefinition` | `GoalDefinition:DA_Goal_IncreaseFoodSupply` | placed override |
| 1 | `/Game/DataAssets/Goals/DA_Goal_ImproveSecurity.DA_Goal_ImproveSecurity` | `GoalDefinition` | `GoalDefinition:DA_Goal_ImproveSecurity` | placed override |

#### Actions

| Index | Asset/object path | Class | Semantic ID | Primary Asset ID | Source |
|---:|---|---|---|---|---|
| 0 | `/Game/DataAssets/Actions/DA_Action_BasicGatherFoodMission.DA_Action_BasicGatherFoodMission` | `ActionDefinition` | `BasicGatherFoodMission` | `ActionDefinition:DA_Action_BasicGatherFoodMission` | placed override |
| 1 | `/Game/DataAssets/Actions/DA_Action_BasicTrainWarrior.DA_Action_BasicTrainWarrior` | `ActionDefinition` | `BasicTrainWarriors` | `ActionDefinition:DA_Action_BasicTrainWarrior` | placed override |
| 2 | `/Game/DataAssets/Actions/DA_Action_BasicDemoteWarrior.DA_Action_BasicDemoteWarrior` | `ActionDefinition` | `BasicDemoteWarrior` | `ActionDefinition:DA_Action_BasicDemoteWarrior` | placed override |
| 3 | `/Game/DataAssets/Actions/DA_Action_BasicScavengeFood.DA_Action_BasicScavengeFood` | `ActionDefinition` | `BasicScavengeFood` | `ActionDefinition:DA_Action_BasicScavengeFood` | placed override |

Important live-editor correction to the older audit: `/Game/DataAssets/Actions/DA_Action_BasicGatherFood` is an `ObjectRedirector`, not a distinct `ActionDefinition`. It redirects to `DA_Action_BasicGatherFoodMission`, which is already at index 0. The redirector has no direct referencers. Adding the old path would resolve to the already-registered object and create a duplicate entry, not activate an omitted action.

#### Units

| Index | Asset/object path | Class | Primary Asset ID | Source |
|---:|---|---|---|---|
| 0 | `/Game/DataAssets/Units/DA_Unit_Worker.DA_Unit_Worker` | `UnitDefinition` | `UnitDefinition:DA_Unit_Worker` | placed override |
| 1 | `/Game/DataAssets/Units/DA_Unit_Scout.DA_Unit_Scout` | `UnitDefinition` | `UnitDefinition:DA_Unit_Scout` | placed override |
| 2 | `/Game/DataAssets/Units/DA_Unit_Warrior.DA_Unit_Warrior` | `UnitDefinition` | `UnitDefinition:DA_Unit_Warrior` | placed override |
| 3 | `/Game/DataAssets/Units/DA_Unit_Drake.DA_Unit_Drake` | `UnitDefinition` | `UnitDefinition:DA_Unit_Drake` | placed override |

#### Stats

| Index | Asset/object path | Class | Semantic ID | Primary Asset ID | Source |
|---:|---|---|---|---|---|
| 0 | `/Game/DataAssets/Stats/DA_Stat_Attack.DA_Stat_Attack` | `StatDefinition` | `Attack` | `StatDefinition:DA_Stat_Attack` | placed override |
| 1 | `/Game/DataAssets/Stats/DA_Stat_Defense.DA_Stat_Defense` | `StatDefinition` | `Defense` | `StatDefinition:DA_Stat_Defense` | placed override |
| 2 | `/Game/DataAssets/Stats/DA_Stat_LaborCapacity.DA_Stat_LaborCapacity` | `StatDefinition` | `LaborCapacity` | `StatDefinition:DA_Stat_LaborCapacity` | placed override |
| 3 | `/Game/DataAssets/Stats/DA_Stat_MilitaryStength.DA_Stat_MilitaryStength` | `StatDefinition` | `MilitaryStrength` | `StatDefinition:DA_Stat_MilitaryStength` | placed override |
| 4 | `/Game/DataAssets/Stats/DA_Stat_LaborOutput.DA_Stat_LaborOutput` | `StatDefinition` | `LAborOutput` | `StatDefinition:DA_Stat_LaborOutput` | placed override |
| 5 | `/Game/DataAssets/Stats/DA_Stat_FoodUpkeep.DA_Stat_FoodUpkeep` | `StatDefinition` | `FoodUpkeep` | `StatDefinition:DA_Stat_FoodUpkeep` | placed override |
| 6 | `/Game/DataAssets/Stats/DA_Stat_FoodConsumption.DA_Stat_FoodConsumption` | `StatDefinition` | `FoodConsumption` | `StatDefinition:DA_Stat_FoodConsumption` | placed override |

`LAborOutput` has inconsistent casing but is unique and is retained unchanged in this phase.

#### Simulation Rules

| Index | Asset/object path | Class | Rule ID | Original priority | Primary Asset ID | Source |
|---:|---|---|---|---:|---|---|
| 0 | `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep.DA_Rule_FactionFoodUpkeep` | `SimulationRuleDefinition` | `FactionFoodUpkeep` | `0` | `SimulationRuleDefinition:DA_Rule_FactionFoodUpkeep` | placed override |

The rule runs at `StartOfDay`, type `ResourceUpkeep`, with driver `FoodUpkeep` at `1`, affected Resource `Food` at `-1` per driver unit, and floor enabled.

#### Evaluation Rules

| Index | Asset/object path | Class | Rule ID | Original priority | Primary Asset ID | Source |
|---:|---|---|---|---:|---|---|
| 0 | `/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel.DA_Eval_LargestPerceivedThreatLevel` | `EvaluationRuleDefinition` | `LargestPerceivedThreatLevel` | `0` | `EvaluationRuleDefinition:DA_Eval_LargestPerceivedThreatLevel` | placed override |

The rule writes `LargestPerceivedThreatLevel` from metric `MilitaryStrength` with `Max` aggregation, minimum output `1`, and scalar `1`. It is the only active writer for that output.

#### Territory, Scenario, geography, and visualization

| Input | Value | Class / identity | Source |
|---|---|---|---|
| Territory rules | `/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default.DA_TerritoryControlRules_Default` | `TerritoryControlRulesDefinition:DA_TerritoryControlRules_Default`; `TerritoryRulesId=None` | placed override |
| Scenario | `/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest.DA_Scenario_FiveRegionTest` | `ScenarioDefinition:DA_Scenario_FiveRegionTest`; `ScenarioId=None` | Event Graph literal |
| Geography | `/Game/DataAssets/Geography/DA_Geography_FiveRegionTest.DA_Geography_FiveRegionTest` | `WorldGeographyDefinition:DA_Geography_FiveRegionTest`; `World.FiveRegionTest` | Scenario hard reference |
| Visualizer | `/Game/Maps/SimTest.SimTest:PersistentLevel.LivingWorldGeographyVisualizerActor_UAID_00155D4661B7AAEB02_1826775575` | `LivingWorldGeographyVisualizerActor` | placed override |

The Scenario has empty `ContentSets` and null `TerritoryControlRules` before migration. Its four faction starts and all geography/start values are preserved unchanged.

### 1.4 Exact BeginPlay and registration sequence

The Event Graph contains `EventBeginPlay` plus unused `EventActorBeginOverlap` and `EventTick` events. `BeginPlay` executes synchronously in this order:

1. Obtain `ULivingWorldSimSubsystem` through `GetLivingWorldSimSubsystem`.
2. Read `PlanningHorizonTicks` and the placed `VisualCompiler` reference.
3. Call `SetSimulationDefinitions` with Resources, Needs, Goals, Actions, Units, Stats, Simulation Rules, Territory Rules, Evaluation Rules, and the planning horizon.
4. Call `SetHorizonPlannerSettings` with horizon, candidate-plan limit, branching limit, and action-per-plan limit.
5. Call `LoadScenarioDefinition` with the literal `DA_Scenario_FiveRegionTest` reference.
6. If Scenario loading succeeds, call `LogScenarioStartSummary`, then `LogSiteGraphSummary`.
7. Call `ValidateWorldGeography`.
8. On valid geography, print `Geography Valid`, check `VisualCompiler`, and call `RefreshVisualization` if valid.
9. On invalid geography, print `Geography Invalid`.
10. If Scenario loading fails, print `Load Scenario Failed.` for five seconds.

There are no delays, latent nodes, registry calls, Asset Manager calls, async loads, or simulation-start call in this graph. Scenario load/validation occurs after both manual definition registration and planner-setting configuration.

### 1.5 Primary Asset identity and authoring audit

Every canonical simulation definition inspected is a direct native Data Asset. No Blueprint-derived definition asset was found. The live classes and Primary Asset types match the approved contract:

| Category | Canonical assets and semantic IDs |
|---|---|
| Resources | `DA_Resource_Food=Food`; `DA_Resource_FoodUpkeep=FoodUpkeep`; `DA_Resource_LaborCapacity=LaborCapacity`; `DA_Resource_LargestPerceivedThreatLevel=LargestPerceivedThreatLevel`; `DA_Resource_MilitaryStrength=MilitaryStrength` |
| Needs | `DA_Need_FoodSecurity=FoodSecurity`; `DA_Need_Security=Security` |
| Goals | `DA_Goal_ImproveSecurity=ImproveSecurity`; `DA_Goal_IncreaseFoodSupply=IncreaseFoodSupply` |
| Actions | `DA_Action_BasicDemoteWarrior=BasicDemoteWarrior`; `DA_Action_BasicGatherFoodMission=BasicGatherFoodMission`; `DA_Action_BasicScavengeFood=BasicScavengeFood`; `DA_Action_BasicTrainWarrior=BasicTrainWarriors` |
| Units | `DA_Unit_Drake=Drake`; `DA_Unit_Scout=Scout`; `DA_Unit_Warrior=Warrior`; `DA_Unit_Worker=Worker` |
| Stats | `DA_Stat_Attack=Attack`; `DA_Stat_Defense=Defense`; `DA_Stat_FoodConsumption=FoodConsumption`; `DA_Stat_FoodUpkeep=FoodUpkeep`; `DA_Stat_LaborCapacity=LaborCapacity`; `DA_Stat_LaborOutput=LAborOutput`; `DA_Stat_MilitaryStength=MilitaryStrength` |
| Simulation Rules | `DA_Rule_FactionFoodUpkeep=FactionFoodUpkeep` |
| Evaluation Rules | `DA_Eval_LargestPerceivedThreatLevel=LargestPerceivedThreatLevel` |
| Territory Rules | `DA_TerritoryControlRules_Default=None` before migration |
| Scenario | `DA_Scenario_FiveRegionTest=None` before migration |
| Geography | `DA_Geography_FiveRegionTest=World.FiveRegionTest`; inactive `DA_Geography_SmokeTest=World.SmokeTest` |

For each canonical asset, `FPrimaryAssetId` is exactly `<approved native type>:<asset object name>`. There are no wrong normalized types and no duplicate canonical Primary Asset IDs in the live editor registry.

The only relevant redirectors are:

- `/Game/DataAssets/Actions/DA_Action_BasicGatherFood` -> `/Game/DataAssets/Actions/DA_Action_BasicGatherFoodMission`.
- `/Game/DataAssets/Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep` -> `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep`.

The redirectors have no direct referencers. Their canonical targets are referenced by the placed runner external actor. This resolves the older audit's apparent duplicate-rule collision and apparent omitted action without any destructive edit.

### 1.6 Pre-migration issues requiring disposition

1. `ScenarioId` is `None`.
2. `TerritoryRulesId` is `None`.
3. Both active rule priorities are the default `0`.
4. The Scenario has no Content Set roots and no selected territory profile.
5. The placed Resource array contains a trailing null at index 5.
6. `DA_Stat_LaborOutput` has semantic ID `LAborOutput` with inconsistent casing.
7. `DA_Action_BasicTrainWarrior` has semantic ID `BasicTrainWarriors`, differing from its singular asset name.
8. The older duplicate-rule and BasicGatherFood findings are already represented by safe editor redirectors, not two live same-ID assets or an unregistered distinct action.

## 2. Migration changes

All asset changes in this section were made through the live Unreal Engine 5.8 editor/MCP session, inspected in memory, then saved explicitly. No native source, Blueprint graph, map, external actor, project setting, or `.ini` file was changed.

### 2.1 Created assets

| Asset | Primary Asset ID | Purpose |
|---|---|---|
| `/Game/DataAssets/ContentSets/DA_ContentSet_CoreSimulation.DA_ContentSet_CoreSimulation` | `LivingWorldContentSetDefinition:DA_ContentSet_CoreSimulation` | Reusable vocabulary matching the non-null definitions currently supplied by the legacy runner. |
| `/Game/DataAssets/ContentSets/DA_ContentSet_FiveRegionTest.DA_ContentSet_FiveRegionTest` | `LivingWorldContentSetDefinition:DA_ContentSet_FiveRegionTest` | Five Region activation root; composes Core and has no duplicated direct members. |

`DA_ContentSet_CoreSimulation` has display name `Core Simulation` and description `Reusable definition vocabulary currently registered by the SimTest legacy runner.` Its typed membership is:

- Resources: `DA_Resource_Food`, `DA_Resource_FoodUpkeep`, `DA_Resource_LaborCapacity`, `DA_Resource_LargestPerceivedThreatLevel`, `DA_Resource_MilitaryStrength`.
- Needs: `DA_Need_FoodSecurity`, `DA_Need_Security`.
- Goals: `DA_Goal_ImproveSecurity`, `DA_Goal_IncreaseFoodSupply`.
- Actions: `DA_Action_BasicDemoteWarrior`, `DA_Action_BasicGatherFoodMission`, `DA_Action_BasicScavengeFood`, `DA_Action_BasicTrainWarrior`.
- Units: `DA_Unit_Drake`, `DA_Unit_Scout`, `DA_Unit_Warrior`, `DA_Unit_Worker`.
- Stats: `DA_Stat_Attack`, `DA_Stat_Defense`, `DA_Stat_FoodConsumption`, `DA_Stat_FoodUpkeep`, `DA_Stat_LaborCapacity`, `DA_Stat_LaborOutput`, `DA_Stat_MilitaryStength`.
- Simulation Rules: `DA_Rule_FactionFoodUpkeep` from `Rules/SimRules`.
- Evaluation Rules: `DA_Eval_LargestPerceivedThreatLevel`.
- Territory Rules: `DA_TerritoryControlRules_Default`.
- Included Content Sets: empty.

`DA_ContentSet_FiveRegionTest` has display name `Five Region Test` and description `Activation root for DA_Scenario_FiveRegionTest; composes the reusable Core Simulation vocabulary.` It includes `DA_ContentSet_CoreSimulation`; all of its direct typed definition arrays are empty.

No generic or untyped array was populated. Neither Content Set includes a Scenario or Geography asset, and neither array order is intended to carry behavior.

### 2.2 Modified assets

| Asset | Exact migration change | Preserved values |
|---|---|---|
| `/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest.DA_Scenario_FiveRegionTest` | `ScenarioId=Scenario.FiveRegionTest`; `ContentSets=[DA_ContentSet_FiveRegionTest]`; `TerritoryControlRules=DA_TerritoryControlRules_Default` | Authored geography and every faction start, resource amount, unit group, claim, ID, and control value. |
| `/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default.DA_TerritoryControlRules_Default` | `TerritoryRulesId=Territory.Default` | All layer thresholds and control values. |
| `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep.DA_Rule_FactionFoodUpkeep` | `ExecutionPriority=100` | `RuleId`, timing/type, driver and affected Resources, numeric values, and floor behavior. |
| `/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel.DA_Eval_LargestPerceivedThreatLevel` | `ExecutionPriority=100` | `RuleId`, output Resource, metric, aggregation, minimum, and scalar. |

The active Simulation Rule and Evaluation Rule arrays each contain one member, so priority `100` exactly reproduces each legacy order and leaves insertion space. There is no multiple-writer conflict: the one active Evaluation Rule is the only writer for `LargestPerceivedThreatLevel`.

### 2.3 Redirector and omission disposition

The two apparent `DA_Rule_FactionFoodUpkeep` assets are not two live Simulation Rule definitions:

- `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep` is the authoritative `SimulationRuleDefinition`, referenced by the placed runner.
- `/Game/DataAssets/Rules/EvaluationRules/DA_Rule_FactionFoodUpkeep` is an unreferenced `ObjectRedirector` whose destination is that authoritative asset.

The contents therefore cannot diverge: the second object has no rule fields or independent Primary Asset ID. No rename, deletion, move, or new redirector was necessary, and the existing redirector was retained as the safest non-destructive resolution.

Likewise, `/Game/DataAssets/Actions/DA_Action_BasicGatherFood` is an unreferenced `ObjectRedirector` to `DA_Action_BasicGatherFoodMission`, not a distinct omitted action. The canonical target has valid unique `ActionId=BasicGatherFoodMission` and was already registered at legacy Action index 0. It depends on active Goal `IncreaseFoodSupply`, active Resource `Food`, active Stat `LaborOutput` (asset semantic ID is the existing `LAborOutput`), and unit tag `Unit.Labor`; active `DA_Unit_Worker` supplies `Unit.Labor`. It is not superseded by another Action asset and introduces no validation or writer conflict.

Adding the redirector path to the Blueprint array would have resolved to the same UObject twice. Accordingly, the runner Action array was deliberately left unchanged: the intended action is already present in both the manual path and Core Content Set. This is the evidence-based correction to the older audit rather than a second registration of the same action.

### 2.4 Explicitly unchanged editor content

- `BP_SimRunner` graph, class defaults, and placed-instance arrays were not edited or resaved.
- `SimTest` and its external actor package were not edited or resaved.
- The trailing null Resource slot was preserved as an exact legacy-baseline characteristic.
- No existing asset was renamed, moved, deleted, replaced, or newly redirected.
- Existing semantic-ID casing/name inconsistencies were reported but not broadly normalized.

## 3. Post-migration intended activation set

The Scenario activation root is `DA_ContentSet_FiveRegionTest`; that set composes `DA_ContentSet_CoreSimulation`, which contributes all 27 active definitions below. “Legacy” means membership in the currently authoritative placed-runner registration, except Geography, which is reached from the legacy Scenario literal.

| Category | Semantic ID | Asset name and full object path | Primary Asset ID | Content Set | Legacy |
|---|---|---|---|---|---|
| Resource | `Food` | `DA_Resource_Food` — `/Game/DataAssets/Resources/DA_Resource_Food.DA_Resource_Food` | `ResourceDefinition:DA_Resource_Food` | Core | yes, index 0 |
| Resource | `FoodUpkeep` | `DA_Resource_FoodUpkeep` — `/Game/DataAssets/Resources/DA_Resource_FoodUpkeep.DA_Resource_FoodUpkeep` | `ResourceDefinition:DA_Resource_FoodUpkeep` | Core | yes, index 3 |
| Resource | `LaborCapacity` | `DA_Resource_LaborCapacity` — `/Game/DataAssets/Resources/DA_Resource_LaborCapacity.DA_Resource_LaborCapacity` | `ResourceDefinition:DA_Resource_LaborCapacity` | Core | yes, index 2 |
| Resource | `LargestPerceivedThreatLevel` | `DA_Resource_LargestPerceivedThreatLevel` — `/Game/DataAssets/Resources/DA_Resource_LargestPerceivedThreatLevel.DA_Resource_LargestPerceivedThreatLevel` | `ResourceDefinition:DA_Resource_LargestPerceivedThreatLevel` | Core | yes, index 4 |
| Resource | `MilitaryStrength` | `DA_Resource_MilitaryStrength` — `/Game/DataAssets/Resources/DA_Resource_MilitaryStrength.DA_Resource_MilitaryStrength` | `ResourceDefinition:DA_Resource_MilitaryStrength` | Core | yes, index 1 |
| Need | `FoodSecurity` | `DA_Need_FoodSecurity` — `/Game/DataAssets/Needs/DA_Need_FoodSecurity.DA_Need_FoodSecurity` | `NeedDefinition:DA_Need_FoodSecurity` | Core | yes, index 0 |
| Need | `Security` | `DA_Need_Security` — `/Game/DataAssets/Needs/DA_Need_Security.DA_Need_Security` | `NeedDefinition:DA_Need_Security` | Core | yes, index 1 |
| Goal | `ImproveSecurity` | `DA_Goal_ImproveSecurity` — `/Game/DataAssets/Goals/DA_Goal_ImproveSecurity.DA_Goal_ImproveSecurity` | `GoalDefinition:DA_Goal_ImproveSecurity` | Core | yes, index 1 |
| Goal | `IncreaseFoodSupply` | `DA_Goal_IncreaseFoodSupply` — `/Game/DataAssets/Goals/DA_Goal_IncreaseFoodSupply.DA_Goal_IncreaseFoodSupply` | `GoalDefinition:DA_Goal_IncreaseFoodSupply` | Core | yes, index 0 |
| Action | `BasicDemoteWarrior` | `DA_Action_BasicDemoteWarrior` — `/Game/DataAssets/Actions/DA_Action_BasicDemoteWarrior.DA_Action_BasicDemoteWarrior` | `ActionDefinition:DA_Action_BasicDemoteWarrior` | Core | yes, index 2 |
| Action | `BasicGatherFoodMission` | `DA_Action_BasicGatherFoodMission` — `/Game/DataAssets/Actions/DA_Action_BasicGatherFoodMission.DA_Action_BasicGatherFoodMission` | `ActionDefinition:DA_Action_BasicGatherFoodMission` | Core | yes, index 0 |
| Action | `BasicScavengeFood` | `DA_Action_BasicScavengeFood` — `/Game/DataAssets/Actions/DA_Action_BasicScavengeFood.DA_Action_BasicScavengeFood` | `ActionDefinition:DA_Action_BasicScavengeFood` | Core | yes, index 3 |
| Action | `BasicTrainWarriors` | `DA_Action_BasicTrainWarrior` — `/Game/DataAssets/Actions/DA_Action_BasicTrainWarrior.DA_Action_BasicTrainWarrior` | `ActionDefinition:DA_Action_BasicTrainWarrior` | Core | yes, index 1 |
| Unit | `Drake` | `DA_Unit_Drake` — `/Game/DataAssets/Units/DA_Unit_Drake.DA_Unit_Drake` | `UnitDefinition:DA_Unit_Drake` | Core | yes, index 3 |
| Unit | `Scout` | `DA_Unit_Scout` — `/Game/DataAssets/Units/DA_Unit_Scout.DA_Unit_Scout` | `UnitDefinition:DA_Unit_Scout` | Core | yes, index 1 |
| Unit | `Warrior` | `DA_Unit_Warrior` — `/Game/DataAssets/Units/DA_Unit_Warrior.DA_Unit_Warrior` | `UnitDefinition:DA_Unit_Warrior` | Core | yes, index 2 |
| Unit | `Worker` | `DA_Unit_Worker` — `/Game/DataAssets/Units/DA_Unit_Worker.DA_Unit_Worker` | `UnitDefinition:DA_Unit_Worker` | Core | yes, index 0 |
| Stat | `Attack` | `DA_Stat_Attack` — `/Game/DataAssets/Stats/DA_Stat_Attack.DA_Stat_Attack` | `StatDefinition:DA_Stat_Attack` | Core | yes, index 0 |
| Stat | `Defense` | `DA_Stat_Defense` — `/Game/DataAssets/Stats/DA_Stat_Defense.DA_Stat_Defense` | `StatDefinition:DA_Stat_Defense` | Core | yes, index 1 |
| Stat | `FoodConsumption` | `DA_Stat_FoodConsumption` — `/Game/DataAssets/Stats/DA_Stat_FoodConsumption.DA_Stat_FoodConsumption` | `StatDefinition:DA_Stat_FoodConsumption` | Core | yes, index 6 |
| Stat | `FoodUpkeep` | `DA_Stat_FoodUpkeep` — `/Game/DataAssets/Stats/DA_Stat_FoodUpkeep.DA_Stat_FoodUpkeep` | `StatDefinition:DA_Stat_FoodUpkeep` | Core | yes, index 5 |
| Stat | `LAborOutput` | `DA_Stat_LaborOutput` — `/Game/DataAssets/Stats/DA_Stat_LaborOutput.DA_Stat_LaborOutput` | `StatDefinition:DA_Stat_LaborOutput` | Core | yes, index 4 |
| Stat | `LaborCapacity` | `DA_Stat_LaborCapacity` — `/Game/DataAssets/Stats/DA_Stat_LaborCapacity.DA_Stat_LaborCapacity` | `StatDefinition:DA_Stat_LaborCapacity` | Core | yes, index 2 |
| Stat | `MilitaryStrength` | `DA_Stat_MilitaryStength` — `/Game/DataAssets/Stats/DA_Stat_MilitaryStength.DA_Stat_MilitaryStength` | `StatDefinition:DA_Stat_MilitaryStength` | Core | yes, index 3 |
| Simulation Rule | `FactionFoodUpkeep` | `DA_Rule_FactionFoodUpkeep` — `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep.DA_Rule_FactionFoodUpkeep` | `SimulationRuleDefinition:DA_Rule_FactionFoodUpkeep` | Core | yes, index 0; priority 100 |
| Evaluation Rule | `LargestPerceivedThreatLevel` | `DA_Eval_LargestPerceivedThreatLevel` — `/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel.DA_Eval_LargestPerceivedThreatLevel` | `EvaluationRuleDefinition:DA_Eval_LargestPerceivedThreatLevel` | Core | yes, index 0; priority 100 |
| Territory Rules | `Territory.Default` | `DA_TerritoryControlRules_Default` — `/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default.DA_TerritoryControlRules_Default` | `TerritoryControlRulesDefinition:DA_TerritoryControlRules_Default` | Core | yes, direct runner selection |

Activation metadata outside the Core member table is:

| Category | Semantic ID / role | Asset and full object path | Primary Asset ID | Relationship to legacy runtime |
|---|---|---|---|---|
| Content Set | Core vocabulary | `/Game/DataAssets/ContentSets/DA_ContentSet_CoreSimulation.DA_ContentSet_CoreSimulation` | `LivingWorldContentSetDefinition:DA_ContentSet_CoreSimulation` | metadata only |
| Content Set | Five Region root | `/Game/DataAssets/ContentSets/DA_ContentSet_FiveRegionTest.DA_ContentSet_FiveRegionTest` | `LivingWorldContentSetDefinition:DA_ContentSet_FiveRegionTest` | Scenario metadata only; includes Core |
| Scenario | `Scenario.FiveRegionTest` | `/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest.DA_Scenario_FiveRegionTest` | `ScenarioDefinition:DA_Scenario_FiveRegionTest` | literal legacy graph input; selects Five Region set and default territory metadata |
| Geography | `World.FiveRegionTest` | `/Game/DataAssets/Geography/DA_Geography_FiveRegionTest.DA_Geography_FiveRegionTest` | `WorldGeographyDefinition:DA_Geography_FiveRegionTest` | hard-referenced and loaded by Scenario |

The inactive `/Game/DataAssets/Geography/DA_Geography_SmokeTest` (`WorldGeographyDefinition:DA_Geography_SmokeTest`, semantic ID `World.SmokeTest`) is valid but intentionally excluded from the Five Region activation union.

## 4. Parity and validation results

### 4.1 Asset and Blueprint validation

- The six created/modified Data Assets loaded cleanly, round-tripped their intended properties, saved successfully, and were no longer dirty after save.
- Scenario geography and complete faction-start structures were compared before and after the metadata edit and remained unchanged.
- Territory thresholds, rule inputs/outputs, and numeric gameplay values were compared before and after and remained unchanged.
- All typed Content Set members resolve to the expected native class. No missing class, broken soft reference, new redirector dependency, duplicate semantic ID, or duplicate canonical Primary Asset ID was found in the activation union.
- `DA_Action_BasicGatherFoodMission` dependency closure is present in Core, including a matching `Unit.Labor` provider on `DA_Unit_Worker`.
- The only project Blueprint, `/Game/Blueprints/BP_SimRunner`, compiled successfully through MCP with no Blueprint compile error. A subsequent clean PIE start reported no Blueprint requiring recompilation.
- `BP_SimRunner` was already dirty before this migration session. Because no Blueprint value or graph was changed, it was compiled but not explicitly saved; the migration did not overwrite the user's pre-existing dirty state.

### 4.2 Asset bundle inspection

The saved Primary Data Assets contain generated serialized `AssetBundleData` for bundle `Definitions`:

- Scenario `Definitions`: `DA_ContentSet_FiveRegionTest`.
- Five Region Content Set `Definitions`: `DA_ContentSet_CoreSimulation`.
- Core Content Set `Definitions`: all 27 typed definition members listed in section 3.

This was verified against the saved editor-resaved `.uasset` metadata, including the `AssetBundleData` and `Definitions` names and referenced object paths. Unreal Python does not expose the protected `FAssetBundleData` field, but its Asset Registry view independently confirmed the three Primary Asset type/name tags. The native `LivingWorldSim.Definitions.Registry.BundleMetadataContract` automation also passed. `ULivingWorldDefinitionDiscoverySettings` was not expected to generate bundle metadata and was not edited.

### 4.3 Clean PIE result

PIE was started from `/Game/Maps/SimTest`, allowed to complete startup, inspected, and stopped cleanly.

- Manual registration logged: Resources 5, Needs 2, Goals 2, Actions 4, Units 4, Stats 7, Simulation Rules 1, Territory Rules 1, Evaluation Rules 1, planning horizon 3.
- `DA_Action_BasicGatherFoodMission` remained visible through the current manual Action set as one of the four Actions.
- `DA_Scenario_FiveRegionTest` loaded successfully.
- Geography `World.FiveRegionTest` validated with 5 Regions, 15 Districts, 60 Sites, and 112 connections.
- Four factions initialized, each with 5 Resources, 2 Needs, 2 Goals, and 4 Actions.
- Eight unit groups and three claimed sites initialized, and the Blueprint printed `Geography Valid`.
- No new null-reference, missing-definition, Scenario-load, or geography-validation error occurred. The original trailing null Resource element is filtered by the legacy registration path and was preserved.
- The active rule arrays remain byte-for-byte in their original single-entry order. Priority metadata does not drive this PIE path.

The current `BP_SimRunner` BeginPlay graph has no simulation-start or day-advance call, so ordinary clean PIE cannot truthfully demonstrate an advancing day counter. Simulation advancement, operation order, planner behavior, and execution were instead exercised by the automation suite below. This is a property of the captured legacy graph, not a migration change.

### 4.4 Automation result

Command-line editor automation ran with `-DDC-ForceMemoryCache`:

```text
Automation RunTests LivingWorldSim
Automation Test Queue Empty 85 tests performed.
85 succeeded; 0 test failures.
```

The passing set includes definition-registry schema/identity/bundle/ordering tests, `Orchestration.PreservesDailyOperationOrder`, execution tests, horizon-planner characterization and known-issue tests, and Scenario/state initialization tests. No characterization result changed and no test was modified.

One pre-existing error-level startup diagnostic remains: `FActiveFactionAction::ActionInstanceId is not initialized properly` from the engine member-initialization check. It was present outside the migration content, did not fail any of the 85 tests, and was not patched under this editor-only scope. The commandlet also emitted the known local Zen/DDC warnings before falling back to the forced memory cache, plus an HTTP-listener port conflict because the live editor MCP server already owned port 8000.

### 4.5 Change manifest and scope confirmation

Created:

- `/Game/DataAssets/ContentSets/DA_ContentSet_CoreSimulation`
- `/Game/DataAssets/ContentSets/DA_ContentSet_FiveRegionTest`

Modified and saved:

- `/Game/DataAssets/Scenarios/DA_Scenario_FiveRegionTest`
- `/Game/DataAssets/Rules/TerritoryRules/DA_TerritoryControlRules_Default`
- `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep`
- `/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel`

Renamed, moved, deleted, replaced, or newly redirected: none. Blueprint/map/external-actor saves: none. Native-schema blockers: none.

No Asset Manager scan configuration, `PrimaryAssetTypesToScan`, Project Settings, `.ini`, cook rule, async loading, loader, traversal service, registry installation/ownership, runtime Scenario activation, shadow comparison, planner/executor registry consumption, or manual-array removal was started. Manual Blueprint registration remains authoritative; Content Sets, Scenario activation metadata, and `ExecutionPriority` remain future-pipeline metadata only.

## 5. Future loader baseline

The future shadow-mode loader must resolve Scenario `Scenario.FiveRegionTest` through root `LivingWorldContentSetDefinition:DA_ContentSet_FiveRegionTest`, traverse its inclusion of `LivingWorldContentSetDefinition:DA_ContentSet_CoreSimulation`, and produce exactly the 27 non-null definitions in section 3. The legacy Resource-array null is baseline noise, not a definition and not part of the canonical set.

Canonical non-rule order is lexical semantic-ID order:

- Resources: `Food`, `FoodUpkeep`, `LaborCapacity`, `LargestPerceivedThreatLevel`, `MilitaryStrength`.
- Needs: `FoodSecurity`, `Security`.
- Goals: `ImproveSecurity`, `IncreaseFoodSupply`.
- Actions: `BasicDemoteWarrior`, `BasicGatherFoodMission`, `BasicScavengeFood`, `BasicTrainWarriors`.
- Units: `Drake`, `Scout`, `Warrior`, `Worker`.
- Stats: `Attack`, `Defense`, `FoodConsumption`, `FoodUpkeep`, `LAborOutput`, `LaborCapacity`, `MilitaryStrength`. The surprising `LAborOutput` position and spelling are deliberate reflections of the current authored ID.
  - **Correction (Phase 3C, 2026-11-24):** the registry comparator is case-insensitive (`FString` ordering), so the verified order is `... FoodUpkeep`, `LaborCapacity`, `LAborOutput`, `MilitaryStrength`. See `Phase3C_DiscoveryAndShadowLoader.md` section 4.1.
- Territory Rules: `Territory.Default`.

Canonical rule order is:

| Category | ExecutionPriority | RuleId | Primary Asset ID | Full object path |
|---|---:|---|---|---|
| Simulation Rule | 100 | `FactionFoodUpkeep` | `SimulationRuleDefinition:DA_Rule_FactionFoodUpkeep` | `/Game/DataAssets/Rules/SimRules/DA_Rule_FactionFoodUpkeep.DA_Rule_FactionFoodUpkeep` |
| Evaluation Rule | 100 | `LargestPerceivedThreatLevel` | `EvaluationRuleDefinition:DA_Eval_LargestPerceivedThreatLevel` | `/Game/DataAssets/Rules/EvaluationRules/DA_Eval_LargestPerceivedThreatLevel.DA_Eval_LargestPerceivedThreatLevel` |

The selected territory profile is `TerritoryControlRulesDefinition:DA_TerritoryControlRules_Default`; the active Geography is `WorldGeographyDefinition:DA_Geography_FiveRegionTest`. The future comparison must continue to treat multiple Evaluation Rules writing the same output Resource as invalid regardless of priority.
