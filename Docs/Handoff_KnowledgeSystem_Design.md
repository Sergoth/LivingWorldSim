# Design handoff: Knowledge system for Living World Sim

**For:** ChatGPT, doing the design work
**From:** Claude, which will implement the result in C++
**Owner and final decision maker:** Trevor
**Code state described:** commit `7108665`, 21 December 2026, Unreal Engine 5.9

## 1. What we need from you

Design the system that decides what each faction knows, how it finds things out, how that information ages and spreads, and how it changes the faction's decisions. The output is a design spec that Claude can implement without having to invent rules. Section 9 lists what the spec must contain.

Please do not write the implementation. Small struct sketches, formulas and pseudocode are welcome where they make a rule unambiguous.

You do not have the repository, so this document describes the parts that matter. If you need something it doesn't cover, ask Trevor for the file by name instead of assuming how it works. Statements here come from reading the code unless they are marked as a decision, a suggestion or an open question.

## 2. The product

Living World Sim is a content-agnostic faction AI and simulation framework for Unreal Engine. It is meant to be sold to other developers on Epic's Fab store, and it will also drive Trevor's own game, Lorebound.

A buyer should be able to describe their own resources, units, needs and actions in data assets and get sensible faction behavior, whether they are making a fantasy RPG, a space 4X or a colony sim. Orcs, food and warriors exist in the project only as test content. Framework code must never refer to them.

## 3. Decisions already made

Treat these as fixed. If you think one is a mistake, say so separately and still design to it.

1. **Factions act on deliberately incomplete information.** This is a core pillar of the product. Factions decide from what they believe, not from the true world state.
2. **Information spreads through the sim.** Knowledge moves between factions; it does not only come from a faction's own scouting.
3. **Exploration is a Knowledge need plus a curiosity bonus.** The need measures known / reachable coverage. The bonus comes from faction leader traits, so only some factions are explorers by temperament.
4. **Knowledge comes before leader traits.** Traits do not exist yet and are the next project. This design must define the hook that curiosity plugs into, and must work with no traits present.
5. **The current all-knowing behavior is intentional for now.** Factions compare themselves against every other faction because the filter that would restrict this was reserved for this system (section 6).

### Trevor's principles

- **Generic and content-agnostic.** No rule may depend on a specific resource, unit, faction type or setting.
- **No arbitrary hard rules.** Prefer costs, memory and weights over "can't do X". For example, the planner once forbade undoing a unit conversion. That was replaced by a cost that fades with time.
- **Sensible for any inputs.** It should behave reasonably with 2 factions or 200, and with strange or missing content.
- **Systematic, not one-off.** A mechanism should apply to every need or every kind of fact through data. A special case for scouting or for threats is a warning sign.
- **Verifiable headless.** Trevor judges the sim by its results and logs, not by watching it play. Every behavior needs a test that runs without rendering.
- **Independent of authoring order.** Results must not depend on the order content was registered or listed.

### Relevant project doctrine

The project's own architecture docs already set a direction. None of the following is built. It is long-term intent, so choose what belongs in the first version.

- Keep reality separate from belief. Example from the docs: true strength 100, while faction A believes about 80 at 45% confidence.
- Store knowledge as individual facts. "The site exists" is separate from "the site has lumber" and "goblins control the site".
- Give facts a confidence, and give sources a reliability.
- Lower confidence over time instead of deleting facts. Volatile facts should age faster than stable ones.
- Eventually support rumors, deception, information trade, secrecy and espionage.
- Simulate outcomes, not details, and generate detail only when it is needed.

## 4. How the sim works today

### Structure

- `ULivingWorldSimSubsystem` is the Unreal-facing entry point. It should stay thin.
- The logic lives in plain C++ services with no access to the Unreal world, so each can be tested directly.
- `FLivingWorldSimulationState` holds the mutable world: regions, districts, sites, site connections, factions and unit groups.
- Data assets hold everything a designer authors, and never hold runtime state. A validated registry loads them through Content Sets, and rejects invalid content as a whole.

### One simulated day

The step is one day. Site resources regenerate and derived stats sync for everyone. Then **each faction in turn** runs this whole sequence before the next faction starts:

1. Apply start-of-day rules, such as upkeep.
2. Refresh daily capacities.
3. Run evaluation rules, which read other factions (section 6).
4. Score needs, then goals, then actions.
5. Plan, or continue the committed plan.
6. Execute today's actions.
7. Progress multi-day actions.
8. Apply end-of-day rules.

There is no shared snapshot, so a faction later in the list sees what earlier factions did that same day.

### Needs

A need compares a **tracked resource** with a **baseline resource**:

```text
Coverage = Tracked / Baseline          (a baseline of 0 or less is treated as 1)
Pressure = (DesiredCoverage - Coverage) / DesiredCoverage
           clamped to [-MaxSurplusValue, 1]
Value    = Pressure * NeedScoreScale * UrgencyMultiplier
```

| Mechanism | What it does |
|---|---|
| Urgency multiplier | Below desired coverage, rises from 1 to `MaxUrgencyMultiplier` as coverage falls to 0, shaped by `UrgencyCurveExponent`. |
| Surplus damping | Above desired coverage, reduces the weight as the surplus grows. |
| Diminishing surplus | Optional. Extra coverage counts for less while income is stable. |
| Deficit exposure | A cost for each day spent short (below). |

```text
Exposure per day = DeficitExposureWeight * NeedScoreScale
                   * Shortfall ^ DeficitExposureExponent
                   * max(0, 1 + DeficitExposureRiskScale * RiskResourceAmount)
```

`Shortfall` is pressure clamped to 0..1. The defaults are weight 1 and exponent 2. The risk resource is optional and lets something like nearby danger make a shortage cost more. A need's value says how bad a moment is; exposure adds how long it lasts.

Needs feed goals (`UGoalDefinition`, the sum of its needs times one weight), and goals feed actions (`UActionDefinition`, weighted goal influences).

### Actions

An action can have resource costs, reservations and outputs, a duration in days, required unit tags, required unit stats, unit conversions (worker to warrior) and unit outputs (recruit a worker). Units assigned to a multi-day action are unavailable until it completes.

Two action fields exist but nothing reads them: `TargetMode` (None, Site, SiteResource, Faction, FactionSite) and `SuccessChance`. **Today no action has a target.** An action happens to the faction as a whole.

### The planner

`FHorizonPlanner` searches multi-day schedules on a copy of the faction's state and never changes the real world.

- **Horizon.** It plans 3 days by default and scores far enough ahead for multi-day actions to finish. The candidate budget is 1,024 plans, at roughly 20 ms per faction per day in an earlier measurement.
- **Score.** Utility is minus the sum of all need values.

```text
Score = (FinalUtility - StartUtility) * LastDayWeight
      + 0.25 * (WeightedAverageUtility - StartUtility)
      - sum of each day's exposure * that day's weight
      - conversion reversal costs
```

- **Time discount.** Day N has weight `0.9 ^ (N-1)`, so distant outcomes count for less.
- **Continuation scoring.** A partial plan is scored as "do this, then keep acting sensibly", not "do this, then stop".
- **Conversion memory.** Undoing an earlier unit conversion costs what that decision was judged to be worth, discounted by its age.
- **Plan commitment.** A faction follows its plan until the plan ends, an action becomes infeasible, or its needs drift more than 25% from the forecast: `sum(|actual - expected|) / max(1, sum(|expected|))`.

### Determinism

The simulation uses no random numbers. A test runs 30 days under different registration orders and requires identical results. The project has 130 automated tests, and all passed in the latest run.

## 5. What the world contains today

The test scenario has 5 regions, 15 districts, 60 sites and 112 connections with travel costs. There are 3 ordinary factions and 1 lone monster, which is also modeled as a faction.

These limits matter for scoping:

- **Units do not travel.** Groups have a `CurrentSiteId`, but no action moves them.
- **Territory does not change during a run.** Starting sites are claimed at setup. Later claiming exists only as a test helper.
- **Sites have no resources in this scenario.** The data structure exists, but the geography asset cannot author them, and gathering creates food without using a site.
- **Factions do not interact.** There is no combat, trade, diplomacy or relationship data.
- **Every faction gets every need, goal and action.** There is no per-faction selection. The `bAlwaysRelevant` flag on needs is unused.
- **Scouts exist but do nothing.** One faction starts with 2 scouts tagged `Unit.Recon`. No action uses that tag.

So the facts that actually change today are other factions' resource amounts, such as military strength. Site knowledge would affect only the Knowledge need until actions can target sites. The spec should say how it handles that.

Useful pieces that already exist: adjacency, hop distance and weighted shortest path over the site graph (`FGeographyModel`), unit locations, unit stats and gameplay tags on units.

## 6. The unused hooks this system should drive

`UEvaluationRuleDefinition` lets a faction measure the others. A rule reads one resource (`MetricDefinition`) from every other faction, combines the values with Max, Min, Sum or Average, applies a floor (`MinimumOutputValue`) and then a multiplier (`EvaluationScalar`), and writes the result to one of the faction's own resources (`OutputResource`).

The test content uses one rule: the largest military strength among other factions becomes `LargestPerceivedThreatLevel`, which is the baseline of the Security need. This is where false or missing knowledge would first change behavior.

These fields are already on the asset, and **nothing reads them**:

| Field | Intended meaning | What is missing |
|---|---|---|
| `bOnlyKnownEntities` | Consider only entities this faction knows about | Any record of what is known |
| `RequiredEntityTags`, `ExcludedEntityTags` | Filter by what the other entity is | Factions have a `FactionType` name but no gameplay tags |
| `RequiredRelationshipTags`, `ExcludedRelationshipTags` | Filter by relationship to the other entity | Relationship data of any kind |

Two constraints apply. The registry rejects two evaluation rules that write the same resource. Also, if no entity qualifies, the output is the floor value times the multiplier, so "I know of no threat" currently looks the same as "there is no threat".

## 7. Constraints your design has to deal with

These come from how the planner and needs work. They are the places where a reasonable-looking design would fail in practice.

1. **The planner must be able to foresee learning.** It chooses actions by simulating their results. Evaluation rules do not run inside that forecast, so their outputs stay frozen for the whole horizon. If scouting changes knowledge only in the real world, the planner sees no benefit and never scouts. Define the *expected* knowledge gain of an action, and how it differs from the actual result.
2. **The planner must not peek.** The expected gain cannot be calculated from hidden truth, or the forecast itself leaks information.
3. **The denominator can leak too.** "Known / reachable" needs a count of reachable things. If that is the true count, a faction knows how much it has not found. Decide whether that is acceptable, estimated, or based on the known frontier.
4. **A need nobody can satisfy still has effects.** It raises total need magnitude, which makes the 25% replanning threshold less sensitive to everything else. The lone monster already shows this: it has a permanent, unfixable food need. Decide what the Knowledge need does for factions with no way to explore.
5. **Knowledge competes with survival.** All needs add up in one score. Exploration should lose to an emergency and win when things are calm, through weights and curves and not through a rule.
6. **New information should cause replanning when it matters.** During a committed plan, only need drift or an infeasible action triggers an early replan. Say whether that is enough when a faction learns something important.
7. **Decay must be visible to the forecast.** The forecast applies start-of-day rules but not end-of-day rules. If knowledge ages, say when, and whether the planner anticipates it.
8. **Order within a day matters.** Since factions act in sequence, define when observation and sharing happen, so that a faction's place in the list gives no information advantage.
9. **Results must be deterministic.** If you want uncertainty or error in reports, specify a seeded, reproducible source. Merging facts from several sources needs a tie-break that does not depend on order.
10. **It has to scale.** Storing every fact for every faction grows quickly. Give expected sizes and a way to bound them, for example for 50 factions and 1,000 sites.
11. **It has to be saveable.** Knowledge belongs in `FLivingWorldSimulationState`. Facts need timestamps, but the current day counter lives in the subsystem, so the spec should assume a day value moves into that state.

### A worked example

The existing need formula can already express a Knowledge need. Suppose a faction knows 6 of 60 reachable things and the desired coverage is 0.5:

```text
Coverage = 6 / 60 = 0.1
Pressure = (0.5 - 0.1) / 0.5 = 0.8
Value    = 0.8 * 100 = 80          (NeedScoreScale 100, no urgency)
Exposure = 1 * 100 * 0.8^2 = 64 per day
```

So the Knowledge need probably does not need new scoring math. What is missing is something generic that produces the "known" and "reachable" amounts as resources, both in the real world and in the forecast.

## 8. Open design questions

Please recommend an answer to each, with a short reason and the main alternative. Flag the ones where Trevor's preference should decide.

**What is known**

1. What is a fact? Is it an entity, or an entity plus an attribute with a value? What is the smallest structure that covers sites, factions and resource amounts, and can later cover relationships and events?
2. Does version one include confidence, wrong values, or both? Or only known/unknown plus age?
3. What does a faction know at the start of a scenario, and how does a designer set it?
4. Does a faction always know its own state perfectly?

**How it is learned**

5. What passively reveals information? Consider unit presence, owned sites, adjacency and unit stats such as a sight range.
6. What does an exploration action look like in data? Should it use the unused `TargetMode`, or stay untargeted in version one and let the system choose what is discovered?
7. If actions become targeted, how do we stop 60 possible sites from overwhelming a planner that considers only a few actions at each step?
8. Do units have to travel for this to be worthwhile, or can version one treat distance as duration or cost?

**How it ages and spreads**

9. How does confidence or usefulness fall with time, and where is volatility set: per resource, per kind of fact, or both?
10. How does information move between factions before relationships exist? Consider proximity, contact, connections between sites and travel cost.
11. How do reliability and detail change as information is passed along? How do we prevent two factions from repeating the same rumor to each other and raising its confidence?
12. What happens when a new report contradicts an old one?

**How it affects decisions**

13. When an evaluation rule uses believed values, how should confidence and age count? Should an uncertain threat be discounted, treated cautiously, or left to a future risk-tolerance trait?
14. How does "unknown" differ from "zero"? How should a faction behave when it suspects there are threats it has not found?
15. What exactly counts toward coverage: sites only, or factions and attributes too? Do important or stale facts count differently?
16. Is there one Knowledge need, or can designers define several, such as geography and rivals?
17. Where does the curiosity bonus apply? Options include need weight, desired coverage and expected gain. What is the neutral value when a faction has no leader traits?

**Product**

18. What is the smallest setup a buyer needs to get value? What happens to existing content that defines no knowledge at all? We suggest that it keeps behaving exactly as it does now.
19. What should be extendable from Blueprint, and which defaults should ship?

## 9. What to send back

One Markdown document that Claude can implement from, containing:

1. **Summary.** The design in under a page, including what is deliberately left out of version one.
2. **Concepts and data model.** Each runtime structure and data asset with field names, types, defaults and purpose. State which existing assets gain fields.
3. **Rules and formulas.** Learning, aging, merging, spreading, coverage, expected gain and the curiosity hook, with edge cases such as zero, missing and unreachable.
4. **Order of operations.** Where each step goes in the daily sequence in section 4.
5. **Planner integration.** What the forecast knows, how an action's expected gain is represented, and what triggers replanning.
6. **Evaluation rule behavior.** Exact semantics for `bOnlyKnownEntities` and the entity tag filters. Say what the relationship filters should do until relationships exist.
7. **Worked examples.** At least three with numbers: a faction deciding to scout, a faction acting on outdated information, and information passing through a third faction. Make at least one of them non-fantasy to show the design is generic.
8. **Test plan.** Headless tests with setup and expected result, plus the numbers a 20 to 50 day run should log so Trevor can judge the behavior.
9. **Implementation stages.** Small steps that each compile, pass tests and leave the sim working. The first stage should visibly change behavior.
10. **Answers to section 8**, and a short list of decisions that need Trevor.

### How we will judge it

- With the feature unused, existing scenarios give the same results as before.
- With it on, two factions with different knowledge make different, explainable choices in the same situation.
- A faction with unmet basic needs does not explore itself to death, and a comfortable one does not ignore the unknown forever.
- Information a faction never received never influences it, including through the planner.
- A designer can add a new kind of thing to know about without changing C++.
- Every rule can be explained without naming any test content.

## Appendix A: key types

Abbreviated from the source. Comments are added here.

```cpp
struct FResourceState            // one per resource per faction
{
    UResourceDefinition* Resource;
    FName ResourceId;
    float CurrentAmount, DesiredAmount, Trend;
};

struct FFactionInstanceState
{
    FName FactionId, FactionType;
    FString FactionName;
    TArray<FResourceState> Resources;
    TArray<FFactionNeedState> Needs;
    TArray<FFactionGoalState> Goals;
    TArray<FFactionActionState> Actions;
    TArray<FActiveFactionAction> ActiveActions;   // multi-day actions in progress
};

struct FFactionPlanningState     // the copy the planner simulates on
{
    FName FactionId;
    TArray<FResourceState> Resources;
    TArray<FFactionNeedState> Needs;
    TArray<FFactionGoalState> Goals;
    TArray<FFactionActionState> Actions;
    TArray<FWorldUnitGroupState> UnitGroups;      // this faction's units only
    TArray<FResourceState> ReservedResources;
    TArray<FActiveFactionAction> ActiveActions;
};

struct FWorldUnitGroupState
{
    FName GroupId, OwningFactionId, UnitTypeId, CurrentSiteId;
    float Count;
    bool bCanAttack;
    float AttackStrength, DefenseStrength;
};

struct FSiteState
{
    FName SiteId, ParentDistrictId, OwningFactionId;
    FText DisplayName;
    FVector2D GraphPosition;     // for display only, not a travel distance
    float ControlPercent, ThreatLevel;
    bool bIsCleared;
    TArray<FSiteResourceState> LocalResources;
};

struct FSiteConnectionState
{
    FName FromSiteId, ToSiteId;
    ESiteConnectionType ConnectionType;   // Path, Road, Trail, Crossing, Tunnel, Portal
    float TravelCost;
    bool bBidirectional, bEnabled;
};
```

## Appendix B: where things live

Paths are under `Source/LivingWorldSim/`. Ask Trevor for any of these if you need the full text.

| Topic | File |
|---|---|
| Need, action, goal and evaluation rule assets | `Public/Data/NeedDefinition.h`, `ActionDefinition.h`, `GoalDefinition.h`, `EvaluationRuleDefinition.h` |
| Need, goal and action scoring | `Private/Simulation/PlanningEvaluation.cpp` |
| Forecasting | `Public/Simulation/PlanningModel.h`, `Private/Simulation/PlanningModel.cpp` |
| Planner search, commitment and memory | `Public/Simulation/HorizonPlanner.h`, `Private/Simulation/HorizonPlanner.cpp` |
| Evaluation rules at runtime | `EvaluateFactionEvaluationRules` in `Private/Subsystems/LivingWorldSimSubsystem.cpp` |
| Daily order | `Private/Simulation/DailySimulationRunner.cpp` |
| Site graph queries | `Public/Simulation/GeographyModel.h` |
| World state | `Public/Types/SimulationState.h` |
| Scenario setup | `Public/Data/ScenarioDefinition.h`, `Private/Simulation/ScenarioModel.cpp` |

The most useful design docs are `Docs/AI_CONTEXT/00_ProjectDoctrine.md` and section 6, "Information & Knowledge", of `Docs/AI_CONTEXT/02_CurrentArchitecture.md`. The `AI_CONTEXT` docs do not yet describe the December planner work, so where they differ from this document on planning, use this one.
