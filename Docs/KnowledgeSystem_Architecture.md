# Living World Sim | How the knowledge system is built

**Describes:** the code on 22 December 2026, steps 1 to 7. Steps 1 to 3 are committed as `402bd2f` and `5f11d4b`, step 4 as `fd9dae4`, step 5, exploration, as `7ba6fa5`, and step 6, investigation, as `851277c`. Step 7, questions from Blueprints, saving and an example scenario, is `bf0d526`. The corrected income forecast in section 10 is `aa22f45`. The fix for visits that never ended, in section 5b, and the planning-length measurement in section 10 were committed together with this version of the document.

**Companion:** [KnowledgeSystem_Design.md](KnowledgeSystem_Design.md) says what was intended. This document says what exists. Section 12 lists where they differ.

Paths are relative to `Source/LivingWorldSim`, under `Public` or `Private`.

## 1. The idea, and the rule that holds it together

**Each faction decides from its own notebook of dated reports, not from the real state of other factions.** A report says "somebody observed this, on this day, and I trust it this much". Trust fades with age. Evaluation rules, which turn facts about others into numbers such as a perceived threat, read the notebook. The planner then works from those numbers as it always did.

**The rule: only observation, a faction's own announcements, and the execution of actions may read the real world. Anything that forms an opinion about another faction may read only the notebook.** A faction always knows its own state exactly.

How firmly the code enforces that varies:

| Boundary | What enforces it |
|---|---|
| Evaluation and forecast | **Structure.** `FKnowledgeModel::EvaluateRule` and `BuildForecast` receive one book, the settings and a day. They have no world to read. |
| One faction's observation | **Mostly structure.** `FObserver` works from a frozen copy of the world, not the live state. That copy does contain hidden units, so the class itself must hold them back. Tests check this. |
| Planner and other factions' reports | **Structure.** The planner receives predicted amounts, not reports or sources. |
| Planning surveys and investigations | **Structure.** `FKnowledgeExploration::BuildView` receives one faction's own record, its presences and its own unfinished work. It has no world to read. The planner gets the resulting list of believed sites and factions. It can only add "work done" and "a report is expected on day X" to it, never sites, ways, owners or amounts. |
| Planner and other factions' units | **Convention.** `FPlanningData::UnitGroups` holds every faction's units. `FPlanningModel::CreateState` keeps only the faction's own. No test targets this. |
| Sharing | **Convention.** `FKnowledgeSharing::Exchange` receives whole faction records, including real amounts. Only `MakeStatements` reads those, for the speaker's own announcements. |
| The subsystem | **Convention.** `EvaluateBeliefsForFaction` could reach the entire world. It passes on only the book. |
| The book log | **Structure.** `FKnowledgeBookLog::Describe` receives one book, the settings, the evaluation rules and a day. It has no world to print. |
| Questions from Blueprints | **Structure**, with one exception. `FKnowledgeQueries` receives one faction's own record. Only `GetProgress` is also given the unfinished work, which contains traces of hidden units. It decides by the kind of fact alone, before it looks anything up, that it will not talk about units. |
| Saves | **Convention.** A save holds everybody's secrets. Blueprints can carry it around but cannot read those parts. C++ can. |

## 2. The pieces

**Five services do the work, and the subsystem only connects them.** A service here is a plain C++ class with no stored state. Three more do no simulation work: `FKnowledgeBookLog` describes a book as text, `FKnowledgeQueries` answers questions about one, and `FSimulationSaveModel` prepares a state for saving.

```mermaid
flowchart TD
    A[Scenario asset] --> SM[FScenarioModel]
    SM -->|settings and starting reports| KM[FKnowledgeModel]
    SM -->|day zero| KO[FKnowledgeObservation]
    R[FDailySimulationRunner] -->|once a day| KO
    W[(Real world state)] --> KO
    KO -->|who met whom| KS[FKnowledgeSharing]
    KS -->|incoming reports| KO
    KO -->|all reports of the day| KM
    KM <-->|merge and read| B[("Book of each faction")]
    B --> KS
    B --> KE[FKnowledgeExploration]
    KE -->|"how much is known, and how much could be"| N
    KE -->|sites and factions worth a look| P
    KM -->|"belief amounts today"| N[Needs, goals, actions]
    KM -->|amounts for coming days| P[FPlanningModel and FHorizonPlanner]
    N --> P
    P --> X[Action execution]
    X --> W
    X -->|finished surveys and investigations, for tomorrow| KO
```

| Piece | Files | Owns | Must not know |
|---|---|---|---|
| Data types | `Types/KnowledgeTypes.h` | The shape of reports, books and settings | Any rules |
| `FKnowledgeModel` | `Simulation/KnowledgeModel` | Trust, merging, evaluation, forecast, setup checks | The world, except during setup |
| `FKnowledgeObservation` | `Simulation/KnowledgeObservation` | Sight, meetings, discovery effort, what surveys and investigations find, the order of the daily pass | What anybody will do with it |
| `FKnowledgeSharing` | `Simulation/KnowledgeSharing` | What is passed on, to whom, and the permission check | The map, and how a meeting came about |
| `FKnowledgeBookLog` | `Simulation/KnowledgeBookLog` | The wording of the readable book log | The world, and where the lines are printed |
| `FKnowledgeExploration` | `Simulation/KnowledgeExploration` | Which sites and factions a faction believes it can look at, how much of that it knows, which one is next, setup checks | The world, and what a look will find |
| `FKnowledgeQueries` | `Simulation/KnowledgeQueries`, answers in `Types/KnowledgeQueryTypes.h` | What is told to Blueprints and game code about one faction's knowledge | The world, and anybody else's record |
| `FSimulationSaveModel` | `Simulation/SimulationSaveModel`, `Types/SimulationSave.h` | Replacing definitions by their IDs in a save, and finding them again | Files, slots and menus |
| Subsystem glue | `Simulation/KnowledgeFacade.cpp`, `Subsystems/Subsystem_Saving.cpp` | Calling the services, writing results, logging, the Blueprint functions | Knowledge rules |
| `FDailySimulationRunner` | `Simulation/DailySimulationRunner` | The order of the day and the day counter | How any step works |
| `FScenarioModel` | `Simulation/ScenarioModel` | Building day zero | Daily behaviour |
| `FPlanningModel`, `FHorizonPlanner` | `Simulation/PlanningModel`, `Simulation/HorizonPlanner` | Imagined futures and the choice of plan | Reports and their sources, and what is really at a site |

## 3. The data

**A report is a dated claim about one fact, and it is never refreshed from the real value.** A *fact* is a subject plus an attribute, such as "faction Rival, `Metric.Strength`". A *metric* is another faction's amount of a resource.

A report (`FKnowledgeReport`) contains:

| Field | Meaning |
|---|---|
| `Key`, `Value` | The fact and the claimed value: a number, yes/no, tags, a reference to somebody or somewhere, or a list of routes |
| `OriginId`, `Method` | Who first observed it, and how |
| `ObservedDay` | The day it describes. This is the only date used for aging |
| `SourceReliability` | Trust in the original observation |
| `PathReliability`, `Hops`, `ViaId` | Trust left after retelling, number of retellings, and who told it last |
| `ReceivedDay` | When this faction got it |
| `InformationControl` | How guarded the information was, from Public to TopSecret. It travels with every copy |

These facts are built in:

| Fact | Half-life, in days | Default guard |
|---|---:|---|
| `Site.Exists`, `Site.Exits` | never ages | Public |
| `Site.Owner` | 10 | Public |
| `Site.Presence` (somebody's units are here) | 2 | Public |
| `Faction.Exists` | never ages | Public |
| `Faction.Tags` | never ages | Restricted |
| `Faction.Sighting` (the site where that faction was recognised) | 2 | Restricted |
| `Metric.<ResourceId>` | 4 | Restricted |

*Half-life* is the number of days until a report counts half as much. A *sighting* is an ordinary report whose value is a site. It is stored only when units are both in view and met. Units that are seen but not met produce only the anonymous `Site.Presence`. Two values take a report back: a presence of "no", and a sighting without a site. Only investigations create them.

**Where things live:**

- **The book** (`FKnowledgeBook`) is on each faction, in `FFactionInstanceState::Knowledge`. `Claims` holds independent evidence. `Announcements` holds what factions say about themselves. Each keeps one winning report per fact, with no history. They are separate so that a statement cannot overwrite a measurement.
- **Unfinished discoveries** are in `FLivingWorldSimulationState::Knowledge.EffortByObserver`, outside the book. An entry such as "3 of 4 days spent on hidden units at Woods" would itself reveal the hidden units. Units at a site have two entries there, one for watching and one for visits (`bVisit`). Section 5b says why.
- **Finished surveys and investigations that have not reported yet** are in `State.Knowledge.PendingObservations`. An entry says who looks at which site, for which faction and amount, by which way and with what method. It never says what is there. The next morning's observation reads it and clears it.
- **Reports the game handed in** are in `State.Knowledge.SubmittedReports` until the next morning. Section 11 describes them.
- **The truth about a faction**, meaning its real tags, guard levels and announcement choices, is on the faction but outside its book. Others learn it only through reports.
- **Belief results** are stored as ordinary resource amounts on the faction, such as `LargestPerceivedThreatLevel`. That is why needs and plans required little change.

## 4. One day, in order

**Everybody observes and shares first, from the same morning. Only then do factions take turns.** `FDailySimulationRunner::RunDay` controls this.

```mermaid
sequenceDiagram
    participant R as RunDay
    participant O as FKnowledgeObservation
    participant S as FKnowledgeSharing
    participant M as FKnowledgeModel
    participant P as FHorizonPlanner
    R->>R: Day +1, regenerate sites, sync stats
    R->>O: ObserveWorldForAllFactions, ObserveDay
    O->>O: FreezeWorld (snapshot)
    O->>O: FObserver::Resolve (finished surveys and investigations) and Observe, per faction
    O->>S: ExchangeReports, Exchange (yesterday's books)
    S-->>O: Incoming reports
    O->>M: MergeReports, per faction
    O->>O: DropAnsweredEffort, LimitExternalKeys
    loop Each faction in turn
        R->>R: Start-of-day upkeep, capacity refresh
        R->>M: EvaluateBeliefsForFaction, EvaluateRule
        R->>R: UpdateExplorationNeeds (FKnowledgeExploration)
        R->>R: Needs, goals, actions
        R->>M: MakeBeliefForecast, BuildForecast
        R->>P: GeneratePlan
        R->>R: ExecuteActionPlan, progress, end-of-day rules
    end
```

1. **Snapshot.** `FreezeWorld` copies owners, usable exits, unit locations and who is close enough to meet. Units busy with an action still count at their site.
2. **Report surveys and investigations.** For each one that ended yesterday, `FObserver::Resolve` follows its planned way on the snapshot and reports what it finds. The snapshot holds real amounts only of the resources that somebody measures today. Sections 5a and 5b describe this.
3. **Observe.** A faction is *present* where it owns a site or has units. It sees that site, plus sites further along the exits if its units have sight. Guarded facts need several days of effort, supplied at 1 per day.
4. **Share.** Two factions talk only if each noticed the other. The speaker must also be able to reach the listener within `ContactCost`. They speak from yesterday's books, so news travels one meeting per day. What a survey or investigation found this morning is therefore told to others tomorrow at the earliest. Announcements are the exception: they are made fresh from the speaker's real amounts. Reports the game handed in since yesterday arrive in the same step.
5. **Merge.** `MergeReports` picks one winner per fact.
6. **Evaluate.** `EvaluateRule` turns the book into an amount, which overwrites the output resource for the day. `UpdateExplorationNeeds` then writes, for each knowledge need, how much the faction knows and how much it could.
7. **Forecast and plan.** `BuildForecast` repeats the evaluation for each coming day, assuming no news. `FPlanningModel::AdvanceForecastOneTick` applies those amounts as the planner imagines each day, and counts the surveys and investigations the plan would have finished. Each imagined morning also decides whether income is stable, with the same function as the real morning, `FPlanningModel::UpdateIncomeHistory`.
8. **Execute.** Actions change the real world. Others can notice from tomorrow morning. A survey or investigation that ends today is only noted down for tomorrow.

**Aging is computed when a report is read. It is never stored.** `CalculateConfidence` works it out from `ObservedDay` and the day being asked about, so reading twice cannot age a report twice. Two results are stored: the lower `PathReliability` of a retold copy, and the evaluated amount, which stays until the next evaluation.

Day zero differs. `FKnowledgeModel::InitializeWorld` installs starting reports, then `ObserveScenarioStart` observes once. Nobody shares, and **no evaluation runs**, so belief resources keep their starting amount until day 1.

## 5. One example, traced

**Faction B trains because a report says a rival has 120 strength. The report's aging is already part of its plan.** This is the setup in the test `DifferentReportsLeadToDifferentChoices`. B has 70 strength and enough labor to train once, for +20. The rule has prior 40 and floor 40. The *prior* is what the faction assumes where it cannot trust a report. The *floor* is the lowest amount the rule may return.

**Arrival, day 0.** `InitializeWorld` turns the authored starting report into a claim with value 120, `ObservedDay` 0 and reliability 1. `MergeReports` stores it.

**Belief, day 1.** `CalculateConfidence` gives 2^(−1/4) = 0.8409. `EvaluateRule` mixes the report with the prior:

`0.8409 × 120 + 0.1591 × 40 = 107.27`

That is above the floor, so B's `PerceivedThreat` becomes 107.27.

**Need, day 1.** B wants strength equal to the threat. `EvaluateNeeds` finds a shortfall of 1 − 70/107.27, which gives a need of 34.75 on a scale of 100.

**Forecast.** `BuildForecast` returns today and the next three days:

| Day | Confidence | Expected threat | Need at 70 strength | Need at 90 strength |
|---:|---:|---:|---:|---:|
| 1 | 0.8409 | 107.27 | 34.75 | 16.10 |
| 2 | 0.7071 | 96.57 | 27.51 | 6.80 |
| 3 | 0.5946 | 87.57 | 20.06 | 0 |
| 4 | 0.5000 | 80.00 | 12.50 | 0 |

**Choice.** `GeneratePlan` scores training today at about 35.7 and doing nothing at about 9.1. I calculated those two scores by hand from the formula in the code. They are not from a log. B trains and ends the day at 90, which the test confirms.

**Contrast.** Faction A holds a four-day-old report of 80. On day 1 it believes 56.82, already has 70, and waits. Changing the rival's real strength to 900 changes nothing for A, and the test checks that.

**Through conversation instead.** Had B only heard the rival announce 120 on day 1, its confidence would be 0.75 (trust in announcements) × 0.8 (one retelling) = 0.6, and its belief 88.

## 5a. Exploring, from choice to report

**Exploring is an ordinary need with an ordinary action. The need asks "how much of what I could look at do I know?", and a survey raises the answer.** Nothing forces a faction to explore. Surveys compete with every other action by score.

**1. What it could look at: the frontier.** `BuildView` starts from every site the faction owns or has units at, and follows the ways out *in its own book*, always the cheapest way. Each site it gets to counts once, including the places at the edge that are only known by name. Where the ways out are unknown, it stops. Sites it knows of but knows no way to do not count.

**2. How well it knows a site: the credit.** A site is surveyed when its ways out and its owner are both known. "Nobody owns it" is an answer too. Until then the credit is the lesser of the two parts, and unfinished work counts in part: 1 day of effort out of an expected 2 is 0.5. Age does not matter. If the work takes longer than expected, the estimate moves with it, so it never reaches 1 before the answer is there.

**3. The need.** Every morning the known credit goes into the need's tracked resource, and the number of frontier sites into its baseline resource. From there the normal need formula applies:

`need = NeedScoreScale × (1 + CuriosityWeight × Curiosity) × (1 − known / (reachable × DesiredCoverageRatio))`

It cannot go below 0. The cost per day of living with a shortfall (deficit exposure) is scaled by curiosity in the same way. `Curiosity` is a plain number from 0 to 1 on each faction, set in the scenario. It is read every day, so leader traits can write to it later.

**4. Being unable is not the same as being busy.** The frontier is empty, and the need 0, only when the faction lacks the means for any survey even with all its people back from work, and none is under way. A crew that is away changes nothing. Without that rule the need would vanish and return with every trip, and each time the faction would drop its plan.

**5. Choosing the site.** When the planner considers a survey, `ChooseJob` picks the site where one more survey adds the most credit. Ties go to the lower travel cost, then to the site name. Sites that a running or already planned survey covers are left out. If nothing would improve, the survey is not a candidate at all, and does not take the place of something useful. A survey and an investigation of the same site do not block each other.

**6. Imagining the result.** In an imagined future, a finished survey adds its effort to the credit of that one site. The planner does not imagine what will be found: no new sites, owners or threats. Two futures that differ only in which site is surveyed are different futures to the search.

**7. Keeping the plan.** The chosen site and way stay with the action through the plan, the commitment and execution. On a later day the plan is dropped if the site has nothing left to learn, if its way is no longer believed in or is too long, or if somebody is already there. Execution never picks another site. Without a valid site, nothing is paid.

**8. The report.** When the survey ends, only a note is left. The next morning `FObserver::Resolve` checks the way on the real map:

| What it meets | What the faction learns |
|---|---|
| It arrives | The site's ways out, its owner, and that units are there, if any are in the open. Not whose they are |
| A way on the route does not exist | The true ways out of the last site it got to. Nothing about the target |
| The real way costs more than `MaxRouteCost` | The true ways out of every site it passed. Nothing about the target |
| Nobody of the faction is left where it set out | Nothing |

**Hidden units are left out in silence.** If units guard their presence, a survey reports exactly what it would report from an empty site, however much effort it has. Nothing marks that something was missed, in the book or in the unfinished work. A survey is not the way to find them. An investigation can be, see section 5b.

**One example, traced.** This is the first case in the test `ScoresFollowWhatIsLeftToLearnAndCuriosity`. Scouts at A see A and B. From B, ways lead on to C and D. The need has scale 20, wants everything known, and costs 0.25 × scale × shortfall² per day. The plan covers one day.

- **Morning, day 1.** Frontier: A, B, C, D. Known: A and B. The need is 20 × (1 − 2/4) = 10.
- **Site.** C and D cost the same and would each add 1. C comes first by name.
- **Score of waiting.** The need stays at 10 for a day: −0.25 × 20 × 0.5² = −1.25.
- **Score of the survey.** The need falls to 5. That is +5 at the end, +0.25 × 5 for the average, and −0.25 × 20 × 0.25² for the remaining shortfall: 5.9375.
- **Choice.** The survey is worth 5.9375 + 1.25 = 7.1875 more, and the test confirms this number. With curiosity 1 it is worth twice as much, 14.375.
- **Evening, day 1.** The scouts are back. Nothing about C is in the book yet.
- **Morning, day 2.** The report arrives, dated day 2. Three of four sites are known, so the need is 5, as forecast. D is next.

**Against other needs.** With gathering food worth 10, the faction above gathers, and a fully curious one surveys. In `UrgentNeedsComeFirst` a hungry faction gathers for two days and starts exploring on day 3. In `ACalmFactionMapsEverythingAndStops` a faction maps a chain of ten sites, one a day, and then stays at home.

## 5b. Investigating, from choice to report

**An investigation sends people to where another faction is believed to be, and measures one amount of it.** It uses the same path as a survey: the same kind of job, the same planning and commitment, the same execution, and a report the next morning. Only the choice of target and the report differ.

**1. Whom it could look at.** `BuildView` lists every faction the book connects with a place: a site it is said to own, or its latest sighting. A name or an announcement alone gives no place, so nobody can be sent. Units seen at a site that no known faction explains count as one more target, "whoever is there". A target counts only if some investigation the faction has the means for can get there, by a known way within `MaxRouteCost`, or from afar.

**2. The need.** There are two new ways to count, beside Surveyed:

| Mode | Counts each target as known | Purpose |
|---|---|---|
| `FirstReading` | Fully, once there is any independent report of the amount, however old. Before that, by the share of the effort already spent | Meet everybody once |
| `Freshness` | By today's trust in the report. Only factions with a report are counted | Keep reports up to date |

The formula is the one in section 5a. With `Freshness` and a `DesiredCoverageRatio` of 0.65, a report with a half-life of 4 days is content for two days and wanting on the third. Announcements count for neither.

**3. Choosing whom.** `ChooseJob` picks the target that relieves the knowledge needs most on the day the report would arrive. Ties go to the lower travel cost, then to the name. It goes to the nearest place that target is believed to be. Somebody already being investigated is left out, wherever that is happening. The planner then decides by its normal score whether this is worth more than gathering food.

**4. Imagining the result.** The plan expects a fresh report on a certain day, and that is all. It does not expect a value. The threat therefore stays as it is believed today, aging as before, and investigating never scores as if a threat had gone down.

**5. The report.** The next morning `FObserver::Investigate` looks at the real site:

- **The owner** is reported, as on a survey. Holding a site is done openly, so an owner counts as found.
- **Units** are found if the effort covers the guard on their presence. Being found counts as contact, so it says who they are. It does not count as a meeting for exchanging reports.
- **The amount and the tags** of the faction it was sent for are measured, each if enough effort has been spent. The value is the real one that morning, never zero for "none". If it was sent for "whoever is there", it measures everybody it found.
- **Guards cost effort, never more.** Effort adds up over visits. With 2 effort per investigation, the five levels take 1, 1, 2, 2 and 3 visits. For an amount, the faction knows that it is not done yet. For hidden units it knows nothing, see step 6.
- **Watching helps a visit and never costs it anything.** Units a faction can see, or is close enough to meet, also get 1 effort a day from watching. Watching from next door shows only that somebody is there. A visit also says who, and measures them. So hidden units have two counts:

  | Count | Grows by | Starts again at zero when |
  |---|---|---|
  | Watching | Every look, from afar or on a visit | The units are noticed, or a visit finds them |
  | Visits | The same looks, up to what the guard asks for | A visit finds them. Nothing else |

  A complete visit count waits, so the next visit succeeds. The most visits in a row without finding them is therefore the number needed without a watch: 1, 1, 2, 2 and 3. If the units also guard their amount, each visit that finds them adds to that measurement, and the visits needed multiply, to 9 at most when both are Top Secret.
- **Other facts need only one count,** because every method that adds effort to them gives the same answer: ways out, owners and tags. Amounts are measured only by investigations.
- **Wrong traces are taken back.** If the book says units are here and none were found, a dated report says "nobody", or "no longer where it was last seen". Being newer and first-hand, it beats old stories that neighbours still tell. Where they went is not revealed.

**6. Hidden and gone look the same.** If units hide better than the effort spent so far, every report is exactly the one an empty site would give, including the corrections. The book, the needs, the plan and its scores are then identical, and `HiddenUnitsLeaveNoHintUntilTheyAreFound` compares them for ten days. The effort is kept outside the book, where nothing that decides can read it. A later visit continues from there and can find them.

**Fixed: a visit could be repeated for ever.** Watching and visits used to share one count. Hidden units with guard Secret need 4 effort. A faction next door had 1 from watching when its visitor arrived, so the visit made it 3 and found nobody. The same morning's watch made it 4, reported only "somebody is there" and set the count back to zero. That sent the visitor out again, two days later, with the same result. In the example this went on all month when factions planned 4 to 7 days ahead. At 3 days it happened only in the version without surveys. Now the visit count stays at 4, and the second visit finds and measures them. `AWatchedHidingPlaceIsNotVisitedForever` lets a faction decide for itself, with every guard level, and also continues from saves made halfway.

**7. Surprises.** A plan is dropped when total need drifts more than 25% from its forecast. In that total, a large hunger can hide a rival that turns out much stronger. `FindSurprise` therefore also checks each need alone, if it reads a belief or a knowledge amount:

`|need today − need the plan expected| / max(1, NeedScoreScale × curiosity factor) > ReplanNeedChangeThreshold`

The expected value already contains aging and the work under way, so neither triggers it. People being away does not either, because the means are judged as if everybody were back. Exactly 25% is not enough. The log names the need, for example "need Safety is 41.67 instead of the expected 0.00, a change of 42% of its scale (threshold 25%)".

**One example, traced.** This is the test `MeasuringARivalChangesALaterDecision`. A faction with defence 70 knows that Rivals own a fort nearby, and nothing about their strength. The threat rule has prior and floor 40. The real strength is 120.

| Morning | Report | Threat | Safety need | Discovery need | What it does |
|---|---|---:|---:|---:|---|
| Day 1 | none | 40 | 0 | 20 | Investigates |
| Day 2 | 120, from day 2 | 120 | 41.67 | 0 | Drops its plan and fortifies |
| Day 3 | same | 107.3 | 6.78 | 0 | Nothing, its defence is at its limit of 100 |
| Day 4 | same | 96.6 | 0 | 0 | Investigates again before the report gets too old |

`41.67 = 100 × (1 − 70/120)`. With a real strength of 30 the same faction investigates too and never fortifies. Without the investigation it never fortifies, even against 120.

## 6. When reports conflict

**The most trusted report wins and the others are discarded. Reports are never averaged.** The comparison is in `IsPreferred`, used by `SelectWinner`, in this order:

1. Higher confidence today. Reports of the same fact age at the same rate, so the winner does not depend on which day you ask.
2. The newer observation.
3. Fewer retellings.
4. The faction's own first-hand observation, over a report it was given.
5. Fixed tie-breaks on names, method and value, so processing order never matters.

An 80 trusted at 0.5 therefore beats a newer 150 trusted at 0.4. A fresh direct reading beats both.

**There is one exception, for facts that never age.** What a faction saw itself counts as fully trusted there, whatever the method's reliability. Because the newer of two equals wins, its latest look replaces anything older. Otherwise an old map could never be corrected. The lower reliability still counts when the report is passed on to others.

**Measurements and announcements meet only at evaluation.** `FindBestReport` uses the more trusted one, and the measurement on a tie. The Blueprint question `TryGetBelief` uses the same function. A faction is never counted twice.

## 7. The off switch

**`bEnableKnowledge` on the scenario is off by default. Off means the original evaluation code runs, including its unrestricted view of everyone.** The choice is copied into `State.Knowledge.bEnabled` when the scenario starts.

| Where it is checked | When off |
|---|---|
| `FKnowledgeModel::InitializeWorld` | No books, and knowledge settings are not even validated |
| `FScenarioModel::StageScenarioState` | No day-zero observation |
| `FDailySimulationRunner::RunDay` | No daily observation |
| `ObserveEverybody` | A second guard for direct callers |
| `EvaluateFactionEvaluationRules` | The original evaluation runs |
| `MakeBeliefForecast` | Returns nothing, so plans hold beliefs constant |
| `MakeExplorationView` | Returns nothing |
| `FScenarioModel::BuildFactions` | Factions get no knowledge needs and no survey or investigation actions |
| `MakeHorizonPlannerInput` | Survey and investigation actions are removed, so their duration cannot stretch the days a plan is judged over |
| `ObserveWorldForAllFactions`, `LogKnowledgeBook` | The daily book log prints nothing. Asked directly, it says in one line that knowledge is off |
| Every Blueprint question, `SubmitObservation` | The answer is `KnowledgeOff`, or an empty list. A report is refused |

The day counter, the empty data fields and the planner's forecast-day counter still exist when it is off.

**The 30-day record** (`LivingWorldSim.Record.FiveRegionThirtyDays`) writes 155 lines: one world line and four faction lines for each of days 0 to 30. Up to `bf0d526` it was identical to the one made at `7108665`, before knowledge existed. The corrected income forecast changes plans with knowledge off too, so later code is compared with `ThirtyDayRecord_bf0d526_IncomeForecast.txt`. Section 10 says what changed.

- **It proves** that FiveRegionTest, with the switch off and the test's planner settings, gives the same recorded amounts, needs, actions, plan scores, ownership and units, to six decimals.
- **It does not prove** anything about knowledge being on, other scenarios, the older greedy planner, activation through Content Sets, or speed. It compares only when given `-LivingWorldCompareRecord=<file>`. Otherwise it passes after writing. Both records are only in `Saved` on this machine.

## 8. What a content author sets

**Only `DA_Scenario_KnowledgeExample` has knowledge on. Section 11 walks through it, and it is the easiest thing to copy from. Switching knowledge on without any reports makes factions blind, not cautious.** Every rule then returns its floor, unless `bUsePriorWhenEmpty` is set.

**Scenario asset**

| Field | Default | Effect |
|---|---|---|
| `bEnableKnowledge` | off | The switch |
| `Knowledge.Facts` | empty | New facts, or changes to built-in ones |
| `Knowledge.ControlRules` | effort 1, 2, 3, 4, 5 | Days of passive effort for Public, Restricted, Confidential, Secret, TopSecret. `Relay` is Open for Public and AuthorizedOnly for the rest |
| `Knowledge.SightStat` | none | Unit stat that says how many connections a unit sees. None means its own site only |
| `Knowledge.ContactCost` | 1 | Highest travel cost at which factions meet. 0 means the same site |
| `Knowledge.RelayReliability` | 0.8 | Trust kept per retelling. 0 turns sharing off |
| `Knowledge.ReportsPerContact` | 8 | Reports one faction gives another per day. 0 turns sharing off |
| `Knowledge.MaxExternalKeysPerObserver` | 1024 | Limit on designer facts per faction. Built-in facts do not count |

Each row in `Facts` has `FactId`, `SubjectKind`, `ValueKind` (Number), `HalfLifeDays` (0, never ages), `bOverrideInformationControl` (off), `InformationControl` (Restricted) and `BroadcastReliability` (0.75, metrics only).

> **Trap:** a row for a built-in fact also replaces its half-life. A row added only to change the guard on `Metric.Strength` stops that metric aging, unless you also enter 4.

**Faction start**

| Field | Default | Effect |
|---|---|---|
| `StartingReports` | empty | What it believes at the start. Each has `Key`, `Value`, `AgeDays` (0), `Reliability` (1) and `SourceId` (none, meaning itself). They may be wrong on purpose |
| `EntityTags` | empty | What kind of faction it really is |
| `InformationControls` | empty | Its own guard level per metric. On `Site.Presence`, a higher level hides its units |
| `Disclosure` | empty | Per metric: `Mode` (Private, or Broadcast to announce it) and `AuthorizedRecipients`, who others may tell while it is guarded |
| `Curiosity` | 0 | How much more than others it wants to know, from 0 to 1. Only needs with a `CuriosityWeight` respond |

**Evaluation rule**

| Field | Default | Effect with knowledge on |
|---|---|---|
| `OutputResource`, `MetricDefinition` | none | The belief written, and the resource it is about |
| `AggregationMode` | Max | How several factions combine: Max, Min, Sum or Average |
| `bOnlyKnownEntities` | off | On counts only factions known to exist. Off also counts a report about a faction never identified |
| `RequiredEntityTags`, `ExcludedEntityTags` | empty | Filter on observed tags. Unknown tags fail either filter |
| `RequiredRelationshipTags`, `ExcludedRelationshipTags` | empty | Not supported. The scenario is refused if either is set |
| `UnknownMetricPrior` | 0 | What fading reports drift towards |
| `bUsePriorWhenEmpty` | off | With no reports, use the prior instead of the floor |
| `MinimumOutputValue` | 0 | The floor |
| `EvaluationScalar` | 1 | Multiplies the result |

The entity filters, `bOnlyKnownEntities` and the prior settings do nothing when knowledge is off.

**Exploration and investigation.** Five assets are needed for either: a need, two resources for it, an action, and a goal that connects need and action. The knowledge example has all of them.

*On the need* (`UNeedDefinition`):

| Field | Default | Effect |
|---|---|---|
| `KnowledgeTerms` | empty | At least one entry makes it a knowledge need. `Mode` is Surveyed, FirstReading or Freshness. `FactId` is `Metric.<ResourceId>` for the last two, and empty for Surveyed. `Weight` (1) balances several entries |
| `CuriosityWeight` | 0 | 0 means every faction cares the same. 1 means the most curious care twice as much |
| `TrackedResource`, `BaselineResource` | none | Two resources used for nothing else. They receive "known" and "reachable" |
| `DesiredCoverageRatio` | 3 | **Must be changed.** At most 1. 0.5 means content with half. The tests use 1 for Surveyed and FirstReading, 0.65 for Freshness |
| `NeedScoreScale` | 100 | How much knowing matters against other needs. The tests use 20, and 8 for Freshness |

*On the action* (`UActionDefinition`), under `KnowledgeEffect`:

| Field | Default | Effect |
|---|---|---|
| `Mode` | None | Survey maps a site. Investigate measures a faction |
| `FactId` | none | What an investigation measures: `Metric.<ResourceId>`, required. Leave empty on a survey |
| `Access` | Route | Remote looks from afar and needs no way, only a place the book names. Investigations only. It needs a price (units, a cost or a reservation) and `MaxRouteCost` 0 |
| `Reliability` | 1 | Trust in the result. For the faction's own map see section 6. On an investigation it applies to the amount and the tags |
| `MaxRouteCost` | 0 | Farthest site by travel cost. 0 means any distance |
| `DiscoveryEffort` | 1 | Effort per survey for each fact. More helps against guarded facts. Hidden units are found only by investigations. The tests use 2 for those, enough for the default guard on amounts |

What a survey costs, whom it needs and how long it takes are the action's normal settings. `DurationDays` must be at least 1. Leave `TargetMode` at None, because the planner chooses the site and the faction. Set `MinimumPlanScore` to 0: its default of 1 would stop a faction before the last few sites, which are worth little each.

A scenario with knowledge on is refused if any of this is inconsistent, for example if something else uses one of the two resources, or if no action of the right kind, for the same amount, serves the need.

**When a surprise causes a new plan** is set by the planner setting `ReplanNeedChangeThreshold` (0.25). The check for single needs uses the same number as the check for the total.

**Smallest setup that shows something.** Duplicate a scenario and turn on `bEnableKnowledge`. Give one faction a starting report: subject kind `Faction`, another faction's ID as subject, fact `Metric.MilitaryStrength`, value 120. If the threat rule has `bOnlyKnownEntities` on, add a `Faction.Exists` report set to true. Run one day with evaluation logging. That faction shows one reading. The others show a fallback, unless somebody told them something.

## 9. When something seems wrong

**Turn on the book log first. It shows every report a faction holds and names the reports behind each belief.** Call `SetKnowledgeBookLogging(true)`, or call `LogKnowledgeBook` once. Evaluation details add how a belief became a need. That is `bLogEvaluationDetails`, set through `SetSimulationLoggingSettings`. Both are off by default.

| Log line begins | Switch | Tells you |
|---|---|---|
| `Knowledge Book \| Day` | Book log | Per faction: every report, then every belief and what decided it |
| `Observation \| Day` | Evaluation details | Per faction: counts of known facts, reports learned today, announcements held |
| `Survey \| Day`, `Investigation \| Day` | Evaluation details | A finished survey or investigation: the site, whom it looked for, the way, and how it ended. This is for you. The faction sees only its reports |
| `Investigation target \| Day` | Evaluation details | Each faction it could investigate: where, how old and trusted its report is, effort spent and expected |
| `Exploration \| Day` | Evaluation details | Per knowledge need: how much is known and could be, open sites, factions to investigate, curiosity, and whether the means are missing |
| `Belief Evaluation \| Day` | Evaluation details | Old and new amount, readings used, whether the fallback or floor applied |
| `Need Eval` | Evaluation details | How the belief became a need |
| `Pre-Planning Threat Diagnostic` | Planning summary | Threat, strength and top action |
| `<Faction> replans:` | Planning summary | Why a plan was dropped. A surprise names the need. A survey or investigation is named with its target, and with the reason it no longer makes sense |
| `Horizon forecast` | Planning details | Expected resources on later days |
| `Knowledge \| Day` | always | Designer facts forgotten over the limit |

Tests are under `LivingWorldSim.Knowledge`:

| Question | Test |
|---|---|
| Do reports change decisions? | `DifferentReportsLeadToDifferentChoices` |
| Does the plan expect aging? | `PlansExpectReportsToAge` |
| Is the arithmetic right? | `EvaluationFollowsTheEvidence` |
| Who wins a conflict? | `ConflictingReportsKeepTheMostTrusted`, `FirstHandObservationsWinTies` |
| Does a faction believe its own eyes on day zero? | `Observation.TheFirstLookBeatsStartingReportsOfTheSameDay`, `Sharing.WrongStartingReportsAreNotPassedOn` |
| What can a faction see? | `Observation.PresenceSeesItsSurroundings` |
| Do hidden units leak? | `Observation.HiddenUnitsTakeLongerAndLeaveNoHint`, `Sharing.HiddenUnitsAreNotGivenAway`, `BookLog.HiddenUnitsDoNotShow`, `Exploration.ASurveyReportsWhatALookAroundShows` |
| What does a survey find, and does it fix a wrong map? | `Exploration.ASurveyReportsWhatALookAroundShows`, `Exploration.AStaleMapIsCorrected` |
| Does a plan know what it should not? | `Exploration.PlansDoNotUseUnseenTruth`, `Investigation.PlansUseNoUnseenTruth` |
| When does a faction explore, and when does it stop? | `Exploration.ACalmFactionMapsEverythingAndStops`, `Exploration.UrgentNeedsComeFirst`, `Exploration.ScoresFollowWhatIsLeftToLearnAndCuriosity` |
| Where does it go? | `Exploration.SurveysGoWhereTheyTeachMost` |
| Does a busy crew cause a new plan? | `Exploration.ABusyCrewIsNoReasonToReplan` |
| Does an investigation change a decision? | `Investigation.MeasuringARivalChangesALaterDecision`, `Investigation.AStaleReportIsCorrected` |
| What do guards and hiding cost? | `Investigation.GuardedAmountsTakeMoreEffort`, `Investigation.HiddenUnitsLeaveNoHintUntilTheyAreFound`, `Investigation.HidingAndGuardedAmountsTogetherTakeLimitedVisits` |
| Can a look repeat for ever? | `Investigation.WatchingNeverUndoesTheWorkOfVisits`, `Investigation.AWatchedHidingPlaceIsNotVisitedForever` |
| What if they moved away? | `Investigation.ARivalWhoMovedOrVanishedIsNotMeasured` |
| When does a faction investigate, and whom? | `Investigation.HungerComesFirstAndFreshReportsAreLeftAlone`, `Investigation.TheMostUsefulSubjectIsChosen` |
| What counts as a surprise? | `Investigation.OnlyARealSurpriseCausesANewPlan` |
| How does news travel? | `Sharing.ReportsTravelOneMeetingADay`, `Sharing.ReportsFollowTheRoads` |
| Who may be told? | `Sharing.GuardedReportsNeedPermissionAtEveryStep`, `Investigation.ResultsAreSharedOnlyWithinPermission` |
| Does order matter? | `Sharing.ThirtyDaysInAnyOrder`, `Observation.FiveRegionThirtyDaysInAnyOrder`, `Exploration.FiveRegionThirtyDaysInAnyOrder`, `Investigation.FiveRegionThirtyDaysInAnyOrder`, `Exploration.LessTrustedSurveysDoNotDependOnArrival` |
| Is the book log right, and harmless? | `BookLog.EveryReportIsOneReadableLine`, `BookLog.BeliefsNameTheReportsBehindThem`, `BookLog.LoggingChangesNothing` |
| Do Blueprint answers match, and do they leak? | `Queries.AnswersMatchTheBook`, `Queries.NothingHiddenShows`, `Queries.OwnProgressIsTold`, `Queries.BlueprintsCanUseAllOfIt` |
| What can the game report? | `Queries.TheGameCanReportDesignerFacts`, `Queries.WrongFactsAreNamedAndKeepTheOldWorld` |
| Does the example work, and does each part matter? | `Example.EveryPartChangesADecision`, `Example.TheStoryHoldsForLongerPlans`, `Example.StartsFromItsAssetsAndLoadsASave`, `Example.OrderDoesNotMatter` |
| Does it hold at the size the spec asks for? | The four `Product` tests |
| Does a loaded game go on the same? | `LivingWorldSim.Save.AContinuedRunMatchesAnUninterruptedOne`, and two more under `LivingWorldSim.Save` |
| Do plans unfold as imagined? | `LivingWorldSim.Planning.Forecast.PlansUnfoldAsImagined`, `Planning.Forecast.RealSurprisesStillCount`, `Planning.Forecast.DifferentPastsAreNotMerged`, `Planning.Forecast.FiveRegionReview` |
| Why was my setup refused? | The five `InvalidSetup…` tests list the refused cases |

**To inspect a book, read the book log.** Two Blueprint functions on the subsystem, under Living World Sim, Logging, print it. Python scripts in a headless run can call them too, as `set_knowledge_book_logging(True)` and `log_knowledge_book("Human1")`.

- `SetKnowledgeBookLogging` prints every faction's book once a day, after observing and sharing and before anybody acts. It starts with day 1.
- `LogKnowledgeBook` prints one faction's book at once, or everybody's when given None. On day zero its belief lines show what the rules would conclude, although no belief has been stored yet.

```text
Knowledge Book | Day: 1 | Faction: Human1 | Independent reports: 15 | Announcements: 1
  Faction Orc1 | Metric.MilitaryStrength: 50 | confidence 0.595 | observed day -2, age 3 | source itself | not retold | method Seed | guard Restricted | independent
  Faction Orc1 | Metric.MilitaryStrength: 31.5 | confidence 0.600 | observed day 1, age 0 | source Orc1 | told by Orc1, 1 retelling | method Broadcast | guard Public | announcement
  Belief LargestPerceivedThreatLevel = 29.73 | rule LargestPerceivedThreatLevel, Max of 3 readings | decided by Faction Goblin1 Metric.MilitaryStrength 50 from itself at confidence 0.595, counted as 29.73; ...
```

These lines are shortened from a test run. Max and Min name the deciding report, or several if they tie. Sum and Average name every report that counted. A fallback or a floor is stated. The log shows only what is in the book, so hidden units, unfinished discoveries and amounts nobody reported cannot appear.

In C++, expand `SimulationState.Factions[n].Knowledge` in the debugger, or call `GetSimulationState()`. In tests, `FWorld::ReadBook` prints a whole book. In a Blueprint, use the questions in section 11. There is no debug panel.

## 10. Limits and rough edges

**The largest limit is what factions do with what they learn.** Amounts, `Faction.Exists` and `Faction.Tags` reach decisions through evaluation rules. Maps, owners, presences and sightings only steer where to look next. Nothing yet makes a faction move, settle or attack because of them.

**Behaviour to expect:**

- Units do not travel, so meetings change only when units are created or lost, or when ownership or connections change.
- At the default relay trust, a second-hand map report never replaces a first-hand one, even a newer one, because it is less trusted and maps do not age. If a road closes out of sight, a faction that once saw it open must look again itself.
- Forecasts assume no news. If a neighbour announces every day, plans still expect that belief to fade, so they underestimate it.
- News alone does not cause a new plan. A faction plans again when total need drifts more than 25% from its forecast, when one need that depends on knowledge changes by more than 25% of its scale, when the plan runs out, or when an action becomes impossible or a planned look pointless.
- Units that hide better than one visit can find make a true trace look wrong. The faction then gives up the lead. It finds them only if something sends it there again. Watching the site can do that: once the watch notices somebody, the lead is back, and the next visit finds them.
- An investigation goes to the nearest place first, even if a farther one was reported more recently. A failed visit corrects the units reported there. A wrong owner is corrected by the owner report, which takes several visits if the scenario guards `Site.Owner`.
- A faction whose every trace is gone is not searched for. Its old report stays and fades.
- A survey that discovers new places usually does cause a new plan, because there is suddenly more to learn than forecast. That is a real change, unlike a busy crew.
- A site counts as surveyed for good. Nobody goes back because a report is old. A wrong map of a place that seems fully known is corrected only when a survey passing through fails there, when the faction sees the place again, or when a better trusted report arrives.
- A survey sends nobody across the map. The units stay where they are and are busy for the action's duration. Distance limits which sites can be surveyed and decides ties, but a far site takes no longer than a near one.
- A faction can look for unowned land, but nothing yet makes it want to settle there.
- Effort spent on hidden units never expires. If they leave and return much later, the old effort still counts.
- A newer report from somebody else ends a faction's own unfinished measurement of an amount, on purpose, because the question is answered. If such reports keep coming, but are trusted too little to satisfy the faction, it could keep starting its own measurement again. This follows from the code and was not seen in any run.
- Saving covers the simulation only. Section 11 says what a game must add.
- A Blueprint question about sites or targets builds the faction's whole picture of the map anew. Ask when something is shown or a day has passed, not on every frame.

**Fixed: a wrong starting report could beat a faction's own first look.** On day zero, a starting report with `AgeDays` 0 and `Reliability` 1 ties with what the faction sees itself. The names used to decide, so the report won when it had no `SourceId`, or one that sorts before the faction's own ID. The wrong version was then told to others on day 1. Now the faction's own observation wins such a tie. A place it cannot see stays as reported. A faction or site that the losing report named is still known to exist.

**Fragile places in the code:**

- Two pairs of rules must stay in agreement. `SelectWinner` and `WouldReplace` both decide who wins, and `FirstHandObservationsWinTies` compares them over many pairs. `LimitExternalKeys` and `FExternalFloor` both decide what is forgotten.
- **Fixed in step 5:** for facts that never age, the winner could depend on arrival order, once a faction's own look was less than fully trusted. Surveys can be, so this mattered now. The cause was a separate rule that threw out everything older than the own look, even when the better report it had beaten was already gone. That rule is replaced by the one in section 6. `LessTrustedSurveysDoNotDependOnArrival` tries every order of four such reports.
- `KnowledgeModel.cpp` is about 1,620 lines and mixes four jobs: fact policies, merging, evaluation and setup validation.
- Facts are identified by text names, and policies are looked up by comparing text, often. With 50 factions all in contact, the last test runs averaged 19 to 23 ms per day for the knowledge pass, in an editor build.
- **At the largest size in the spec, memory is fine, and a crowd where everybody meets everybody is slow.** Measured in an editor build. These are medians of two runs for the knowledge pass alone, without planning:

  | World | Knowledge pass per day |
  |---|---:|
  | 50 factions, 1,000 sites, everybody sees and knows everything | 186 to 205 ms |
  | 200 factions, each meets two neighbours | 10 to 11 ms, or 3 ms with sharing off |
  | 200 factions, everybody meets everybody | 440 to 486 ms, or 77 to 80 ms with sharing off |

  The first world holds 152,450 site reports, 22,050 faction reports and 200,000 ways in 50 MiB, about 1 MiB for each faction. The spec's 19 MiB was an estimate of the bare contents. One report takes 176 bytes.
- Any further action makes planning slower, because the search has more to compare. FiveRegionTest, run alone in an editor build on one machine, before and after the corrected income forecast:

  | Setup | New plans in 120 faction days | Whole day | Planning all four from scratch |
  |---|---:|---:|---:|
  | Knowledge off | 40, now 40 | 101 to 103 ms, now 106 to 110 | 310 to 311 ms, now 318 to 334 |
  | Knowledge on, no exploring | 51, now 40 | 148 ms, now 116 to 120 | 258 to 259 ms, now 350 to 364 |
  | Surveys too | 60, now 50 | 226 to 232 ms, now 194 to 198 | 269 to 275 ms, now 414 |
  | Surveys and investigations | 61, now 54 | 310 to 323 ms, now 276 to 280 | 489 to 506 ms, now 458 to 468 |

  These numbers come from `Planning.Forecast.FiveRegionReview`, with the planner limits of `BP_SimRunner`. They are higher than earlier ones in this document's history, which used smaller limits. Planning from scratch is measured in different situations before and after, because the factions act differently, so that column does not compare like with like.
- **Fixed: plans were dropped because the forecast froze one flag.** A need can value a surplus differently while income is stable, meaning that the stock has not fallen over the last days (`bTrackedIncomeStable`). Real mornings worked this out anew. Imagined ones kept the answer from the day of planning, so a plan in which people stop gathering expected the wrong value for its own food. Now both use one function, and the search no longer treats two futures as equal when their stock histories differ. Food was wrongly forecast on 4 to 18 of 30 mornings for each of three factions, depending on the setup, and now on none. No plan is dropped over food any more.
- **The better forecast did not make factions better off.** With knowledge off, over 21 versions of FiveRegionTest with different starting food, the average unmet need per day changed from 67.9 to 66.9 for Human1, from 47.1 to 48.5 for Goblin1, and from 49.3 to 54.7 for Orc1, which was worse in all 21. Orc1 settles into a three-day routine with seven warriors instead of eight. Two things hold it there. Within three days, the eighth warrior costs more food than it is worth to the planner. The planner also charges for undoing earlier unit changes, and it remembers those Orc1 made. In one run in which that memory was cleared on day 13, Orc1 reached eight warriors with the same three days of planning. An earlier version of this document said that Orc1 does much better when it plans seven days ahead. That came from single runs, and the next point corrects it.
- **Planning stays at 3 days. Longer plans were measured and are not a dependable gain.** FiveRegionTest ran for 30 days with 21 different amounts of starting food. The numbers are average unmet needs per day, for Human1, Orc1 and Goblin1 together:

  | Planning days | 3 | 4 | 5 | 6 | 7 |
  |---|---:|---:|---:|---:|---:|
  | Knowledge off, 1,024 plans compared (the setting) | 170 | 185 | 175 | 185 | 160 |
  | Knowledge off, 4,096 plans | 163 | 178 | 171 | 187 | 167 |
  | Knowledge on, 1,024 plans | 4.9 | 5.9 | 5.6 | 4.1 | 4.0 |
  | Slowest day, knowledge off, 1,024 plans | 376 ms | 597 ms | 653 ms | 766 ms | 1,645 ms |

  With knowledge off, the gain at 7 days disappears when the search compares more plans. It is also gone over 90 days, where 7 days was worse in 4 of 5 starts. With investigations it was worse in 5 of 7 starts. With knowledge on, 6 and 7 days help a little and reliably, but the needs are nearly met anyway. This is one map with one set of content, and each timing comes from one start on one machine. `LivingWorldSim.Measurement.PlanningLength` repeats the measurement. It does nothing unless started with `-LivingWorldMeasure=<name>`.
- **The forecast still leaves out three things.** None matters for the current content. It does not refill a daily capacity that is not derived from units, it does not apply rules set to End Of Day, and it does not apply a resource's own minimum and maximum to upkeep. With knowledge off, it also assumes that threats stay as they are.
- All 218 tests pass, and all 155 lines of the 30-day record match. Four tests are new for the visits that never ended, and one is the planning-length measurement, which skips itself. The suite ran as five groups, each in its own process, not as one run.

| Easy to change later | Hard to change later |
|---|---|
| Half-lives, efforts, relay trust, budgets, priors | One winning report per fact, with no history |
| Who may be told what | Blending towards a prior as trust fades |
| The order in which reports are offered | Order independence, which every new rule must keep |
| Adding a designer fact | The names of built-in facts, once content or saves use them |
| Adding a new observation method at the end of the list, or a field to a saved struct | Everybody observing before anybody acts |

## 11. Using it without C++: questions, reports, saves and the example

**Everything here is a Blueprint function on the subsystem, under Living World Sim, Knowledge or Save. None of it adds a rule.** It is the spec's stage 6. The spec numbers its stages differently: its stage 4 is step 5 here, and its stage 5 is step 6.

### Questions

**Each question is about one faction, and the answer contains only what that faction could know.** Answers are copies in a fixed order, and asking changes nothing.

| Function | Answers |
|---|---|
| `TryGetBelief` | What it believes about one fact: the report with source and date, and today's confidence |
| `GetBeliefs` | Every report about one subject, or the whole book if the subject has no ID |
| `GetMetricEvidence` | The measured and the announced version of an amount, side by side |
| `GetEvaluationEvidence` | What a rule concludes today, and each reading that counted |
| `GetKnowledgeCoverage` | How much of what a knowledge need counts is known, and how much could be |
| `GetKnownFrontier` | The sites it knows a way to, what is still unknown there, and the way |
| `GetInvestigationTargets` | Whom it could investigate, where it would look, what it holds already, effort spent and expected |
| `GetDiscoveryProgress` | Unfinished work on one fact |

A fact is asked for by subject kind (`Site` or `Faction`), subject ID and fact ID, such as `Faction`, `HighlandClan`, `Metric.Strength`.

**"Nothing known" is not zero.** Every answer except the list from `GetBeliefs` says which it is: `Found`, `NoEvidence`, `KnowledgeOff`, `UnknownFaction`, `UnknownDefinition` for a fact, need or rule that does not exist, or `NotTold`.

`NotTold` belongs to `GetDiscoveryProgress`. It never talks about finding units, not even to say that there is no progress. If it did, a different answer at one site would show that somebody hides there. For a faction or site the observer has not heard of, it says `NoEvidence`. The test `NothingHiddenShows` asks every question in two worlds that differ only in hidden units and real strengths, and the answers are the same until the units are found.

**A faction holds no reports about its own amounts.** It simply knows them, and the resource functions show them.

`GetKnownFrontier` and `GetInvestigationTargets` are empty for a faction that has nobody to send, even if it has heard of places and rivals. Use `GetBeliefs` for those.

### Reports from the game

`SubmitObservation` gives one faction a report about a fact that the scenario declares under `Knowledge.Facts`, such as a toll or a permit. The faction reads it the next morning and may tell others from the day after. It is checked like a starting report, and a refusal says why. As there, the site a designer fact is about is not checked, so a misspelt site ID is accepted.

A faction never retells reports about itself, so make a toll a fact about a site, not about the faction that asks for it. The example does this: the league starts with a report on the toll at Harbor, and the guild has it by day 3 at the latest.

Built-in facts are refused. A second source for owners or strengths could contradict the simulation. This function is the game speaking, so call it from trusted code only.

### Saving

**`SaveSimulation` copies the whole running simulation into one struct, and `RestoreSimulation` continues it exactly.** The project had no save system, and this is not a complete one. It is the part only this plugin can do.

1. Make a SaveGame class with a variable of type `LivingWorldSimulationSave`.
2. Between days, call `SaveSimulation` and store the object with the engine's own nodes, such as Save Game to Slot.
3. To load, call `ActivateScenario` with the `ScenarioAssetId` in the save, and wait until it has completed.
4. Set planner settings if the game uses its own. Then call `RestoreSimulation`.

| Saved | Not saved |
|---|---|
| Day, map, units, resources, needs and their histories, running actions with their jobs | The definitions themselves. The save names them by ID |
| Books, unfinished effort, finished work and submitted reports waiting for the morning | Planner and logging settings, which the game sets |
| Each faction's current plan and its memory of recent unit conversions | |

Plans and conversion memory belong to the planner, and the spec calls saving them separate work. They are included because exact continuation needs them: without the plans, 8 of 11 continued test runs made a different decision.

**A save that does not fit is refused, and the running game stays as it was.** That covers an empty save, another version, another scenario, and an ID the content no longer has, which the message names. Added definitions are fine, and the old game does not use them. Changed numbers in a definition are not noticed: the game goes on with the new ones.

**What a real save game still needs:** slots and menus, the state of the rest of the game, a way to convert saves when `CurrentSchemaVersion` rises, and compression if size matters. The example takes about 237 KB. A save from before the fix in section 5b still loads. Its visits to hidden units only start counting again.

### The example scenario

**`DA_Scenario_KnowledgeExample` shows two factions preparing for a rival that neither could name on the first day.** It uses only its own 38 assets. They are in a `KnowledgeExample` folder below each type's folder, because the Asset Manager looks for each type in one place.

```text
Harbor --1-- Crossing --2-- Hills --2-- Pass --2-- Fortress
                |2             |2
              Ruins          Marsh
```

| Faction | Site | Role |
|---|---|---|
| River Guild | Crossing | Curious, with one ranger. The ranger surveys or investigates, never both at once |
| Harbor League | Harbor | Nobody to send. Near enough to the guild to talk, and announces its own strength |
| Highland Clan | Fortress | Strength 120, too far away for anybody to notice |
| Hermits | Ruins | Hidden next door to the guild |

What happens:

| Day | Event |
|---:|---|
| 1 | The guild sees its surroundings and hears the league's announcement. It sends its ranger to check that |
| 3 | The league's strength is measured. Surveys begin |
| 5 | The hermits have been noticed, and the ranger looks into it. They are measured on day 7 |
| 8 | A survey finds the fortress and its owner. The ranger sets out to measure the clan |
| 10 | Strength 120. The believed threat jumps from 20 to 115, and the guild trains three guards |
| 11 | The guild has told the league, which believes 84 and trains three guards too |
| 12 to 30 | The report fades, and the guild refreshes it every four to six days. Each new report reaches the league a day later |

**Each part matters.** The test repeats the run with one part missing:

| Without | Result |
|---|---|
| Sharing | The guild trains, the league never does |
| Surveys | Nobody finds the clan, and nobody trains against it |
| Investigations | The clan is found on day 4, but nobody learns that it is strong, and nobody trains against it |
| Knowledge | Everybody knows everything. Both train from day 1, and so do the hermits, who then have no supplies on 23 of 30 days |

With knowledge on, the hermits train one guard on day 1 in every version. They start with one, and the floor of the threat rule asks for two.

**It also holds for longer plans.** With 4 to 7 days of planning, the ranger looks into the hermits first and surveys from day 5 instead of day 3. The clan is still found on day 8 and measured on day 10, and each part still changes a decision. `TheStoryHoldsForLongerPlans` checks this.

**To run it without the editor,** in PowerShell:

```powershell
& "U:\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "U:\UE5Projects\LivingWorldSim_5_9\LivingWorldSim.uproject" -ExecCmds="Automation RunTests LivingWorldSim.Knowledge.Example.EveryPartChangesADecision; Quit" -unattended -nullrhi -nosplash
```

It takes about half a minute and writes `Saved/LivingWorldSim/KnowledgeExample.txt`: a summary of the five versions, then one line per faction and day.

**In the editor,** `BP_SimRunner` has a `Scenario` and a `DaysToSim` variable. Choose `DA_Scenario_KnowledgeExample` and 30 on the runner in the level. This way was not tested, because no editor was opened for this work.

**To change it,** edit the values in `Scripts/CreateKnowledgeExample.py` and run the script as its first lines describe. It brings all 38 assets back to its values, so changes made to them in the editor are lost.

## 12. Differences from the design spec

**Most differences are additions. The first two are gaps.**

| Spec | Code |
|---|---|
| Set beliefs on day zero without a tick | First evaluated on day 1 |
| Remove other factions' units before planning | The planner receives all, then filters |
| Tags are learned by investigation | Also learned by sharing a site, after 2 days by default |
| A full tie is decided by names | A faction's own observation comes first, then names |
| No anonymous presence fact | `Site.Presence` added, and units are anonymous until met |
| Unfinished effort is inside the book | Kept outside it, so it cannot reveal anything |
| Guard override is part of `FMetricDisclosure` | A separate `InformationControls` list, which also covers hiding units |
| Nearby factions exchange reports | Both must also have noticed each other |
| A survey reports ways out and the owner | It also reports that units in the open are there, without saying whose. Trevor decided this |
| A survey can target an area, or be done from afar | One known site per survey, always by a known way. Only investigations can be done from afar |
| Investigations need an identified subject | They can also go to units nobody has recognised, and identify them. This is a reading of Trevor's rule about contact, not yet confirmed |
| Hidden units: not described for investigations | They take effort like any guarded fact, and leave no hint until found |
| An absent subject invalidates the ownership at once | The ordinary owner report replaces it, so a guarded owner can take several visits |
| Clear a sighting that proved wrong | A dated report says so, or a neighbour's old story would bring it back |
| Expected effort follows any classified report | Not if the faction's own guard could explain the classification |
| Jobs are ranked by need value plus one day's exposure | By need value alone. The planner's score then includes exposure |
| A change in which surveys or investigations are possible counts as drift | Not when people are only busy. Approved by Trevor |
| Only the last site reached is corrected when a way fails | Also every site passed, when the way was longer than believed. Otherwise the same mistake could repeat every day |
| An own look only displaces older reports of facts that never age | It counts as fully trusted there, so arrival order cannot matter |
| Control comes from the fact or its subject | What only hidden units could have seen is also as guarded as those units |
| `Binding`, `Resource`, `Qualifier`, `Symbol`, `ControllerId` | Not present |
| `GetDiscoveryProgress` gives spent and estimated effort | For ways out, owners, tags and amounts only. For units it always answers `NotTold` |
| One missing status | Five reasons, so that a misspelt name is not taken for ignorance |
| Saving plans and conversion memory is separate work | Included, because runs differ without them |
| The example is one content set | It is, but its assets are spread over one folder per type, as the Asset Manager requires |
| The thirty-day review has about forty fields per line, and reports candidate counts | The example report has the fields that explain a decision. The planner does not count candidates |
| Bound of three reports per site and observer | Four, because of `Site.Presence` |
| Status line: "no implementation" | Out of date |
