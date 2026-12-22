# Living World Sim | How the knowledge system is built

**Describes:** the code in the working tree on 21 December 2026, steps 1 to 5. Steps 1 to 3 are committed as `402bd2f` and `5f11d4b`, step 4 as `fd9dae4`. Step 5, exploration, is committed together with this version of the document. Step 6 is not built.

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
| Planning surveys | **Structure.** `FKnowledgeExploration::BuildView` receives one faction's own record, its presences and its own unfinished work. It has no world to read. The planner gets the resulting list of believed sites and can only add "work done" to it, never sites, ways or owners. |
| Planner and other factions' units | **Convention.** `FPlanningData::UnitGroups` holds every faction's units. `FPlanningModel::CreateState` keeps only the faction's own. No test targets this. |
| Sharing | **Convention.** `FKnowledgeSharing::Exchange` receives whole faction records, including real amounts. Only `MakeStatements` reads those, for the speaker's own announcements. |
| The subsystem | **Convention.** `EvaluateBeliefsForFaction` could reach the entire world. It passes on only the book. |
| The book log | **Structure.** `FKnowledgeBookLog::Describe` receives one book, the settings, the evaluation rules and a day. It has no world to print. |

## 2. The pieces

**Five services do the work, and the subsystem only connects them.** A service here is a plain C++ class with no stored state. One more, `FKnowledgeBookLog`, does no simulation work: it only describes a book as text.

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
    KE -->|"known and reachable sites"| N
    KE -->|sites worth surveying| P
    KM -->|"belief amounts today"| N[Needs, goals, actions]
    KM -->|amounts for coming days| P[FPlanningModel and FHorizonPlanner]
    N --> P
    P --> X[Action execution]
    X --> W
    X -->|finished surveys, for tomorrow| KO
```

| Piece | Files | Owns | Must not know |
|---|---|---|---|
| Data types | `Types/KnowledgeTypes.h` | The shape of reports, books and settings | Any rules |
| `FKnowledgeModel` | `Simulation/KnowledgeModel` | Trust, merging, evaluation, forecast, setup checks | The world, except during setup |
| `FKnowledgeObservation` | `Simulation/KnowledgeObservation` | Sight, meetings, discovery effort, the order of the daily pass | What anybody will do with it |
| `FKnowledgeSharing` | `Simulation/KnowledgeSharing` | What is passed on, to whom, and the permission check | The map, and how a meeting came about |
| `FKnowledgeBookLog` | `Simulation/KnowledgeBookLog` | The wording of the readable book log | The world, and where the lines are printed |
| `FKnowledgeExploration` | `Simulation/KnowledgeExploration` | Which sites a faction believes it can reach, how much of that it knows, which one to survey next, setup checks for surveys | The world, and what a survey will find |
| Subsystem glue | `Simulation/KnowledgeFacade.cpp` | Calling the services, writing results, logging | Knowledge rules |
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

*Half-life* is the number of days until a report counts half as much. A *sighting* is an ordinary report whose value is a site. It is stored only when units are both in view and met. Units that are seen but not met produce only the anonymous `Site.Presence`.

**Where things live:**

- **The book** (`FKnowledgeBook`) is on each faction, in `FFactionInstanceState::Knowledge`. `Claims` holds independent evidence. `Announcements` holds what factions say about themselves. Each keeps one winning report per fact, with no history. They are separate so that a statement cannot overwrite a measurement.
- **Unfinished discoveries** are in `FLivingWorldSimulationState::Knowledge.EffortByObserver`, outside the book. An entry such as "3 of 4 days spent on hidden units at Woods" would itself reveal the hidden units.
- **Finished surveys that have not reported yet** are in `State.Knowledge.PendingObservations`. An entry says who looks at which site, by which way and with what method. It never says what is there. The next morning's observation reads it and clears it.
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
    O->>O: FObserver::Resolve (finished surveys) and Observe, per faction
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
2. **Report surveys.** For each survey that ended yesterday, `FObserver::Resolve` follows its planned way on the snapshot and reports what a look around shows. Section 5a describes this.
3. **Observe.** A faction is *present* where it owns a site or has units. It sees that site, plus sites further along the exits if its units have sight. Guarded facts need several days of effort, supplied at 1 per day.
4. **Share.** Two factions talk only if each noticed the other. The speaker must also be able to reach the listener within `ContactCost`. They speak from yesterday's books, so news travels one meeting per day. What a survey found this morning is therefore told to others tomorrow at the earliest. Announcements are the exception: they are made fresh from the speaker's real amounts.
5. **Merge.** `MergeReports` picks one winner per fact.
6. **Evaluate.** `EvaluateRule` turns the book into an amount, which overwrites the output resource for the day. `UpdateExplorationNeeds` then writes how many sites the faction knows and how many it could, for its knowledge needs.
7. **Forecast and plan.** `BuildForecast` repeats the evaluation for each coming day, assuming no news. `FPlanningModel::AdvanceForecastOneTick` applies those amounts as the planner imagines each day, and counts the surveys the plan would have finished.
8. **Execute.** Actions change the real world. Others can notice from tomorrow morning. A survey that ends today is only noted down for tomorrow.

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

**5. Choosing the site.** When the planner considers a survey, `ChooseJob` picks the site where one more survey adds the most credit. Ties go to the lower travel cost, then to the site name. Sites that a running or already planned survey covers are left out. If nothing would improve, the survey is not a candidate at all, and does not take the place of something useful.

**6. Imagining the result.** In an imagined future, a finished survey adds its effort to the credit of that one site. The planner does not imagine what will be found: no new sites, owners or threats. Two futures that differ only in which site is surveyed are different futures to the search.

**7. Keeping the plan.** The chosen site and way stay with the action through the plan, the commitment and execution. On a later day the plan is dropped if the site has nothing left to learn, if its way is no longer believed in or is too long, or if somebody is already there. Execution never picks another site. Without a valid site, nothing is paid.

**8. The report.** When the survey ends, only a note is left. The next morning `FObserver::Resolve` checks the way on the real map:

| What it meets | What the faction learns |
|---|---|
| It arrives | The site's ways out, its owner, and that units are there, if any are in the open. Not whose they are |
| A way on the route does not exist | The true ways out of the last site it got to. Nothing about the target |
| The real way costs more than `MaxRouteCost` | The true ways out of every site it passed. Nothing about the target |
| Nobody of the faction is left where it set out | Nothing |

**Hidden units are left out in silence.** If units guard their presence, a survey reports exactly what it would report from an empty site, however much effort it has. Nothing marks that something was missed, in the book or in the unfinished work. A survey is not the way to find them.

**One example, traced.** This is the first case in the test `ScoresFollowWhatIsLeftToLearnAndCuriosity`. Scouts at A see A and B. From B, ways lead on to C and D. The need has scale 20, wants everything known, and costs 0.25 × scale × shortfall² per day. The plan covers one day.

- **Morning, day 1.** Frontier: A, B, C, D. Known: A and B. The need is 20 × (1 − 2/4) = 10.
- **Site.** C and D cost the same and would each add 1. C comes first by name.
- **Score of waiting.** The need stays at 10 for a day: −0.25 × 20 × 0.5² = −1.25.
- **Score of the survey.** The need falls to 5. That is +5 at the end, +0.25 × 5 for the average, and −0.25 × 20 × 0.25² for the remaining shortfall: 5.9375.
- **Choice.** The survey is worth 5.9375 + 1.25 = 7.1875 more, and the test confirms this number. With curiosity 1 it is worth twice as much, 14.375.
- **Evening, day 1.** The scouts are back. Nothing about C is in the book yet.
- **Morning, day 2.** The report arrives, dated day 2. Three of four sites are known, so the need is 5, as forecast. D is next.

**Against other needs.** With gathering food worth 10, the faction above gathers, and a fully curious one surveys. In `UrgentNeedsComeFirst` a hungry faction gathers for two days and starts exploring on day 3. In `ACalmFactionMapsEverythingAndStops` a faction maps a chain of ten sites, one a day, and then stays at home.

## 6. When reports conflict

**The most trusted report wins and the others are discarded. Reports are never averaged.** The comparison is in `IsPreferred`, used by `SelectWinner`, in this order:

1. Higher confidence today. Reports of the same fact age at the same rate, so the winner does not depend on which day you ask.
2. The newer observation.
3. Fewer retellings.
4. The faction's own first-hand observation, over a report it was given.
5. Fixed tie-breaks on names, method and value, so processing order never matters.

An 80 trusted at 0.5 therefore beats a newer 150 trusted at 0.4. A fresh direct reading beats both.

**There is one exception, for facts that never age.** What a faction saw itself counts as fully trusted there, whatever the method's reliability. Because the newer of two equals wins, its latest look replaces anything older. Otherwise an old map could never be corrected. The lower reliability still counts when the report is passed on to others.

**Measurements and announcements meet only at evaluation.** `FindBestReading` uses the more trusted one, and the measurement on a tie. A faction is never counted twice.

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
| `FScenarioModel::BuildFactions` | Factions get no knowledge needs and no survey actions |
| `MakeHorizonPlannerInput` | Survey actions are removed, so their duration cannot stretch the days a plan is judged over |
| `ObserveWorldForAllFactions`, `LogKnowledgeBook` | The daily book log prints nothing. Asked directly, it says in one line that knowledge is off |

The day counter, the empty data fields and the planner's forecast-day counter still exist when it is off.

**The 30-day record** (`LivingWorldSim.Record.FiveRegionThirtyDays`) writes 155 lines: one world line and four faction lines for each of days 0 to 30. The latest record is identical to the one made at `7108665`, before knowledge existed.

- **It proves** that FiveRegionTest, with the switch off and the test's planner settings, gives the same recorded amounts, needs, actions, plan scores, ownership and units, to six decimals.
- **It does not prove** anything about knowledge being on, other scenarios, the older greedy planner, activation through Content Sets, or speed. It compares only when given `-LivingWorldCompareRecord=<file>`. Otherwise it passes after writing. The baseline file is only in `Saved` on this machine.

## 8. What a content author sets

**No existing scenario has knowledge on. Switching it on without any reports makes factions blind, not cautious.** Every rule then returns its floor, unless `bUsePriorWhenEmpty` is set.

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

**Exploration.** Five assets are needed, and none exists in the content yet: a need, two resources for it, an action, and a goal that connects need and action.

*On the need* (`UNeedDefinition`):

| Field | Default | Effect |
|---|---|---|
| `KnowledgeTerms` | empty | One entry with `Mode` Surveyed makes it a knowledge need. `Weight` (1) only matters once there are several modes |
| `CuriosityWeight` | 0 | 0 means every faction cares the same. 1 means the most curious care twice as much |
| `TrackedResource`, `BaselineResource` | none | Two resources used for nothing else. They receive "known" and "reachable" |
| `DesiredCoverageRatio` | 3 | **Must be changed.** At most 1. 0.5 means content with half |
| `NeedScoreScale` | 100 | How much exploring matters against other needs. The tests use 20 |

*On the action* (`UActionDefinition`), under `KnowledgeEffect`:

| Field | Default | Effect |
|---|---|---|
| `Mode` | None | Survey makes it a survey |
| `Reliability` | 1 | Trust in the result. For the faction's own map see section 6 |
| `MaxRouteCost` | 0 | Farthest site by travel cost. 0 means any distance |
| `DiscoveryEffort` | 1 | Effort per survey for each fact. More helps against guarded facts, not against hidden units |

What a survey costs, whom it needs and how long it takes are the action's normal settings. `DurationDays` must be at least 1. Leave `TargetMode` at None, because the planner chooses the site. Set `MinimumPlanScore` to 0: its default of 1 would stop a faction before the last few sites, which are worth little each.

A scenario with knowledge on is refused if any of this is inconsistent, for example if something else uses one of the two resources, or if no survey serves the need.

**Smallest setup that shows something.** Duplicate a scenario and turn on `bEnableKnowledge`. Give one faction a starting report: subject kind `Faction`, another faction's ID as subject, fact `Metric.MilitaryStrength`, value 120. If the threat rule has `bOnlyKnownEntities` on, add a `Faction.Exists` report set to true. Run one day with evaluation logging. That faction shows one reading. The others show a fallback, unless somebody told them something.

## 9. When something seems wrong

**Turn on the book log first. It shows every report a faction holds and names the reports behind each belief.** Call `SetKnowledgeBookLogging(true)`, or call `LogKnowledgeBook` once. Evaluation details add how a belief became a need. That is `bLogEvaluationDetails`, set through `SetSimulationLoggingSettings`. Both are off by default.

| Log line begins | Switch | Tells you |
|---|---|---|
| `Knowledge Book \| Day` | Book log | Per faction: every report, then every belief and what decided it |
| `Observation \| Day` | Evaluation details | Per faction: counts of known facts, reports learned today, announcements held |
| `Survey \| Day` | Evaluation details | A finished survey: the site, the way, and whether it arrived. This is for you. The faction sees only its reports |
| `Exploration \| Day` | Evaluation details | Known and reachable sites, open sites, curiosity, and whether the means are missing |
| `Belief Evaluation \| Day` | Evaluation details | Old and new amount, readings used, whether the fallback or floor applied |
| `Need Eval` | Evaluation details | How the belief became a need |
| `Pre-Planning Threat Diagnostic` | Planning summary | Threat, strength and top action |
| `<Faction> replans:` | Planning summary | Why a plan was dropped. A survey is named with its site, and with the reason it no longer makes sense |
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
| Does a plan know what it should not? | `Exploration.PlansDoNotUseUnseenTruth` |
| When does a faction explore, and when does it stop? | `Exploration.ACalmFactionMapsEverythingAndStops`, `Exploration.UrgentNeedsComeFirst`, `Exploration.ScoresFollowWhatIsLeftToLearnAndCuriosity` |
| Where does it go? | `Exploration.SurveysGoWhereTheyTeachMost` |
| Does a busy crew cause a new plan? | `Exploration.ABusyCrewIsNoReasonToReplan` |
| How does news travel? | `Sharing.ReportsTravelOneMeetingADay`, `Sharing.ReportsFollowTheRoads` |
| Who may be told? | `Sharing.GuardedReportsNeedPermissionAtEveryStep` |
| Does order matter? | `Sharing.ThirtyDaysInAnyOrder`, `Observation.FiveRegionThirtyDaysInAnyOrder`, `Exploration.FiveRegionThirtyDaysInAnyOrder`, `Exploration.LessTrustedSurveysDoNotDependOnArrival` |
| Is the book log right, and harmless? | `BookLog.EveryReportIsOneReadableLine`, `BookLog.BeliefsNameTheReportsBehindThem`, `BookLog.LoggingChangesNothing` |
| Why was my setup refused? | The four `InvalidSetup…` tests list the refused cases |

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

In C++, expand `SimulationState.Factions[n].Knowledge` in the debugger, or call `GetSimulationState()`. In tests, `FWorld::ReadBook` prints a whole book. There is no Blueprint query that returns reports, and no debug panel.

## 10. Limits and rough edges

**The largest limit is that factions observe more than they use.** Metrics, `Faction.Exists` and `Faction.Tags` affect decisions, and since step 5 so do maps and owners, for exploring only. Presences and sightings are still only recorded. Nothing yet measures another faction's strength, so amounts come only from starting reports, announcements, and retellings of those.

**Behaviour to expect:**

- Units do not travel, so meetings change only when units are created or lost, or when ownership or connections change.
- At the default relay trust, a second-hand map report never replaces a first-hand one, even a newer one, because it is less trusted and maps do not age. If a road closes out of sight, a faction that once saw it open must look again itself.
- Forecasts assume no news. If a neighbour announces every day, plans still expect that belief to fade, so they underestimate it.
- News alone does not cause a new plan. A faction plans again when total need drifts more than 25% from its forecast, when the plan runs out, or when an action becomes impossible or a planned survey pointless.
- A survey that discovers new places usually does cause a new plan, because there is suddenly more to learn than forecast. That is a real change, unlike a busy crew.
- A site counts as surveyed for good. Nobody goes back because a report is old. A wrong map of a place that seems fully known is corrected only when a survey passing through fails there, when the faction sees the place again, or when a better trusted report arrives.
- A survey sends nobody across the map. The units stay where they are and are busy for the action's duration. Distance limits which sites can be surveyed and decides ties, but a far site takes no longer than a near one.
- A faction can look for unowned land, but nothing yet makes it want to settle there.
- Effort spent on hidden units never expires. If they leave and return much later, the old effort still counts.
- There is no save and load.

**Fixed: a wrong starting report could beat a faction's own first look.** On day zero, a starting report with `AgeDays` 0 and `Reliability` 1 ties with what the faction sees itself. The names used to decide, so the report won when it had no `SourceId`, or one that sorts before the faction's own ID. The wrong version was then told to others on day 1. Now the faction's own observation wins such a tie. A place it cannot see stays as reported. A faction or site that the losing report named is still known to exist.

**Fragile places in the code:**

- Two pairs of rules must stay in agreement. `SelectWinner` and `WouldReplace` both decide who wins, and `FirstHandObservationsWinTies` compares them over many pairs. `LimitExternalKeys` and `FExternalFloor` both decide what is forgotten.
- **Fixed in step 5:** for facts that never age, the winner could depend on arrival order, once a faction's own look was less than fully trusted. Surveys can be, so this mattered now. The cause was a separate rule that threw out everything older than the own look, even when the better report it had beaten was already gone. That rule is replaced by the one in section 6. `LessTrustedSurveysDoNotDependOnArrival` tries every order of four such reports.
- `KnowledgeModel.cpp` is about 1,580 lines and mixes four jobs: fact policies, merging, evaluation and setup validation.
- Facts are identified by text names, and policies are looked up by comparing text, often. With 50 factions all in contact, the last test runs averaged 19 to 23 ms per day for the knowledge pass, in an editor build.
- Any further action makes planning slower, because the search has more to compare. On FiveRegionTest, planning all four factions from scratch took 71 ms without exploration, 153 ms with an ordinary need and action added, and 154 ms with exploration instead. So exploring itself costs about 1 ms of that. An average whole day took 52, 71 and 96 ms: explorers make new plans more often. All in an editor build, on one machine.
- All 178 tests pass, including the 13 exploration tests from step 5, and all 155 lines of the 30-day record match. The suite ran as three groups at the same time, each in its own process, not as one run.

| Easy to change later | Hard to change later |
|---|---|
| Half-lives, efforts, relay trust, budgets, priors | One winning report per fact, with no history |
| Who may be told what | Blending towards a prior as trust fades |
| The order in which reports are offered | Order independence, which every new rule must keep |
| Adding a designer fact | The names of built-in facts, once content or saves use them |
| Adding a new observation method at the end of the list | Everybody observing before anybody acts |

## 11. Where step 6 plugs in (planned, not built)

**It adds a way to learn. It should not need a new way to believe.** The spec numbers its stages differently: sharing is its stage 3. I therefore read step 5 as its stage 4, discovery, and step 6 as its stage 5, investigation. Its stage 6, product checks, would still follow.

| Planned | Where it would attach |
|---|---|
| **Step 6:** an action that investigates | A new `EKnowledgeMode` beside Survey, and a subject on `FKnowledgeJob`. Planning, commitment, execution and the morning report already carry a job |
| **Step 6:** wanting to know about somebody | A new `ECoverageMode` beside Surveyed |
| **Step 6:** measuring strength | `EObservationMethod::Investigation` and `AddDiscoveryEffort`, which already accepts more than 1 effort |
| **Step 6:** finding whom to investigate | `Site.Owner` and `Faction.Sighting` |
| **Step 6:** reacting to surprises | A check per need, beside today's total drift check |

Blueprint queries, saving and an example content set belong to the spec's stage 6.

## 12. Differences from the design spec

**Most differences are additions or work not reached yet. The first two are gaps.**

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
| A survey can target an area, or be done from afar | One known site per survey, always by a known way |
| Effects and need terms name a fact | They name only a mode. Surveyed always means ways out and owner |
| A change in which surveys are possible counts as drift | Not when people are only busy. Approved by Trevor |
| Only the last site reached is corrected when a way fails | Also every site passed, when the way was longer than believed. Otherwise the same mistake could repeat every day |
| An own look only displaces older reports of facts that never age | It counts as fully trusted there, so arrival order cannot matter |
| Control comes from the fact or its subject | What only hidden units could have seen is also as guarded as those units |
| `Binding`, `Resource`, `Qualifier`, `Symbol`, `ControllerId` and an External method | Not present |
| Status line: "no implementation" | Out of date |
