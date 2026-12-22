# LivingWorldSim AI Context Entry Point

This folder contains project context for AI assistants working on LivingWorldSim.

Before giving architecture advice, generating code, editing files, or proposing refactors, read the documents in this folder first.

## Required Reading Order

1. `00_ProjectDoctrine.md`
2. `01_DevelopmentWorkflow.md`
3. `02_CurrentArchitecture.md`
4. `04_ImplementationArchitecture.md`
5. `03_Roadmap.md`

If advice conflicts with Project Doctrine, the Doctrine takes precedence.

Additional context documents should be read as needed.

For actor traits, use the [design interview decisions and scope](../ActorTraitSystem_Design.md) and [what is built so far](../ActorTraitSystem_Architecture.md). For current Knowledge behavior, see the [Knowledge architecture](../KnowledgeSystem_Architecture.md).

The completed phase-by-phase architectural history is recorded in
`ArchitecturalRefactorChangelog.md`.

---

## Project Summary

LivingWorldSim is an Unreal Engine 5 project focused on building a content-agnostic, data-driven AI and faction simulation framework.

The long-term goal is to create a reusable simulation architecture that can support multiple game genres, including RPGs, survival games, RTS games, 4X games, grand strategy games, and systemic sandbox games.

LivingWorldSim is being developed as a standalone project before eventual integration into Lorebound. The simulation framework should remain reusable and independent of any specific game setting whenever practical.

---

## Core Design Priorities

The project should remain:

* Content-agnostic
* Data-driven
* Designer-facing
* Blueprint-extensible
* Marketplace-friendly
* Modular
* Scalable
* Genre-agnostic

Framework systems should avoid hardcoded assumptions about specific factions, races, resources, locations, gameplay loops, or narrative settings.

---

## Important Rules For AI Assistants

Apply [Progressive Complexity](00_ProjectDoctrine.md#progressive-complexity) to every framework proposal. Describe the simplest useful setup first, then how designers can tune presets, create reusable rules and extend behavior. Keep advanced configuration optional and make results explainable.

Do not assume missing code. Inspect relevant files before making implementation recommendations.

Do not hardcode specific factions, species, resources, or gameplay concepts into framework systems.

Treat example content such as Red-Tusk Orcs, Ash-Banner Orcs, Human Survivors, Food, and MilitaryStrength as test content rather than framework concepts.

Prefer generic systems over game-specific solutions.

Prefer Data Assets, Gameplay Tags, interfaces, subsystems, and extensible architecture where appropriate.

Preserve the project's long-term marketplace and reuse goals.

Fix root causes instead of patching individual edge cases whenever possible.

When multiple solutions are available, favor solutions that improve maintainability, extensibility, and designer usability.

---

## Development Workflow Summary

Before generating code:

1. Review the relevant existing files.
2. Summarize the current implementation.
3. Propose the intended architectural change.
4. Wait for approval before major changes.
5. Make one focused change set at a time.
6. Provide complete file or function replacements.
7. Avoid unrelated refactors.
8. Compile and test between checkpoints whenever practical.

---

## High-Level Simulation Model

The simulation is built around generic concepts rather than hardcoded gameplay systems.

Current high-level flow:

Faction
→ Needs
→ Goals
→ Actions
→ Simulation Results

Example concepts currently used by the project include:

Resources:

* Food
* MilitaryStrength

Needs:

* FoodSecurity
* Security

Goals:

* IncreaseFoodSupply
* ImproveSecurity

Actions:

* GatherFood
* TrainWarriors

These examples are not framework assumptions and may change over time.

---

## Current State Disclaimer

Current implementation details, architecture, subsystem responsibilities, and roadmap priorities evolve over time.

Always consult the latest versions of:

* `01_DevelopmentWorkflow.md`
* `02_CurrentArchitecture.md`
* `03_Roadmap.md`

before making implementation recommendations.

Do not assume that information contained in this file represents the current state of the codebase.

---

## Purpose Of This Context Pack

This context pack exists to provide persistent project knowledge that can be shared between:

* Human developers
* AI assistants
* Local LLM systems
* MCP-enabled development tools
* Future contributors

The context pack should be treated as part of the project's documentation and maintained alongside the codebase.
