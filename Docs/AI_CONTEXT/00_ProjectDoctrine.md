# LivingWorldSim Project Doctrine

This document defines the core architectural and design principles that govern LivingWorldSim.

When evaluating solutions, making implementation decisions, or proposing architectural changes, these principles should take precedence over convenience, short-term optimization, or project-specific assumptions.

---

## Purpose

LivingWorldSim exists to create a reusable simulation framework capable of driving believable entities, groups, factions, and worlds.

The framework should remain useful across multiple genres and settings without requiring modification of core systems.

The project is intended to support both the development of Lorebound and potential future marketplace distribution.

---

## Core Philosophy

### Build Systems, Not Content

The framework should provide tools and systems rather than game-specific content.

Framework code should define how simulation works, not what is being simulated.

Examples:

Good:

* Resource system
* Need system
* Goal system
* Action system
* Faction system

Avoid:

* Orc system
* Human system
* Farming system
* Kingdom system

Content should be created through data rather than hardcoded into systems.

---

### Content-Agnostic First

The framework should not assume:

* Fantasy settings
* Science fiction settings
* Specific races or species
* Specific resources
* Specific economies
* Specific combat systems

If a feature only works for one type of game, the design should be reconsidered.

---

### Data Over Code

Whenever practical, designers should be able to create new content without modifying C++.

New content should be introduced through:

* Data Assets
* Gameplay Tags
* Configuration Assets
* Blueprint Extensions

Adding a new faction, resource, need, goal, or action should not require modifying framework source code.

---

### Source-Agnostic Simulation Data

LivingWorldSim systems should not assume that simulation data was manually authored.

Core systems should be able to consume valid simulation data from multiple sources, including:

- Procedural generation
- Hand-authored assets
- Runtime systems
- Save files
- External content packs

The origin of the data should not determine how the simulation behaves.

### Designer-Facing Architecture

The framework should be usable by designers who are not programmers.

Complex implementation details should remain inside systems while exposing intuitive interfaces to content creators.

Systems should favor clarity and usability over technical elegance alone.

---

### Progressive Complexity

Every LivingWorldSim framework should be easy to use for the first time and give experienced designers control over how it works. Apply this principle to new systems and extensions across all architectural pillars.

Designers should be able to start small and keep their work as their needs grow.

1. **Start with defaults.** A common use case should work with minimal setup. Offer a palette of named presets where designers would otherwise need to assemble several rules.
2. **Tune a preset.** Expose the choices designers most often change first. Explain what each choice affects and let designers inspect the effective settings.
3. **Create and share rules.** Let designers combine, customize, save and share presets using the same data available to the framework's own authors. A supplied preset should be a starting point they can adapt.
4. **Extend behavior.** Provide Blueprint and C++ extension points where the available rules cannot express a new behavior.

Keep advanced options optional. Make dependencies visible when a designer opts in. A designer should be able to explain a result, trace it to its contributing rules and change one part without rebuilding the rest.

For example, a designer can create a fixed trait, choose a decay preset later, then customize the decay curve while keeping the same trait and its existing uses.

---

### Blueprint Extensibility

Core simulation systems may be implemented in C++, but extension points should be exposed to Blueprint whenever practical.

Blueprints should allow designers to:

* Create content
* Extend behaviors
* Configure systems
* Prototype features

without modifying framework code.

---

### Modular Design

Systems should have clear responsibilities and limited coupling.

Large monolithic classes should be avoided.

When a class becomes responsible for multiple independent concerns, consider splitting responsibilities into focused components or subsystems.

Maintainability should be prioritized over minimizing file count.

---

### Scalability Over Short-Term Convenience

Avoid solutions that work only for current project size.

Systems should be designed to accommodate:

* Additional resources
* Additional needs
* Additional goals
* Additional actions
* Additional factions
* Additional world entities

without requiring significant architectural changes.

---

### Simulation First

LivingWorldSim prioritizes simulation consistency over gameplay convenience.

Gameplay systems should ideally emerge from simulation state rather than bypassing it.

Exceptions may exist for performance, usability, or project-specific requirements, but simulation-driven solutions should generally be preferred.

---

### Marketplace Readiness

When evaluating solutions, prefer approaches that increase reusability.

Framework systems should avoid assumptions that only make sense within Lorebound.

The project should be capable of serving as a standalone simulation framework.

---

## Simulation Philosophy

### Information Is Not Perfect

Simulation entities should not possess perfect information.

Knowledge should be limited by:

* Observation
* Communication
* Intelligence gathering
* Memory

The player should also operate with incomplete information whenever practical.

---

### Simulate Outcomes, Not Details

The simulation should focus on meaningful outcomes rather than modeling every individual activity.

Examples:

Good:

* Daily resource production
* Territory control changes
* Faction expansion
* Economic growth

Avoid:

* Simulating every individual swing of a pickaxe
* Simulating every individual farm task
* Simulating every NPC every second

Use abstraction when it produces similar gameplay outcomes at lower cost.

---

### Uncertainty, Influence, and Gradual Change

The simulation should favor uncertainty, influence, and gradual change over perfect information, binary state transitions, and instantaneous outcomes.

Strategic actors should operate with incomplete information whenever practical.

Examples:

* Knowledge must be acquired.
* Intelligence may be outdated.
* Reports may be incomplete.
* Observations may be localized.

Likewise, control and ownership should generally exist on a spectrum rather than as binary states.

Examples:

* Influence can exist without ownership.
* Multiple stakeholders may share a location.
* Territorial control may shift gradually over time.
* Strategic presence may provide benefits without full control.

This philosophy supports more believable world simulation, richer strategic decision making, and stronger emergent narrative opportunities.

Systems should generally prefer:

* Partial information over omniscience.
* Influence over binary ownership.
* Gradual transitions over instantaneous state changes.
* Emergent outcomes over scripted outcomes.

Exceptions may exist where simplicity or gameplay requirements justify alternative approaches.


### Generate Detail On Demand

Information should be generated when needed.

Examples:

* NPC statistics generated upon encounter.
* Encounter groups generated when relevant.
* Local details derived from faction state.

The simulation should avoid maintaining unnecessary detail that is never observed.

---

### Multiple Valid Playstyles

The framework should support:

* Solo play
* Group play
* Leadership play
* Mercenary play
* Faction play
* Alternate species starts

Core systems should avoid assumptions about how players choose to engage with the world.

---

## Decision Hierarchy

When evaluating competing solutions, prioritize in roughly this order:

1. Correctness
2. Maintainability
3. Extensibility
4. Designer Usability
5. Reusability
6. Performance
7. Convenience

Performance matters, but should not be used to justify premature optimization or brittle architecture.

Optimize when a measurable problem exists.

---

## Anti-Patterns

Avoid:

* Hardcoded gameplay assumptions
* Hardcoded faction types
* Hardcoded resource types
* Monolithic manager classes
* Special-case logic for specific content
* Premature optimization
* Hidden designer dependencies
* Framework behavior dependent on Lorebound-specific content

If a proposed solution violates these principles, an alternative should be considered before implementation.

---

## Long-Term Goal

The long-term objective is to create a robust, reusable, designer-friendly simulation framework capable of driving living worlds across multiple genres while remaining practical for independent development and future commercialization.
