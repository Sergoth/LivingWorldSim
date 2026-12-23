# LivingWorldSim | Actor Trait System

**Status** — T1–T11 record agreed design decisions as of 2026-12-22. The [implementation phases](#implementation-phases) and [first handoff to Claude](Handoff_ActorTraitSystem_AT1.md) are proposed delivery boundaries. Phases AT1 and AT2 are built, see [how they work](ActorTraitSystem_Architecture.md). AT3 to AT6 are not.

[Project doctrine](AI_CONTEXT/00_ProjectDoctrine.md#progressive-complexity) · [Architectural pillars](AI_CONTEXT/02_CurrentArchitecture.md) · [Current Knowledge behavior](KnowledgeSystem_Architecture.md)

## What a designer can do

Give two factions the same map, needs and resources. Make one more curious and see when it pays for a survey while the other keeps its crew at home. Later, let experience change that preference. The same trait model should work for an individual, a group or a faction, including actors that never run their own planner.

## Progressive Complexity

Start with a fixed trait. **Automatic evolution is off by default.** A designer who only wants a permanent modifier can stop there.

| Designer goal | Authoring experience |
|---|---|
| Make a trait change over time | Pick a named preset from a palette and preview what will change. |
| Tune it | Adjust the common settings, such as a decay rate or a baseline, without having to build the rule. |
| Define new behavior | Inspect, combine and customize rules, then save and share the result as a reusable preset. |
| Extend the framework | Use Blueprint or C++ when a new behavior needs an extension. |

For example, a designer might give a faction heightened caution after a defeat, then select **Return to Baseline**. The designer could change how long recovery takes and later make recovery slower during a conflict. The same trait remains attached throughout. This example illustrates the authoring experience. The preset catalog and tuning values remain open.

## Agreed decisions

### T1. Personal traits and explicit packages

Every actor has a mutable personal trait bank and any number of package attachments. Personal entries can contain scoped modifiers, such as separate reputation adjustments for different actors. Designers define the meaning of each package. An individual can simultaneously receive packages for ancestry, membership, rank and a reward.

A group can create and revise packages for its members. It explicitly selects what it distributes. Its own personality stays separate. Changes propagate to existing recipients according to T2.

### T2. Configurable propagation

Designers choose when distributed effects reach recipients. Supported design cases include immediate application, learning about a change, completing training and satisfying an access condition. A package can therefore change while some recipients still lack an effect.

For example, the River Clan adds *For the River Clan!* to its membership package during a war. It grants +1 attack and +1 damage against Blacktooth members. An isolated scout could receive it immediately or after hearing the news. Once the scout has the trait, T8 determines whether it applies to a particular target.

### T3. Retention and earned changes

On detachment, an effect can disappear, persist as a personal trait, decay, remain until a condition is met or transform. Preserve its origin. A temporary grant can also confer a lasting personal benefit through use while access is active. A member who earned proficiency keeps it when the training bonus ends. Membership alone need not award proficiency.

### T4. Trait representation

Support presence, continuous intensity, discrete levels, signed values, normalized values, stacks and duration. Designers can configure bounds, scaling and conditions as applicable. A temporary status such as poisoning uses this same foundation. Content defines the meaning of a status and its effects.

### T5. Stacking and modifier operations

Resolve repeated instances separately from different modifiers affecting one value.

* Instance policies include unique, refresh duration, extend duration, stack intensity, independent instances, strongest wins, replace and unique per source. Support optional caps.
* Value operations include flat changes, additive and multiplicative percentages, overrides, floors and ceilings.
* Preserve eligible contributions and their sources when temporarily suppressed. If the strongest grant expires, the next eligible grant can take effect. Resolution must be deterministic. Exact precedence and tie rules remain open.

### T6. Authority and institutional identity

An organization retains its own personality across leadership changes. Rights & Influence determines who participates in each decision and with what weight. Support organizational decisions, delegated authority and weighted participation. A leader's influence can change with the strength of their position. A leader's actions may also shape the institution over time through T7.

Replacing a leader can immediately change a decision without rewriting the institution's traits. A faction can operate with its own personality alone when no leadership is simulated.

### T7. Optional evolution

Use one configurable rule mechanism for actions taken, outcomes, external experiences and sustained exposure. Existing traits may influence how an actor responds to the same experience. Designers can choose, combine, customize and create presets. Introduce advanced sources as their supporting systems mature.

### T8. Condition evaluation and confidence

Designers choose how each condition is evaluated. Different conditions on the same trait can use different modes.

| Mode | What satisfies the condition |
|---|---|
| Objective | The condition holds in the actual world, regardless of the actor's belief. |
| Perceived | The actor believes the condition holds and the supporting belief meets the designer's minimum confidence for that condition. Misinformation can activate or suppress the effect. |
| Verified | The actor has sufficient evidence that the condition holds and it also holds in the actual world. |

For perceived conditions, compare the belief's confidence on the day being evaluated with the minimum using `confidence >= minimum`. Use the [Knowledge confidence calculation](../Source/LivingWorldSim/Private/Simulation/KnowledgeModel.cpp), which accounts for source reliability, transmission and age. A missing belief cannot establish membership even if the minimum is zero. In forecasts, use the confidence projected for the relevant day from evidence available at planning time.

For example, with a 70% minimum, a false report identifying a merchant as Blacktooth at 80% confidence activates the perceived bonus. At 70% it still qualifies. At 69% it no longer qualifies. The same false report cannot satisfy a verified membership condition. These percentages illustrate the boundary and set no global default.

Only authoritative resolution can check hidden truth for objective and verified effects. Two worlds that differ solely in a hidden affiliation must yield the same planning inputs and choices, even if execution produces different results.

### T9. Traits, knowledge and the value of investigation

Designers can configure three independent ways traits affect Knowledge. Examples illustrate possibilities across the full design scope.

| Influence | Question | Example |
|---|---|---|
| Information valuation | What is worth finding out? | A cautious actor prioritizes intelligence about nearby threats. |
| Acquisition capability | How effectively can the actor find it out? | A trained observer contributes more discovery effort per visit. |
| Information processing | How does the actor interpret or retain a report? | A skeptical actor gives secondhand reports less weight. |

Uncertainty can motivate investigation even at zero curiosity. Its importance depends on both the actor's sensitivity to uncertainty and how much the information matters to its current plans. Curiosity can still make discovery worthwhile without an immediate use. Investigation competes with other actions for time and resources.

For example, an actor with one available scout has equally uncertain reports about two crossings. Only one crossing lies on its planned route. With equal cost, timing and expected improvement in confidence, a cautious actor with zero curiosity should favor investigating that crossing. If its route changes, the priority should follow the new route. The planner can value a better-informed choice without predicting which crossing is safe.

### T10. Information relevance, consequences and risk tolerance

Infer which facts matter to a plan from the information its evaluation uses wherever practical. Designers can supplement, override or disable that inference. For example, a designer can flag a route report as important to a particular action, set its importance and desired confidence, or exclude it from consideration.

Three questions guide the decision to seek confirmation.

* **Relevance.** Could a different answer change the actor's choice?
* **Consequences.** Given what the actor knows, what could it lose by relying on a mistaken belief?
* **Risk tolerance.** How willing is this actor, given its traits, to accept that exposure?

At equal confidence and investigation cost, an actor has more reason to confirm a route before sending its only supply convoy than before sending a replaceable scout. Given the same convoy and evidence, a risk-tolerant actor may proceed while a cautious one seeks confirmation. Both can assign the same confidence to the report. Risk tolerance changes willingness to act on that evidence.

Use the actor's beliefs to assess possible consequences. The planner cannot look up the actual danger to decide whether a report is worth checking. Detailed comparisons across alternative outcomes remain a later planner enhancement. The initial estimation method is open.

### T11. Acting under uncertainty and the effects of circumstances

Designers choose the information policy for a decision.

| Policy | Behavior |
|---|---|
| Soft preference **(default)** | Falling short of desired confidence makes the action less attractive. Urgency, consequences, alternatives and the actor's risk tolerance can still make acting now the best choice. |
| Hard minimum | Below the configured confidence the decision is ineligible, even under pressure. |
| Emergency override | An explicit designer-defined circumstance can temporarily relax the specified requirement. The ordinary policy resumes when the exception ends. |

These policies govern choosing a plan. T8 independently governs whether a particular effect applies. A desperate actor can accept uncertainty without gaining confidence, discovering a fact or activating a modifier whose evidence requirement it fails.

Circumstances can confer temporary traits on any actor. Designers can use **both severity and duration** to determine whether the experience leaves a lasting change. The temporary response and the lasting consequence have separate lifetimes. A brief shortage might cause temporary desperation alone. A prolonged, severe shortage might also leave a lasting preference for larger reserves. Both are content examples. The framework supplies the rules for exposure and change.

## Implementation phases

Each phase describes a usable capability and an observable result. Claude can divide a phase into smaller construction steps, builds and test checkpoints. Completing those steps never expands the requested delivery. The first handoff covers **AT1 only**. AT1 and AT2 together cover the initial foundation, behavioral integration and basic evolution. Later phases can be scheduled as their dependencies mature.

| Phase | What the designer can do | Demonstration before moving on |
|---|---|---|
| **AT1 · Fixed traits and packages** | Give an actor personal modifiers and multiple live packages. Revise a package for all recipients. Inspect how they combine. Use curiosity as the first real consumer. | In the existing close choice between gathering and surveying, a package changes the chosen plan. Removing it restores the original preference. Unmodified scenarios keep their results. |
| **AT2 · Time, conditions and basic evolution** | Add timed and conditional effects, decay, thresholds, basic retention and reusable presets. Use an actor's own circumstances to grant a temporary trait. Extend stacking to handle duration and independent instances. | A brief shortage grants a temporary response that expires. A severe, sustained shortage can also produce a lasting trait under an authored rule. Saving midway preserves elapsed exposure. |
| **AT3 · Knowledge and perception** | Configure objective, perceived and verified conditions, confidence thresholds, discovery effort and interpretation of reports independently of curiosity. | A false report at the threshold activates a perceived bonus. It fails verification and ages below the threshold. Two actors with identical evidence cannot infer hidden membership from plan scores. |
| **AT4 · Investigation and risk** | Combine inferred and authored information relevance, consequences, risk tolerance and the three decision policies in T11. | A cautious actor with zero curiosity investigates a consequential uncertainty. With a deadline, compare acting now, investigating and choosing an alternative under each policy. |
| **AT5 · Experience and retention** | Extend the same evolution rules to actions, outcomes, external events and sustained exposure. Add trait-dependent responses, earned personal benefits, transformation and remaining retention policies. | Two recipients lose the same training package. Only the recipient who met its practice requirement keeps the earned benefit. |
| **AT6 · Organizations and authority** | Add delayed package propagation through knowledge, training or access. Apply delegated and weighted authority as those systems mature. Exercise the same trait model on individual and organizational actors. | An isolated member learns about a revision later. Changing leaders shifts decisions while preserving institutional traits. Repeated leadership choices can gradually change the institution. |

### Foundations to preserve from AT1

* **Actor identity and scale.** Keep the trait model independent of the faction planner. A faction is the first runtime host. A state-only individual should be able to use the same model without a planner, a Knowledge book or a full population simulation.
* **Source and lifetime.** Distinguish reusable definitions, an actor's personal entries, a group's distributed package and the attachment through which an actor receives it. Preserve source identity so detachment, future delayed updates and earned personal effects can be resolved independently.
* **Decision boundaries.** Resolve effects from explicit inputs. Separate what an actor may know from privileged inspection and execution. Keep forecast evaluation free of authoritative writes. Future confidence, timing and authority rules can then supply additional inputs.
* **Designer control.** Keep common defaults usable, preserve a trace of contributing sources and validate unsupported choices. Expose each advanced policy when its behavior is delivered. Avoid speculative editors, empty extension classes and settings that silently do nothing.
* **Continuity.** Use stable identities for saved data. Keep the no-traits baseline and deterministic replay checks in every phase. Test new behavior against both an uninterrupted run and a save/restore continuation.

## Knowledge and planning boundaries

**Current behavior.** Factions already have scenario-authored curiosity between 0 and 1. A Knowledge need scales its score by `1 + CuriosityWeight × Curiosity`. This changes need pressure and the cost of remaining short. The [exploration tests](../Source/LivingWorldSim/Private/Tests/LivingWorldKnowledgeExplorationTests.cpp) include a close choice that curiosity can reverse. The general trait system is planned.

Today, [investigation selection](KnowledgeSystem_Architecture.md#5b-investigating-from-choice-to-report) compares how much each target would relieve Knowledge needs when the report arrives. The forecast can credit a fresh report while leaving its contents unknown. T9 adds the relevance of the information to a particular plan as a design goal.

**Design constraints for integration**

* Preserve the existing scenario result when no traits apply. A preference for discovery changes willingness to pay for information. Improving the ability to acquire it is a separate effect.
* Planning uses the actor's own state and beliefs. A conditional modifier must never reveal a hidden identity, membership or fact through a score, candidate choice or predicted outcome. Observation and execution resolve real-world effects.
* Apply the same effective preferences to live need evaluation and to the [horizon forecast](../Source/LivingWorldSim/Private/Simulation/HorizonPlanner.cpp). Comparing imagined plans cannot grant experience, consume a real status or change a shared package.
* Let designers trace the result from a contributing source through the active rule to the changed value. Keep privileged inspection separate from actor knowledge.

## Decisions to revisit by phase

The [AT1 handoff](Handoff_ActorTraitSystem_AT1.md) gives narrow proposed defaults for the first delivery. The remaining choices can wait for the phase that needs them.

* **AT2** — How do separate episodes of exposure accumulate or recover? How should simultaneous rules, conflicting overrides, caps and duration refreshes resolve?
* **AT3** — Which acquisition and interpretation presets ship first? How does a designer specify sufficient evidence for verified conditions?
* **AT4** — How should the planner estimate consequence, price delay and react when no plan clears a hard minimum?
* **AT5** — What happens to partial progress when access is lost and later regained?
* **AT6** — What effect stays active while a revision or withdrawal is in transit? Can a trait override its package's propagation policy? How do overlapping authorities combine?
