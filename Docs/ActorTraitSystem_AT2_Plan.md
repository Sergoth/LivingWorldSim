# Actor traits AT2: review and construction plan

Dec 22, 2026 · **Approved by Trevor on Dec 22, 2026, with all five recommendations of section 9**

| # | Decided |
| --- | --- |
| 1 | A faction expects its circumstances to stay as they are this morning, and known fading and endings to happen on schedule |
| 2 | Exposure goes down by one day for each good day. Each rule can set its own number |
| 3 | Traits from a package last as long as the membership. Their clock starts on leaving |
| 4 | Percentages, overrides, floors and ceilings are not part of AT2 |
| 5 | Curiosity stays the only value traits change in the simulation |

**After AT2, a trait can wear off, fade or grow, and an actor can gain one from what it lives through.** For example, a faction that runs short of supplies becomes desperate for a few days. If the shortage is severe and goes on long enough, it is changed for good. Nothing changes over time unless a designer asks for it, so AT1 content behaves as it does now.

The planner needs one real change: a value for each imagined day instead of one for all of them. The rest extends AT1's records and its trait service.

This plan comes from reading the source at `ccbf444`. Nothing was compiled or run for it. Names of new types and fields are proposals. Paths are relative to `Source/LivingWorldSim/Private` unless they say otherwise. The five choices are explained in section 9.

## 1. What AT2 includes and leaves out

The [design](ActorTraitSystem_Design.md#implementation-phases) says:

> Add timed and conditional effects, decay, thresholds, basic retention and reusable presets. Use an actor's own circumstances to grant a temporary trait. Extend stacking to handle duration and independent instances.

It asks for this demonstration:

> A brief shortage grants a temporary response that expires. A severe, sustained shortage can also produce a lasting trait under an authored rule. Saving midway preserves elapsed exposure.

| Design term | What it means here |
| --- | --- |
| Timed effects | A trait or a package membership can last a number of days |
| Decay | A trait's strength can fade. Growth is the same rule with a higher goal, so it is included |
| Conditional effects, thresholds | An effect can require a circumstance, such as a shortage of at least 50% |
| Own circumstances | A rule watches one actor's own situation and gives that actor a trait |
| Basic retention | When somebody leaves a package, a trait can go, stay or fade |
| Stacking | What happens when a trait is given again, and whether several sources add up |

**Left out:**

- **AT3:** conditions about others, beliefs, confidence and verification.
- **AT4:** risk, and what a piece of information is worth.
- **AT5:** rules triggered by actions, results or events, responses that depend on other traits, earned benefits, transformation, and the other retention policies.
- **AT6:** delayed packages and leadership.
- **No phase yet:** percentages, overrides, floors and ceilings (choice 4).

## 2. How AT1's code is extended

**AT1's records stay and gain fields. One new record counts exposure, and one new asset type describes a rule.**

| AT1 today | AT2 |
| --- | --- |
| A personal trait has an actor, a trait, a source and a strength (`Public/Types/TraitTypes.h`, `FPersonalTrait`) | Also its first day, its last day, how it was obtained and an instance number |
| A package membership is there or not (`FTraitAttachment`) | Can have a last day |
| Giving a trait again from the same source overwrites its strength (`Simulation/TraitModel.cpp:244-255`) | Still the default. The trait can choose another policy |
| All contributions are added in a fixed order (`TraitModel.cpp:578-584`) | Still the default. The trait can choose "only the strongest" |
| A condition asks for another trait (`Public/Data/TraitDefinition.h`, `FTraitCondition`) | Can ask for a circumstance instead |
| Leaving a package removes its traits (`TraitModel.cpp:381`) | Still the default. Each row of a package can choose otherwise |

### Duration

**A trait that lasts 3 days counts for three days of decisions and is gone on the fourth morning.** It counts at once when somebody asks for the value, as in AT1. Its clock starts with the next simulated day, or the same day if a morning rule gave it.

### Change over time

**Only the strength changes.** The trait moves towards a goal strength, by default 0:

- **Steadily:** by a fixed amount a day.
- **By halves:** half the remaining distance in a set number of days, like the half-life of a report.

A trait has its full strength on its first day. Fading to 0 ends it. "By halves" never quite arrives, so below 0.01 it counts as gone.

### Stacking

Two questions get separate settings, because they are separate in play.

| When the same source gives it again | Result |
| --- | --- |
| **Start afresh (default)** | New strength, new clock. This is AT1's behaviour |
| Refresh | Keeps the greater strength and restarts the clock |
| Extend | Adds the new days to the remaining ones, up to an optional limit |
| Strengthen | Adds the strengths, up to an optional limit, and restarts the clock |
| Separate | Each one counts and ends on its own, up to a set number. Beyond that, the one that ends soonest is replaced |

| When several sources give it | Result |
| --- | --- |
| **All count (default)** | AT1's plain sum |
| Only the strongest counts | The others wait and are shown as waiting. When the strongest ends, the next one takes over |

This covers T5's list of instance policies. "Unique" and "strongest wins" become one setting, because T5 also wants the other grants preserved. Equal strengths are decided by AT1's fixed name order. A waiting trait still counts as present for conditions, as an inactive one does today.

### Rules

**A rule says: when this has been true of an actor for so many days, give it that trait.** It writes only to that actor's own personal traits, with the rule as the source. It never changes a package or anybody else.

A rule can watch two things in AT2:

- **A need's shortfall**, from 0 (met) to 1 (nothing there). For factions.
- **A base value** by its tag, for any actor. A formula can supply it, so a game can feed in anything it knows, such as a person's wounds. Values with traits applied are not offered, because a rule could then trigger itself.

The rule counts days of exposure. When the count reaches the number it needs, the trait is given. It is then given again every morning the circumstance lasts, or only once per episode if the designer prefers. How the count goes down again is choice 2.

### Leaving a package

Each row of a package says what happens when a member leaves: **gone** (default), **stays**, or **fades** using a preset. What stays becomes a personal trait that remembers the package and its issuer. Rejoining removes it again, so nobody gains by leaving and returning. The same applies when a membership runs out or its issuer is removed.

## 3. New fields and state

**The smallest setup does not change: one trait, one effect, one entry in the scenario.** Every new field starts at the value that means "as in AT1".

| Asset | New fields | Default |
| --- | --- | --- |
| Trait | Days it lasts | 0, no end |
| | Change over time: a preset, or own numbers | None |
| | Given again, several sources, and their limits | Start afresh, all count |
| Condition | A circumstance and a threshold, instead of a trait | A trait |
| Package row | On leaving | Gone |
| Scenario trait or package row | Days, if different from the trait's own | 0, use the trait's own. For packages, no end |
| Scenario | `TraitRules`: a rule and whom it applies to | Empty |
| **New: change preset** | Goal, steady or by halves, speed | Shipped: fade fast, fade slowly, grow slowly |
| **New: trait rule** | ID, what to watch, threshold, days needed, recovery, trait, strength, days | No default rule |

A preset is shared by reference, so changing it changes every trait that uses it. To vary one trait, a designer copies the preset or enters own numbers. Saves never mention presets, so they need no ID. Rules do need one, because a save stores their progress. They go through Content Sets like traits.

A rule row in the scenario names a kind of actor, one single actor, or nobody in particular, which means everybody.

| New state in `FTraitWorldState` | Contents |
| --- | --- |
| Exposure | Actor, rule, days counted, whether it has fired in this episode |
| Recorded circumstances | What was measured this morning, per actor |

**Why circumstances are recorded.** A faction's needs are recalculated in the middle of its turn, between the two moments that read its curiosity (`Simulation/KnowledgeFacade.cpp:455` and `Simulation/Planning.cpp:75`). Read directly, a condition could hold for the need and not for the plan. Recording it each morning avoids that, as AT1 already does with formula results.

`FFactionNeedState` gains the shortfall. `Simulation/PlanningEvaluation.cpp:201` already calculates that number and then discards it.

## 4. The planner

**Each faction works out its coming days once per decision, on a copy, and all imagined plans share the result.**

### Why AT1's single value is no longer enough

Take curiosity 0.2 plus a fading trait worth 0.4, 0.3 and 0.2 on three days, and a need with `CuriosityWeight` 1. The need counts ×1.6, ×1.5 and ×1.4. AT1 would imagine ×1.6 throughout. Next morning it would find ×1.5, a difference of 6%, and drop its plan because more than 1% changed. That would repeat every morning while the trait fades.

### How it works

1. **Copy.** Take one actor's traits, memberships, exposure and recorded circumstances out of the live state, together with the packages it receives.
2. **Step.** Run the same daily function that the real morning uses, once per coming day, on the copy.
3. **Resolve.** Note the effective curiosity of each day. The list goes into the exploration view, where the single number is today.
4. **Use.** `FPlanningModel::AdvanceForecastOneTick` (`Simulation/PlanningModel.cpp:396`) sets each knowledge need's factor for the day it has reached, before it evaluates needs. The choice of whom to visit uses the factor of the day the report arrives (`Simulation/KnowledgeExploration.cpp:339` and `:1386`).

**The live traits cannot be written.** The forecast receives them as read-only, and the planner still sees only numbers and no traits. Sharing one daily function matters just as much: two versions would drift apart and cause false surprises.

### Expected and unexpected change

**The replan rule needs no change and nothing new is saved.** A plan already stores the needs it expects for each of its days, factor included (`Simulation/HorizonPlanner.cpp:1449`). The check compares today's factor with the one expected for today (`HorizonPlanner.cpp:353`). Once the forecast has a value per day:

| What happens | Expected factor | Result |
| --- | --- | --- |
| A trait fades or ends on schedule | Already includes it | The plan stands |
| A shortage begins or ends, and a trait comes or goes | Does not include it | New plan, if the factor differs by more than 1% |
| The game gives or removes a trait, or a package is revised | Does not include it | The same |
| A formula returns a new base | Held at today's value | The same as in AT1 |

### What a faction assumes about its own future

**I recommend that it plans as if its circumstances stay as they are this morning** (choice 1). If it is short today, exposure keeps counting in the imagined days and a temporary response keeps being renewed. Beliefs already work this way: their forecast assumes no news.

The alternative is to work out traits separately in every imagined plan. A faction could then plan to avoid becoming desperate, but each of up to 1,024 candidate plans would need its own trait calculation on each imagined day.

### Cost

With the recommendation, the extra work is one short calculation per faction and decision, whatever the number of candidate plans. Inside the search it is one lookup per knowledge need and imagined day. Following a plan also needs the calculation, because the planner's input is built before it decides. I expect this to be small next to the search, and step 3 measures it.

## 5. The order of a day

**All traits change before anybody observes or acts.** Today's order is in `Simulation/DailySimulationRunner.cpp:29-155`. The new steps are in bold.

1. The day counter goes up. Sites regenerate, and derived resources are updated.
2. **Whatever ended yesterday is removed. What a package leaves behind becomes personal.**
3. **Strengths fade or grow by one day.**
4. Base formulas run, as in AT1.
5. **Circumstances are recorded:** each need's shortfall as the faction last judged it, and base values.
6. **Rules count exposure, then give traits.**
7. Everybody observes.
8. Each faction in turn pays upkeep, evaluates its needs, plans and acts.

**A shortage felt today has its effect tomorrow morning.** The shortfall is the one the faction saw when it planned, after upkeep, and it matches the pressure in the `Need Eval` log line. Before the first day there is none, so no rule can fire on day 1 because of a need.

**Why the order of actors, rules and lists does not matter:**

- Each actor's step reads only its own records, shared assets and package contents, and nothing changes package contents during the step.
- All rules are evaluated before any of them writes.
- Two rules that give the same trait are two sources, so neither overwrites the other.
- Results are written in name order, and sums keep AT1's fixed order.

Formulas run after step 3, so a formula that asks for a value with traits sees today's strengths, but not yet what today's rules give.

## 6. Saves and determinism

**Everything AT2 needs is in the simulation state, so saving includes it.** That covers first and last days, current strengths, exposure and recorded circumstances. Saved plans already contain the expected factor per day.

| Save | Behaviour |
| --- | --- |
| Made with AT1 | Loads. Its traits have no end and no exposure |
| Made with AT1, and the asset has since gained a duration | The trait stays without an end. A duration is fixed when a trait is given |
| Made with AT1, and the asset now fades | Starts fading on the next morning |
| Made with AT1, and the scenario now has rules | They start counting on the next morning |
| Made with AT2 | Continues exactly, also in the middle of an exposure |
| Made with AT2, loaded by an AT1 build | The old build would ignore durations and exposure without warning |

I recommend keeping the save version at 1, for the reason AT1 gave: raising it refuses every existing save.

A save is refused, with nothing changed, if it names an unknown rule, holds an invalid number, or has the same entry twice. Progress on a rule that is still in the content but no longer in the scenario is dropped, with a line in the log.

The new steps use no random numbers and no clock time. Strengths are stored and stepped once a day, so a restored game takes the same steps as one that never stopped.

## 7. What a designer does and sees

**From simple to advanced, and each step keeps the earlier work:**

1. **Make it temporary.** Enter a number of days on the trait.
2. **Make it fade.** Pick a preset under "change over time".
3. **Tune it.** Enter own numbers, or copy the preset.
4. **Let it happen.** Create a rule and add it to the scenario.
5. **Go beyond it.** Feed a rule with your own Blueprint formula.

A **Preview** button on the trait and on the preset prints the strength for each coming day to the log, without starting a game. It is not a graph.

| New Blueprint function | Does |
| --- | --- |
| `GrantTrait` | Gives a trait for a number of days and follows its "given again" setting |
| `AttachTraitPackageForDays` | A membership that ends |
| `GetTraitForecast`, `LogTraitForecast` | The expected value on each coming day, as the planner would see it |
| `GetTraitExposure` | How far each rule has counted for an actor |

AT1's functions keep their names, pins and meaning. `SetPersonalTrait` always starts the trait afresh. It replaces everything that source gave.

### Example

Two rules on the same supply need, for a faction with base curiosity 0.60:

| Rule | Fires when | Gives |
| --- | --- | --- |
| Hard times | Shortfall of at least 0.5 on 1 day | *Desperate*, curiosity −0.30, for 2 days |
| Long hunger | Shortfall of at least 0.8 on 4 days | *Frugal*, curiosity −0.15, for good |

**A brief shortage**, with a shortfall of 0.9 on day 1, 0.6 on day 2 and 0.2 from day 3:

| Day | Desperate | Long hunger has counted | Curiosity |
| --- | --- | --- | --- |
| 1 | No | 0 of 4 | 0.60 |
| 2 | Yes | 1 of 4 | 0.30 |
| 3 | Yes, renewed | 0 of 4, recovering | 0.30 |
| 4 | Yes, last day | 0 of 4 | 0.30 |
| 5 | Gone | 0 of 4 | 0.60 |

**A severe one**, with 0.9 on days 1 to 4: Long hunger counts 1, 2, 3 and 4 on the mornings of days 2 to 5. On day 5 the faction also becomes Frugal, and it stays so after the desperation ends. A game saved at the end of day 3 holds a count of 2 and reaches 4 on the same day 5.

The breakdown would gain the time and the reason:

```text
Traits | Faction RiverGuild | LivingWorld.Modifier.Curiosity | day 5
  Base (authored)                                                0.60
  Personal  Desperate  rule HardTimes   last day 6              -0.30
  Personal  Frugal     rule LongHunger  no end                  -0.15
  Sum 0.15 | allowed 0 to 1 | effective 0.15
  Rule LongHunger: 4 of 4 days, Supply shortfall 0.90, needs 0.80
```

## 8. Construction steps and checks

**Eight steps after a baseline. Each is compiled, tested and committed before the next.** After every step the affected tests run and the 30-day record must match `ThirtyDayRecord_bf0d526_IncomeForecast.txt`. The full suite runs at step 0, after step 3, after step 6 and at the end.

| Step | Built | Checked before moving on |
| --- | --- | --- |
| 0. Baseline, and AT1's two gaps | A speed measurement and a Blueprint check, both described below | AT1's speed is known. Its functions and a formula work from a real Blueprint |
| 1. Time | First and last days, `GrantTrait`, timed memberships, removal in the morning | A 3-day trait counts on exactly 3 days, whether from the scenario, a function or a grant made in the morning step. An AT1 save loads unchanged |
| 2. Change over time | Fading and growing, presets, Preview | Hand-calculated strengths, both ways. The preview equals what happens |
| 3. Planner | A value per day | A fading trait causes no replan, and a removed one does. Repeated forecasts leave the trait state identical. With fixed traits, plans equal AT1's. Planning time compared with step 0 |
| 4. Stacking | Both settings, instances, limits | Every policy by hand. The next strongest takes over. Shuffled input gives the same result |
| 5. Leaving a package | Gone, stays, fades | Leaving, running out and losing the issuer agree. Leaving and rejoining gains nothing |
| 6. Circumstances and rules | The rule asset, shortfall, exposure, circumstance conditions | The two shortages above. Save in the middle and continue. A person without a planner uses a rule through a base value. Another faction cannot tell |
| 7. Designer access | The remaining functions, breakdown and log | Refusals change nothing. The breakdown adds up to the value the need used |
| 8. Example and documents | A new example scenario by script, updated documents | The example shows both shortages. Speed and Blueprint checks repeated with AT2 |

Step 6 touches the most files, because a new asset type is listed in the registry, loader, discovery, comparison, Content Set, settings file and their tests. The runner's order test changes on purpose. The AT1 example stays as it is.

### Speed

**AT1's speed was never measured, and its code suggests where it will hurt.** Every value searches the traits and memberships of all actors (`TraitModel.cpp:107` and `:118`). Checking a save compares each trait with the others, so its time grows with the square of their number (`TraitModel.cpp:418` and `:464`).

- **Measure:** 10, 100, 1,000 and 10,000 actors with 5 and 20 traits each. Time one value, the whole morning step, planning, checking a save, and the size of the save.
- **Target, my proposal and not a measurement:** with 1,000 actors and 10 traits each, under 5 ms for the morning step and under 50 ms to check a save, in an editor build on this machine.
- **By design:** the morning step groups the records by actor once, instead of searching for each actor.
- **If a target is missed:** add a lookup table that is rebuilt when needed and never saved. I would not add it before a measurement calls for it.

### Real Blueprints

AT1's tests call the functions and a formula from C++ only. Step 0 adds two small Blueprint assets: a formula, and an object whose graph calls every trait function. An automated test loads and runs both, and compares the results with C++. This also shows whether the pins are usable. Creating them needs an editor. I can run one without a window, but no other editor may be open during builds.

## 9. Contradictions, defaults and your choices

### Contradictions and gaps found

| Where | What | How this plan reads it |
| --- | --- | --- |
| Design, AT2 and AT5 | Both claim sustained exposure | AT2 counts exposure to an actor's own needs and base values. AT5 adds actions, results and events |
| Design, T5 and phases | No phase owns percentages, overrides, floors and ceilings, yet the AT2 questions mention overrides and caps | Limits on stacking are in AT2. The rest is choice 4 |
| Design, T3 and phases | "Basic retention" is not defined | Gone, stays, fades. "Until a condition is met" and "transform" are AT5 |
| Design, T11 example | A lasting wish for larger reserves needs a value the simulation does not read yet. `ActorTraits.cpp:298` knows only curiosity | Choice 5 |
| `04_ImplementationArchitecture.md`, daily order | Leaves out the formula and observation steps that the code has | Corrected in step 8 |

There is no AT2 handoff document in the repository. This plan is based on the design, AT1's documents and the source.

### Defaults I would use unless you object

- A rule gives its trait again every morning the circumstance lasts.
- A trait's own number of days can be changed for a single grant.
- A trait that a revision takes out of a package simply goes. "On leaving" applies only to leaving.
- Rejoining a package removes what was kept from it.
- The save version stays at 1.

### Choices only you can make

They change what designers see or how the simulation behaves.

| # | Question | Recommendation | Alternatives and what they cost |
| --- | --- | --- | --- |
| 1 | What does a faction expect of its own future? | **Its circumstances stay as they are this morning, and known fading and endings happen on schedule** | *It foresees how each plan would change it.* Cleverer, much slower, harder to explain. *It expects nothing.* A renewed trait that fades would cause a new plan every morning |
| 2 | How does exposure go down between bad spells? | **One day back for each good day.** Four bad days, one good and four bad still count as a long hardship. Each rule can set its own number | *Back to zero after one good day.* Simple, but one lucky day erases weeks. *Never.* Every actor gets there in the end |
| 3 | Do traits from a package wear off while somebody is a member? | **No. They last as long as the membership, and their clock starts on leaving.** The membership itself can be limited | *Yes, from the day of joining.* Members of one group would then have different strengths, and a revision would have to decide whether everybody's clock restarts |
| 4 | Do percentages, overrides, floors and ceilings belong in AT2? | **No. Give them a small step of their own, after AT2.** Its rule of precedence needs a decision of its own, and nothing in AT2's demonstration uses them | *Yes.* One more step, and that decision now |
| 5 | Should traits change a second value in AT2, such as how much a need matters? | **No. Show AT2 with curiosity, then add that value as a separate step.** Hunger that lowers curiosity already shows everything AT2 adds | *Yes.* Shortages could directly lead to larger reserves, which is easier to see. But it changes how every need is scored, and that deserves its own tests |

**Approval.** `01_DevelopmentWorkflow.md` asks for approval of architecture, data model and planner changes before implementation. AT2 is all three. Trevor approved the plan with the recommended choices on Dec 22, 2026, before any code was written.
