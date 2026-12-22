# Living World Sim | How actor traits are built

**Describes:** the code of phase AT1, fixed traits and packages, on 22 December 2026. Later phases (AT2 to AT6) are not built.

**Companions:** [ActorTraitSystem_Design.md](ActorTraitSystem_Design.md) holds the decisions T1 to T11 and all phases. [ActorTraitSystem_AT1_Plan.md](ActorTraitSystem_AT1_Plan.md) is the approved plan. Section 9 here lists where the code differs from it.

Paths are relative to `Source/LivingWorldSim`, under `Public` or `Private`.

## 1. The idea

**A trait adds a number to a value. A value is a base plus everything the actor's traits add.**

`effective value = base + sum of (amount × strength), then limited by whoever reads the value`

An *actor* is anybody who can have traits: a faction, an organization, a person. Traits reach an actor in two ways:

- **Personal traits** belong to that actor alone. Each has a source, so two sources can give the same trait and each can be taken back alone.
- **Packages** are lists of traits that an *issuer* hands out. Everybody who receives a package points to the same live copy. When the issuer changes it, it changes for all of them at once, and somebody who joins later gets the current version.

The first value that uses this is **curiosity**, which decides how much finding things out is worth to a faction. Curiosity itself is not a trait. It is a value, and traits change it.

## 2. The pieces

| Piece | Files | Does | Must not know |
|---|---|---|---|
| `UTraitDefinition`, `UTraitPackageDefinition` | `Data/TraitDefinition.h`, `Data/TraitPackageDefinition.h` | Say what a trait or package means. Never change during a run | Who has them |
| `FTraitWorldState` | `Types/TraitTypes.h` | Says who has what. IDs and numbers only | What a trait means |
| `FTraitModel` | `Simulation/TraitModel` | All changes, all checks and the sum | The world, the subsystem, factions, curiosity, any limit |
| `FActorTraits` | `Simulation/ActorTraits` | Connects the model to this simulation: factions as actors, the scenario's start, base values, limits | Plans, needs |
| `UBaseValueFormula` | `Data/BaseValueFormula.h` | A designer's own calculation of a base value | - |
| `ULivingWorldSimSubsystem` | `Subsystems/Subsystem_Traits.cpp` | The Blueprint functions, and running formulas | - |

The state is in `FLivingWorldSimulationState::Traits`, not on the faction. Actors that are no factions can use it too, and code that is handed a faction is not handed its traits.

## 3. Set it up, from simple to advanced

1. **A fixed trait.** Create a `TraitDefinition` with a `TraitId` and one effect: target `LivingWorld.Modifier.Curiosity`, amount 0.10. Put it in a Content Set. Pick it under `StartingTraits` of a faction in the scenario.
2. **A shared package.** Create a `TraitPackageDefinition` and list traits in it. Put it in a Content Set. Pick it under `StartingPackages` of several factions. With no issuer they all share the scenario's one live package.
3. **Different issuers.** Fill in `Issuer` on the package row. The same package from two issuers is two live packages, and changing one leaves the other alone. An issuer is a faction (kind `Faction` and its ID) or one of the `OtherActors`.
4. **Somebody who is no faction.** Add a row to the scenario's `OtherActors`. Kind is any name except `Faction`. It can have base values, traits and packages, and hand out packages.
5. **Conditions.** An effect can require that the actor also has other traits. All of them must be there. It does not matter whether their own effects are active, so two traits can require each other.
6. **Your own values.** Use any other Gameplay Tag as a target. The simulation does not read it, but your game can, with `GetEffectiveValue` or `GetModifiedValue`.
7. **Base values from attributes.** See section 4.

Strength multiplies all amounts of a trait and must be above 0. To lower a value, use a negative amount.

## 4. Where the base comes from

| Base | Set up by | Shown in the breakdown as |
|---|---|---|
| A formula's last result | A row in the scenario's `BaseValueFormulas` | `formula` |
| Otherwise the authored number | `Curiosity` on a faction, `BaseValues` on another actor | `authored` |
| Otherwise 0 | Nothing | `not set` |

**A formula** is a Blueprint or C++ class derived from `BaseValueFormula` with one function, `CalculateBaseValue`. It receives the actor, the target and the authored number, and returns the base. Where it finds an attribute is up to the game. A row names the target, the kind of actor and the formula. No kind means everybody, and a row for one kind wins over it.

- **When it runs:** when the scenario starts, when an actor is added, every morning before anybody observes or acts, and when the game calls `RefreshBaseValues`.
- **What is kept:** the result is recorded in the state and saved. Decisions read the record. The planner never runs a formula, however many futures it compares.
- **What it may do:** read. Every change to traits is refused while formulas run. Each run uses new objects, so a formula cannot remember anything that a save would miss.
- **If the result is not a number:** the last valid result stays, or the authored number if there is none yet, and the log says so.
- **If your attributes load later than the scenario:** call `RefreshBaseValues` with an empty actor once they are there.

Neither a formula nor a trait ever writes the authored `Curiosity` of a faction.

## 5. How curiosity reaches a decision

```mermaid
flowchart LR
    S[Scenario] -->|traits, packages, base| T[(Trait state)]
    F[Formulas, once a morning] -->|recorded base| T
    B[Blueprint functions] --> T
    T --> E["FActorTraits::Explain: base + traits, limited to 0..1"]
    E -->|one number| V[Exploration view]
    V --> N[Need this morning]
    V --> P[Planner, all futures]
    V --> Q[Questions from Blueprints]
```

**One place resolves it:** `MakeExplorationView` in `Simulation/KnowledgeFacade.cpp`. It puts the number into the view, and the live need, the planner and the queries read that view. They cannot disagree. A knowledge need is then worth `NeedScoreScale × (1 + CuriosityWeight × curiosity)`.

**A changed curiosity makes a faction plan again.** Factions follow a plan for several days. The general check, a drift of 25% in what they need, can miss this: when nearly everything is known, the need is about 0 at any curiosity, but a survey is still worth more or less than other work than it was. So the plan also remembers the factor `1 + CuriosityWeight × curiosity` for each knowledge need. If it differs by more than `ReplanScoreScaleChangeThreshold`, 1% by default, the plan is dropped. The log then says, for example, "need Exploration now counts x2.00 instead of x1.00, because the faction's curiosity changed". Swapping one trait for another with the same effect changes no factor, so the plan stands.

**Changes count from the next decision on.** That is normally the next morning.

## 6. Rules worth knowing

- **Order never matters.** Contributions are sorted by name before they are added, so the same traits give the same number to the last bit, whatever was granted first.
- **Nothing is half done.** Every change is checked in full before anything is written. A refused one returns false, says why, and leaves everything as it was.
- **The same trait from two sources counts twice.**
- **What is above the limit is not lost.** At a sum of 1.3, taking away 0.2 still leaves curiosity at 1. The breakdown shows the sum before the limit.
- **An issuer is not affected by its own package,** unless it receives it as well.
- **Everybody but factions has to be declared.** A misspelt issuer is refused instead of quietly becoming a second one.
- **Removing an actor** also removes the packages it issued, so others lose them. The log says how often that happened.
- **Traits are private.** They are in no book, no report, no other faction's plan, and not in the key that orders unknown groups (`MakeBannerKey`). `GetTraitBreakdown` and `LogTraits` are for designers. Never show them to something that plays a faction.

## 7. Functions, and finding out why

All are under *Living World Sim | Traits*. Those that change something return false and a reason when refused, and also log it.

| Function | Does |
|---|---|
| `SetPersonalTrait`, `RemovePersonalTrait` | One trait of one actor from one source |
| `PublishTraitPackage` | Makes an issuer hand out a package asset. If it already does, sets the contents back to the asset's |
| `PublishTraitPackageContents` | The same with contents the game decides, for example a revision |
| `AttachTraitPackage`, `DetachTraitPackage` | Whether one actor receives one package |
| `AddTraitActor`, `RemoveTraitActor` | Somebody who is no faction |
| `RefreshBaseValues` | Runs the formulas now, for one actor or everybody |
| `GetEffectiveValue` | The value decisions use |
| `GetModifiedValue` | What the actor's traits make of a base value you pass in |
| `GetTraitBreakdown`, `LogTraits` | How a value comes about |

This is what `LogTraits` prints for the River Guild of the example:

```text
Traits | Faction RiverGuild | LivingWorld.Modifier.Curiosity
  Base (authored)                                                                           0.20
  Personal  Inquisitive  source Scenario                                                   +0.10
  Inactive  Package   Scholars  Rivalry  issuer Scenario  revision 1  needs trait Veteran  (+0.05)
  Package   Scholars  WellRead  issuer Scenario  revision 1                                +0.15
  Package   ClanTeachings  Wayfaring  issuer Organization RiverClan  revision 1            +0.25
  Sum 0.70 | allowed 0 to 1 | effective 0.70
```

Two setups are correct but look broken, so they get a line in the log when the scenario starts: a target that nothing in the simulation reads, and curiosity traits while Knowledge is off. The daily `Exploration` line shows curiosity with its base beside it.

**The example** is the scenario `DA_Scenario_TraitExample`, made by `Scripts/CreateTraitExample.py`. It uses the valley, needs and actions of the knowledge example, which stays unchanged. The River Guild starts almost out of supplies.

| | Curiosity | Day 1 | Day 2 |
|---|---:|---|---|
| Follows the River Clan | 0.70 | The scout investigates, the others gather | Everybody gathers |
| Does not, or has left | 0.45 | Everybody gathers | The scout investigates, the others gather |

The clan is an organization with no plans of its own. The Harbor League and Mira, a single person, follow it too, so one revision of its teachings reaches all three.

## 8. Saving, checks and tests

A save contains the trait state, recorded base values included, so a restored game goes on without running a formula first. The save version is still 1. **A save from before AT1 loads with no traits**, not with the scenario's starting traits. If the scenario now has formulas, their results count from the next morning.

A save is refused, with nothing changed, if it uses a trait or package that is not active, if it names an actor that does not exist, or if a number in it is invalid.

Mistakes in assets are found when the content is loaded: missing or duplicate IDs, an effect without a target, a trait that no active Content Set contains, a trait twice in a package, a strength of 0 or less. Mistakes in a scenario refuse its start with the code `InvalidTraitConfiguration` and leave the running one alone.

| Question | Test, under `LivingWorldSim.Traits` unless noted |
|---|---|
| Are bad assets named? | `LivingWorldSim.Definitions.Registry.TraitsAndPackages` |
| Do packages add up, revise and end as they should? | `Model.SharedAndPrivatePackages`, `Model.SourcesConditionsAndTargets` |
| Does order matter? | `Model.OrderChangesNothing` |
| Does a refusal leave traces? | `Model.RefusalsChangeNothing`, `Blueprint.ChangesAndRefusals` |
| Is a damaged state found? | `Model.BrokenStatesAreFound`, `Save.RoundTripAndRefusals` |
| Does a scenario start with what it says, and nothing older? | `Scenario.StartsWithExactlyWhatItSays` |
| Are setups noted that look broken? | `Scenario.SetupsWithoutEffectAreNoted` |
| When do formulas run? | `BaseValues.FormulasAreRecordedOnce` |
| Is a package as good as an authored number? | `Curiosity.DecidesTheSameWhereverItComesFrom` |
| When is a plan dropped? | `Curiosity.ARealChangeReplansAndAnEquivalentOneDoesNot` |
| Can anybody else tell? | `Curiosity.NobodyElseCanTell` |
| Is the explanation complete? | `Blueprint.TheBreakdownTellsEverything` |
| Does a saved game go on the same way? | `Save.AContinuedRunMatchesAnUninterruptedOne` |
| Does the example do what it says? | `Example.TeachingsChangeAPlanAndLeavingRestoresIt` |

## 9. Limits, and differences from the plan

**Limits of AT1.** Curiosity is the only value the simulation reads. Contributions can only be added. Conditions can only ask for other traits. Traits do not change by themselves, fade or grow. Nobody chooses to hand out a package: the game or the scenario does.

**Differences from the plan:**

- `PublishTraitPackageContents` is an additional function. The plan needs runtime contents for revisions such as +0.25 to +0.40, and one function with either an asset or a list would have been unclear.
- Removing an actor removes the packages it issued. The plan did not say what happens to them.
- The mistakes in a scenario's traits are checked when it is staged, not when the registry is built. Both happen before anything is replaced.
- The Blueprint functions were written together with step 3, because the tests of steps 3 and 4 need them.
