# LivingWorldSim Current Architecture

This document describes the current architecture of LivingWorldSim as it exists today.

Unlike Project Doctrine, this document is expected to evolve alongside the codebase and should be updated whenever major architectural changes occur.

This document describes current implementation, active architectural direction, and the intended relationships between major simulation systems.

The architectural pillars are expected to remain relatively stable.

Individual implementations may change significantly as the project evolves, but new systems should generally fit within the existing pillar structure rather than introducing entirely new conceptual foundations.

---

# Implementation Status Definitions

### Implemented

The system currently exists and is functional within the project.

### Partially Implemented

The system exists in some form but remains under active development.

### Planned

The system is part of the intended architecture but is not yet implemented.

---

# Architectural Overview

LivingWorldSim is a content-agnostic world simulation framework.

The framework is designed to support simulation-driven games across multiple genres, scales, and settings.

The architecture prioritizes:

* Data-driven design
* Content agnosticism
* Designer configurability
* [Progressive Complexity](00_ProjectDoctrine.md#progressive-complexity) across all ten pillars
* Emergent behavior
* Imperfect information
* Multi-level abstraction
* Long-term maintainability

## Runtime Implementation Boundary

The runtime implementation uses a thin Unreal-facing façade over plain C++
simulation services.

`ULivingWorldSimSubsystem` owns Unreal lifecycle integration, reflected
Blueprint entry points, configuration, and the authoritative
`FLivingWorldSimulationState` aggregate. It does not own the algorithms for
horizon planning, action effects and execution, daily scheduling, graph
queries, territory control, resource access, ID allocation, unit rules, or
scenario-state conversion.

Those algorithms live under `Public/Simulation` and `Private/Simulation` as
plain C++ models, runners, planners, and executors. They accept explicit state
and definition inputs and do not depend on `UWorld` or the subsystem. This is
the required direction for new simulation behavior.

See `04_ImplementationArchitecture.md` for the current file map, dependency
rules, testing seams, and migration status.

The simulation is built around a set of core architectural pillars which represent the fundamental concepts required to model a living world.

---

# Core Architectural Pillars

The following pillars represent the foundational concepts of the framework.

All major systems should derive from one or more of these pillars.

1. Data & Representation
2. Time & Simulation
3. Geography & Spatial Structure
4. Resources & Value
5. Actors
6. Information & Knowledge
7. Rights & Influence
8. Decision Making & Planning
9. Conflict & Resolution
10. Events & World Evolution

---

# 1. Data & Representation

**Status:** Implemented / Active Development

---

## Purpose

The Data & Representation pillar answers the question:

> What exists within the simulation, and how is that information represented?

This pillar defines how simulation state is created, stored, loaded, modified, and communicated between systems.

LivingWorldSim is fundamentally data-driven.

Simulation systems should consume data rather than depend on hardcoded content.

The framework is intentionally designed so that the source of data is largely irrelevant to simulation behavior.

A faction generated through a PCG system should be treated the same as a faction created manually by a designer.

A site loaded from a save file should be treated the same as a site generated at runtime.

Simulation systems should operate on valid simulation data regardless of where that data originated.

---

## Core Concepts

### Data-Driven Architecture

Simulation behavior should be defined through data whenever practical.

Framework systems should provide rules and processing logic.

Content should primarily be provided through data.

The goal is to minimize situations where new content requires modification of framework code.

---

### Source-Agnostic Data

The framework should not assume a specific content creation workflow.

Simulation data may originate from:

* Data Assets
* PCG Systems
* Runtime Generation
* Save Files
* Handcrafted Content
* External Content Packs
* Future Data Sources

Simulation systems should generally remain unaware of how content was originally created.

---

### Separation of Systems and Content

Framework systems define:

* Rules
* Behaviors
* Relationships
* Processing

Content defines:

* Specific factions
* Specific resources
* Specific locations
* Specific events
* Specific settings

This separation is essential for maintaining content agnostic architecture.

---

### Designer Ownership

Whenever practical, content creation should occur through editor-accessible workflows rather than requiring source code modifications.

The framework should empower designers to create and modify content without requiring programming knowledge.

Under [Progressive Complexity](00_ProjectDoctrine.md#progressive-complexity), a designer should be able to start with defaults, tune a reusable preset and eventually author a custom rule within the same system. Presets and custom definitions that express the same settings should produce the same simulation behavior, whatever their source.

---

## Systems

### Data Asset Framework

**Status:** Implemented

Provides data-driven definitions for simulation concepts.

Current examples include:

* Resource Definitions
* Need Definitions
* Goal Definitions
* Action Definitions

The Data Asset framework serves as the primary method of defining simulation content.

---

### Gameplay Tag Integration

**Status:** Implemented

Provides categorization, filtering, relationship management, and extensibility across simulation systems.

Gameplay Tags are used to avoid hardcoded content relationships whenever possible.

---

### Source-Agnostic Simulation Data

**Status:** Partially Implemented

Defines the architectural expectation that simulation systems consume data regardless of source.

Current implementation primarily utilizes Data Assets.

Future implementations will expand support for additional data sources.

---

### Save State Representation

**Status:** Planned

Provides persistent storage of simulation state.

The framework should support reconstruction of world state from saved data.

---

### Content Pack Integration

**Status:** Planned

Supports adding new content without modifying framework code.

Examples may include:

* New factions
* New resources
* New event libraries
* New world generation rules
* New simulation content packs

---

### Runtime Data Generation

**Status:** Planned

Supports creation of simulation content during gameplay.

Examples:

* Generated factions
* Generated sites
* Generated resources
* Generated events

---

### PCG Integration

**Status:** Partially Implemented

PCG is considered a first-class data source.

Procedural systems may generate:

* World structures
* Regions
* Districts
* Sites
* Resource distributions
* Factions
* NPC populations
* Events

Simulation systems should consume generated content without requiring specialized logic.

---

## Current Implementation

Current implementation focuses on establishing a fully data-driven foundation for faction simulation.

The framework currently relies heavily on Data Assets and Gameplay Tags.

Resources, Needs, Goals, and Actions are defined through data rather than hardcoded systems.

This approach allows new simulation content to be introduced without modifying core framework logic.

The current implementation intentionally prioritizes flexibility and extensibility over feature completeness.

---

## Planned Evolution

Future development will expand the number of supported data sources while maintaining source-agnostic simulation behavior.

Major planned areas include:

* Expanded PCG integration
* Runtime content generation
* Save/load architecture
* Content pack support
* Designer-facing authoring tools
* Additional data-driven simulation definitions

The long-term goal is for all major simulation content to be represented through data rather than code.

---

## Relationships To Other Pillars

### Geography & Spatial Structure

Geographic structures are represented through data.

Worlds, Regions, Districts, and Sites may be generated, authored, loaded, or modified through data-driven systems.

---

### Resources & Value

Resources are defined through data-driven resource definitions.

---

### Actors

Actor definitions, configurations, and initialization data originate from this pillar.

---

### Information & Knowledge

Knowledge systems ultimately store and operate on represented data.

---

### Rights & Influence

Rights, influence relationships, and stakeholder systems require data representations of ownership, claims, permissions, and obligations.

---

### Decision Making & Planning

Decision systems consume data generated and maintained by other pillars.

---

### Conflict & Resolution

Conflict systems require access to represented simulation state.

---

### Events & World Evolution

Events are represented, generated, stored, and processed through data-driven systems.

---

# 2. Time & Simulation

**Status:** Implemented / Active Development

---

## Purpose

The Time & Simulation pillar answers the question:

> When does change occur within the world?

This pillar defines how simulation state advances over time, how frequently systems update, how simulation time is represented, and how different layers of simulation interact.

LivingWorldSim is designed around the principle that not all systems require the same level of simulation detail or update frequency.

The framework intentionally supports multiple levels of abstraction operating simultaneously.

This allows large worlds to be simulated efficiently while still supporting detailed simulation where it provides meaningful value.

---

## Core Concepts

### Simulation Time

Simulation time represents meaningful world progression rather than frame progression.

The framework generally prioritizes simulation updates based on world significance rather than real-time execution.

Examples:

* Day advancement
* Seasonal progression
* Economic cycles
* Strategic planning periods
* Event triggers

The exact time unit should remain configurable by content creators.

---

### Time Representation

The framework separates simulation time from real-world time.

Simulation time may progress independently of real-world time.

Designers should be able to define how simulation time maps to real-world time.

Examples:

* One real-world second = one simulation second
* One real-world second = one simulation minute
* One real-world minute = one simulation hour
* One player turn = one simulation day

The framework should support arbitrary mappings between simulation time and real-world time.

Examples:

* Accelerated day/night cycles
* Grand strategy time compression
* City-builder fast-forward systems
* Turn-based progression
* Pausable real-time simulation

---

### Temporal Agnosticism

The framework should not assume a specific gameplay time model.

LivingWorldSim is designed to support:

* Real-Time
* Pausable Real-Time
* Turn-Based
* Hybrid Systems
* Accelerated Simulation
* Variable Time Scales

Simulation systems should operate on simulation time rather than frame time whenever practical.

This allows the same simulation architecture to support multiple game genres and gameplay styles without requiring fundamental system changes.

Questions such as real-time progression, turn-based progression, pausable simulation, time compression, and day-length scaling are considered content-layer decisions rather than framework-layer decisions.

The simulation should operate correctly regardless of how simulation time is presented to the player.

---

### Multi-Layer Simulation

LivingWorldSim separates simulation into multiple layers of abstraction.

Different layers may operate at different levels of detail and update frequencies.

Examples include:

* Strategic Simulation
* Operational Simulation
* Tactical Simulation
* Local Simulation
* Player-Adjacent Simulation

The framework should support transitions between these layers without requiring separate simulation architectures.

---

### Generate Detail On Demand

The framework follows the doctrine principle:

> Generate Detail On Demand.

Systems should not maintain maximum simulation fidelity at all times.

Higher-fidelity simulation should only occur when additional detail provides meaningful value.

Examples:

* NPCs generated when encountered.
* Detailed combat generated when relevant.
* Site-level activity abstracted when distant.
* Faction populations represented statistically until needed.
* Strategic conflicts represented abstractly until escalation requires additional detail.

This approach supports large-scale simulation while maintaining performance.

---

### Deferred Detail Reconciliation

The framework may defer detailed simulation until the detail becomes relevant.

When a location, actor, or system transitions from background simulation to foreground simulation, the framework may reconcile detailed state from macro-level history.

This allows the simulation to preserve causal continuity without continuously simulating every detail.

Examples:

- A settlement damaged by a raid may generate burned buildings when the player returns.
- A key NPC may receive mood, memory, injury, or death state based on recent macro events.
- A road may become blocked after a regional disaster.
- A resource site may show depletion after repeated extraction.
- A district affected by corruption may generate local hazards when entered.
- A faction-occupied site may spawn guards, patrols, banners, or defenses based on current macro control.

The goal is for foreground detail to feel consistent with background history without requiring every foreground detail to exist at all times.

---

### Background vs Foreground Simulation

The framework distinguishes between:

#### Background Simulation

Abstract simulation occurring outside direct player interaction.

Examples:

* Resource production
* Population growth
* Territory shifts
* Strategic planning
* Economic activity
* Political activity

#### Foreground Simulation

Detailed simulation occurring within areas of interest.

Examples:

* NPC behavior
* Local combat
* Interactive encounters
* Immediate world interactions
* Player-facing systems

The transition between these layers is a major architectural goal of the framework.

---

## Systems

### Daily Simulation Tick

**Status:** Implemented

The current simulation advances through daily updates.

Each tick represents a meaningful progression of world state.

Current systems include:

* Resource updates
* Need evaluation
* Goal selection
* Action assignment

This serves as the foundation of the current faction simulation.

---

### Macro Simulation Layer

**Status:** Implemented / Active Development

Handles large-scale strategic simulation.

Current responsibilities include:

* Faction state evaluation
* Resource changes
* Goal generation
* Action selection

Future systems will expand macro-level simulation significantly.

---

### Micro Simulation Layer

**Status:** Planned

Handles detailed simulation of active areas.

Examples include:

* Unit behavior
* Detailed encounters
* Local combat
* Site interactions

Micro simulation is expected to operate on a much shorter update cadence than macro simulation.

---

### Deferred Detail Reconciliation System

**Status:** Planned

Generates or updates foreground-level details from background simulation state when additional fidelity is required.

This system may reconcile:

- NPC state
- Site condition
- Terrain changes
- Resource depletion
- Local hazards
- Faction presence
- Environmental damage
- Local rumors
- Recent event traces

This system supports the transition between macro simulation and micro simulation.

---

### Simulation Fidelity Transitions

**Status:** Planned

Provides mechanisms for transitioning between abstract and detailed simulation.

Examples:

* Abstract faction member → generated NPC
* Statistical site population → individual units
* Strategic conflict → detailed encounter
* Abstract economic activity → localized transactions

This system is essential to maintaining scalability.

---

### Simulation Time Control

**Status:** Planned

Provides control over simulation progression.

Examples:

* Pause
* Resume
* Fast Forward
* Slow Motion
* Variable Time Multipliers
* Turn Advancement

The framework should support modification of simulation speed without requiring individual simulation systems to be rewritten.

Simulation systems should respond to changes in simulation time rather than directly depending on frame updates.

---

### Temporal Event Scheduling

**Status:** Planned

Supports future scheduling of simulation activity.

Examples:

* Timed events
* Delayed actions
* Construction projects
* Travel durations
* Seasonal changes
* Planned strategic operations

---

### Multi-Scale Time Systems

**Status:** Planned

Different simulation systems may operate on different temporal scales.

Examples:

* Combat may operate in seconds.
* Travel may operate in minutes.
* Construction may operate in hours.
* Faction planning may operate in days.
* Seasonal effects may operate in months.
* Long-term societal changes may operate in years.

The framework should support simultaneous operation across multiple time horizons.

Not every system requires the same update frequency.

---

### Calendar & Time Structure Framework

**Status:** Planned

Provides configurable representations of time.

Examples:

* Day length
* Week length
* Month length
* Seasonal structure
* Calendar systems
* Custom world calendars

The framework should support content-specific definitions of time without requiring simulation logic changes.

Examples include fantasy calendars, science-fiction calendars, accelerated timelines, and real-world calendar structures.

---

## Current Implementation

The current implementation focuses primarily on daily faction simulation.

This was intentionally chosen because strategic faction behavior does not require frame-level updates.

A faction deciding how to address food shortages typically does not need to evaluate its situation sixty times per second.

The daily simulation tick provides a strong foundation for strategic world progression while remaining computationally efficient.

Current development is focused on expanding the strategic simulation before introducing more detailed simulation layers.

This allows higher-level world behavior to be validated before investing in lower-level simulation complexity.

The current architecture prioritizes meaningful simulation progression over real-time precision.

---

## Planned Evolution

Future development will expand the framework into a fully multi-scale simulation architecture.

The long-term vision includes:

* Strategic Simulation
* Operational Simulation
* Tactical Simulation
* Local Simulation
* Player-Adjacent Simulation

Each layer should operate at an appropriate level of detail and update frequency.

The framework should support smooth transitions between abstract and detailed representations of the same world state.

Future development should support deferred detail reconciliation so macro-level events can produce believable foreground consequences when locations or actors become relevant again.

Future development will also expand support for:

* Time scaling
* Simulation speed controls
* Turn-based progression
* Pausable real-time progression
* Custom calendars
* Custom time structures
* Long-duration simulations

The goal is to allow massive simulated worlds without requiring every entity to exist in maximum detail at all times.

---

## Relationships To Other Pillars

### Data & Representation

Time determines when simulation data is created, updated, modified, and persisted.

---

### Geography & Spatial Structure

Different geographic layers may be simulated at different levels of detail and update frequencies.

---

### Resources & Value

Resource production, consumption, movement, and scarcity occur through simulation time.

---

### Actors

Actors make decisions and perform actions over time.

---

### Information & Knowledge

Knowledge may become outdated, decay, spread, or be discovered over time.

Information reliability is often dependent on time.

---

### Rights & Influence

Influence, ownership, claims, obligations, and relationships may change gradually through simulation progression.

---

### Decision Making & Planning

Planning systems operate within specific time horizons and evaluate future world states.

---

### Conflict & Resolution

Conflicts unfold over time and may occur at multiple simulation scales.

---

### Events & World Evolution

Events frequently act as major drivers of temporal change within the simulation and often depend on temporal conditions or schedules.

---

# 3. Geography & Spatial Structure

**Status:** Partially Implemented / Active Development

---

## Purpose

The Geography & Spatial Structure pillar answers the question:

> Where does simulation occur, and how does space influence behavior?

This pillar defines how the world is organized, how locations relate to one another, how actors move through space, and how simulation locations connect to playable content.

Geography is not merely a representation of physical space.

It is the framework's model of spatial relationships and the consequences those relationships create.

Distance, accessibility, connectivity, terrain, and location all influence decision-making, resource flow, information propagation, conflict, and world evolution.

---

## Core Concepts

### Geographic Abstraction

The framework organizes space through simulation abstractions rather than fixed physical scales.

The hierarchy defines organizational and strategic relationships between locations.

It does not prescribe the physical size of those locations.

---

### Hierarchical World Structure

The default LivingWorldSim hierarchy is:

```text
World
→ Region
→ District
→ Site
```

Each layer represents a different level of simulation organization.

The exact interpretation of each layer depends on the content utilizing the framework.

Examples:

#### Fantasy Kingdom Simulation

```text
World
→ Kingdom

Region
→ Territory

District
→ Settlement Cluster

Site
→ Settlement / Point of Interest
```

#### Lorebound

```text
World
→ City

Region
→ Major City Area

District
→ Neighborhood / Borough / Themed Area

Site
→ Point of Interest
```

#### Science Fiction Space Simulation

```text
World
→ Galaxy

Region
→ Sector

District
→ Solar System

Site
→ Planet / Station / Installation
```

The hierarchy should be understood as a simulation structure rather than a physical scale structure.

---

### Scale Agnosticism

Locations are defined by their role within the simulation rather than their physical size.

A Site may represent:

* A blacksmith shop
* A dungeon
* A fortress
* A settlement
* A space station
* An entire planet

The framework should remain agnostic to the physical scale of represented locations.

---

### Site-Centric Simulation

Sites are the primary simulation nodes within the framework.

Most simulation activity ultimately converges at the Site level.

Sites may contain or be associated with:

* Resources
* Actors
* Information
* Rights
* Influence
* Events
* Conflicts

Most strategic decisions ultimately affect Sites directly or indirectly.

Because of this, Sites represent the most important geographic abstraction within the framework.

---

### Site Representation

A Site may exist purely as an abstract simulation location or may be connected to explorable content.

Possible representations include:

* Pre-authored levels
* World Partition regions
* Generated dungeons
* Generated maps
* Grid-based tactical maps
* Hex-based maps
* Narrative locations
* Text adventure locations
* Abstract simulation-only locations

The simulation interacts with the Site itself rather than its physical representation.

This allows the framework to support multiple genres and gameplay styles without requiring architectural changes.

---

### Spatial Relationships

Locations do not exist in isolation.

They form networks of relationships.

Examples include:

* Adjacency
* Connectivity
* Distance
* Travel Time
* Accessibility
* Borders
* Route Dependencies

These relationships often have greater strategic importance than the locations themselves.

---

### Strategic Geography

Space should influence behavior.

Geography is not merely descriptive.

It should affect simulation outcomes.

Examples include:

* Resource accessibility
* Travel requirements
* Defensive positions
* Chokepoints
* Expansion opportunities
* Trade efficiency
* Supply logistics
* Threat assessment

The same resource may have dramatically different strategic value depending on its geographic context.

---

### Environmental Context

Locations may contain simulation-relevant metadata.

Examples include:

* Terrain
* Climate
* Hazard levels
* Infrastructure
* Population density
* Strategic value
* Resource potential

The framework should support geographic context without requiring specific content assumptions.

---

## Systems

### Geographic Hierarchy

**Status:** Partially Implemented

Provides the organizational structure for simulated space.

Current hierarchy:

```text
World
→ Region
→ District
→ Site
```

Future implementations may support additional layers where appropriate.

---

### Site Framework

**Status:** Planned

Defines the primary simulation locations utilized throughout the framework.

Sites serve as the intersection point for most simulation systems.

---

### Site Representation Framework

**Status:** Planned

Provides the connection between simulation locations and physical content.

Sites may reference:

* Existing levels
* World Partition content
* Procedural generation rules
* Tactical maps
* Narrative content
* Other project-specific representations

A Site may also exist entirely as an abstract simulation entity.

Examples:

```text
Site
→ Existing Level Reference
```

or

```text
Site
→ Procedural Generation Rules
```

The simulation should function regardless of which representation is used.

A common implementation pattern may be:

```text
Site
→ Existing Map Reference

If reference exists:
    Load authored content

If reference is absent:
    Generate content from rules
```

This allows handcrafted and procedural content to coexist within the same simulation framework.

---

### Adjacency & Connectivity Framework

**Status:** Planned

Defines relationships between locations.

Supports:

* Neighbor relationships
* Connectivity graphs
* Travel routes
* Strategic pathways

Connectivity is expected to influence planning, information propagation, trade, and conflict.

---

### Travel & Movement Framework

**Status:** Planned

Provides movement rules between locations.

Examples include:

* Unit travel
* Resource transport
* Information transmission
* Migration
* Exploration

Travel should be influenced by geography rather than treated as instantaneous.

---

### Transportation Network Framework

**Status:** Planned

Represents infrastructure that influences movement.

Examples:

* Roads
* Rivers
* Railways
* Portals
* Shipping lanes
* Space lanes

Transportation networks may alter accessibility, travel cost, and strategic value.

---

### Terrain & Hazard Framework

**Status:** Planned

Provides environmental modifiers affecting simulation behavior.

Examples:

* Mountains
* Forests
* Deserts
* Radiation zones
* Magical corruption
* Hostile environments

Terrain and hazards may influence:

* Travel
* Visibility
* Resource production
* Settlement viability
* Conflict outcomes

---

### Territory Mapping Framework

**Status:** Planned

Provides geographic visualization and aggregation of influence.

Geography defines locations.

Rights & Influence defines control over those locations.

This framework supports the spatial representation of territorial relationships without directly determining ownership.

---

### Geographic PCG Integration

**Status:** Planned

Supports generation of geographic structures through procedural systems.

Examples include:

* Regions
* Districts
* Sites
* Connectivity graphs
* Terrain distributions
* Transportation networks

Generated geography should be fully compatible with simulation systems.

---

## Current Implementation

Current development focuses primarily on establishing the World → Region → District → Site hierarchy and integrating it with PCG-driven world generation.

The architecture intentionally treats geographic structures as simulation abstractions rather than content-specific implementations.

This allows the same simulation systems to function across multiple genres and scales.

Current implementation remains focused on creating the foundational structures required by planning, territory, resource, and information systems.

---

## Planned Evolution

Future development will expand geography into a fully realized spatial simulation framework.

Planned areas include:

* Site systems
* Connectivity graphs
* Travel systems
* Transportation networks
* Terrain modeling
* Hazard systems
* Geographic influence mapping
* Geographic PCG generation
* World Partition integration
* Procedural map generation

The long-term goal is for geography to serve as a foundational layer supporting all major simulation pillars.

Space should influence simulation outcomes rather than merely provide organizational structure.

---

## Relationships To Other Pillars

### Data & Representation

Geographic structures are represented through data and may be generated, authored, loaded, or modified through multiple data sources.

---

### Time & Simulation

Movement, travel, expansion, migration, and geographic change occur over time.

---

### Resources & Value

Resources exist within geographic locations and derive value from accessibility, scarcity, and strategic position.

---

### Actors

Actors occupy, traverse, influence, and compete over locations.

---

### Information & Knowledge

Information is often location-dependent and may spread through geographic relationships.

Scouting, exploration, and discovery rely heavily on geography.

---

### Rights & Influence

Rights and influence are frequently attached to geographic locations.

Geography defines where things are.

Rights & Influence defines who can use them.

---

### Decision Making & Planning

Geography strongly influences planning through distance, accessibility, threat exposure, and strategic opportunity.

---

### Conflict & Resolution

Many conflicts occur because of geographic relationships and competition over locations.

---

### Events & World Evolution

Events may originate from, target, or alter geographic structures and relationships.

---

# 4. Resources & Value

**Status:** Implemented / Active Development

---

## Purpose

The Resources & Value pillar answers the question:

> What do actors care about?

Resources represent anything that actors consider valuable and are willing to acquire, preserve, consume, transform, exchange, protect, or compete over.

The framework intentionally treats resources as content-agnostic concepts rather than specific gameplay mechanics.

Resources may be physical, abstract, tangible, intangible, localized, distributed, or entirely conceptual.

The framework should not assume that any specific resource exists in all projects.

Instead, resources should be defined through data and interpreted according to the needs of the content utilizing the framework.

Resources serve as one of the primary drivers of actor behavior, planning, conflict, cooperation, expansion, and world evolution.

---

## Core Concepts

### Resource Agnosticism

LivingWorldSim does not define a universal set of resources.

Resources should be entirely data-driven.

Examples include:

* Food
* Ore
* Gold
* Fuel
* Energy
* Mana
* Military Strength
* Population
* Research
* Influence
* Reputation
* Morale
* Information
* Political Capital

Different projects may use different resources without requiring changes to framework architecture.

The framework should focus on how resources behave rather than what specific resources exist.

---

### Tangible vs Intangible Resources

Resources may be either physical or abstract.

#### Tangible Resources

Physical assets that can typically be stored, transported, consumed, or transformed.

Examples:

* Food
* Ore
* Lumber
* Equipment
* Fuel
* Manufactured Goods

#### Intangible Resources

Non-physical assets that still possess strategic value.

Examples:

* Morale
* Reputation
* Influence
* Research
* Information
* Political Capital
* Military Readiness

The framework should support both categories equally.

---

### Value Is Contextual

Resources do not possess universal value.

Value emerges from context.

Factors influencing value may include:

* Scarcity
* Accessibility
* Demand
* Ownership
* Strategic Importance
* Current Needs
* Geographic Position
* Existing Stockpiles

A resource that is abundant may have little value.

The same resource may become critical during a shortage or crisis.

---

### Resources Are Relative To Actors

Different actors may value the same resource differently.

Examples:

* A starving settlement may value food above all else.
* A technologically focused faction may prioritize research.
* A military organization may prioritize equipment and readiness.
* A diplomatic faction may prioritize influence and reputation.

The framework should not assume all actors evaluate resources equally.

Value should emerge from actor goals, needs, circumstances, and priorities.

---

### Multi-Level Resource Representation

Resources may exist at multiple levels simultaneously.

#### World Resources

Resources that exist within the broader simulation environment.

Examples:

* Untapped mineral deposits
* Fertile farmland
* Trade routes
* Strategic locations

#### Site Resources

Resources associated with specific locations.

Examples:

* Mines
* Forests
* Fisheries
* Industrial facilities

#### Actor Resources

Resources controlled by actors.

Examples:

* Stockpiles
* Treasuries
* Equipment reserves
* Strategic reserves

#### Abstract Resources

Resources that may not be tied to a specific physical location.

Examples:

* Morale
* Reputation
* Influence
* Research
* Military Strength

The framework should support resources across all levels of abstraction.

---

### Information Has Value

Information is both a knowledge concept and a resource.

Information may be:

* Acquired
* Stored
* Shared
* Sold
* Purchased
* Traded
* Stolen
* Lost

Information may possess:

* Economic value
* Strategic value
* Diplomatic value
* Military value

Information is therefore considered a resource while simultaneously participating in the Information & Knowledge pillar.

---

### Resource Flow

Resources should move through the simulation.

Examples:

* Production
* Consumption
* Trade
* Taxation
* Tribute
* Logistics
* Distribution
* Theft
* Aid

Resource movement is often more important than resource existence.

The framework should support systems that model resource flow between actors and locations.

---

### Resource Transformation

Resources may be converted into other resources.

Examples:

```text
Ore
→ Weapons

Food
→ Morale

Gold
→ Military Strength

Information
→ Strategic Advantage

Research
→ New Capabilities
```

The framework should support resource conversion without assuming specific transformation chains.

---

### Scarcity Creates Pressure

Scarcity is one of the primary drivers of simulation behavior.

Resource shortages may create:

* Conflict
* Expansion
* Trade
* Diplomacy
* Innovation
* Migration
* Strategic Planning

Without scarcity, many forms of meaningful decision making disappear.

The framework should support resource limitations and competition for valuable assets.

---

## Systems

### Resource Definition Framework

**Status:** Implemented

Provides data-driven definitions for resources.

Resources are currently represented through Data Assets and associated simulation definitions.

The framework should support creation of new resource types without requiring modifications to core simulation code.

---

### Resource Storage Framework

**Status:** Partially Implemented

Provides mechanisms for actors to possess and manage resources.

Current implementation primarily focuses on faction resource pools.

Future implementations may expand storage systems to support additional actor types and storage models.

---

### Resource Production Framework

**Status:** Planned

Provides mechanisms for generating resources over time.

Examples:

* Farming
* Mining
* Manufacturing
* Research
* Intelligence Gathering

Production systems should remain content agnostic whenever practical.

---

### Resource Consumption Framework

**Status:** Planned

Provides mechanisms for spending or utilizing resources.

Examples:

* Upkeep
* Maintenance
* Construction
* Training
* Operations

Consumption should act as a balancing force against production.

---

### Resource Transfer Framework

**Status:** Planned

Supports movement of resources between actors and locations.

Examples:

* Trade
* Taxation
* Tribute
* Aid
* Theft
* Contracts
* Diplomatic Exchanges

---

### Resource Transformation Framework

**Status:** Planned

Supports conversion of resources into other forms.

Examples:

* Raw materials into manufactured goods
* Wealth into military capability
* Research into technological advancement

Transformation rules should remain data-driven whenever practical.

---

### Resource Valuation Framework

**Status:** Planned

Provides mechanisms for determining contextual resource value.

Valuation may be influenced by:

* Scarcity
* Demand
* Accessibility
* Strategic Importance
* Actor Priorities

Resource value should be capable of changing dynamically over time.

---

### Resource Flow Framework

**Status:** Planned

Tracks and manages movement of resources throughout the simulation.

The framework should support resource movement between:

* Sites
* Districts
* Regions
* Actors
* Organizations

Resource flow is expected to play a major role in economic, political, and military systems.

---

## Current Implementation

Current implementation focuses on a small set of strategic resources used by faction simulation.

Examples currently include:

* Food
* MilitaryStrength

These resources participate in the existing:

* Need Evaluation
* Goal Selection
* Action Assignment

systems.

The current implementation intentionally prioritizes establishing data-driven architecture over resource variety or economic complexity.

---

## Planned Evolution

Future development will expand the resource framework into a generalized value system capable of supporting multiple genres and simulation styles.

Planned areas include:

* Resource Production
* Resource Consumption
* Resource Transportation
* Resource Transformation
* Economic Simulation
* Trade Systems
* Information Markets
* Resource Valuation
* Logistics Systems

The long-term goal is for resources to serve as one of the primary drivers of simulation behavior while remaining fully content agnostic.

---

## Relationships To Other Pillars

### Data & Representation

Resources are defined, stored, and configured through data-driven systems.

---

### Time & Simulation

Resources are produced, consumed, transferred, and transformed over time.

---

### Geography & Spatial Structure

Resources often exist within locations and are influenced by geography, accessibility, and transportation.

---

### Actors

Actors acquire, manage, consume, and compete for resources.

---

### Information & Knowledge

Knowledge of resources may be incomplete, inaccurate, or valuable in its own right.

Information itself may function as a resource.

---

### Rights & Influence

Rights determine who may access, utilize, transfer, or profit from resources.

---

### Decision Making & Planning

Resource availability, scarcity, and value strongly influence actor decision making.

---

### Conflict & Resolution

Many conflicts emerge from competition over valuable resources.

---

### Events & World Evolution

Events may create, destroy, redistribute, reveal, or alter resources throughout the simulation.

---

# 5. Actors

**Status:** Partially Implemented / Active Development

---

## Purpose

The Actors pillar answers the question:

> Who possesses state and influences the simulation?

Actors are the primary entities through which simulation occurs.

An actor is any simulation entity capable of possessing state, participating in systems, influencing the world, or being influenced by it.

Actors are not limited to characters, NPCs, or factions.

The framework intentionally treats actors as content-agnostic simulation entities capable of representing individuals, groups, organizations, settlements, factions, nations, and other designer-defined concepts.

Actors serve as the primary containers through which resources, knowledge, rights, relationships, goals, plans, and other simulation state are organized.

Actors possess capabilities that determine which actions and plans are available to them.

Most interactions within the simulation ultimately occur through actors.

---

## Core Concepts

### Actor Agnosticism

The framework should not assume actors represent any specific type of entity.

Examples include:

* Individuals
* Players
* NPCs
* Units
* Squads
* Settlements
* Guilds
* Corporations
* Religious Orders
* Factions
* Nations
* Empires

The framework should support any entity that participates in simulation regardless of thematic context.

---

### Actors Are State Containers

Actors serve as containers for simulation state.

Examples include:

* Resources
* Stats
* Knowledge
* Rights
* Relationships
* Goals
* Plans
* Traits
* Memories

The framework should allow actors to possess arbitrary state without requiring specialized code for each content type.

Most simulation systems ultimately operate by reading, modifying, or reacting to actor state.

---

### Stats As First-Class Data

Actors may possess arbitrary designer-defined statistics.

The framework should not assume specific stat types.

Examples include:

#### Traditional RPG Stats

* Strength
* Dexterity
* Intelligence
* Health
* Armor

#### Strategy Stats

* Labor Capacity
* Food Consumption
* Industrial Output
* Military Readiness

#### Narrative Stats

* Importance Rating
* Narrative Weight
* Trustworthiness

#### Environmental Stats

* Corruption Level
* Forest Density
* Mineral Richness
* Terrain Difficulty

Stats should be data-driven and content agnostic.

The framework should support creation of new stats without requiring architectural changes.

---

### Resources vs Stats

Resources and stats serve different purposes.

#### Resources

Represent things an actor possesses.

Examples:

* Food
* Gold
* Equipment
* Information

#### Stats

Represent properties of an actor.

Examples:

* Strength
* Morale
* Armor
* Labor Capacity
* Importance Rating

Some values may function as either resources or stats depending on content requirements.

The framework should remain flexible enough to support both interpretations.

---

### Actors Exist At Multiple Levels

Actors may exist at different levels of abstraction.

#### Individuals

Examples:

* NPCs
* Players
* Merchants
* Guards
* Leaders

#### Groups

Examples:

* Military Units
* Work Crews
* Caravans
* Adventuring Parties

#### Organizations

Examples:

* Settlements
* Guilds
* Companies
* Religious Orders

#### Strategic Actors

Examples:

* Factions
* Nations
* Alliances
* Empires

The framework should support actors at all levels simultaneously.

---

### Hierarchical Actors

Actors may contain, manage, or oversee other actors.

Example:

```text id="bx7z9q"
Faction
├─ Settlement
│  ├─ Guard Unit
│  ├─ Worker Unit
│  └─ Merchant Unit
│
├─ Settlement
│  ├─ Scout Unit
│  └─ Builder Unit
│
└─ Army
```

Hierarchical structures allow simulation responsibility to be distributed across multiple levels of abstraction.

This supports scalable simulation while preserving organizational relationships.

---

### Autonomous vs Subordinate Actors

Not all actors require the same level of decision-making authority.

#### Autonomous Actors

Actors capable of generating and pursuing their own goals.

Examples:

* Factions
* Settlements
* Independent Organizations

#### Subordinate Actors

Actors that operate under the direction of another actor.

Examples:

* Military Units
* Workers
* Scouts
* Specialized Teams

#### State-Only Actors

Actors that primarily exist to store and expose simulation state.

Examples may vary by project requirements.

The framework should support varying levels of autonomy without requiring separate architectures.

---

### Persistent Identity

Actors should maintain identity over time.

Identity may include:

* Name
* Traits
* History
* Reputation
* Relationships
* Memories

Persistent identity helps support narrative continuity and long-term simulation consequences.

---

### Variable Fidelity Representation

Actors may exist at different levels of simulation detail.

The framework should support abstraction when high-fidelity simulation is unnecessary.

Example:

```text id="fgk1wp"
Faction Population = 1000
```

does not require:

```text id="zgh5bh"
1000 fully simulated NPCs
```

to exist simultaneously.

Additional detail may be generated or reconciled when required by gameplay.

This concept directly supports Generate Detail On Demand and Deferred Detail Reconciliation.

---

### Actor Relationships

Actors rarely exist in isolation.

Relationships may include:

* Alliance
* Rivalry
* Hostility
* Employment
* Membership
* Leadership
* Family
* Contract
* Debt
* Trust

Relationships should be treated as first-class simulation data.

Relationships often influence planning, diplomacy, information sharing, conflict, and event generation.

---

## Systems

### Actor Definition Framework

**Status:** Planned

Provides data-driven definitions for actor types.

The framework should support creation of new actor types without requiring modifications to core simulation systems.

---

### Stat Framework

**Status:** Planned

Provides storage, evaluation, and modification of actor statistics.

Stats should remain entirely data-driven.

---

### Identity Framework

**Status:** Planned

Supports persistent actor identity.

Examples include:

* Names
* Traits
* Reputation
* History
* Memories

---

### Relationship Framework

**Status:** Planned

Supports actor-to-actor relationships.

Relationships should be capable of influencing planning, diplomacy, cooperation, and conflict.

---

### Hierarchical Actor Framework

**Status:** Planned

Supports actors containing and managing other actors.

This framework provides the foundation for organizational structures.

---

### Faction Framework

**Status:** Implemented

Current primary actor type within LivingWorldSim.

Factions currently participate in:

* Resource Management
* Need Evaluation
* Goal Selection
* Action Assignment

---

### Settlement Framework

**Status:** Planned

Supports settlements as actors.

Settlements may function as subordinate organizations operating within larger faction structures.

---

### Unit Framework

**Status:** Planned

Supports simulation entities such as:

* Workers
* Scouts
* Builders
* Warriors
* Specialists

Units may operate independently or as components of larger organizational structures.

---

### Actor Lifecycle Framework

**Status:** Planned

Supports creation, growth, transformation, succession, and destruction of actors.

This framework provides the foundation for long-term world evolution.

---

## Current Implementation

Current implementation primarily focuses on factions as the primary actor type.

Factions currently maintain:

* Resources
* Needs
* Goals
* Actions

The architecture intentionally establishes actor-driven simulation before introducing additional actor categories.

This provides a stable foundation for future expansion.

---

## Planned Evolution

Future development will expand the actor system into a generalized simulation entity framework.

Planned areas include:

* Settlements
* Units
* Organizations
* Persistent NPCs
* Relationship Systems
* Identity Systems
* Memory Systems
* Hierarchical Organizations
* Actor Lifecycle Management

The long-term goal is to support a wide variety of actor types while maintaining a unified simulation architecture.

---

## Relationships To Other Pillars

### Data & Representation

Actors are defined and configured through data-driven systems.

---

### Time & Simulation

Actors evolve, act, grow, decline, and interact over time.

---

### Geography & Spatial Structure

Actors occupy, traverse, influence, and compete over locations.

---

### Resources & Value

Actors acquire, manage, consume, transform, and compete for resources.

---

### Information & Knowledge

Actors possess knowledge, gather information, and act on perceived understanding of the world.

---

### Rights & Influence

Actors possess rights, exercise influence, and participate in ownership and control systems.

---

### Decision Making & Planning

Actors generate goals, evaluate opportunities, and execute plans.

---

### Conflict & Resolution

Actors participate in cooperation, competition, negotiation, and conflict.

---

### Events & World Evolution

Actors create, react to, and are affected by world events.

---

# 6. Information & Knowledge

**Status:** Early Design / Architectural Foundation Defined

---

## Purpose

The Information & Knowledge pillar answers the question:

> What do actors believe to be true?

Actors do not act on objective reality.

They act on their perception of reality.

This pillar governs the acquisition, storage, interpretation, propagation, decay, protection, and manipulation of information throughout the simulation.

Information is treated as a first-class simulation concept rather than a simple fog-of-war mechanic.

Actors may possess incomplete, outdated, inaccurate, or intentionally false information while still making rational decisions based on what they believe to be true.

This distinction between reality and belief is one of the foundational principles of LivingWorldSim.

---

## Core Concepts

### Reality vs Belief

The simulation maintains objective world state.

Actors maintain beliefs about that world state.

These are not the same thing.

Example:

```text
Reality:
Red-Tusk Military Strength = 100

Faction A Belief:
Red-Tusk Military Strength ≈ 80
Confidence = 45%

Faction B Belief:
Red-Tusk Military Strength ≈ 150
Confidence = 70%
```

Actors make decisions based on beliefs rather than objective reality.

---

### Knowledge Is Granular

Knowledge should be represented as individual facts rather than broad states.

Example:

```text
Forest Glen Exists
```

is separate from:

```text
Forest Glen Contains Lumber
```

which is separate from:

```text
Forest Glen Is Controlled By Goblins
```

which is separate from:

```text
Forest Glen Contains Hidden Threats
```

Each fact may be independently discovered, updated, forgotten, traded, or verified.

---

### Knowledge Objects

Knowledge is represented as discrete observations or claims.

Examples:

```text
Forest Glen Exists

Forest Glen Lumber ≈ 200

Recent Encampment Detected

Goblin Army Sighted

Mayor Broke Promise
```

Knowledge objects should be capable of representing both environmental observations and social information.

---

### Confidence-Based Knowledge

Knowledge is not binary.

Actors may possess varying levels of confidence in a claim.

Examples:

```text
Lumber Estimate:
Confidence 80%

Rumor:
Confidence 25%

Scout Report:
Confidence 65%

Verified Observation:
Confidence 100%
```

Confidence should influence decision making and planning.

---

### Source Reliability

Information sources possess varying levels of reliability.

Examples:

```text
Veteran Scout
Reliability 90%

Known Informant
Reliability 70%

Traveling Merchant
Reliability 50%

Village Gossip
Reliability 15%
```

Source reliability may influence confidence, trust, and future information valuation.

---

### Knowledge Decay

Information becomes less trustworthy over time.

The framework should support confidence decay rather than immediately deleting information.

Example:

```text
Day 0
Lumber Estimate = 200
Confidence 80%

Day 30
Lumber Estimate = 200
Confidence 50%

Day 90
Lumber Estimate = 200
Confidence 15%
```

Actors may continue to possess information long after its usefulness has diminished.

---

### Information Has Value

Information is both knowledge and a resource.

Information may be:

* Acquired
* Stored
* Shared
* Traded
* Purchased
* Sold
* Stolen
* Lost

Information may possess economic, strategic, political, military, and narrative value.

Information therefore participates in both the Resources & Value pillar and the Information & Knowledge pillar.

---

### Information Markets

Information may function as a tradable commodity.

Examples include:

* Resource Locations
* Threat Reports
* Strategic Assessments
* Diplomatic Intelligence
* Rumors
* Maps
* Historical Records

Organizations may emerge that specialize in gathering, evaluating, storing, and selling information.

---

### Information Security

Information may possess security classifications.

Examples include:

* Public
* Restricted
* Confidential
* Secret
* Top Secret

Information security influences:

* Access
* Distribution
* Disclosure
* Trade
* Theft
* Consequences of leaks

Information should be capable of existing behind rights and permissions.

---

### Information Propagation

Information may spread throughout the simulation.

Examples:

* Gossip
* News
* Rumors
* Official Announcements
* Military Reports

Different information types may spread at different rates.

The framework should support information movement through social, organizational, and geographic networks.

---

### Information Volatility

Some information remains valuable indefinitely.

Other information becomes obsolete rapidly.

Examples:

#### Low Volatility

* Ancient Ruins Exist
* Mountain Pass Exists

#### High Volatility

* Merchant Location
* Enemy Patrol Route
* Current Market Prices

Volatility should influence confidence decay and information value.

---

### Deception & Misinformation

Information does not need to be true.

Actors may intentionally create, alter, conceal, or distribute false information.

Examples:

* Propaganda
* False Reports
* Strategic Deception
* Fake Threats
* Manufactured Rumors

False information should be capable of influencing actor behavior if believed.

---

### Memory

Actors may retain information over time.

Examples:

* Personal Experiences
* Relationships
* Promises
* Betrayals
* Historical Events
* Reputation

Memory is a specialized form of persistent knowledge.

Different actor types may support different levels of memory fidelity.

---

### Scalable Knowledge Fidelity

Not all information requires the same simulation depth.

Knowledge may exist at multiple levels of abstraction.

Examples:

```text
Faction Knowledge
```

```text
Settlement Knowledge
```

```text
Unit Knowledge
```

```text
Individual Knowledge
```

Detailed memories and personal knowledge should be generated, maintained, or reconciled only when necessary.

This concept directly supports Generate Detail On Demand and Deferred Detail Reconciliation.

---

### World Discovery

The world itself may be unknown.

Actors may need to discover:

* Locations
* Resources
* Threats
* Opportunities
* Routes
* Factions

Geographic knowledge should be acquired rather than assumed.

---

## Systems

### Knowledge Representation Framework

**Status:** Planned

Provides storage and management of knowledge objects.

Knowledge should be represented as discrete facts rather than broad visibility states.

---

### Confidence Framework

**Status:** Planned

Supports confidence values associated with knowledge.

Confidence should influence planning and decision making.

---

### Source Reliability Framework

**Status:** Planned

Tracks reliability of information sources.

Supports trust-based information evaluation.

---

### Knowledge Decay Framework

**Status:** Planned

Supports aging and degradation of information confidence over time.

---

### Information Market Framework

**Status:** Planned

Supports trading, purchasing, selling, and brokering information.

---

### Information Security Framework

**Status:** Planned

Supports access restrictions, classification systems, disclosure rights, and information ownership.

---

### Information Propagation Framework

**Status:** Planned

Supports spread of information between actors and locations.

---

### Memory Framework

**Status:** Planned

Supports actor memories, historical records, and persistent knowledge.

---

### Discovery Framework

**Status:** Planned

Supports acquisition of previously unknown information.

Examples include:

* Exploration
* Scouting
* Observation
* Research
* Investigation
* Espionage

---

## Current Implementation

Information systems are currently represented indirectly through simulation state and actor resources.

Dedicated knowledge systems have not yet been implemented.

The architectural principles of imperfect information and actor-specific knowledge have already been established and will guide future development.

---

## Planned Evolution

Future development will establish information as a first-class simulation system.

Planned areas include:

* Knowledge Objects
* Confidence Systems
* Source Reliability
* Knowledge Decay
* Information Markets
* Security Classifications
* Memory Systems
* Information Propagation
* Espionage
* Deception Systems

The long-term goal is to support actors making decisions based on beliefs rather than objective reality.

---

## Relationships To Other Pillars

### Data & Representation

Information is represented through data-driven knowledge structures.

---

### Time & Simulation

Information is acquired, forgotten, propagated, and updated over time.

---

### Geography & Spatial Structure

Locations, routes, resources, and threats must often be discovered before they can be utilized.

---

### Resources & Value

Information is itself a valuable resource.

---

### Actors

Actors acquire, store, evaluate, share, and act upon information.

---

### Rights & Influence

Information may be owned, protected, restricted, classified, or leaked.

---

### Decision Making & Planning

Actors plan using perceived reality rather than objective reality.

---

### Conflict & Resolution

Information may create, prevent, escalate, or resolve conflicts.

---

### Events & World Evolution

Events generate new information and alter existing beliefs throughout the simulation.

---

# 7. Rights & Influence

**Status:** Architectural Foundation Defined / Active Design

---

## Purpose

The Rights & Influence pillar answers the question:

> Who has the authority to do what, and why?

This pillar governs ownership, permissions, influence, authority, legitimacy, governance, and contractual relationships throughout the simulation.

Traditional simulations often reduce control to simple ownership.

LivingWorldSim instead separates ownership, rights, and influence into distinct concepts.

This allows actors to own assets without directly using them, utilize assets without owning them, influence decisions without possessing authority, and negotiate complex agreements through rights-based systems.

The Rights & Influence pillar serves as the framework's model of legitimacy, authority, governance, and societal structure.

---

## Core Concepts

### Ownership

Ownership answers:

> Who possesses the ultimate claim?

Ownership represents the highest-level claim over an asset, location, resource, organization, or other simulation entity.

Examples:

* Red-Tusk owns a forest.
* Human Survivors own a settlement.
* An alliance jointly owns a fertile valley.

Ownership may be:

* Sole Ownership
* Shared Ownership
* Fractional Ownership

Ownership grants authority to assign, revoke, negotiate, or transfer rights.

Ownership does not automatically imply direct use.

---

### Rights

Rights answer:

> What is an actor permitted to do?

Rights represent authorized actions.

Examples include:

* Mining Rights
* Lumber Rights
* Fishing Rights
* Trade Rights
* Transit Rights
* Settlement Rights
* Information Access Rights
* Governance Rights

Rights may exist independently of ownership.

Ownership may grant rights, but rights do not imply ownership.

---

### Influence

Influence answers:

> Who has the ability to shape outcomes?

Influence represents practical power rather than legal authority.

Examples include:

* Territorial Influence
* Political Influence
* Economic Influence
* Religious Influence
* Military Influence
* Social Influence

Influence may affect:

* Territorial Control
* Governance
* Elections
* Negotiations
* Diplomatic Leverage
* Strategic Decision Making

Influence is not limited to geography.

---

### Ownership, Rights, and Influence Are Independent

These concepts should remain distinct.

Example:

```text
Red-Tusk Owns Forest

Dwarves Have Lumber Rights

Goblins Have Mining Rights

Humans Have Trade Access

Red-Tusk Ownership = 100%
```

Ownership, rights, and influence may overlap but should not be treated as interchangeable.

---

### Stakeholders

Stakeholders are actors possessing meaningful interests in an entity, location, resource, organization, or outcome.

Examples:

* Owners
* Resource Users
* Contract Holders
* Governments
* Religious Organizations
* Guilds
* Local Populations

Stakeholder systems allow multiple actors to simultaneously possess interests in the same asset.

---

### Shared Ownership

Ownership may be divided between multiple actors.

Example:

```text
Fertile Valley

Human Survivors: 50%

Red-Tusk Orcs: 50%
```

Shared ownership does not require shared usage.

Rights agreements may determine actual utilization.

---

### Conditional Rights

Rights may contain requirements, obligations, costs, restrictions, or triggers.

Examples:

```text
Fishing Rights

Condition:
30% of harvest transferred to owner
```

```text
Transit Rights

Condition:
50 gold toll per caravan
```

```text
Mining Rights

Condition:
Maintain alliance status
```

Conditions allow rights to support economic and diplomatic agreements.

---

### Governance

Governance determines who can make decisions.

Governance may be separate from ownership.

Examples:

* Merchant Guild controls trade policy.
* Church influences religious law.
* Military council controls security.
* Noble house controls taxation.

Governance systems allow organizations to participate in political structures without requiring ownership.

---

### Legitimacy vs Possibility

Rights determine legitimacy.

They do not determine possibility.

Example:

```text
No Lumber Rights
```

does not mean:

```text
Cannot Harvest Lumber
```

Instead:

```text
Harvesting Is Unauthorized
```

Unauthorized actions may create consequences such as:

* Reputation Loss
* Legal Action
* Diplomatic Consequences
* Economic Penalties
* Conflict

This distinction supports crime, corruption, smuggling, espionage, and contract violations.

---

### Contracts

Contracts are structured agreements between actors.

Conceptually:

```text
Contract
=
Rights
+
Conditions
+
Duration
+
Consequences
```

Examples:

* Resource Agreements
* Trade Treaties
* Defense Pacts
* Information Sharing Agreements
* Employment Contracts
* Access Agreements

Contracts should emerge from rights systems rather than requiring unique implementations for each agreement type.

---

### Rights Are Information

Ownership, rights, contracts, and governance arrangements may themselves be information.

Examples:

* Secret Treaty
* Hidden Alliance
* Undisclosed Trade Agreement
* Classified Authorization
* Illegal Claim

Knowledge of rights structures may possess strategic value.

Rights therefore interact heavily with the Information & Knowledge pillar.

---

### Rights Violations

Actors may violate rights.

Examples:

* Theft
* Trespassing
* Smuggling
* Unauthorized Mining
* Information Leaks
* Contract Breaches
* Illegal Occupation

Rights violations create opportunities for conflict, diplomacy, law enforcement, and narrative development.

---

## Systems

### Ownership Framework

**Status:** Planned

Supports ownership relationships between actors and simulation entities.

Ownership should remain flexible and data-driven.

---

### Rights Framework

**Status:** Planned

Supports permissions, authorizations, restrictions, and obligations.

Rights should be defined through data rather than hardcoded systems.

---

### Influence Framework

**Status:** Planned

Supports influence tracking across territorial, political, economic, social, religious, and organizational contexts.

---

### Stakeholder Framework

**Status:** Planned

Supports multiple actors maintaining interests within the same entity or location.

---

### Governance Framework

**Status:** Planned

Supports authority structures and decision-making power within organizations and political systems.

---

### Contract Framework

**Status:** Planned

Supports agreements composed of rights, conditions, durations, and consequences.

---

### Rights Enforcement Framework

**Status:** Planned

Supports detection, response, and consequences associated with rights violations.

---

### Territorial Control Framework

**Status:** Planned

Uses influence to determine control of geographic areas.

Control thresholds may grant strategic benefits while preserving multi-stakeholder participation.

---

## Current Implementation

Ownership, rights, and influence systems have not yet been implemented directly.

The architectural principles governing these systems have been established through territory control, stakeholder discussions, resource access concepts, and future diplomacy planning.

Current implementation focuses on creating the supporting simulation architecture required for future integration.

---

## Planned Evolution

Future development will establish rights and influence as first-class simulation systems.

Planned areas include:

* Territorial Influence
* Multi-Stakeholder Control
* Ownership Systems
* Rights Systems
* Governance Systems
* Contract Systems
* Diplomacy Systems
* Reputation Consequences
* Crime and Enforcement
* Information Security Rights

The long-term goal is to model authority, legitimacy, and control without relying on simplistic ownership structures.

---

## Relationships To Other Pillars

### Data & Representation

Ownership, rights, influence, and contracts should be represented through data-driven systems.

---

### Time & Simulation

Rights, influence, and governance structures evolve over time.

---

### Geography & Spatial Structure

Ownership and influence frequently apply to geographic entities.

Territorial control is one expression of influence.

---

### Resources & Value

Rights frequently govern access to resources, production, trade, and profit distribution.

---

### Actors

Actors own assets, hold rights, exercise influence, and participate in governance.

---

### Information & Knowledge

Rights, ownership, contracts, and governance structures may be hidden, discovered, traded, or manipulated.

---

### Decision Making & Planning

Actors plan around the authority, permissions, restrictions, and influence available to them.

---

### Conflict & Resolution

Many conflicts emerge from competing claims, rights disputes, influence struggles, and governance challenges.

---

### Events & World Evolution

Rights structures, ownership arrangements, influence distributions, and governance systems may change through events and long-term simulation.

---

# 8. Decision Making & Planning

**Status:** Partially Implemented / Active Development

---

## Purpose

The Decision Making & Planning pillar answers the question:

> Given what an actor knows, wants, possesses, and is capable of doing, what should it do next?

This pillar governs how actors evaluate situations, identify opportunities and threats, establish priorities, generate plans, and select actions.

Actors do not make decisions based on objective reality.

They make decisions based on their beliefs, goals, resources, rights, relationships, capabilities, and constraints.

Decision making serves as the bridge between simulation state and simulation change.

Without planning, actors possess state but cannot act upon it.

---

## Core Concepts

### Planning Is Driven By Needs

Planning begins with needs.

Needs represent deficiencies, pressures, opportunities, desires, or objectives that motivate action.

Examples include:

* Food Security
* Military Security
* Economic Growth
* Political Stability
* Resource Acquisition
* Exploration
* Expansion

Needs create the motivation for planning.

---

### Needs Generate Goals

Goals represent desired future states.

Examples:

```text
Need:
Food Security

Goal:
Increase Food Supply
```

```text
Need:
Security

Goal:
Strengthen Military Presence
```

Goals provide direction without specifying implementation.

---

### Goals Generate Plans

Plans define how a goal may be achieved.

Examples:

```text
Goal:
Increase Food Supply

Possible Plans:

- Gather Food
- Establish Farms
- Purchase Food
- Request Aid
- Raid Neighbor
```

Multiple plans may satisfy the same goal.

---

### Plans Generate Actions

Actions represent executable steps.

Examples:

* Gather Food
* Travel
* Recruit Unit
* Trade Resources
* Negotiate Treaty
* Investigate Rumor

Actions are the lowest level of planning execution.

---

### Planning Operates On Belief

Actors plan using perceived reality rather than objective reality.

Example:

```text
Reality:
Goblin Army = 500
```

```text
Belief:
Goblin Army ≈ 100
Confidence = 40%
```

The resulting plan may be entirely reasonable given the actor's beliefs while still producing poor outcomes.

Planning failures are often information failures rather than decision-making failures.

---

### Opportunities Emerge From State

Opportunities are not predefined objects.

They emerge from the interaction of knowledge, resources, geography, rights, capabilities, and goals.

Example:

```text
Known Mine

Unclaimed

Accessible

Need Ore
```

Creates:

```text
Opportunity:
Claim Mine
```

The planner should identify opportunities dynamically whenever possible.

---

### Planning Is Constrained

Not every theoretically desirable action is possible.

Planning must consider constraints.

Examples include:

* Resources
* Geography
* Information
* Rights
* Relationships
* Time
* Capabilities
* Risk

Constraints help create realistic and varied behavior.

---

### Utility-Based Evaluation

Multiple possible plans may exist simultaneously.

Actors should evaluate alternatives and determine relative desirability.

Evaluation may consider:

* Expected Benefit
* Cost
* Risk
* Time
* Probability of Success
* Strategic Value
* Actor Traits

The current implementation primarily utilizes utility-style scoring.

---

### Multi-Step Planning

Many goals require more than a single action.

The framework should support plans composed of multiple stages.

Example:

```text
Need:
Ore

Plan:
Acquire Mining Rights
→ Establish Mine
→ Gather Ore
```

Multi-step planning allows more sophisticated behavior than immediate action selection.

---

### Horizon Forecasting

Actors should be capable of evaluating potential future outcomes.

Examples:

* Resource Shortages
* Military Threats
* Economic Collapse
* Strategic Opportunities

Forecasting allows actors to act proactively rather than exclusively reactively.

The depth of forecasting may vary based on actor importance, available information, and simulation scale.

---

### Cooperation As A Planning Tool

Actors should be capable of achieving goals through cooperation.

Examples:

* Request Aid
* Trade Resources
* Form Alliances
* Share Intelligence
* Negotiate Access Rights
* Coordinate Defense

Cooperation should be considered alongside self-sufficient solutions whenever appropriate.

---

### Deception As A Planning Tool

Actors may intentionally manipulate information.

Examples:

* Propaganda
* False Reports
* Strategic Misinformation
* Information Leaks
* Hidden Intentions

The likelihood of utilizing deceptive strategies may depend upon actor traits, relationships, goals, and circumstances.

---

### Traits Influence Planning

Actors with identical circumstances may generate different plans.

Examples:

* Aggressive
* Cautious
* Greedy
* Trustworthy
* Deceptive
* Ambitious

Traits should influence plan selection rather than merely modifying outcomes.

---

### Failure Is Valuable

Actors should not always succeed.

Failure may result from:

* Bad Information
* Resource Shortages
* Unexpected Events
* Enemy Actions
* Incorrect Assumptions
* Poor Decisions

Failure often creates new opportunities, conflicts, and emergent narratives.

The framework should support reasonable mistakes.

---

### Replanning

Actors should be capable of adapting to changing circumstances.

Plans may become invalid due to:

* New Information
* Resource Changes
* Rights Changes
* Environmental Changes
* Conflict
* Events

Actors should periodically reevaluate plans and adjust accordingly.

---

### Algorithm Agnosticism

The framework should not be tied to a specific planning methodology.

Possible implementations include:

* Utility AI
* GOAP
* HTN
* Rule-Based Systems
* Hybrid Approaches
* Future Planning Architectures

The architecture should focus on planning concepts rather than specific algorithms.

---

## Systems

### Need Evaluation Framework

**Status:** Implemented

Evaluates actor needs and determines priority scores.

Current implementation serves as the entry point for planning.

---

### Goal Selection Framework

**Status:** Implemented

Generates goals based on evaluated needs.

Current implementation utilizes data-driven goal definitions.

---

### Action Selection Framework

**Status:** Implemented

Selects actions based on goal suitability and scoring.

Current implementation utilizes utility-style evaluation.

---

### Planning Framework

**Status:** Partially Implemented

Supports generation and evaluation of multi-step plans.

---

### Horizon Forecasting Framework

**Status:** Partially Implemented

Supports evaluation of future outcomes and consequences.

---

### Opportunity Identification Framework

**Status:** Planned

Supports discovery and evaluation of emergent opportunities.

---

### Cooperative Planning Framework

**Status:** Planned

Supports collaborative solutions involving multiple actors.

---

### Deception Planning Framework

**Status:** Planned

Supports strategic misinformation, concealment, and manipulation.

---

### Trait Influence Framework

**Status:** Fixed traits, shared packages, traits that end or fade, and rules that give them are [built](../ActorTraitSystem_Architecture.md), with curiosity as the first value they change. Everything else is planned.

The [Actor Trait System design](../ActorTraitSystem_Design.md) covers personal traits and distributed packages at individual and organizational scales. Rights & Influence determines whose traits contribute to a decision. Planning uses the resulting preferences with the actor's own knowledge. An organization's identity persists through leadership changes.

---

### Replanning Framework

**Status:** Planned

Supports adaptation to changing circumstances and newly acquired information.

---

## Current Implementation

Current implementation follows a simplified planning architecture:

```text
Need
→ Goal
→ Action
```

Actors evaluate needs, select goals, score available actions, and execute the highest scoring option.

The horizon-planning path is implemented as a plain C++ service. `FHorizonPlanner`
owns candidate search and deterministic plan selection, while `FPlanningModel`
owns construction, evaluation, and advancement of hypothetical planning-state
copies. Neither class is a UObject or has access to the authoritative simulation
aggregate.

`ULivingWorldSimSubsystem` remains the Blueprint-facing facade. It assembles
read-only definition handles, unit-state views, and planner settings before
delegating to `FHorizonPlanner`. Plan execution remains a separate subsystem
responsibility.

This boundary allows horizon behavior to be tested directly without invoking
the subsystem planning implementation while preserving designer-authored Data
Assets and the existing Blueprint API.

Current limitations include:

* Forecasting is bounded by configured candidate, branch, action, and tick limits
* Delayed enabling chains are not yet explored across forecast-time boundaries
* Some authored utility, probability, and activation settings are not yet used
  by horizon selection
* Reactive behavior
* Reduced long-term strategic reasoning

These limitations are expected to be addressed through future evolution of the planning framework.

---

## Planned Evolution

Future development will expand planning from immediate utility-based action selection into a broader strategic planning architecture.

Planned areas include:

* Multi-Step Plans
* Horizon Forecasting
* Opportunity Evaluation
* Cooperative Planning
* Deceptive Planning
* Strategic Resource Forecasting
* Dynamic Replanning
* Trait-Based Behavioral Variation

The long-term goal is to create actors capable of generating believable, adaptable, and emergent behavior while remaining computationally scalable.

---

## Relationships To Other Pillars

### Data & Representation

Needs, goals, actions, plans, and evaluations should remain data-driven whenever possible.

---

### Time & Simulation

Planning occurs over time and may consider future states.

---

### Geography & Spatial Structure

Location, travel, accessibility, and territorial conditions influence planning decisions.

---

### Resources & Value

Resources often drive goals, opportunities, and constraints.

---

### Actors

Actors generate plans and execute actions.

---

### Information & Knowledge

Actors plan using beliefs rather than objective reality.

Information quality directly influences planning quality.

---

### Rights & Influence

Rights, authority, influence, and governance affect what plans are available and how they may be executed.

---

### Conflict & Resolution

Conflict often emerges from competing plans and objectives.

---

### Events & World Evolution

Events create new opportunities, invalidate existing plans, and generate changing priorities.

---

# 9. Conflict & Resolution

**Status:** Architectural Foundation Defined / Planned

---

## Purpose

The Conflict & Resolution pillar answers the question:

> When multiple possible outcomes exist, how is a result determined?

Conflict is not limited to combat.

Conflict occurs whenever uncertainty, competition, opposition, negotiation, cooperation, or incompatible objectives require resolution.

This pillar provides a generalized framework for determining outcomes and applying consequences throughout the simulation.

Examples include:

* Combat
* Negotiation
* Auctions
* Elections
* Espionage
* Discovery
* Trade Disputes
* Political Struggles
* Environmental Challenges
* Social Interactions

Conflict resolution serves as the mechanism through which simulation state changes.

---

## Core Concepts

### Conflict Is Generalized

Conflict should not be interpreted solely as violence.

A conflict exists whenever multiple outcomes are possible and a resolution mechanism is required.

Examples:

* Army vs Army
* Bidder vs Bidder
* Investigation vs Concealment
* Persuasion vs Resistance
* Scout vs Hidden Threat
* Faction vs Resource Scarcity
* Actor vs Environment

The framework should support all forms of contest and uncertainty through common systems whenever possible.

---

### Conflict Emerges Naturally

Conflict often emerges from competing interests.

Examples:

* Resource Scarcity
* Territorial Claims
* Political Ambition
* Information Control
* Economic Competition
* Religious Differences

Actors should not require explicit hostility to generate conflict.

Conflict frequently emerges from normal planning and goal pursuit.

---

### Conflict May Be Intentional

Some actors may actively seek conflict.

Examples include:

* Expansionist Empires
* Raider Tribes
* Fanatical Cults
* Mindless Hordes
* Bloodthirsty Monsters

Traits, goals, needs, and faction design should influence the likelihood of intentionally pursuing conflict.

---

### Multiple Resolution Paths

The same problem may support multiple solutions.

Example:

```text
Need Iron
```

Possible approaches:

```text
Mine Iron
Purchase Iron
Trade For Iron
Negotiate Access
Raid Mine
Conquer Territory
```

The planner should evaluate available approaches and select among them based on utility, traits, beliefs, and circumstances.

Multiple valid solutions are a core simulation principle.

---

### Deterministic Resolution

Some contests are resolved through direct comparison.

Examples:

* Auctions
* Influence Contests
* Resource Availability Checks
* Ownership Verification

Example:

```text
Highest Bid Wins
```

No randomness is required.

---

### Probabilistic Resolution

Some contests involve uncertainty.

Examples:

* Detection
* Stealth
* Investigation
* Persuasion
* Discovery

Outcomes may be influenced by probability, variance, and incomplete information.

---

### Hybrid Resolution

Many contests combine deterministic and probabilistic factors.

Examples:

* Combat
* Diplomacy
* Espionage
* Politics

Example:

```text
Military Strength
+
Random Variance
=
Battle Result
```

The framework should support mixed resolution approaches.

---

### Resolution Agnosticism

The framework should not assume a specific contest type.

Resolution systems should operate on generic inputs.

Examples:

```text
Stat vs Stat
```

```text
Value vs Value
```

```text
Influence vs Influence
```

```text
Detection vs Concealment
```

Designers should define what is being compared rather than requiring specialized systems for every contest type.

---

### Risk Assessment

Actors should evaluate likely outcomes before initiating contests.

Considerations may include:

* Probability of Success
* Potential Rewards
* Potential Losses
* Alternative Options
* Strategic Importance

Risk assessment should operate on perceived reality rather than objective reality.

---

### Escalation

Conflicts may increase in severity over time.

Examples:

```text
Trespass
→
Theft
→
Border Skirmish
→
War
```

Small disputes should be capable of evolving into larger conflicts.

---

### Grievances

Actors may retain records of harmful actions.

Examples:

* Trespassing
* Theft
* Betrayal
* Assassination
* Resource Disputes
* Treaty Violations

Grievances should possess severity and persistence.

Example:

```text
Minor Trespass
Severity: 5
```

```text
Settlement Destruction
Severity: 100
```

Grievances may influence future planning and relationships.

---

### Grievance Decay

Not all offenses remain equally important forever.

The framework should support grievance decay over time.

Examples:

* Forgiveness
* Reduced Hostility
* Improved Relations
* Reconciliation

This prevents minor incidents from automatically resulting in permanent hostility.

---

### Persistent Conflicts

Not all conflicts resolve immediately.

Examples:

* Wars
* Feuds
* Political Rivalries
* Trade Disputes
* Investigations
* Sieges

These represent ongoing conflict states rather than single contests.

---

### Resolution Events

Individual contests may occur within larger conflicts.

Example:

```text
War
├─ Battle
├─ Raid
├─ Negotiation
├─ Ambush
└─ Treaty
```

The conflict state persists even as individual resolution events occur.

---

### Non-Binary Outcomes

Conflict outcomes should exist on a spectrum.

Examples:

* Major Success
* Success
* Partial Success
* Stalemate
* Partial Failure
* Failure
* Catastrophic Failure

Binary win/lose outcomes are often insufficient.

---

### Partial Success

Actors may achieve some, but not all, objectives.

Example:

```text
Requested:
100 Iron

Received:
60 Iron
```

The actor gains value while still retaining unmet needs.

Partial success should naturally generate future planning opportunities.

---

### Unresolved Outcomes

A contest may modify the world without fully resolving the underlying conflict.

Example:

```text
Battle
```

Result:

```text
Both Sides Suffer Losses
Neither Side Retreats
```

The war continues.

Conflict resolution should not automatically terminate conflict.

---

### Contest Entry & Exit Conditions

Some contests permit voluntary withdrawal.

Examples:

* Auctions
* Negotiations
* Trade Agreements

Other contests may constrain participation.

Examples:

* Sieges
* Natural Disasters
* Starvation
* Invasions

The framework should support contest-specific entry and exit conditions.

---

### Hidden Information

Participants may not possess complete information.

Examples:

* Hidden Armies
* Secret Alliances
* Concealed Resources
* Bluffing
* Misinformation

Conflict resolution frequently operates on perceived reality rather than objective reality.

---

### Multi-Party Contests

The framework should support more than two participants.

Examples:

* Elections
* Auctions
* Political Coalitions
* Territorial Influence Struggles
* Multi-Faction Wars

The framework should not assume binary opposition.

---

### Conflict Does Not Require Winners

Some outcomes may benefit multiple participants.

Examples:

* Trade Agreements
* Alliances
* Joint Ventures
* Negotiated Settlements

Possible outcomes include:

* Win-Win
* Win-Lose
* Lose-Lose
* Mixed Outcomes

The framework should support mutually beneficial resolutions.

---

### Consequences Drive Simulation

The purpose of conflict resolution is not determining winners.

The purpose is generating new world state.

Potential consequences include:

* Resource Changes
* Rights Changes
* Ownership Changes
* Influence Changes
* Relationship Changes
* Information Changes
* Reputation Changes
* Territorial Changes
* Actor Changes

Conflict resolution serves as a world-state transition mechanism.

---

## Systems

### Generic Resolution Framework

**Status:** Planned

Provides a common system for resolving contests using arbitrary inputs, modifiers, and resolution methods.

---

### Deterministic Resolution Framework

**Status:** Planned

Supports direct comparison contests.

---

### Probabilistic Resolution Framework

**Status:** Planned

Supports uncertainty-driven contests.

---

### Hybrid Resolution Framework

**Status:** Planned

Supports contests combining deterministic and probabilistic factors.

---

### Grievance Framework

**Status:** Planned

Tracks offenses, severity, persistence, and escalation potential.

---

### Escalation Framework

**Status:** Planned

Supports growth of conflicts over time.

---

### Conflict State Framework

**Status:** Planned

Supports persistent conflicts that span multiple resolution events.

---

### Consequence Framework

**Status:** Planned

Applies world-state changes resulting from contest outcomes.

---

## Current Implementation

Dedicated conflict systems have not yet been implemented.

Current simulation primarily resolves needs, goals, and actions without generalized contest resolution.

Architectural principles for conflict, escalation, grievances, and resolution have been established and will guide future development.

---

## Planned Evolution

Future development will establish a generic resolution framework capable of supporting:

* Combat
* Diplomacy
* Politics
* Espionage
* Discovery
* Trade
* Negotiation
* Social Interactions
* Environmental Challenges

The long-term goal is to provide a unified system for resolving competing outcomes across all simulation domains.

---

## Relationships To Other Pillars

### Data & Representation

Conflict definitions, modifiers, and outcomes should remain data-driven.

---

### Time & Simulation

Conflicts may evolve, escalate, decay, and persist over time.

---

### Geography & Spatial Structure

Many conflicts occur within or over geographic locations.

---

### Resources & Value

Scarcity, ownership, and resource competition frequently generate conflict.

---

### Actors

Actors initiate, participate in, and react to conflicts.

---

### Information & Knowledge

Conflict resolution frequently operates on perceived reality rather than objective reality.

---

### Rights & Influence

Ownership, authority, influence, contracts, and governance structures often define what is being contested.

---

### Decision Making & Planning

Planning generates many of the goals and actions that produce conflicts.

Conflict outcomes influence future planning.

---

### Events & World Evolution

Conflicts create events and may fundamentally reshape the simulation world.

---

# 10. Events & World Evolution

**Status:** Architectural Foundation Defined / Planned

---

## Purpose

The Events & World Evolution pillar answers the question:

> How does meaningful change occur, propagate, and become visible within the simulation?

Events represent meaningful changes to the world, its actors, its resources, its relationships, and its state.

Events are not merely notifications or messages.

Events are simulation objects that represent, communicate, and propagate meaningful change.

This pillar provides the framework for introducing new circumstances, recognizing emergent situations, generating narrative opportunities, and evolving the simulation over time.

---

## Core Concepts

### Events Are Meaningful State Changes

Events are distinct from raw world state.

Example:

```text
Food = 10
Military = 50
Threat = 80
```

represents state.

Whereas:

```text
Famine Threatening Settlement
```

represents an event.

Events package meaningful changes into simulation objects that can be understood, communicated, stored, and acted upon.

---

### Events Are Simulation Objects

Events should be represented as first-class simulation entities.

Events may:

* Possess data
* Possess duration
* Have stakeholders
* Generate information
* Generate memories
* Trigger planning
* Create quests
* Cause additional events

Events are not merely UI notifications.

---

### Events Create New Circumstances

Events frequently introduce new situations into the simulation.

Examples:

* Portal Opens
* Military Arrives
* Ancient Ruins Discovered
* New Trade Route Established
* Plague Begins
* Drought Starts

Events serve as mechanisms for introducing change into otherwise stable systems.

---

### Events May Be Scripted

Events may be intentionally authored by designers.

Examples:

```text
Military Arrives On Day 100
```

```text
Portal Opens During Story Chapter
```

```text
Ancient Evil Awakens
```

Scripted events may occur:

* Deterministically
* Randomly
* Conditionally
* Through event pools
* Through director systems

---

### Events May Be Procedural

Events may emerge from simulation conditions.

Examples:

```text
Food Shortage
+
Winter
=
Famine
```

```text
Rapid Military Growth
+
Political Instability
=
Civil War
```

Procedural events should emerge naturally from world state whenever possible.

---

### Events May Be Emergent

Some events are not directly authored or generated through predefined conditions.

Instead, they emerge from interactions between systems.

Examples:

* Unexpected Wars
* Economic Collapse
* Alliance Chains
* Cascading Faction Failures
* Political Revolutions

Emergent events are often among the most interesting outcomes of simulation.

---

### Events Can Recognize Meaning

The framework should be capable of identifying noteworthy world conditions.

Examples:

```text
Population Drops 50%
```

```text
Military Strength Doubles In 10 Days
```

```text
Unknown Threat Expands Rapidly
```

The simulation should be capable of recognizing significant changes and generating events from them.

---

### Event Visibility

Events may occur before actors become aware of them.

Example:

Reality:

```text
Ancient Evil Awakens
```

Knowledge:

```text
No Actors Aware
```

Actors must discover events through information systems.

Event existence and event awareness are separate concepts.

---

### Events Generate Information

Events frequently produce knowledge.

Examples:

* Rumors
* Reports
* Evidence
* Historical Records
* Witness Accounts

Events are major sources of information throughout the simulation.

---

### Events Generate Memories

Events may create lasting memories.

Examples:

* Wars
* Betrayals
* Disasters
* Discoveries
* Victories

Actors may remember events differently depending on perspective, involvement, and available information.

---

### Events Have Stakeholders

Events frequently affect multiple actors.

Examples:

```text
Festival
```

Stakeholders:

* Settlement
* Merchant Guild
* Church
* Local Population

Example:

```text
War Declaration
```

Stakeholders:

* Attacking Faction
* Defending Faction
* Allies
* Neighboring States
* Merchants

Stakeholders may react differently to the same event.

---

### Event Scope

Events may exist at multiple scales.

Examples:

#### Personal

```text
NPC Marries
```

#### Local

```text
Mine Collapses
```

#### Regional

```text
Plague Outbreak
```

#### Global

```text
Military Arrives
```

#### Meta

```text
Alternate Start Unlocked
```

The framework should support all scales of meaningful change.

---

### Event Duration

Some events occur instantly.

Examples:

* Assassination
* Discovery
* Treaty Signing

Others may persist.

Examples:

* Drought
* Plague
* Religious Schism
* Economic Depression
* War

Event duration should be supported when appropriate.

---

### Event Chains

Events frequently create additional events.

Example:

```text
Portal Opens
```

↓

```text
New Faction Arrives
```

↓

```text
Territorial Conflict
```

↓

```text
War Begins
```

↓

```text
Settlement Destroyed
```

↓

```text
Refugee Crisis
```

The framework should support cascading chains of consequences.

---

### Events Create Opportunities

Events frequently generate opportunities for action.

Examples:

* Investigation
* Exploration
* Diplomacy
* Trade
* Conflict
* Cooperation

Events often serve as catalysts for planning and player interaction.

---

### Events Drive Quest Generation

Quest generation should primarily emerge from events.

Conceptually:

```text
Quest
=
Event
+
Desired World Change
+
Reward
```

Example:

```text
Bandits Disrupt Trade Route
```

Potential responses:

* Eliminate Bandits
* Escort Caravans
* Negotiate Truce
* Investigate Source

Events provide natural quest hooks.

---

### Events May Change World State

Events may modify:

* Resources
* Ownership
* Rights
* Influence
* Relationships
* Reputation
* Geography
* Population
* Information
* Actors

Events frequently serve as mechanisms for world-state transformation.

---

### Events May Enable Future Events

Events may unlock future possibilities.

Examples:

* Story Progression
* Faction Evolution
* Technology Development
* World Evolution
* Meta Progression

This allows worlds to evolve over time in response to prior history.

---

### Meta-Progression Events

Some projects may support persistence beyond individual simulation runs.

Examples:

* Alternate Starts
* Unlockable Content
* Historical Outcomes
* Persistent World Flags

These systems are optional and content-dependent.

The framework should support them without requiring them.

---

## Systems

### Event Framework

**Status:** Planned

Supports creation, storage, management, and propagation of events.

---

### Event Detection Framework

**Status:** Planned

Identifies noteworthy world conditions and generates procedural events.

---

### Scripted Event Framework

**Status:** Planned

Supports authored events, triggers, and event pools.

---

### Procedural Event Framework

**Status:** Planned

Generates events from simulation conditions.

---

### Event Chain Framework

**Status:** Planned

Supports cascading events and consequence propagation.

---

### Event Visibility Framework

**Status:** Planned

Supports event discovery and information distribution.

---

### Event Stakeholder Framework

**Status:** Planned

Tracks affected parties and event participants.

---

### Quest Generation Framework

**Status:** Planned

Generates opportunities and objectives from event analysis.

---

### Meta-Progression Framework

**Status:** Optional / Content Dependent

Supports persistence between simulation runs when applicable.

---

## Current Implementation

Dedicated event systems have not yet been implemented.

Current simulation primarily evolves through direct state changes and planning outcomes.

Architectural principles governing event generation, recognition, propagation, and consequence handling have been established and will guide future implementation.

---

## Planned Evolution

Future development will establish events as first-class simulation entities.

Planned areas include:

* Event Detection
* Scripted Events
* Procedural Events
* Event Chains
* Event Visibility
* Quest Generation
* Event-Driven Narrative
* World Evolution
* Meta Progression Support

The long-term goal is to create worlds capable of generating meaningful history, opportunities, stories, and consequences through simulation.

---

## Relationships To Other Pillars

### Data & Representation

Events should be represented through data-driven definitions whenever possible.

---

### Time & Simulation

Events occur, persist, evolve, and expire over time.

---

### Geography & Spatial Structure

Events frequently occur within geographic locations and may affect spatial systems.

---

### Resources & Value

Events often modify resources and create new opportunities for value generation.

---

### Actors

Actors create, participate in, react to, and remember events.

---

### Information & Knowledge

Events generate information and may require discovery before becoming known.

---

### Rights & Influence

Events may modify ownership, rights, authority, governance, and influence structures.

---

### Decision Making & Planning

Events create new priorities, opportunities, risks, and planning considerations.

---

### Conflict & Resolution

Conflicts frequently generate events, and events frequently generate conflicts.

The two systems are deeply interconnected.

---

# Simulation Infrastructure

**Status: Partially Implemented**

Simulation infrastructure provides the foundational runtime systems that support all architectural pillars.

Current infrastructure includes:

* LivingWorldSimSubsystem
* Simulation Runner
* Data Asset Framework
* Gameplay Tag Integration
* Blueprint Integration
* Designer-Facing Data Definitions
* Runtime Simulation Execution Framework

Core simulation logic is implemented in C++ while maintaining designer-facing configuration workflows.

The infrastructure layer exists to support content-agnostic simulation systems while minimizing the need for project-specific code modifications.

---

# Current Active Development

Primary development focus:

* Planning System Refactoring
* Horizon-Based Planning
* Territory Systems
* Site Systems
* Unit Systems
* World Generation Systems
* PCG Integration

---

# Known Limitations

Current implementation remains focused primarily on strategic faction simulation.

Many architectural pillars are defined but not yet fully implemented.

Several systems currently operate using simplified approximations that are intended to validate architectural assumptions before more sophisticated implementations are introduced.

Future development will continue expanding these systems while maintaining content agnostic and data-driven design principles.

---

# Documentation Note

This document describes the conceptual architecture of LivingWorldSim.

It is intentionally focused on simulation philosophy, architectural pillars, and long-term design goals rather than temporary implementation details.

Implementation details may change significantly over time as systems evolve.

Architectural principles should remain relatively stable and serve as the primary reference when evaluating future design decisions.

This document should be updated whenever major architectural systems, assumptions, or design philosophies evolve.

---

# Architectural Summary

LivingWorldSim is a data-driven world simulation framework in which actors with imperfect information compete for influence over resources, locations, rights, opportunities, and outcomes across multiple levels of abstraction.

The framework is designed to remain content agnostic, scalable, and extensible while supporting emergent behavior, procedural storytelling, and dynamic world evolution.

The ten architectural pillars described in this document form the conceptual foundation upon which all current and future LivingWorldSim systems are built.
