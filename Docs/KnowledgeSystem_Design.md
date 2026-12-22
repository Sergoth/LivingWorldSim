# Living World Sim | Faction knowledge

**Status:** designed · **Updated:** 2026-12-21 · **Baseline:** UE 5.9, `7108665`

**Owner:** Trevor · **Scope:** design for review, no implementation

[Design handoff](Handoff_KnowledgeSystem_Design.md) · [Project doctrine](AI_CONTEXT/00_ProjectDoctrine.md) · [Pillars 6 and 8](AI_CONTEXT/02_CurrentArchitecture.md) · [Scenario activation](AI_CONTEXT/Architecture/Phase6_ManualRegistrationRemoved.md)

## 1. The decision a faction gets to make

> We know a route to the station. We can afford one expedition. Do we chart the station, investigate the organization we already met, or keep that crew working at home?

Each faction keeps its own record of claims. A route tells it how to reach a site. A survey reveals the site's exits and who controls it. A separate investigation can tell it how strong that owner is. A neighbor can pass on any of those reports that the designer allows. Two factions can consequently make different, rational choices in the same world.

**Trevor's decisions, 21 December**

| ID | Decision | Consequence |
|---|---|---|
| K1 | A distant survey identifies the owner only as far as faction intelligence goes. | No owner metrics or tags ride along. An investigation costs another action. A faction may also receive the result of someone else's investigation. |
| K2 | Nearby factions automatically exchange shareable reports, one contact hop per day. | A report can travel beyond the original observer. Passing it on preserves its age and weakens its reliability. |
| K3 | Continue into the reachable frontier. Give old intelligence its own optional refresh need. | Default discovery targets full coverage of currently evidenced opportunities. A stale estimate never turns a mapped site back into unexplored territory. |
| K4 | Investigation requires scouting access to an associated area. | A party can take a known route or use a capable alternative such as scrying or a drone. An identity alone never supplies access. |
| K5 | Factions expect danger in a hostile world. | A known weak opponent leaves room for unseen dangers. Use an authored threat floor even after identifying a rival. |
| K6 | Each faction may keep strength private or announce it. Later, it can exaggerate or conceal capability. | A statement about oneself has its own source and credibility. It can conflict with independent intelligence. V1 announcements are truthful. |
| K7 | Information control influences discovery difficulty and permission to spread a claim. | A successful investigation grants knowledge. The recipient still needs permission to disclose it through ordinary channels. |

**Recommendation.** Ship one discovery need with two independently configurable contributions, surveyed sites and first independent readings about accessible factions. Finding an accessible owner creates work even when refresh is disabled. A second need can reward keeping those readings current. Ordinary goals, budgets, unit assignments, utility and deficit exposure determine when either is worth the expense. Future curiosity changes how much the leader cares about discovery.

**Boundary.** Only observation, action resolution and contact detection read external truth. The decision code receives self-state, definitions and the faction's own evidence. It can predict the work a survey completes, never who or what it will find. With knowledge disabled, keep the current path intact.

**Leave out of v1.** Physical expeditions, general action targeting, noisy sensors, generated lies, corroboration bonuses, trade, general rights enforcement, intentional leaks, diplomacy, relationship inference, event histories, individual memories and leader implementation. Preserve a place for their data. A remembered or authored claim can already be wrong. No random rolls are needed.

**Reading guide.** Sections 2–7 specify behavior, 8–10 give examples, tests and delivery stages, and 11 answers all 19 handoff questions. [ASSUMPTION] All new tuning values and policy choices below are proposed defaults unless identified as Trevor's decisions. Existing code values and example fixtures are labeled separately.

## 2. What the designer builds

### Smallest useful setup

1. Enable knowledge on a scenario. Use an existing evaluation rule and give one start a report about another faction's metric. Leave a second start uninformed. For strict identity filtering give the first start an existence report too. No new need or action is necessary to see different evaluations.
2. For a living example, register the sample knowledge content with that scenario. Add one survey, one investigation of the evaluation metric, a discovery need, its resource pair and its goal. Give at least one faction the means to perform both actions. Include at least one contact pair for sharing. In the hostile-world sample configure the threat evaluation as in §4 and give one start a broadcast policy for the metric. Leave the others private.
3. Add a freshness need and resource pair if repeated investigation is valuable. Link it to investigation. Leave it out for a game about first encounters.

Do this in a separate example scenario or transient fixture. Leave existing worlds and their activation roots alone. A buyer can add another metric by referencing a different resource in a definition, an investigation and a coverage term. A game can also introduce an entirely new named fact, such as a transit permit, through authored claims or a Blueprint observation without a C++ change.

### Authoring contract

Use reflected, Blueprint-readable structs. Names below are proposed. `Name` means `FName`, `Tags` means `FGameplayTagContainer`, `Ref<T>` is a typed definition reference, `[]` is an array. Defaults throughout are None/null, empty collections, false, numeric zero and an unset optional unless specified. Required fields must be set to activate the feature. Use stable semantic IDs in saved state.

| Existing type | New fields and purpose |
|---|---|
| `UScenarioDefinition` | `bEnableKnowledge:bool`, `Knowledge:FKnowledgeSettings`. Inline the settings so the first slice needs no new Primary Asset type. |
| `FScenarioFactionStart` | `EntityTags:Tags` for authored classification, `StartingReports:FKnowledgeSeed[]` private to this observer, `Disclosure:FMetricDisclosure[]` for the faction’s own announcements. The existing starting site is known even for a nonclaimant. |
| `UActionDefinition` | `KnowledgeEffect:FKnowledgeEffect`. Default mode None. Keep ordinary costs, assignments and duration. |
| `UNeedDefinition` | `KnowledgeTerms:FCoverageTerm[]`, `CuriosityWeight:float=0`. Empty terms preserve ordinary scoring. Reuse tracked and baseline resources. |
| `UEvaluationRuleDefinition` | `UnknownMetricPrior:float=0` in metric units before floor/scalar, `bUsePriorWhenEmpty:bool=false`. Existing opt-in identity flag defaults false. Existing tag fields retain their types. |

No new standalone asset class is required. Use existing Content Sets for resources, stats, units, goals, actions, needs and evaluation rules. No changes to resource or unit schemas. The scenario settings contain the following rows.

| Struct | Fields and semantics |
|---|---|
| `FKnowledgeSettings` | `Facts:FFactDefinition[]`, `SightStat:Ref<UStatDefinition>` optional, `ContactCost:float=1`, `RelayReliability:float=0.8`, `ReportsPerContact:int32=8`, `MaxExternalKeysPerObserver:int32=1024` (§9). Zero cost allows co-location only. Zero budget or reliability turns off reports. |
| `FFactDefinition` | `FactId:Name` required, `SubjectKind:Name` required, `ValueKind:EFactValue=Number`, `Binding:EFactBinding=External`, `Resource:Ref<UResourceDefinition>` for metric bindings, `HalfLifeDays:float=0` for stable, `InformationControl:EInformationControl=Restricted`, `BroadcastReliability:float=0.75` for self-reported metrics. Inline rows may override the built-in policies below by exact ID. |
| `FKnowledgeSeed` | `Key:FFactKey`, `Value:FFactValue`, `AgeDays:int32=0`, `Reliability:float=1`, `SourceId:Name` defaults to the receiving faction. Supplies a claim, never a request to look up its value. |
| `FKnowledgeEffect` | `Mode:EKnowledgeMode=None` or Survey or Investigate, `FactId:Name` required only for Investigate, `Reliability:float=1`. `Access:EScoutAccess=Route` or Remote and `MaxRouteCost:float=0` (unlimited for Route). `DiscoveryEffort:int32=1` (positive units per completion). ActionId identifies the method. One selected site or one selected faction metric per completion. |
| `FMetricDisclosure` | `FactId:Name` required, `Mode:EDisclosure=Private` or Broadcast, `ControlOverride:optional<EInformationControl>`, `AuthorizedRecipients:Name[]` for permission to relay the independent reading. Empty grants nobody special access. Default private issuance, inherit the fact’s control. |
| `FCoverageTerm` | `Mode:ECoverageMode=Surveyed` or FirstReading or Freshness, `FactId:Name` required for the latter two, `Weight:float=1` per opportunity. A need can combine terms or contain just one. |

**Fact vocabulary.** Supply intrinsic rows when enabled. Names denote bindings, never content IDs. Every actively evaluated or investigated resource gets one FactionMetric row automatically. Its ID is `Metric.<ResourceId>` using the entire resource ID. Allow explicit rows for additional resources. Rows may change half-life and information control, never the built-in shape. A zero half-life means no aging.

| Fact ID | Subject / value / binding | Half-life in days | Default InformationControl |
|---|---|---:|---|
| Site.Exists | Site / Bool / Identity | 0 | Public |
| Site.Exits | Site / Routes / Survey | 0 | Public |
| Site.Owner | Site / Entity / Owner | 10 | Public |
| Faction.Exists | Faction / Bool / Identity | 0 | Public |
| Faction.Tags | Faction / Tags / Classification | 0 | Restricted |
| Faction.Sighting | Faction / Entity (site) / Sighting | 2 | Restricted |
| Metric.* | Faction / Number / FactionMetric | 4 | Restricted |
| Designer ID | Designer subject / chosen type / External | 0 | Restricted |

Identity and survey records stay stable in v1. Owner confidence is available to queries. A remembered owner never confers rights. An owner value of None explicitly means unclaimed. An empty route list means a surveyed dead end. A missing record means no evidence. The empty tag set is a known classification. A numeric zero is a reading.

### Runtime contract

| Type | Fields and meaning |
|---|---|
| `FSubjectRef` | `Kind:Name`, `Id:Name`. Kinds include Site and Faction. No pointer to a live object. |
| `FFactKey` | `Subject:FSubjectRef`, `FactId:Name`, `Qualifier:FSubjectRef` optional. A qualifier can identify a second actor or object in a later relationship claim. Built-ins use none. |
| `FKnownRoute` | `ToSiteId:Name`, `Cost:float` positive. The source is the subject. |
| `FFactValue` | `Kind:EFactValue=Number`, one active payload among `Number:float`, `Bool:bool`, `Entity:FSubjectRef`, `Tags:Tags`, `Routes:FKnownRoute[]`, `Symbol:Name`. Store heavy payloads out of line if needed. Compare only the active payload. |
| `FKnowledgeReport` | `Key:FFactKey`, `Value:FFactValue`, `OriginId:Name`, `ObservedDay:int32`, `SourceReliability:float=1`, `PathReliability:float=1`, `Hops:int32`, `ViaId:Name`, `ReceivedDay:int32`, `Method:EObservationMethod=Seed` or Local, Survey, Investigation, Broadcast, External. `InformationControl:EInformationControl=Restricted`, `ControllerId:Name` optional. Preserve method, controller and class on relay. |
| `FKnowledgeBook` | `Claims:map<FFactKey,FKnowledgeReport>` for independent evidence and `Announcements:map<FFactKey,FKnowledgeReport>` for self-issued metrics. `Effort:map<FFactKey,int32>` for incomplete work. One winner per key per collection. Queries never allocate missing entries. |
| `FKnowledgeJob` | `Key:FFactKey` for Site.Exits or a metric, `AreaId:Name` required, `Access:EScoutAccess=Route`, `Path:Name[]` including origin and destination for Route, empty for Remote. ActionId identifies the booked method. |
| `FPendingObservation` | `ObserverId:Name`, `DueDay:int32`, `ActionId:Name`, `Job:optional<FKnowledgeJob>`, `ExternalReport:optional<FKnowledgeReport>`. Exactly one job or external report. |
| `FFactionInstanceState` | `EntityTags:Tags`, `Knowledge:FKnowledgeBook`, `Disclosure:map<Name,FMetricDisclosure>` initialized from the start. Other factions cannot read this classification directly. |
| `FLivingWorldSimulationState` | Move `SimulatedDayCount:int32=0` here. Add `PendingObservations:FPendingObservation[]`. Books are inside its faction states. |
| `FPlannedFactionAction`, `FActiveFactionAction` | `KnowledgeJob:optional<FKnowledgeJob>` travels with a scheduled action and is persisted while active. |
| `FHorizonPlanCommitmentDay` | `KnowledgeJobs:optional<FKnowledgeJob>[]` parallel to ActionIds. Use existing ExpectedNeeds for the check in §7. |
| `FKnowledgeView` | Immutable per search. `Day:int32`, `Book:const book view`, `Origins:Name[]`, `Opportunities:FFactKey[]`, `Paths:map<Name,Name[]>` logically, stored as a predecessor tree, `EnabledTerms:array<(NeedId,Mode,FactId)>` for the frozen capability mask, `EligibleMethods:map<FFactKey,Name[]>` for usable action IDs, `ExpectedEffort:map<FFactKey,int32>`, `Curiosity:float`. Only own evidence and self-state. |
| `FFactionPlanningState` | `KnowledgeView:optional<shared immutable view>`, `ForecastDay:int32`, `ExpectedReadings:map<FFactKey,FExpectedReading>`. `ProjectedEffort:map<FFactKey,int32>` stores branch changes to incomplete work. In-flight reservations come from active jobs. |
| `FExpectedReading` | `CompletionDay:int32`, `Reliability:float`. Forecast-only evidence of work. No truth value or new entity. |
| `FEvaluationEvidence` | Transient per observer/rule. `ReadingCount:int32`, `EligibleCount:int32`, `bUsedFallback:bool`, `bFloorRaisedResult:bool`, `Raw:float`, `Output:float`. Rebuild from the book. Expose alongside numeric output for diagnostics. |

**Validation.** Extend the existing registry and scenario validation transaction. Reject ambiguous IDs, bindings, writer conflicts, mismatched types, nonfinite numbers, negative ages/cost limits/half-lives/budgets, relay outside [0,1], source reliability outside (0,1], invalid references, unregistered resources and duplicate terms within a need. Validate seed subjects against scenario identities for built-ins. Never validate a claimed value against the actual amount. For external facts the provider owns subject IDs.

Require positive term weights, desired coverage in (0,1], nonnegative curiosity weight and two different dedicated output resources per knowledge need. Neither amount can be authored as starting stock, independently written, refreshed, decayed, reserved, spent or produced. Reserve evaluation outputs against competing writers too. Exclude knowledge and evaluation outputs from observed metrics to avoid feedback. Reject unsupported nonempty relationship filters when enabled. Require a primary goal path with positive weights from each term to at least one matching effect, and a positive duration with TargetMode None for these effects. A scenario may enable passive reports and evaluation alone. Warn about unobservable custom facts and impossible rosters. Keep legacy activation unchanged. Package the new needs, goals and dispatch actions in an opt-in Content Set. With the feature off, skip needs with KnowledgeTerms and actions with a KnowledgeEffect during scenario construction so accidentally included dispatches cannot consume workers.


For built-in claims validate the referenced IDs, route costs and shape, including true-only existence claims, stable identity and survey half-lives, and unique destinations. Do not verify that an asserted route or owner is true. Canonicalize term, resource, report and subject iteration by semantic IDs before accumulating amounts. Keep the existing rule priority order.

Validate each disclosure once per faction and FactId against an active faction metric. Reject conflicting entries, invalid broadcast reliability outside (0,1], negative route limits and nonzero route limits on Remote. Require a Remote action to specify at least one positive unit-stat requirement, cost or reservation representing its means of access. Only the owner issuance service may create a Broadcast. Seeds and external callers cannot impersonate issuers. Validate positive discovery effort and unique authorized recipient IDs. Use only registered factions. Existence records are public references in v1, with acquisition still limited by observation. Reject overrides on those two identity rows.

## 3. Learning and contact

### Day zero and passive observation

A faction knows its own resources, units, assignments, territory and decisions exactly. Read those directly. Only explicit disclosure can publish self-state. Never serialize a shadow copy of private truth. Ignore incoming reports about one's own faction state. Facts about a site one owns still have independent keys.

After successful scenario construction, claims and derived-stat sync, install seeds with ObservedDay = −AgeDays and ReceivedDay = 0. Observe the starting site once, including an unclaimed start. Also perform normal local observation. Do not transmit on day zero. Initialize derived outputs without ticking, advancing history or spending resources.

* A presence is an owned site or a site with a positive own unit count. Include assigned units at their saved site because v1 assignments do not move them. Deduplicate site IDs. No presence means no local observation or Route origin. A remembered starting site alone does not project permanent influence.
* At each presence observe Site.Exists, Site.Exits and Site.Owner. Learn Faction.Exists on receiving owner evidence or meeting a locally present faction. A nearby contact also identifies the counterpart. Identity means a stable reference only. A nonclaimant is discoverable by presence, contact, introduction or a seed. For other groups at the same site also record Faction.Sighting with that site. Contact across sites identifies a counterpart without disclosing its location.
* With SightStat set, a unit sees the same site facts along outgoing enabled paths up to floor(max(0, unit stat)) hops. Take the greatest range present per origin, never multiply by head count. Without the stat, the range is zero. A remote sighting gives the same faction detail as a survey. Seeing further creates no new sight origin.
* A survey records the complete set of enabled outgoing destinations at the observed site, collapsing parallel arcs to minimum travel cost and recording reverse arcs only where traversable. Each exit identifies its endpoint. It reveals no exits, owner, population, tags or metrics **at that endpoint**. Replace a previous exit list atomically, including an empty list. Site.Exits records progress on the map portion of a survey. Owner, resources and identity remain separate.
* Direct observations use reliability 1. A completed Survey uses its effect's reliability for all resulting claims. Only fully acquired facts can produce identity claims. A Site.Owner claim naming a faction identifies it even on relay. Likewise a route identifies its endpoints. Materialize those identity claims with the parent evidence metadata, without resolving IDs against truth. These implications carry no additional payload. A standalone metric report does not imply confirmed identity.
* Investigation requires a subject, an area and a method as defined below. Only after meeting discovery effort and checking access and local evidence in the dawn snapshot may the resolver sample the selected resource and classification. Record those as independent claims at the action’s reliability. Missing subject or resource produces no reading. Do not substitute zero.

### Information control

[Information & Knowledge](AI_CONTEXT/02_CurrentArchitecture.md#information-security) describes five classifications. [Rights & Influence](AI_CONTEXT/02_CurrentArchitecture.md#legitimacy-vs-possibility) separates permission from physical possibility. K7 uses **one ordered control variable** for both questions. Keep source credibility, confidence, age and control independent. An old secret does not become public because it aged.

| InformationControl | Effort for one discovery or fresh sample | Ordinary relay |
|---|---:|---|
| Public | 1 | Any contact within the channel budget |
| Restricted | 2 | Only recipients authorized by the controller |
| Confidential | 3 | Only recipients authorized by the controller |
| Secret | 4 | Only recipients authorized by the controller |
| Top Secret | 5 | Only recipients authorized by the controller |

These are starting effort costs, not success odds. Use a shared profile `FKnowledgeSettings.ControlRules:FControlRule[]` indexed by the five classes. Each row has `Class:EInformationControl`, `RequiredEffort:int32` and `Relay:ERelayPermission` (Open, AuthorizedOnly or Closed). Initialize to the table. Require exactly one row per class, positive nondecreasing effort and equally or more restrictive relay as control increases. The maximum required effort bounds unfinished work. Designers can make Top Secret closed even to otherwise authorized recipients.

**Resolve control per fact.** The default comes from the definition. For a faction metric the subject controls the underlying information and may override its class. Use the controlling faction’s grant list for that key. For other built-ins and External facts use the definition policy with no individual grants in v1. An absent controller can never satisfy AuthorizedOnly. Keep the authoritative policy and authorization lists outside other actors' planning inputs. The observer sees the classification carried by a received claim. A faction deciding to publish a statement creates a separate Public claim, leaving its independent metric classification unchanged.

**Discovery effort.** After checking access, each successful opportunity contributes the method's effort separately to each fact it can reveal. Passive observation contributes one per key per day regardless of overlapping sensors. A survey contributes only to site observations. An investigation contributes to the requested metric and classification. An owner learns its own controlled site facts immediately. A successful observation described above supplies effort. Store the payload only when earned. Contact and other inherent identity observations supply public references directly. Give failure corrections such as a disproved location immediately to the observer without disclosing unrelated facts. Exact setup reports, explicit deliveries and originator-authored observations are already acquired and skip discovery effort. Attach their proper class on creation.

1. Accumulate effort per observer and key across days. Sum simultaneous contributions in canonical order. On reaching the required effort, sample the current value once at the shared boundary, use the strongest contributing source that day (lexical ActionId for ties), stamp its class and reset effort to zero. Discard excess. No partial truth, premature location or confidence is exposed. Keep a prior reading aging until replaced. FirstReading completes only on an independent reading.
2. Count no work for an inaccessible area or absent subject. Preserve prior incomplete work across an interruption. Remove it if its key is retired. An incoming independent report clears incomplete work for that same key only if it wins and is at least as recent as the current work began. Record `EffortStartDay:map<FFactKey,int32>` alongside nonzero effort. An announcement never clears investigation work.
3. Evaluate ordinary permission **before** allocating contact bandwidth. Open allows, Closed denies, AuthorizedOnly requires the intended recipient in the controller's grants. An authorized recipient cannot forward to an unauthorized third party. The holder need not be on the list to deliver to an authorized recipient. Recheck every hop. Preserve restrictions on every copy, including seeds. Access by a capable investigator can succeed with no permission. Future theft, leaks and penalties can use the same permission result. V1 has no voluntary violation action.
4. A new policy affects future observations and releases. Already disclosed Public claims remain in circulation. Do not retroactively announce a restricted fact or erase someone else's memory. A faction can decline to broadcast even an easy-to-observe fact.

### Scouting access

**Find an area from evidence.** For an identified faction, take the union of sites where the observer's Site.Owner names it and the site in its latest Faction.Sighting, if any. A confirmed sighting implies site and faction identity and can come from local presence or an explicit seed. Keep one sighting per faction, resolving simultaneous sightings with the standard tie-break. An empty sighting clears the last location. A claim can become stale without supplying a new location. A name, an announced strength, a distant contact or a metric rumor alone provides no area.

| Method | What the planner must be able to show | What resolution checks |
|---|---|---|
| Route | A directed path from a presence to the area in the observer's own map. Cost must fit MaxRouteCost when positive. Co-location costs zero. | Origin still present, every booked leg traversable and actual total cost within the limit. |
| Remote | The action explicitly confers remote access to a known area. The observer can meet its unit, resource, assignment and duration requirements. | The booked capability was actually committed and completed, and the named site exists. No ground connection required. |

The basic party uses Route. An authored scrying action could consume a resource, while a drone action might reserve a qualified unit. In v1 Remote reaches any **known** area with the required evidence. It never searches by faction ID to discover a hidden site. Use Route with a cost limit for a method constrained to known paths. Do not infer air distances from display coordinates. Both modes use the normal executor. Author their costs in the action itself. No special-case unit tags or resource names in code.

**On arrival for investigation**, verify that the subject owns the area or has a positive local group there, including assigned units. If absent, invalidate the disproved ownership association and clear any matching sighting. Use ordinary discovery control before reporting a replacement owner. Reveal no new location or metric. For either action, with a broken route invalidate the broken edge, apply ordinary effort to observing revised exits at the last reached site and stop. If the origin disappeared, return no observations. If an edge cost changed beyond the budget, report the updated exits at that leg's source. No hidden reroute, refund or retroactive cancellation. Keep historical readings. Check these facts only at resolution, never during planning or commitment validation.

### Confidence, contradictions and duplicates

For the same key use identical policy in authoritative and projected reads. Compute on demand from the observation day, never from receipt time.

```text
age        = max(0, Day - ObservedDay)
retention  = 1 if HalfLifeDays == 0 else 2^(-age / HalfLifeDays)
confidence = clamp(SourceReliability * PathReliability * retention, 0, 1)
```

New observations have path reliability 1, zero hops and no intermediary. A relay multiplies path reliability by RelayReliability once, increments hops and sets ViaId to the sender. Preserve origin, observation day, source reliability, method and payload. A relay changes certainty, never the numeric estimate itself.

Within each collection and key, include the incumbent and select one winner over the entire batch. Prefer greater current confidence, newer observation day, fewer hops, then lexically smaller origin, method, intermediary and canonical payload in that order. Break any remaining metadata tie by greater source then path reliability and earliest receipt. For comparison use double precision log2(source) + log2(path) + ObservedDay / half-life, dropping the last term for stable facts. The common day term cancels. This avoids underflow and makes the choice independent of the query day. No epsilon-based sort. Discard zero-path offers. Canonical order uses invariant lexical ID strings, sorted tag names, sorted routes and normalized finite payloads. Never use array positions, FName indices, random action GUIDs or map iteration order.

A second copy supplies no additive confidence. A shorter path may restore the original quality at most. Exact duplicates keep the earliest receipt. Suppress a returned report at its original observer. An equally reliable newer direct reading wins. Losing claims can be logged but need no history because all reports for a key age at the same rate. Claims persist even as their effective confidence approaches zero. V1 assumes persistent entities and positive existence observations. A missing observation is never evidence of destruction.

### Private strength and public statements

Each issuer controls publication per metric. **Private** publishes nothing. **Broadcast** issues one Public statement per enabled metric from the common pre-upkeep snapshot each dawn, starting day 1. The issuer reads its own actual resource. Skip missing resources. Use the subject as OriginId, method Broadcast, ObservedDay D, reliability BroadcastReliability and the metric's normal half-life. Never advertise access grants or underlying control levels.

Direct contacts can receive a new statement on D. Charge one contact hop, one relay attenuation and one budget slot. Forward it no earlier than D+1. Reissued statements are new observations. Switching to Private stops issuance. Existing copies keep aging and may still circulate. V1 uses authored policies. Autonomous policy changes come later.

Keep the announced value separate from the independently observed value of the same metric. Choose one estimate per subject for evaluation. Prefer greater effective confidence, then independent evidence on a tie. Never count the subject twice. A declaration can influence preparations without satisfying independent verification or supplying a location.

**Deception hook, deferred.** V1 sets `AnnouncedValue = ActualValue`. A later strategy may choose a higher or lower AnnouncedValue. Only that value enters the public report. The recipient receives no truth, lie flag or hidden modifier. Investigation continues to sample reality. This permits both exaggeration and concealment without changing the recipient's reasoning.

### Automatic sharing

For A → B, find whether any A presence can reach any B presence through enabled directed connections of total cost ≤ ContactCost. Zero distance qualifies. Test B → A separately. Co-location is sufficient. At most one directed contact per pair per day, regardless of overlapping units or sites. Compute contacts using the real graph inside the observation service only. This is an actual encounter. It identifies the parties to one another without giving them a route map, permission to inspect each other, or the contact graph.

At dawn D take **yesterday's books** as immutable senders and receivers. Add today's new owner statements as the only same-day outgoing exception. Test disclosure permission separately for each independent or announced report. Exclude returns to origin, unissued self-state and claims about the recipient's own faction. Skip a relayed version if it would lose to or duplicate the recipient's incumbent in that collection. Deduplicate by collection and key before spending bandwidth. Rank offers by missing entry first, then oldest recipient ObservedDay, highest offered confidence, canonical key, then independent before announced. Send at most ReportsPerContact per directed pair. Count an exit list as one envelope. Merge all offers alongside today's observations. The exchange service uses recipient evidence only for suppression and ranking. The sender learns nothing about it.

No physical movement means two remote isolated starts may never exchange reports. Test contact deliberately. Increasing the contact radius or adding nearby starts changes the network. Surveying a site does not create a permanent relay station.

## 4. What a faction believes about others

When knowledge is off, preserve the existing sequential evaluation including its unrestricted reads and unused filters. When enabled, **all** faction evaluation rules use the book. Setting the existing flag false cannot restore omniscience.

| Rule input | Enabled semantics |
|---|---|
| `bOnlyKnownEntities=true` | Start with other factions identified by positive Faction.Exists claims. Require a numeric claim to contribute a reading. |
| `bOnlyKnownEntities=false` | Also accept a named metric report without a separate identification claim. This permits an unverified report or a rumor about a previously unknown actor. Never enumerate the world's faction list. |
| Required / excluded entity tags | If either filter is populated, require an observed complete tag set. Use gameplay tag hierarchy semantics, HasAll(required) and !HasAny(excluded). Unknown tags cannot prove an exclusion. A known empty set passes an exclusion-only test. Never derive tags from FactionType. |
| Relationship tags | Reject either nonempty filter at activation until relationship evidence exists. Defensive runtime fallback for malformed inputs is no eligible entities plus a diagnostic. |
| Missing metric | Count the identified, filter-passing candidate in EligibleCount. Skip its contribution, including the Average divisor. A numeric zero counts in ReadingCount. |

For each eligible reading in lexical subject order, compute the estimate in the metric's own units. Use the stronger of independent evidence and announcement per subject as defined in §3.

```text
estimate = confidence * reportedValue + (1 - confidence) * UnknownMetricPrior
raw      = aggregate(estimates)                        if ReadingCount > 0
           UnknownMetricPrior                          if empty and bUsePriorWhenEmpty
           MinimumOutputValue                          otherwise
output   = max(MinimumOutputValue, raw) * EvaluationScalar
```

Use the existing Max, Min, Sum or arithmetic Average. Never add an imaginary faction to Sum. Apply the empty fallback once. Record the raw aggregate, reading count, fallback use and whether the floor raised the output.

**Hostile-world preset (K5).** Set the sample threat rule to Max, UnknownMetricPrior 40, bUsePriorWhenEmpty true, MinimumOutputValue 40 and EvaluationScalar 1. The prior expresses uncertainty about a report. The floor reserves capacity for unseen threats even after discovering a weak faction. Empty evidence, verified zero and verified 15 all yield a planning baseline of 40 with different supporting evidence. Verified 120 yields 120. No hidden entity count, threat lookup or fake faction enters the calculation. The value 40 is a tuning proposal in sample units. Other evaluation rules keep their authored floors and priors.

## 5. Knowledge as a need

### Build the opportunity set without hidden counts

Construct a directed graph **only** from the observer's retained exit lists. Run a multi-source shortest-path search from its presences. Include origins at cost zero, visited sites and each distinct reachable endpoint, even if that endpoint has never been surveyed. Do not follow unknown exits. For a feasible Remote survey include individually known sites from Site.Exists, even if disconnected. Never infer routes between them. Otherwise retain disconnected reports outside route coverage. Equal-cost paths prefer fewer hops, then lexically smaller full site sequence. Graph positions are decorative.

| Term | One opportunity for each | Credit in [0,1] |
|---|---|---|
| Surveyed | Distinct accessible site | Fraction of work completed for Site.Exits and Site.Owner as defined below. A known unclaimed result counts. |
| FirstReading | Identified other faction with a feasible method and associated area for this metric | 1 for an independent reading, even zero or stale. Otherwise credit incomplete work as below. |
| Freshness | Same accessible subject with an independent reading | Confidence of that reading, with partial work toward a better sample credited below. |

Use the definition's class for expected effort until the observer receives independent evidence bearing a classification. Use that observed classification thereafter. Let E be the corresponding required effort. An incomplete attempt implies at least one more unit is necessary. Use `E = max(E, spent + 1)` for that unresolved key at the next decision, bounded by the profile maximum. Never derive E from the subject's hidden override or from a Public announcement. Freeze each estimate for the search.

* Unfinished acquisition earns `p = min(1, spent / E)` for planning only. Progress never creates a report. For Surveyed, take the lesser completion of the two site keys, each 1 when acquired, else p. This permits a follow-up if the owner was harder to establish than the exits. The normal Public pair completes together.
* For Freshness use `c + p × max(0, r − c)` where c is current independent confidence and r the highest reliability of a usable investigation method for the key, including active work. A completed expected sample replaces partial credit with its expected confidence. Use the same formula in real and forecast coverage. Report raw confidence separately.
* Deduplicate by subject and metric across methods and sites. If the last access is lost, retain the evidence for evaluation while excluding the unreachable task. In-flight work stays included until resolution. A Public statement alone advances neither FirstReading nor Freshness.

**Ability to act.** At each real decision boundary, include a term only if it has an in-flight matching job or at least one matching action could start on the faction's pre-plan state, testing normal costs, reservations, unit requirements and a dry-run assignment without requiring a goal score or positive gain. Then test each opportunity against that action’s area and method requirements in §3. Freeze eligible keys, estimated effort and available methods at the real decision boundary. Always recheck branch affordability and unit assignment before booking. Match Survey to Surveyed and Investigate to the same FactId in FirstReading or Freshness. This deliberately defers pressure during temporary incapacity too. Recheck tomorrow. Freeze the resulting capability mask for every branch of today's search, including the continuation. Spending money or dismissing the last qualified worker must never earn a forecast benefit by removing the need. A designer wanting the AI to train its first specialist should supply a basic method that uses generally available labor. V1 does not infer a recruitment chain from an impossible action.

```text
Known     = sum(term.Weight * credit) over included opportunities
Reachable = sum(term.Weight)          over the same opportunities
coverage  = Known / Reachable         when Reachable > 0
```

Write both amounts to that need's own dedicated resources before evaluating needs. If Reachable is zero write (0,0) and explicitly set value, exposure and contribution to drift to zero. Skip the ordinary baseline-of-one fallback for this case. Clear stale desired amount and omit inactive history samples. Do not change unrelated needs. When the mask changes, compare active values against zero on the absent side for that one transition. Permanently inactive needs contribute nothing.

**Example.** Two surveyed sites and two open endpoints give 2/4. A survey completes one endpoint. Its expected result is 3/4. If it reveals three distinct new endpoints and one previously unknown owner with one configured first-reading term, the next real discovery total is 3/8 at equal weights. The map grew and fresh work appeared. Record both counts in logs. Forecasting 3/8 would leak the discovery.

### Starting content and curiosity

| Setting | Discovery | Optional intelligence refresh |
|---|---:|---:|
| Terms | Surveyed ×1 and FirstReading ×1 for a chosen metric | Freshness ×1 for that metric |
| DesiredCoverageRatio | 1 | 0.65 |
| NeedScoreScale | 20 | 8 |
| MaxUrgencyMultiplier / MaxSurplusValue | 1 / 0 | 1 / 0 |
| DeficitExposureWeight / exponent | 0.25 / 2 | 0.10 / 2 |
| CuriosityWeight | 1 | 0 |

Disable stable-income surplus adjustment for these samples. Use ordinary goals of weight 1 with positive action influences of 1. Survey serves discovery. Investigation serves discovery and, if installed, refresh. Use MinimumPlanScore 0 on both. The existing positive-score check still applies. A fixed threshold of 1 would drop the final useful survey on a large map. Author dedicated resources with bounds large enough for the weighted totals. Never clamp discovery counts to a typical stockpile maximum.

At the decision boundary sample a future leader input Curiosity in [0,1], neutral 0. Use `effectiveScale = NeedScoreScale * (1 + CuriosityWeight * Curiosity)` in both need value and deficit exposure, including every forecast. Freeze the input during the search. No change to observed truth, desired coverage, reliability, action gains or the number of actions allowed. This raises the price a curious leader is willing to pay while keeping the frontier open for everyone.


## 6. A day in the simulation

[DailySimulationRunner](../Source/LivingWorldSim/Private/Simulation/DailySimulationRunner.cpp) owns the ordering. Keep the subsystem as a façade. Use plain services for observation, merging, queries and the shared computation of coverage and evaluation. They accept explicit inputs and have no access to UWorld.

| Boundary | Authoritative work |
|---|---|
| Start D | Increment state.SimulatedDayCount once. Regenerate sites and sync derived stats for everyone. Freeze the relevant observation inputs before any faction applies upkeep or takes a turn. |
| All observers | Resolve jobs due D against that same snapshot. Collect external reports, passive observations and contacts. Apply discovery work. Generate outgoing envelopes from D−1 books plus owner statements issued from the D snapshot. Merge every inbox independently. Compute ages using D. |
| Each faction | Keep reset, start rules, capacity refresh and derived sync. Evaluate from its book, build its opportunities and capability mask, write coverage, sample income history once, then score needs, goals and actions. Check the commitment and plan. |
| Execution | Pay and reserve normally. Store the chosen job with the active action. Progress as today, including the starting day. Completion queues an observation for D+1 and releases units through the ordinary executor. Finish normal end rules and sync. |
| Close D | Persist books, pending observations and remaining active jobs. No additional observation, sharing or aging pass. |

A duration-one action started on day 3 finishes during day 3. Its result describes the **day 4 pre-upkeep snapshot**, has age zero on day 4, and can first be sent on day 5. Duration two started on day 3 arrives on day 5. A queued job, unlike an authored report, contains no sampled metric. No later faction can learn from an earlier faction's turn that day. An end rule on day 3 may change the reading on day 4.

Move the existing increment out of the subsystem so direct runner tests advance the same clock. Keep conversion memory on that clock. Reset day and pending state only with successful new-world initialization. Clearing planner settings does not rewind time. In disabled mode skip the entire knowledge pass and keep the old evaluation call at its original point.

**Save boundary.** Support saves after initialization and at closed days. Serialize semantic IDs, active assignments and jobs, pending observations, the clock, both evidence collections, effort and start days, disclosure policies, area/method/path, source and control fields, scenario identity and schema version (start at 1). Retain existing commitment schedules, conversion memory and need histories for exact continuation. Save adapter work for those existing subsystem-owned fields is separate from storing knowledge. Rebuild derived indexes and views on load, validate definition compatibility, and do not replay setup observations. Reject incompatible active data transactionally. Legacy saves without knowledge remain disabled unless explicitly migrated.

## 7. Planner and action selection

### Use one candidate per action definition

A survey or investigation uses the ordinary untargeted action definition. Bind an internal job when constructing a candidate. Do not add 60 site actions. The planner still chooses **which action** and **when**. A deterministic selector chooses the subject using the branch's own evidence.

1. List matching opportunities from included terms. Omit keys already booked by any active or newly scheduled job. For a survey select only known reachable, incompletely surveyed sites accessible by this method. For investigation require a believed location plus a usable method for that location. No omniscient lookup of a headquarters. A completed first reading alone has no further discovery value.
2. Compare two copies at the action's completion boundary, one with the proposed credit and one without it. Include other already booked completions in both. For ranking, sum the reductions in the affected knowledge need values plus their one-day exposures. Evaluate only the changed term totals. All other resources held equal. Require a positive reduction. This check prevents a map deficit from justifying repeated investigation of an already known value. Normal planner scoring still decides whether the scheduled expense is worth paying.
3. Prefer greater reduction, lower believed travel cost, then lexical fact key and AreaId. Use the cheapest valid believed path from §5 for either Route action. Remote has zero path cost and pays the authored action costs. Fixed duration and resource costs represent a dispatch, with proximity as a tie-break in v1. Travel cost also limits contact. No unit moves. Distance-based durations could later use a bounded maximum in the common evaluation window.
4. Keep existing action score filtering, ordering, branching cap and schedule budget. Reject candidates with no useful job **before** truncation. Consider the same job selector in greedy continuations. In the sample use DurationDays 1, DiscoveryEffort 1 for survey and 2 for basic investigation (covers Restricted) and a positive UnitStatRequirements entry of 1 on a stat available to a crew that could otherwise do productive work. Optional tags go on the stat requirement. A bare RequiredUnitTags check validates presence and reserves nobody. An alternative survey can use a specialist for lower authored cost.

A zero-benefit knowledge-only dispatch is an empty request. Do not attach independent economic outputs to these examples. Warn on mixed-output actions since filtering an empty job also filters those outputs. If targeted actions are introduced later, reuse this ranking, expose the first two distinct subjects per definition at most, and apply the existing global branch budget afterwards.

### What a search is allowed to know

[Planning.cpp](../Source/LivingWorldSim/Private/Simulation/Planning.cpp) currently supplies all groups and [CreateState](../Source/LivingWorldSim/Private/Simulation/PlanningModel.cpp) filters them. For enabled scenarios filter **before** entering the planner. Give it owned groups and assignments, the view in §2, ordinary self-state and the public portion of definition data. Omit other starts, private controls, grant lists and future releases. No foreign groups, truth graph, live pointer to another book, global population, pending external packets, contact list or resolver callback. Share one immutable base per search. Copy only small branch changes.

| At the forecast boundary | Expected result | Real resolution |
|---|---|---|
| Survey | Add effort to each site key still incomplete. Only when the estimate is met mark that key complete. Keep the same endpoints. | Resolve access and control, then report only acquired facts. New endpoints and identities enter the next real decision. |
| Investigate | Add effort to the independent metric. At estimated completion credit the first reading and expected freshness using the method’s reliability. | Check area and access. Apply real effort and control. Sample only on completion, then merge normally. |
| Passive and shared observations | No predicted new messages, subjects or free verifications. | Determined by the common dawn pass. |

On projected completion reset projected effort to zero. Until then retain partial work and allow another assignment on a later day after the current job releases. For each key, expected presence is real presence OR a completed projected reading. Expected freshness is the larger of decayed real confidence and the decayed projected reliability. Retain the strongest projected record per key using §3, including the newer-day tie-break. Include a newly expected first reading in the optional freshness denominator when it completes. Count every key only once. A future survey is a credit overlay, never a fabricated empty exit list. A later branch cannot book an as-yet-unknown site.

**Do not let the planner buy a smaller threat by requesting a measurement.** Re-evaluate external metrics every projected dawn using only today's real reports aged to the projected date. Expected work changes coverage only. A new reading's numeric value and any classification remain unknown until delivered. This is a deliberate conservative forecast. It avoids awarding an artificial gain for finding weak rivals or a penalty for finding strong ones. Information has an explicit acquisition value through needs. The next real plan responds to its contents.

In [AdvanceForecastOneTick](../Source/LivingWorldSim/Private/Simulation/PlanningModel.cpp), progress actions, advance ForecastDay by one, credit due work, apply existing start rules and sync, then recompute belief outputs and coverage before EvaluateInputs. Do the same projection after each within-day ApplyAction without advancing time or crediting unfinished jobs. Anchor ForecastDay at today's already evaluated day. Do not run real sensors inside forecast calls. The existing forecast models start-of-day upkeep and omits end-of-day rules. Keep that limitation visible in diagnostics.

### Commitment and deduplication

[HorizonPlanner](../Source/LivingWorldSim/Private/Simulation/HorizonPlanner.cpp) stores IDs, scores and expected needs, and constructs a signature to prune repeated states. Carry the exact chosen job through expanded nodes, continuation steps, scheduled actions, commitment replay, feasibility checks and execution. Include the day, keyed expected readings with timing and quality, projected effort, active jobs with method, area, paths and remaining duration, and reservations in the canonical signature. Two equal totals covering different sites are different futures. Never reselect a target during execution. Validate before paying or assigning. A failed execution check skips that job and invalidates the remaining commitment for tomorrow. Existing active work continues.

Retain plan exhaustion, feasibility checks and the existing aggregate drift test. Also use two knowledge-aware checks at the **start of the real day**.

* Replan if today's committed job has no remaining benefit, lost its believed area, access method or required route or is already booked. Test the committed key, even if a different eligible key would now rank higher. Validate actions in order against a rolling feasibility copy. Things the faction cannot see cannot invalidate a commitment.
* For each need consuming a coverage or belief output as tracked or baseline resource, compare `abs(actualValue - expectedValue) / max(1, effectiveScale)` with the existing ReplanNeedChangeThreshold (default 0.25). A strict excess in any one triggers a replan. This catches one important surprise diluted by unrelated high need magnitudes. Reuse ExpectedNeeds. A change to a risk-only input remains reflected in exposure at the next search. Log the triggering need and values.

No replan simply because a book changed. A small new frontier can wait until the current schedule expires. The subsystem defaults at this commit are 3 decision days, 1,024 search nodes, 4 branching actions and 3 actions per day. Direct planner tests should set these explicitly because the standalone settings default to 64 nodes. With completion extension enabled the existing window already covers a final-day dispatch. A projected tick ends at the next decision boundary.

## 8. Worked decisions

### A crew, two open routes and an emergency

Use a one-day decision and evaluation window, one available crew, no other changes, no reversal cost, neutral curiosity and the sample discovery settings. Known = 2, Reachable = 4. The daily score is 1.25 times utility improvement less that day's exposure.

| Choice | End coverage | End need value | Exposure | Score from discovery |
|---|---:|---:|---:|---:|
| Wait | 2/4 | 10 | 1.25 | −1.25 |
| Survey | 3/4 | 5 | 0.3125 | 5.9375 |

Survey improves the plan by **7.1875**. At curiosity 1 this improvement doubles to 14.375. Now add a competing shortage with scale 100, urgency 1, exposure weight 1 and exponent 2. The same crew can reduce its shortfall from 0.50 to 0.25. That improves the plan by `1.25 × 25 + 25 − 6.25 = 50`. The crew supplies the shortage. When it is resolved and extra supply has no reward, the crew surveys. No emergency override is needed.

Suppose the site has no onward route and belongs to a new faction. Tomorrow's total is 3/5 including that owner's missing reading. Investigating takes it to 4/5. The first investigation is worthwhile even with refresh disabled. With only those two equally weighted jobs remaining, equal costs and equal action scores, lexical ActionId resolves the action tie under the existing candidate order.

### A stale strength estimate changes production

Two observers each have 70 defensive capacity. They use a Max rule with floor 40, scalar 1, prior 40 and empty fallback enabled. Their corresponding need has desired coverage 1, scale 100, urgency 1 and zero surplus reward. Both once identified the same rival at a site reachable by each observer. Its true strength is now 120.

* A last measured 80 four days ago at reliability 1. Confidence is 0.5. Its estimate is 60. Coverage 70/60 exceeds target, leaving zero deficit. Adding 20 defense cannot help that need.
* B measured 120 today. Its estimate is 120. Pressure is 1 − 70/120 = 0.4167. Adding 20 defense reduces its need value from 41.67 to 25 and reduces daily exposure at weight 1 from 17.36 to 6.25. With just training and waiting available, B trains while A waits.
* With the optional refresh need A sees 0.5/0.65 of its freshness target. Its refresh value is about 1.846. A new reliable investigation would clear that shortfall. If it returns 120, the defense need jumps from 0 to 41.67. A one-need drift of 0.417 exceeds 0.25 even if unrelated needs total 500. An observer with no reading would use 40. A verified zero yields a raw 0 and the same baseline of 40 because of unseen danger.

These figures describe the current decision boundary. The planner also ages those reports forward. For example, tomorrow B projects approximately 107.27 before receiving any new evidence, still enough to make training useful.

### A concealed capability and a public claim

X has strength 120. Its private metric has Secret control (4 effort). A knows X owns an outpost across a disconnected region. A's ordinary scout cannot book that investigation. An available remote action costs one charge and supplies 2 effort. After one use A has no reading. After two, if X is still there, A independently measures 120. A can act on that report. Its neighbor cannot receive it through ordinary sharing without a grant from X.

If X instead broadcasts, a direct contact receives an announced 120 at confidence 0.75 × 0.8 = 0.60, yielding an estimate of 88 with prior 40. A fresh independent reading at confidence 1 still wins. The underlying Secret class does not change. Once deception exists, an announced 200 would give 136 and an announced 20 would give 28 before the hostile-world floor raises it to 40. Neither changes the actual 120.

### A logistics report

A, B and C operate freight terminals. A can contact B and B can contact C. A cannot contact C. D is a fourth company. Seed A with a day 0 investigation report of D’s throughput at 100 crates/day and reliability 1. B and C have no direct readings. The metric is Public, half-life 4, relay reliability 0.8. Use a permissive rule with prior 20.

| Day | Observer | Observation day | Hops | Confidence | Evaluated throughput |
|---|---|---:|---:|---:|---:|
| 0 | A | 0 | 0 | 1 | 100 |
| 1 | B | 0 | 1 | 0.8 × 2^(−1/4) ≈ 0.6727 | 73.82 |
| 2 | C | 0 | 2 | 0.64 × 2^(−2/4) ≈ 0.4525 | 56.20 |

C cannot know this on day 1. C's copy sent back to B cannot beat B's shorter path. At day 4 C's confidence is 0.32 and the estimate is 45.6 if no new evidence arrives. A strict identity rule would also need an introduction to D.


## 9. Headless acceptance plan

These are proposed tests. No runtime results are claimed. Use [the existing fixtures](../Source/LivingWorldSim/Private/Tests/LivingWorldTestFixtures.h), pure service tests and runner integration tests. Compare IDs, timestamps and schedules exactly. Compare displayed numeric examples within 0.01 and computed float assertions within 0.0001 unless testing an explicit score threshold.

| Case | Setup | Required result |
|---|---|---|
| Disabled parity | Replay the original content and order permutations for 30 days with new fields at defaults. | Same existing outcomes, action sequence, needs and evaluation values as the pre-change run. No book work. |
| First visible change | Two otherwise identical observers from §8 with fresh and stale seeds. Training uses a shared, finite labor budget per faction. | Baselines 120 and 60, training versus waiting. Swap only books and the choices swap. |
| Hidden twins | Same own state, observations and content. Beyond an unobserved endpoint add 100 sites, change a distant metric and reverse the hidden owner's tags. Keep the contact graph and received reports identical. | Same opportunities, evaluation, candidate IDs, exact jobs, scores, node counts and commitment until the first revealing observation. Compare again with a changed received reading as a positive control. |
| Separate acquisition | A → B → C. A is home, B owned by X, C hidden. Sight zero, contact disabled by distance. Survey B for one day, then investigate X. | Initially 1/2. Next dawn B's exits and owner but no tags or metric, now 2/4 with C and X unresolved. Following dawn 3/4 plus the selected metric and classification. |
| Access | X identified with no location. Then add an outpost with no route, then a Remote action with 1 available charge. Repeat with a known route costing 4 and MaxRouteCost 3. | No job on name alone. The outpost enables only the funded Remote method. Route becomes eligible at limit 4. One subject contributes at most once. |
| Hidden control | Two worlds differ only in a private metric override, Restricted vs Secret. Dispatches supply 2 effort. | Identical plans until the first result. One yields a reading, the other 2 effort and no number. On returning with another 2, sample the then-current amount. No automatic disclosure of the hidden class before acquisition. |
| Control and grants | Hold a Secret reading. Add B alone to the controller’s grants. B contacts C. Repeat with Closed. | No ordinary transfer without grants. Only B receives under AuthorizedOnly. C receives nothing. Closed blocks even B. Class and date persist on allowed copies. |
| Broadcast | Compare identical 120-strength issuers, Private and Broadcast, on an A → B → C chain with spare bandwidth. | Only the latter issues. B sees an announced estimate of 88 on day 1. C first sees it on day 2. Independent 120 wins at full confidence. No duplicated Sum, fake access or cleared investigative progress. |
| Hostile world | No reading, verified zero, verified 15, then verified 120. | Baselines 40, 40, 40, 120. Only the first uses empty fallback. The middle two record that the floor raised the result. |
| Stale site association | After booking a valid investigation the target leaves the site. | No hidden cancellation. Resolution supplies no metric and invalidates that site as a lead. Another site is never revealed for free. |
| Passive observation | Unclaimed start with a group, an assigned group, a sight stat of 1, a disabled edge and an incoming-only link. | Local presence persists through assignment. See one traversable hop and its exits. No reverse traversal, no repeated expansion from seen sites. |
| Presence and topology | Two routes to one endpoint, a disconnected map, then a closure on a booked path. | One endpoint counted, cheapest known path selected, isolated map contributes zero. Failure updates the broken leg without revealing the target. |
| Absence and filtering | One orphan reading 20, one identified reading 0 and one identified missing reading. All fresh. | Permissive Average 10, strict Average 0. Unknown tags fail either populated filter. Verified empty tags pass exclusions only. Relationship filters fail activation. |
| Aggregation | Two fresh eligible values 2 and 6, then no readings. Floor 3, scalar 2, empty prior off. | Max 12, Min 6, Sum 16, Average 8, empty 6. With empty prior 5 enabled, empty gives 10. |
| Contradictions | Old report 80 at confidence 0.5 versus new report 150 at 0.4, then a direct 100 at 1. Reverse input order and repeat equal ties. | Keep 80 until the direct 100. Same winner and provenance under permutations. No compounding decay on repeated reads. |
| Relays | §8 freight chain, reverse order, duplicate contacts, private tags, loop back to A. Repeat with a one-way link and budget 1. | C first receives day 2 at about 0.45255 in the single-report case. No tag leak, confidence increase or same-day second hop. Enforce cap and direction. |
| Multi-day forecast | Duration two, start D, one worker, one endpoint, hidden owner. Test idle, rollout, committed replay and real progress. | No new credit on D+1. Exactly one at D+2. No duplicate booking or invented owner. One release. Same endpoint delivered in every path. |
| Aging and commitment | Advance four ticks without reports. Then send an irrelevant claim and later the defense surprise from §8. | Half confidence in forecast and reality before refresh. Keep plan for irrelevant claim. Replan on defense surprise. A drift of exactly 0.25 alone does not exceed the threshold. |
| Capability and scale | No qualifying crew, all crews busy, no origin, no known foreigner, zero opportunities, then a new eligible crew. Test spending the last budget in one branch. | Inactive terms contribute no permanent pressure or exposure. In-flight work stays accounted for. New capacity activates next boundary. No utility improvement from losing capacity. |
| Curiosity and survival | Repeat §8 one-day fixture with curiosity 0 and 1. Then use 999 surveyed of 1,000 with otherwise idle crew. | Survey gains 7.1875 and 14.375. Relief wins both emergencies. Final survey has score improvement 0.025005 and remains eligible. |
| Search identity | Two paths to equal numeric coverage but different booked sites. | Both states survive signature comparison. Real state and other branches unchanged by a search. |
| Save and determinism | Save with a queued observation and another active job. Resume, reverse faction, definition and connection order, compare after 30 days. | Same sorted claims, provenance, dates, decisions, coverage and derived values. No duplicate transmissions or deliveries. Ignore generated GUIDs and timing. |
| Designer extension | Add an Public External Symbol fact via configuration. Seed and relay it, query through the façade. Repeat with a conflicting ID or invalid type. | Valid new fact survives round trip with no native edit. Invalid activation preserves the preceding world and reports the offending ID. |

### Thirty-day review

Collect one line per observer per decision day. Include day, observer, presence and contact counts, new and refreshed keys by fact type, reports offered/accepted/rejected, mean age and confidence by type, Known and Reachable per need, frontier size, eligible/reading counts, estimated output, fallback flag, need values and exposures, curiosity, chosen action, access method, area, key, effort spent and estimated effort, independent versus announced evidence, permitted and denied relay counts, expected credit, actual credited key on delivery, newly revealed opportunities, commitment status and replan reason. Log the observation day, source and path behind the winning estimate. Keep unobserved control, private grants, hidden truth and errors in a separate post-run oracle. Never feed oracle results into planning.

Use three controlled runs alongside the existing scenario. Report time to first survey, time to first reading, coverage on days 1/10/20/30, unmet-need days, accumulated exposure by need, action counts, duplicate jobs, investigation intervals, delivery lag, candidate counts, planner median/p95 milliseconds and memory per observer.

* **Calm chain.** Ten directed sites in a line, one free crew, one-day surveys, sight zero, no external actors or other work. Use one decision day to isolate behavior. Expect nine surveys on days 1–9, 10/10 by day 10, no further surveys through day 30. A 3-day commitment can introduce idle days. Repeat with the subsystem settings and require completion by day 30.
* **Shock.** Same chain plus the §8 shortage at the first decision, with the supply action restoring full coverage in two equal increments and no ongoing consumption. One decision day, one crew. Expect supply on days 1 and 2, first survey day 3, 10/10 by day 12. Compare accumulated shortage exposure to an otherwise identical no-exploration control.
* **Information network.** Use the freight chain with only the seeded metric shareable, no reinvestigation or additional sources. Expect first arrivals on days 1 and 2, zero fabricated refreshes and zero duplicate gains. Repeat with B → C broken and no alternate path. C gets no reading in 30 days.

### Storage and cost

Store only observed keys. For 50 factions, 1,000 sites, mean outgoing degree 4 and three observed metrics per rival, full discovery implies up to 150,000 site records (existence, exits, owner), 200,000 route entries and 22,050 foreign records (49 × 50 × 9 including existence, tags, a sighting and two collections of three metrics). At illustrative packed sizes of 96 bytes per record and 16 per route this is about **19 MiB** of payload before containers, tag data, incomplete effort, policy grants, indexing and allocation overhead. Measure native sizes and live memory. Do not treat this estimate as a measured Unreal allocation.

The intrinsic bound per observer is `3S + (3 + 2M)(F − 1)` winning keys plus E directed exits, for S sites, F factions and M metric definitions. Allow at most one unfinished effort counter and start day per independent key. External facts must use a finite provider vocabulary. Ship a configurable `MaxExternalKeysPerObserver:int32=1024` on FKnowledgeSettings. On overflow retain the highest-confidence external keys, then newest observation and canonical key. Apply once per merged batch and log evictions. Zero disables external storage. Built-in discovery and metric keys never compete for that budget. Do not silently forget a map to save space.

Index presences by site, cache bounded contact searches for unchanged locations and topology, and cache sorted shareable keys, invalidating on book changes. Avoid a full graph search inside a candidate or a full book copy per node. Reuse unchanged projection totals and update affected terms only. A directed contact sends at most eight envelopes by default. Finding them can require scanning the entire book. Measure worst-case comparisons separately. At 200 fully connected factions there are 39,800 directed pairs and up to 318,400 deliveries per day. Stress both sparse and dense graphs. If scanning dominates, index changed keys and per-contact delivery history without changing selection order. Compare disabled and enabled timings on the same machine and settings.

## 10. Implementation order for Claude

Each checkpoint should compile, run the existing headless suite and pass the indicated new tests before continuing. Use a small transient fixture first. Keep new configuration disabled in production examples until its stage is complete.

| Stage | Deliverable | Observable exit |
|---|---|---|
| 1. Belief changes a decision | Opt-in scenario, day counter, seeded faction identity and metric reports, confidence, prior, evaluation and evidence logs. | The paired observers train versus wait. Disabled parity holds. |
| 2. Observation | Control profiles, discovery effort, stable map records, local observation, contact identification, tag evidence, conflict resolution and the common dawn pass. | Different starts learn different things. Order permutations agree. |
| 3. Propagation | Automatic bounded relays, provenance, per-hop permissions, separate owner statements and age. | Freight chain, loop and disconnection tests pass. |
| 4. Discovery | Introduce term outputs, capability mask, survey job and forecast credit together. Include commitments, signatures and next-dawn delivery. | Calm chain, delayed work and hidden twins pass. No action ships with a real effect invisible to search. |
| 5. Investigation | Area and method eligibility, FirstReading and optional Freshness, actual metric delivery, forecast aging of evaluation outputs, local drift check and neutral curiosity input. | Owner-only survey, stale intelligence, surprise, survival and refresh tests pass. |
| 6. Product checks | Complete registry diagnostics, external fact injection, Blueprint queries, save round trip, example Content Set and profiling. | Thirty-day report, scale runs, existing suite and new tests pass. |

**Blueprint surface.** Provide read-only `TryGetBelief(ObserverId, Key, OutReport, OutConfidence)`, `GetKnowledgeCoverage(ObserverId, NeedId)`, `GetEvaluationEvidence(ObserverId, RuleId)` and `GetKnownFrontier(ObserverId)`. Add `GetMetricEvidence(ObserverId, Key)` for both acquired claims and their provenance, plus `GetDiscoveryProgress(ObserverId, Key)` for spent and estimated effort only. Return explicit missing status and stable sorted copies. A trusted game-side `SubmitObservation(ObserverId, Seed)` accepts registered External facts only, stamps observation day from the current clock minus age, validates payload and queues for next dawn. No arbitrary per-node Blueprint callbacks. New fact names, values, volatility and propagation work in data. Automatically sampling a new native field requires a provider. Supplying that observation from Blueprint avoids a native change.

## 11. Handoff decisions and alternatives

These are recommendations against the [19 open questions](Handoff_KnowledgeSystem_Design.md). K1–K7 record Trevor’s decisions. The numerical defaults remain proposals for testing.

| # | Recommended rule and reason | Main alternative and tradeoff |
|---|---|---|
| 1 | Subject + attribute + optional qualifier + typed value. Allows independently changing claims. | One entity snapshot reveals unrelated facts together. |
| 2 | Confidence, age, stale and authored wrong values. Direct readings are accurate at source. | Seeded noise adds tuning and reproducibility costs. |
| 3 | Local start plus per-observer seeds allows asymmetric scenarios. | Global starting atlas is simpler but predefines geography. |
| 4 | Perfect self-state keeps internal budgeting reliable. | Imperfect internal reporting needs organizational simulation. |
| 5 | Presence plus optional sight and observed exits gives a natural frontier. | Automatic full adjacent surveys shorten the discovery loop. |
| 6 | Untargeted definitions bind internal jobs. K1 separates survey and investigation. | General TargetMode would expand every execution interface. |
| 7 | One ranked job per action contains search cost. | Top two per action later permits strategic alternatives. |
| 8 | K4 requires access to a believed area by a viable method. Fixed duration abstracts the expedition. | Physical movement would allow interception but requires a movement system. |
| 9 | Exponential confidence decay with fact defaults and metric overrides keeps volatility in data. | Hard expiry loses useful old evidence. |
| 10 | K2 uses directed proximity for daily contact without diplomacy. | Same-site contact would rarely fire in static worlds. |
| 11 | K6–K7 preserve source, date and class. Check permission each hop. Keep public claims separate. | Combining every copy would inflate certainty. |
| 12 | Strongest current evidence wins, newer breaks ties. | Latest-only allows weak gossip to replace direct observation. |
| 13 | Regress toward a prior as confidence decays. Use the stronger source once. | Leaving the value unchanged makes age affect only refresh. |
| 14 | K5 provides a positive hostile-world floor and distinct evidence counts. | An empty-only fallback loses protection on meeting a single weak rival. |
| 15 | K3 uses evidenced reachable sites and first readings, with freshness separate. | A true denominator leaks isolated and distant regions. |
| 16 | Permit multiple needs and weighted terms to reuse scoring. | One compulsory composite forces the same priorities on buyers. |
| 17 | Curiosity scales discovery value and exposure, neutral zero. | A larger expected yield would misrepresent actual learning. |
| 18 | Scenario switch plus one seeded metric demonstrates value. | Mandatory setup would change existing content. |
| 19 | Ship presets, typed claims, observed queries and queued external input. | Blueprint evaluation inside search makes isolation harder. |

### Parameters to tune in playtests

The first tuning pass should vary the sample threat floor and prior, test discovery effort against the cost of qualified methods, and measure how far announcements spread relative to independent reports. These settings belong to content. Keep the access, permission and evidence rules consistent across runs.
