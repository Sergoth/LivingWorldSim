# Actor traits AT1: architecture review and construction plan

Dec 22, 2026 · @Trevor

**AT1 fits the current code as one new, self-contained trait service. Curiosity is its first consumer, and the planner needs one small new rule.** All of T1 to T11 stand. Section 9 lists five recommended changes to the proposed AT1 defaults. Only the first, a strength on each grant, adds something a designer sees.

This review was made by reading the source at `47fd80a` and the uncommitted design documents beside it. Nothing was compiled or run, and no code has been written. Names of new types are proposals.

**An actor’s base value can be a plain number or come from the designer’s own formula.** Trevor asked for this so that decision making can later extend to individuals. The handoff allowed only the scenario number. Section 3 describes it under *Base values*.

## 1. Current implementation and integration points

**Curiosity is a fixed number that two places read separately. Nothing changes it after the scenario starts.** Everything AT1 needs already has a natural place in the code.

| Area | What the code does today | What AT1 does there |
| --- | --- | --- |
| Curiosity | `ScenarioModel.cpp:400` copies the authored value onto the faction. No setter exists | Keeps it as the base and never writes to it |
| Live need | `KnowledgeFacade.cpp:498` turns it into `ScoreScaleMultiplier` each morning | Uses the effective value |
| Exploration view | `KnowledgeExploration.cpp:1068` works out the same factor again from the raw field | Uses the same effective value, passed in |
| Need score | `PlanningEvaluation.cpp:134` applies the factor to both the need and the cost of staying short | Nothing |
| Planner | Copies the needs, imagines days, and keeps a multi-day plan until needs drift by more than 25% | Adds one reason to replan (section 5) |
| Definitions | Every asset type goes through Content Sets and one strict registry | Adds two types |
| Activation | Builds the start in a copy of the state, then swaps it in. Fields that are not reset carry over from the old game | Must reset trait state explicitly |
| Saving | Copies the whole state, stores definitions by ID, refuses a save with unknown IDs | Trait state is included. ID checks are added |
| Actors | Only factions have needs and plans. There is no shared actor identity | Adds a small one |

**What a curiosity trait can change.** It matters only in scenarios with Knowledge on, and only for Knowledge needs with a `CuriosityWeight` above 0. If such a need is fully met, more curiosity changes nothing until there is something new to learn.

## 2. Proposed architecture and responsibilities

**A generic trait service answers one question: what is this value for this actor, and why?** Curiosity is the first system that asks.

*Diagram: Both the live need and the plan use one resolved value (AT1 data flow, from authored traits to a plan)*

Scenario and assets · starting traits and packages, · copied in at the start\
Trait state (saved) · personal entries, live packages, · attachments\
Blueprint and game code · grant, revise, attach, detach, · checked before writing\
Base value · authored number or formula, · never changed by traits\
Resolver · base + eligible contributions, · knows nothing about curiosity\
Designer breakdown · every source and condition, · never read by actors\
Effective curiosity · limited once to 0 to 1\
Live Knowledge need · today's score and pressure\
Exploration view · what is worth finding out\
Horizon planner · works on copies, sees no traits

| Piece | Owns | Must not know |
| --- | --- | --- |
| `FTraitModel`, new, plain C++ | Checking and applying changes to grants, resolving a target, explaining the result | Curiosity, Knowledge, factions, the planner |
| Trait state, new | Who has what, from whom | What any trait means |
| `FKnowledgeExploration`, existing | What curiosity does to a Knowledge need | Where the value came from |
| `FHorizonPlanner`, existing | Noticing that a preference changed since the plan was made | Traits |
| `FScenarioModel`, `FSimulationSaveModel`, existing | Starting traits, checks when loading | How values are combined |
| The subsystem, existing | Blueprint functions and logging, running base formulas and recording their results, joining base and resolver | Trait rules |

The new files sit beside the existing ones: types under `Types`, assets under `Data`, the service and its subsystem functions under `Simulation`. The service depends on neither the world nor the subsystem, as the implementation architecture requires.

## 3. Data definitions and runtime state

**Assets say what a trait means. Runtime state says who has it, from whom, and how strongly.** Runtime state holds IDs only and never changes an asset.

### Assets

| Asset | Fields | Notes |
| --- | --- | --- |
| `UTraitDefinition` | `TraitId`, name, description, `Effects` | A trait with no effects is valid. Other traits can test for it |
| One effect | `Target`, `Amount`, `Conditions` | `Amount` is a flat, signed number. All conditions must hold. An empty list means always |
| One condition | `Trait` | Holds when the recipient has that trait, whether personal or from a package |
| `UTraitPackageDefinition` | `PackageId`, name, description, `Traits` | Each row is a trait and a strength. A trait may appear once per package |

`Target` is a Gameplay Tag, chosen from a picker. The framework supplies `LivingWorld.Modifier.Curiosity` from C++. Designers can add their own tags and read the result from Blueprint.

### Runtime state

It lives in one place, `FLivingWorldSimulationState::Traits`, and not on the faction. A state-only individual can then use it, and code that receives a faction record never receives its traits.

| Record | Contents | Identity |
| --- | --- | --- |
| Actor | Kind and ID, such as `Faction / RiverGuild` or `Person / Mira` | Kind + ID |
| Personal entry | Trait, strength, source label | Actor + trait + source |
| Live package | Issuer, traits with strengths, revision number, the asset it came from | Issuer + package ID |
| Attachment | Which live package an actor receives | Actor + issuer + package ID |

Three results follow from these identities:

- **Attaching twice changes nothing.** The second attachment has the same identity as the first.
- **Two issuers can use one definition independently.** Each has its own live package, and revising one leaves the other alone.
- **Recipients never hold a copy.** They point to the live package, so a revision reaches everyone at once and a late joiner gets the latest version.

Identities are made from names and not from a counter, so the order in which things are created cannot change a result.

### Base values

**Curiosity is a value and not a trait. Traits modify it.** No actor is required to have it: a missing base counts as 0, and a designer can define curiosity through traits alone.

| Base comes from | Setup | Suits |
| --- | --- | --- |
| A number, the default | The existing `Curiosity` field on a faction. An optional list of target and number on other actors | Hand-placed factions and characters |
| A formula | One row under the scenario’s `BaseValueFormulas`: target, actor kind, formula | Many actors whose value follows from their attributes |

A formula is a small Blueprint or C++ class with one function. It receives the actor, the target and the authored number, and returns the base. How it finds attributes is the game’s business, so the simulation never learns what an attribute is.

For example, one row can say that every `Person` gets curiosity from *Intelligence / 20*, while factions keep their authored numbers. A row for one kind wins over a row for all kinds. Two rows for the same target and kind are refused.

**The result is recorded, and decisions use the recorded number.** Formulas run when the scenario starts, when an actor is added, and every morning before anyone observes or acts. The game can also call `RefreshBaseValues` after an attribute changes. The planner never runs a formula.

## 4. Designer workflow: authoring and inspection

**The smallest useful setup is one new asset and two list entries.** Every later step keeps the earlier work.

1. **A fixed trait.** Create a trait asset, for example *Inquisitive*, with one effect: Curiosity +0.10. Add it to the Content Set, then pick it under the faction’s `StartingTraits`.
2. **A shared package.** Create a package asset that lists traits. Pick it under `StartingPackages` on several factions. If no issuer is set, the scenario itself is the issuer and they all share one live package.
3. **Separate issuers.** Set the issuer on a package row. The same package from two issuers is then two live packages.
4. **Actors that are not factions.** List organizations or individuals under the scenario’s optional `OtherActors`. They can hold traits and issue packages without needs, plans or a Knowledge book.
5. **Changes during play.** Use the Blueprint functions below. To calculate base values from attributes, add a formula (section 3).

| Blueprint function | What it does |
| --- | --- |
| `SetPersonalTrait`, `RemovePersonalTrait` | Changes one personal entry from one source |
| `PublishTraitPackage` | Creates a live package or revises it for all recipients |
| `AttachTraitPackage`, `DetachTraitPackage` | Changes one actor’s membership of one package |
| `AddTraitActor`, `RemoveTraitActor` | Adds or removes an actor that is not a faction |
| `GetModifiedValue` | Applies an actor’s traits to a base value the caller supplies, for any target. GetEffectiveValue does the same with the actor’s recorded base, and RefreshBaseValues runs its formulas again |
| `GetTraitBreakdown`, `LogTraits` | Explains a result |

Every change is checked in full before anything is written. A refused call says why and leaves the last valid state in place.

### Inspection

The breakdown shows the base, every contribution with its source, the conditions, and the result. This is how it would read for the example in the handoff:

```text
Traits | Faction RiverGuild | LivingWorld.Modifier.Curiosity
  Base (scenario)                                              0.20
  Personal  Inquisitive    source Scenario                    +0.10
  Package   Scholars       issuer Scenario         revision 1 +0.15
  Package   ClanTeachings  issuer Order RiverClan  revision 1 +0.25
  Inactive  Rivalry        needs trait Veteran                 (+0.05)
  Sum 0.70 | allowed 0 to 1 | effective 0.70
```

It also shows the sum before limiting, so a designer can see when a bonus is wasted above 1. The daily `Exploration` log line gains the base next to the effective value. This view is for designers and is never an input to an actor’s decision.

Two harmless but confusing setups get a note in the log at scenario start: curiosity traits while Knowledge is off, and a target that no framework system reads.

## 5. Knowledge and planner integration

**One function becomes the only reader of the base curiosity, and its result is passed to everything that needs it.**

1. `GetEffectiveCuriosity` takes the faction’s base, authored or recorded from a formula, asks the resolver for its curiosity contributions, and limits the sum once to 0 to 1.
2. The morning need update uses that value.
3. `BuildView` receives it as an argument and no longer reads the faction’s field. The bonus cannot be applied twice, because neither place adds anything itself.
4. The planner’s copied needs take their factor from that same view. Today they take it from the last morning. The daily run gives the same result either way, but a plan requested from Blueprint after a package change would otherwise mix old and new values.
5. Traits stay constant across the imagined days. That is correct while traits are fixed. The planner receives no trait data, only the resulting factor, so imagining a plan cannot change a trait.

### The planner needs an explicit reason to replan

**The existing drift checks can miss a large change in curiosity.** Take the exploration test’s need of 10 on a scale of 20, and raise curiosity from 0 to 1:

- The need becomes 20 and its scale becomes 40. The single-need check sees 10 / 40 = 25%, and it only reacts above 25%.
- The total check sees 100% if this is the only need. If the forecast needs add up to 40 or more, it sees 25% or less and also stays quiet.

The faction would then follow a plan made with its old preferences until that plan ran out.

**The new rule:** when a Knowledge need’s factor differs by more than 1% from the one its plan expected, the faction replans that morning and the log names the need and both factors. The commitment already stores the expected factor inside `ExpectedNeeds`, and saves already include it, so this needs no new state.

Replacing a package with an equivalent one gives the same factor and does not trigger the rule. The 1% is a planner setting. Without it, a formula that wobbles slightly every day would force a new plan every day. The comparison is always with the plan’s own expectation, so slow drift still adds up and counts. Actions already under way continue.

## 6. Determinism, persistence and backward compatibility

**With no traits, the resolver returns the base unchanged, so existing scenarios should give identical results.** The 30-day record and the existing test suite check that at every step.

- **Order.** Contributions are sorted by source, issuer, package, trait and effect before they are added. Attachment order and list order cannot affect the sum.
- **Conditions.** Presence is collected first, from personal entries and attached packages. Effects are evaluated afterwards. A trait counts as present even if its own effects are inactive, so conditions cannot form a loop.
- **Timing.** A change applies to all recipients at once and affects decisions from the next simulated day. Nothing in AT1 changes traits during a day. Formulas for all actors run before the first faction’s turn, so turn order cannot affect them.
- **Saving.** Trait state is part of the simulation state, so `SaveSimulation` includes it. On restore, a missing trait definition, an attachment to a missing package or a duplicate identity refuses the save. The running game is left untouched. Recorded base values are saved. The formulas themselves come from the scenario and run again the next morning, so a game must restore its own attributes before that.
- **Hidden information.** Nothing about traits enters another faction’s book, view or planner input. The key that decides how strangers are numbered (`BannerKey`) will leave traits out. Otherwise a rival’s hidden package could change which group an observer calls `Unknown.1`, and with it a tie-break.

| Save | Behaviour |
| --- | --- |
| Made before AT1, loaded after | Loads with no traits and continues as before. This holds even if the scenario asset has gained traits since |
| Made after AT1, loaded after | Continues exactly |
| Made after AT1, loaded by an older build | The older build would ignore the traits without warning |
| A trait’s numbers changed in the asset | The new numbers apply, as they already do for other definitions |

I recommend keeping `CurrentSchemaVersion` at 1. The code raises it only when older saves can no longer be read, and raising it would refuse every existing save.

**Two rules a formula’s author must follow.** The code cannot enforce them:

- The same game state must give the same result, or a restored game can continue differently.
- It should read only what the actor itself has or knows. A formula that looks at a rival’s real strength would leak hidden information.

If a formula returns something that is not a number, the last valid value stays and the log names the formula.

## 7. How the foundation accommodates AT2 to AT6

**Each later phase adds fields or inputs to a record AT1 already has. None of these fields is added now,** because a setting that does nothing yet would mislead a designer.

| Phase | Where it attaches | What AT1 provides |
| --- | --- | --- |
| AT2: time, evolution, stacking | Start day and duration on entries and attachments. A stacking policy on the trait. Rules that write personal entries | Every grant is its own record with a source. Contributions are listed before they are combined, so other operations can replace the plain sum |
| AT3: perceived and verified conditions | A kind, an evaluation mode and a minimum confidence on the condition. A forecast day and one actor’s book as resolver inputs | Conditions are already a list of records. The resolver works only from inputs it is given |
| AT4: investigation and risk | New targets such as risk tolerance, read by the planner | Targets are open tags, so the resolver does not change |
| AT5: experience and retention | Rules triggered by actions and outcomes. What happens when a package is detached | Personal entries and package grants are separate, and a personal entry keeps its source |
| AT6: organizations and authority | The revision each recipient has learned about, stored on the attachment. Several actors’ values weighted into one decision | Attachments are separate records, packages have revision numbers, and issuers have their own traits |

**Two things will need real design work later.** AT2 decay means a trait changes during the imagined days, so the planner will need a value per day, as it already has for beliefs. AT6 delayed revisions need older package versions to be kept. AT1 keeps only the latest.

### Extending decisions to individuals

**AT1 prepares the values an individual would decide with. It does not make individuals decide.** An individual can hold traits, have a base from a number or formula, and return an effective curiosity through the same call a faction uses. Needs, plans and Knowledge books still belong to factions only.

A later planner for individuals can ask for the effective value and pass it on, because the curiosity code receives a number and not a faction. Making needs and the planner independent of factions is separate work that none of the six phases describes yet. It should get its own design before it is needed.

## 8. Construction steps and verification checkpoints

**Six steps after a baseline, each compiled, tested and committed on its own branch before the next.** Existing scenarios can be affected only from step 4 on.

| Step | Built | Checked before moving on |
| --- | --- | --- |
| 0. Baseline | A new branch. Your design documents as their own first commit | Full test suite. A 30-day record that matches `ThirtyDayRecord_bf0d526_IncomeForecast.txt` |
| 1. Definitions | The two asset types, Content Set lists, registry, discovery and loader support, scan folders | Duplicate IDs and missing references are named. Existing scenarios still activate |
| 2. Trait service | Actor identity, runtime state, recorded base values, resolver, all changes to grants. No faction uses it yet | The 0.70, 0.85 and 0.45 example. Duplicate and reversed attachment, late joiner, unrelated issuer, failed revision. A holder without a planner and an arbitrary second target |
| 3. Start and save | Scenario fields, base formulas and their morning step, reset on activation, save checks | A second scenario starts without the first one’s traits. Save and restore round trip. Bad saves are refused. One formula serves many individuals without a planner, follows a changed attribute, and an invalid result keeps the last value |
| 4. Curiosity | Effective curiosity, the view argument, the replan rule | Base 0 plus a package of 1, and a formula that returns 1, both give the same scores and choice as authored curiosity 1. Removal restores the base. Replanning happens on a real change and not on an equivalent one. Repeated forecasts change nothing. The 30-day record still matches |
| 5. Designer access | Blueprint functions, breakdown, log | Refusals leave the state unchanged. The breakdown adds up to the value the need used. A save made after a package change continues like an uninterrupted run, including a later detachment |
| 6. Example and documents | A small example scenario made by a script, an architecture document, status updates | The example shows a package changing a plan and its removal restoring it. Full suite, day time compared with the baseline |

Step 1 is mostly mechanical but touches about a dozen files, because each definition type is listed in the registry, the loader, discovery and their tests. Some tests count types and assets, so their expected numbers will change.

The example will be a new scenario. `DA_Scenario_KnowledgeExample` stays as it is, because its tests depend on its exact story.

Builds need the Unreal Editor closed, including Lorebound if it uses the same engine. At the end you get the evidence the handoff asks for, including anything not verified. AT2 does not start without your authorization.

## 9. Concerns and recommended changes to the AT1 defaults

**I found no contradiction with T1 to T11.** These are the five changes I recommend:

| # | Change | Why | Without it |
| --- | --- | --- | --- |
| 1 | Give each grant a strength, 1 by default. Contribution = amount × strength | The handoff revises a package from +0.25 to +0.40. If amounts exist only in assets, a group can only swap in another prepared trait. It is also the start of T4’s continuous intensity | Every level needs its own trait asset, and runtime-made packages can use only those levels |
| 2 | Replan when a Knowledge need’s factor changes | Section 5: the current checks can miss it | Package changes can take days to show |
| 3 | Declare every actor that is not a faction | A misspelt issuer would otherwise quietly become a second, separate package | Typing errors look like working content |
| 4 | Use Gameplay Tags for targets | A picker prevents typing errors, and tags are already used in the project | Free text that silently matches nothing |
| 5 | Keep the save version at 1 | Section 6 | Existing saves are refused |

**Behaviour to expect in AT1**

- Strength must be above 0. A negative effect comes from a negative amount.
- The same trait from two sources counts twice. That is the proposed sum rule, and AT2 adds other policies. It should remain the default then, so AT1 content keeps its behaviour.
- Bonuses above the limit are not lost. If the sum is 1.3 and a grant of 0.2 is removed, the effective value stays at 1.
- A group’s package does not affect the group itself unless it is attached to the group. That follows T1.
- A trait must be in an active Content Set to be used, like every other definition.

**One comment in the code contradicts the design.** `FFactionInstanceState::Curiosity` says leader traits can change it later. AT1 corrects that comment, because the field stays the authored number. Neither traits nor formulas overwrite it.
