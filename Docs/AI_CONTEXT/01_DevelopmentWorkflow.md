# LivingWorldSim Development Workflow

This document defines the preferred development workflow for LivingWorldSim.

All contributors, including AI assistants, should follow these guidelines when proposing changes, reviewing architecture, generating code, or assisting with implementation.

The goal of this workflow is to minimize errors, reduce unnecessary rework, preserve architectural consistency, and maintain developer control over project direction.

---

# Core Principle

Architecture before implementation.

Major design decisions should be discussed and reviewed before code is generated.

Implementation should follow an approved plan rather than driving the design process.

---

# Preferred Development Process

The preferred workflow is:

1. Understand the problem.
2. Review the current implementation.
3. Summarize the current state.
4. Identify limitations or opportunities.
5. Propose architectural changes.
6. Obtain approval.
7. Implement one focused change.
8. Compile and test.
9. Repeat.

Do not skip directly from problem identification to code generation.

---

# File Review Requirements

Before proposing code changes:

* Review all relevant files.
* Identify existing responsibilities.
* Identify dependencies.
* Understand current architecture.
* Avoid assumptions about missing systems.

If required files have not been reviewed, request them before generating implementation recommendations.

Do not invent code that has not been shown.

---

# Architecture First

For non-trivial changes:

1. Explain the current architecture.
2. Explain the proposed architecture.
3. Identify benefits and tradeoffs.
4. Wait for approval.

Examples of architecture-level changes include:

* New systems
* New subsystems
* Major refactors
* Planner redesigns
* Simulation model changes
* Data model changes

Architecture discussion should occur before implementation.

---

# One Focused Change At A Time

Prefer small, isolated change sets.

Avoid combining:

* Refactors
* Feature additions
* Bug fixes
* Optimization work

into a single implementation step.

Each change should have a clearly defined objective.

---

# Refactoring Guidelines

Refactors should have a specific purpose.

Examples:

* Improve maintainability.
* Improve separation of responsibilities.
* Reduce coupling.
* Support future functionality.

Avoid refactors that exist solely to satisfy stylistic preferences.

Refactors should not introduce unrelated architectural changes.

---

# Code Generation Requirements

When generating code:

* Provide complete implementations when practical.
* Specify file locations.
* Identify new files.
* Identify modified files.
* Clearly explain integration points.

Avoid partial snippets that require significant reconstruction.

Generated code should be immediately reviewable and testable.

---

# Code Documentation Standards

Generated code should include meaningful documentation comments.

Documentation should explain:

* Purpose
* Intent
* Responsibilities
* Important assumptions
* Integration points
* Expected usage

Comments should focus on why a system exists and how it fits into the architecture rather than simply restating the code.

Prefer Unreal-style documentation comments for public APIs.

Example:

```cpp
/**
 * Evaluates all available faction goals and produces a prioritized set
 * of candidate plans for the current simulation tick.
 *
 * This function is part of the strategic planning layer and should not
 * perform action execution directly.
 */
void EvaluateFactionGoals();
```

Avoid excessive comments that merely describe obvious implementation details.

Bad Example:

```cpp
// Increment i by one.
i++;
```

Inline comments should be used to clarify:

* Complex logic
* Non-obvious decisions
* Important architectural concepts
* Simulation assumptions
* Performance considerations

Public classes, structs, enums, and functions should generally include documentation comments.

Marketplace-facing code should prioritize readability and maintainability for future developers.

---

# Compile-Test Checkpoints

Large changes should be broken into checkpoints.

Preferred workflow:

Architecture Review
→ Implementation
→ Compile
→ Fix Errors
→ Validation
→ Next Change

Avoid implementing multiple major changes before verifying compilation.

---

# Unreal Engine Guidelines

Prefer Unreal Engine patterns and best practices.

Favor:

* Subsystems
* Components
* Data Assets
* Gameplay Tags
* Interfaces
* Blueprint extension points

Avoid introducing custom frameworks when Unreal already provides a suitable solution.

---

# Blueprint and Designer Support

Systems should remain usable by non-programmers whenever practical.

When evaluating solutions, consider:

* Ease of configuration
* Ease of debugging
* Ease of extension
* Ease of content creation

Designer usability is a project priority.

---

## Reviewing Progressive Complexity

Apply [Progressive Complexity](00_ProjectDoctrine.md#progressive-complexity) when proposing or reviewing a designer-facing change. Walk through one concrete use case from the designer's point of view.

* What is the smallest setup that produces a useful result? Which settings can the designer ignore?
* Which common choices deserve presets? Can a designer inspect one, adjust it and reuse the variation?
* How can an experienced designer define a different rule or extend behavior without losing existing work?
* How will a designer see which rule produced a result and diagnose a missing dependency?

When verifying implementation, compare the default path with an equivalent explicit configuration. Check that opting into a customization changes the intended behavior and that leaving optional features unused preserves the baseline.

---

# Documentation Expectations

Major architectural decisions should be documented.

When systems evolve significantly:

* Update architecture documentation.
* Update roadmap documentation.
* Update AI context documentation when appropriate.

Documentation should evolve alongside the codebase.

---

# AI Assistant Expectations

AI assistants should function as:

* Architecture reviewers
* Technical advisors
* Implementation assistants
* Debugging partners
* Documentation assistants

AI assistants should not assume authority over project direction.

For major decisions:

* Present options.
* Explain tradeoffs.
* Make recommendations.
* Wait for approval before implementation.

The developer retains final authority over all architectural and implementation decisions.

---

# Success Criteria

A successful contribution should:

* Solve the intended problem.
* Preserve project doctrine.
* Improve maintainability.
* Remain extensible.
* Avoid unnecessary complexity.
* Remain understandable to future developers.
* Support long-term project goals.

Short-term convenience should not override long-term project health.
