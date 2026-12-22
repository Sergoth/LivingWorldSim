# Claude handoff | Actor traits AT1

**Project** — LivingWorldSim, UE 5.9. Reviewed against `47fd80a` on 2026-12-22. Check the current checkout before planning changes.

**Assignment** — Scope the first usable release of the [Actor Trait System](ActorTraitSystem_Design.md#implementation-phases). The decisions in T1–T11 describe the full direction. The AT1 defaults below are proposals for review. Follow the [project workflow](AI_CONTEXT/01_DevelopmentWorkflow.md) for architecture approval before implementation.

## The outcome

A designer gives a faction a personal trait and attaches two independent packages. A group can revise one shared package and change several recipients' behavior. The designer can inspect why one faction chose to survey while another gathered resources. Removing that package leaves personal traits and other grants intact.

Use the project's [required reading order](AI_CONTEXT/README_FOR_AI.md) and [Knowledge architecture](KnowledgeSystem_Architecture.md). Check actual source wherever older architecture notes differ. Preserve the existing documentation changes in this workspace.

## Proposed AT1 defaults

| Area | First delivery |
|---|---|
| Authoring | Start with an empty personal bank and no attachments. Let designers define fixed traits and packages in data, assign them at scenario start and inspect or change them through the existing façade. Provide one reusable example. No evolution setup is required. |
| Identity | Keep the model usable by any actor. Connect factions first. Track the source of each grant separately from the trait definition. Distinct issuers can use the same definition independently. |
| Packages | Support any number of explicit attachments. Treat repeat attachment of the same grant as idempotent. A group can create or update its distributed package in runtime state without mutating an authored asset. Apply changes to all current recipients together before the next decision. New members receive the latest version. Detachment removes only that source. |
| Effects | Support fixed numeric modifiers identified by a designer-defined target. An unconditional modifier and a simple condition on the recipient's own trait presence are sufficient. Test presence against attached or personal entries before evaluating effects to avoid circular dependencies. |
| Stacking | Sum distinct eligible flat contributions in stable source order. Preserve individual contributions for inspection and removal. Multiple independent grants may use the same definition. Defer percentages, competing overrides, strongest-wins and timed policies. |
| First consumer | Use scenario curiosity as the base. Add eligible contributions, then clamp the result once to the existing 0–1 range. Never overwrite the base. Keep the generic resolver independent of curiosity and Knowledge. A second arbitrary modifier target should resolve in a direct test without a new gameplay system. |
| Planning | Use one consistent effective curiosity value across the live need, exploration view and copied forecast for a decision. Reconsider a remaining commitment at the next planning boundary if the effective value driving a Knowledge need changes. A source change with an identical result should not itself force replanning. Existing in-progress actions continue. |
| Inspection and persistence | Show the base, each source, condition result, contribution and final value to the designer. Keep private data out of other actors' planning inputs. Save and restore runtime grants, revisions and attachments by stable identity. Explain compatibility with existing saves before changing the schema. |

For a concrete example, give two recipients base curiosity 0.20, a personal +0.10 and a separate package worth +0.15. A shared package worth +0.25 brings each to 0.70. Revise it to +0.40 and both reach 0.85. Detaching the first recipient returns it to 0.45 while the second remains at 0.85. These values illustrate arithmetic only. Use the existing exploration test for the behavioral comparison.

## Where to verify the integration

* [Scenario initialization](../Source/LivingWorldSim/Private/Simulation/ScenarioModel.cpp) copies authored curiosity into faction state. Check the current definition registry and scenario activation path before choosing how to author traits.
* [Knowledge façade](../Source/LivingWorldSim/Private/Simulation/KnowledgeFacade.cpp) sets the need multiplier. [Exploration](../Source/LivingWorldSim/Private/Simulation/KnowledgeExploration.cpp) also uses curiosity when building the view. Keep both consistent and avoid applying a bonus twice.
* [Planning evaluation](../Source/LivingWorldSim/Private/Simulation/PlanningEvaluation.cpp) and the [horizon planner](../Source/LivingWorldSim/Private/Simulation/HorizonPlanner.cpp) use need scores and commitments. Keep dynamic lookups and authoritative changes out of hypothetical plans.
* [Simulation saves](../Source/LivingWorldSim/Public/Types/SimulationSave.h) include the simulation state and ongoing plan commitments. Check validation and restore as well as serialization.

## Evidence for accepting AT1

1. Existing scenarios with no traits behave as before, including Knowledge disabled, zero curiosity weight and existing nonzero scenario curiosity.
2. Demonstrate the two-recipient example, duplicate attachment, reversed attachment order, a late joiner and an unrelated issuer sharing a definition. A failed update leaves the previous valid state intact.
3. Reuse the [exploration close choice](../Source/LivingWorldSim/Private/Tests/LivingWorldKnowledgeExplorationTests.cpp). With the same evidence, compare a base of zero plus a package granting one against authored curiosity of one. Scores and choices should match. Removing the package restores the base under equivalent starting conditions.
4. Show that repeated forecasts leave real traits, packages and knowledge unchanged. Test a commitment across both a meaningful change and an equivalent replacement.
5. Save after a package change, restore, then compare the next decision and subsequent detachment with an uninterrupted run. Include a direct test using a trait holder without a faction planner.
6. Report build and test results, any unverified cases, the designer workflow and deviations from these proposals. Update the implementation status only for behavior demonstrated.

## Stop at AT1

Break AT1 into construction checkpoints as needed. Leave timers, exposure, full stacking, learned outcomes, hidden-world conditions, new investigation scoring, leadership, delayed distribution and individual population simulation for later deliveries. Record any dependency that would expand scope before adding it.
