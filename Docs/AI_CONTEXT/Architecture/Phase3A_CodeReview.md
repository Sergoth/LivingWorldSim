# LivingWorldSim Phase 3A Architectural Code Review

**Review type:** Formal architecture review  
**Reviewed phase:** Phase 3A - Definition Pipeline Foundation Types  
**Review snapshot:** 2026-08-01  
**Authoritative contract:** `Docs/AI_CONTEXT/Architecture/PrimaryAssetDiscoveryArchitecture.md`  
**Implementation status assumed:** Compiles; focused and full automation pass

This review is stored under `Docs/AI_CONTEXT/Architecture` because that is the
repository's established location for architecture contracts, audits, and
implementation reviews. It reviews only the Phase 3A change surface and does
not modify or propose patches to implementation code.

## Executive Summary

**Overall rating: 6.5/10**  
**Approval status: Request changes**

Phase 3A establishes the correct broad shape: a non-Blueprint registry value,
resolved-object input, private reflected ownership, typed semantic indexes,
structured diagnostics, transactional construction, typed soft Content Set
membership, and inert project settings. It preserves the subsystem facade and
keeps Asset Manager, world, simulation-state, and subsystem dependencies out of
the registry. The valid-input build path is deterministic and scales
comfortably for the projected definition counts.

The implementation should not be approved as the long-term foundation in its
current form. Three contract-level issues should be corrected before Phase 3B:

1. Failed builds and their diagnostics can depend on input order because the
   first conflicting object is retained before conflicts are canonicalized.
2. `AssetManagerActivation` does not implement the approved identity and
   provenance contract, while `ExplicitResolvedObjects` can mistakenly treat
   transient, synthesized IDs as real provenance.
3. Collection accessors prevent array mutation but still expose mutable
   definition objects, allowing callers to invalidate semantic maps and sort
   invariants after construction.

These are foundation issues rather than formatting or optimization concerns.
Fixing them after the loader and subsystem start consuming the registry would
expand the migration surface and weaken shadow-mode diagnostics.

There are no Critical findings. There are three Major findings, five Moderate
findings, two Minor findings, and several positive observations.

## Strengths

- The dependency boundary is faithful. The registry includes definition
  headers only and does not include Asset Manager, Asset Registry,
  `ULivingWorldSimSubsystem`, `UWorld`, simulation state, or Blueprint runtime
  headers (`LivingWorldDefinitionRegistry.cpp:1-13`).
- `FLivingWorldDefinitionRegistryInput` is an explicit already-resolved seam;
  it performs no lookup or loading (`LivingWorldDefinitionRegistry.h:31-84`).
- Construction is genuinely transactional for the registry value. Work occurs
  in a local `Candidate`, and `OutRegistry` is assigned only after all errors
  are checked (`LivingWorldDefinitionRegistry.cpp:985-986`, `1194-1206`).
- Registry arrays and maps are private reflected transient fields, matching the
  intended future ownership by a subsystem `UPROPERTY(Transient)`
  (`LivingWorldDefinitionRegistry.h:139-207`).
- Typed maps provide expected O(1) semantic lookup, and collections are sorted
  once during activation rather than during simulation
  (`LivingWorldDefinitionRegistry.cpp:880-951`, `1018-1135`).
- Validation correctly uses pointer membership for resolved dependency closure,
  so a hard-loaded but inactive dependency does not satisfy activation closure
  (`LivingWorldDefinitionRegistry.cpp:298-307`, `309-595`).
- Derived-stat cycle detection, multiple Evaluation Rule writer rejection, and
  selected-territory membership are in the correct construction layer
  (`LivingWorldDefinitionRegistry.cpp:598-709`).
- Diagnostics are returned rather than logged by low-level helpers and include
  stable codes, severity, asset identity/path, referring context, and semantic
  identity (`LivingWorldDefinitionDiagnostics.h:8-159`).
- `ULivingWorldContentSetDefinition` contains vocabulary only. It has no
  Scenario, geography, faction, starting-state, exclusion, or untyped catch-all
  fields (`LivingWorldContentSetDefinition.h:18-88`).
- All Content Set membership edges are typed soft references, supporting future
  plugin and DLC packages without introducing hard activation closure
  (`LivingWorldContentSetDefinition.h:51-87`).
- Discovery settings are configuration-only, use `Config=Game` and
  `DefaultConfig`, and are not read by runtime code
  (`LivingWorldDefinitionDiscoverySettings.h:9-34`).
- The 28 focused tests cover every major category, success and failure paths,
  transactional replacement, cycles, rule conflicts, territory selection, and
  current Scenario closure (`LivingWorldDefinitionRegistryTests.cpp:162-751`).

## Findings

### Critical

None.

### Major

#### M1. Failed construction and diagnostics are input-order dependent

`BuildCategory` iterates the caller's array and immediately installs the first
object for each semantic ID into the candidate array and map. A later object
with that ID becomes the diagnostic subject and is discarded
(`LivingWorldDefinitionRegistry.cpp:157-223`). Reversing the same two invalid
objects therefore swaps subject/referrer paths and changes the human-readable
message (`LivingWorldDefinitionRegistry.cpp:200-217`).

The effect is more serious than diagnostic presentation. Dependency validation
runs against whichever conflicting object appeared first. If a Need references
one of two Resources sharing a semantic ID, one input order can consider the
reference active while the reverse order emits an additional missing-dependency
error (`LivingWorldDefinitionRegistry.cpp:298-332`). Primary Asset ID conflicts
have the same first-seen behavior (`LivingWorldDefinitionRegistry.cpp:119-140`).
Sorting diagnostics after construction cannot make two different diagnostic
sets equivalent (`LivingWorldDefinitionRegistry.cpp:1194-1201`).

This violates the deterministic-construction contract in
`PrimaryAssetDiscoveryArchitecture.md:593-601` and weakens reproducible editor,
CI, and marketplace validation. The existing shuffle test exercises only valid
Resource ordering and compares successful collection output
(`LivingWorldDefinitionRegistryTests.cpp:264-298`); it does not expose this
failure mode.

**Required before Phase 3B:** Canonicalize identity candidates before choosing
representatives or validating dependencies. Conflict diagnostics must assign
subject/referrer roles using stable asset identity/path ordering, not encounter
order. Add reversed-invalid-input tests that compare the complete structured
diagnostic sequence.

#### M2. Activation identity and provenance do not meet the approved contract

The approved registry requires valid, correctly typed Primary Asset identities
and provenance in `AssetManagerActivation`, while relaxed input must omit
objects without usable identity from the provenance index
(`PrimaryAssetDiscoveryArchitecture.md:307-318`, `332-348`). The implementation
has three gaps:

1. `HasUsablePrimaryAssetIdentity` checks only `IsAsset`, `RF_Transient`, and
   syntactic ID validity. Neither it nor `ValidatePrimaryAssetIdentity` verifies
   the required Primary Asset type for the typed category
   (`LivingWorldDefinitionRegistry.cpp:78-140`). The approved type table is
   explicit (`PrimaryAssetDiscoveryArchitecture.md:471-491`).
2. `ValidatePrimaryAssetIdentity` inserts every syntactically valid ID into the
   temporary collision map, even in `ExplicitResolvedObjects`
   (`LivingWorldDefinitionRegistry.cpp:113-140`). UE5.8's
   `UPrimaryDataAsset::GetPrimaryAssetId` synthesizes class/name identity for a
   normal object regardless of persistence
   (`Engine/Private/DataAsset.cpp:73-121`), while `UObject::IsAsset` rejects
   transient objects (`CoreUObject/Private/UObject/Obj.cpp:2759-2764`). Two
   same-named transient definitions under different outers can therefore report
   a false Primary Asset conflict in the mode intended to ignore unusable load
   identity.
3. The registry stores no Primary Asset ID-to-definition/provenance index and
   the input cannot associate a definition with contributing Content Sets
   (`LivingWorldDefinitionRegistry.h:37-84`, `139-207`). Only the global active
   Content Set ID list survives. That cannot support the contract's source-aware
   conflict reports or “all contributing sets” diagnostics without changing the
   public input/registry representation later.

Additionally, an `AssetManagerActivation` build with any valid definition can
succeed without an active Scenario or Geography because the empty-input check
is mode-independent and ignores required roots once `DefinitionCount > 0`
(`LivingWorldDefinitionRegistry.cpp:988-1016`). The contract reserves
vocabulary-only construction for `ExplicitResolvedObjects` and requires these
roots for an activated Scenario (`PrimaryAssetDiscoveryArchitecture.md:317-318`).

**Required before Phase 3B:** Define category-to-required-Primary-Asset-type
validation, add the approved provenance representation, exclude unusable
transient IDs from relaxed provenance/conflict checks, and make strict root
requirements explicit. If definition-only strict construction is intended, it
needs a separately named purpose/mode rather than silently weakening
`AssetManagerActivation`.

#### M3. Const collection views expose mutable definitions behind immutable indexes

The registry's collection API returns
`TConstArrayView<TObjectPtr<UDefinition>>` (`LivingWorldDefinitionRegistry.h:102-110`).
The view prevents adding, removing, or replacing array entries, but a const
`TObjectPtr<T>` still returns `T*` from `Get()` and `operator->()` in UE5.8
(`CoreUObject/Public/UObject/ObjectPtr.h:697`, `736-739`). A caller can therefore
change `ResourceId`, `ActionId`, relationship arrays, or other definition data
through a registry collection view.

Changing a semantic ID after construction immediately makes the corresponding
map and canonical ordering stale while `IsValid()` remains true. Lookup methods
correctly return const pointers (`LivingWorldDefinitionRegistry.h:112-120`), but
the collection APIs bypass that protection. This is a public invariant leak,
not merely theoretical UObject mutability.

**Required before Phase 3B:** Expose const-pointee iteration/views or another
read-only range API while retaining private non-const `TObjectPtr` storage for
GC. Add a compile-time/API test or focused usage test demonstrating that normal
consumers cannot mutate definition objects through registry accessors.

### Moderate

#### MOD1. The relaxed construction mode is the public default

`FLivingWorldDefinitionRegistryInput::BuildMode` defaults to
`ExplicitResolvedObjects` (`LivingWorldDefinitionRegistry.h:42-44`). A future
production caller that forgets one assignment silently bypasses persisted asset
identity checks. A five-year public API should fail safely: either default to
`AssetManagerActivation` or require callers to choose a mode explicitly through
named construction factories.

#### MOD2. Validation is temporarily split between two divergent rule sets

The registry implements identity and closure checks, while the existing
subsystem still independently validates IDs, references, Need numeric values,
Goal shape, Action shape, and Evaluation Rules through direct `LogTemp` output
(`LivingWorldSimSubsystem.cpp:162-426`). The registry does not yet retain the
approved authored-value checks for ranges, weights, action duration/chance,
conversion values, Scenario counts, supported rule values, or territory
thresholds (`LivingWorldDefinitionRegistry.cpp:293-788`).

Leaving the subsystem unchanged was an explicit Phase 3A behavior restriction,
so this is an understandable transitional deviation. It must not persist into
loader/shadow validation: the architecture requires one unified diagnostic
ruleset and a compatibility facade, not two validators
(`PrimaryAssetDiscoveryArchitecture.md:619-631`). Establish the consolidation
boundary before Phase 3B adds more schema and validation branches.

#### MOD3. Bundle naming does not follow the single-constant/test contract

The bundle name `Definitions` is repeated on every Content Set field
(`LivingWorldContentSetDefinition.h:51-87`) and again on the Developer Settings
property (`LivingWorldDefinitionDiscoverySettings.h:25-34`). There is no module
constant and no reflection test asserting bundle metadata, contrary to
`PrimaryAssetDiscoveryArchitecture.md:214-233`.

The settings metadata is also misleading under standard UE behavior:
`UPrimaryDataAsset::UpdateAssetBundleData` is what scans `AssetBundles`
metadata (`Engine/Classes/Engine/DataAsset.h:57-64`;
`Engine/Private/DataAsset.cpp:49-68`). `UDeveloperSettings` is not a Primary
Data Asset, so this metadata does not create normal Asset Manager bundle data
for project-default roots. The future loader should explicitly resolve those
root references.

#### MOD4. Tests cover categories but not every implemented branch or invariant

The focused suite is valuable, but several copy/paste-sensitive edges are not
directly exercised:

- Need `BaselineResource` (only `TrackedResource` is broken at
  `LivingWorldDefinitionRegistryTests.cpp:326-340`).
- Action reservations and outputs (only costs are broken at lines 382-396).
- Deprecated `LinkedGoal`, `ToUnit`, and each resource-array branch.
- Simulation Rule affected Resource (only driver is broken at lines 527-541).
- Evaluation Rule output Resource (only metric is broken at lines 545-559).
- Scenario starting Unit, invalid Geography `WorldId`, invalid Content Set ID,
  and null selected-territory fallback.
- `NAME_None` across each typed semantic getter; the current case exercises a
  Resource only (`LivingWorldDefinitionRegistryTests.cpp:247-260`).
- Primary Asset ID conflicts, wrong Primary Asset types, provenance, strict
  required roots, and same-named transient objects under different outers.

Most importantly, no test shuffles invalid inputs and compares full diagnostics.
The suite therefore verifies the implemented success ordering but not the
architecture's deterministic validation contract.

#### MOD5. Diagnostics are structured but not yet precise enough for editor tooling

`ReferringProperty` is a single `FName` and diagnostics have no explicit
definition category, expected type, array index, or contributing Content Set
provenance (`LivingWorldDefinitionDiagnostics.h:49-81`). For example, every bad
Goal influence reports only `GoalInfluences`, and Scenario starts report broad
paths such as `FactionStarts.StartingResources`
(`LivingWorldDefinitionRegistry.cpp:371-382`, `743-784`).

Messages are adequate for current automation, but a designer-facing validation
report with hundreds of assets needs to identify the exact property element
without parsing prose. Add structured field/index/source context before editor
validation UI becomes dependent on the current shape.

### Minor

#### MIN1. Sort comparators allocate strings repeatedly

Semantic and Primary Asset comparisons repeatedly call `ToString` inside sort
comparators (`LivingWorldDefinitionRegistry.cpp:17-35`, `226-237`), and the
diagnostic comparator constructs multiple strings per comparison
(`LivingWorldDefinitionDiagnostics.h:117-159`). This remains acceptable at the
projected counts because construction is activation-time O(N log N), but cached
canonical keys would reduce allocation spikes for large invalid content packs.

#### MIN2. The transient fixture's GC ownership is narrower than its comments imply

`FCompleteGraph` strongly roots one `UResourceDefinition` owner while most test
objects are raw pointers with that object as `Outer`
(`LivingWorldDefinitionRegistryTests.cpp:59-158`). The synchronous tests do not
yield or invoke GC, so they are safe today. Future latent/asynchronous loader
tests should use explicit strong roots or an `FGCObject` fixture rather than
assuming an Outer relationship alone is a reverse GC reference.

### Observations

- No dominant hidden O(N^2) path exists for the expected 500 Resources, 400
  Needs, 600 Goals, 2,000 Actions, and 800 Units. Category construction is
  O(N), sorting is O(N log N), and dependency checks are O(V+E) using temporary
  pointer sets.
- Derived-stat cycle reporting uses recursive DFS and `Stack.Find`, which can
  become quadratic for adversarial long-cycle graphs, but the expected Stat
  scale does not make this a near-term bottleneck
  (`LivingWorldDefinitionRegistry.cpp:598-679`).
- Arrays plus semantic maps deliberately hold two reflected references per
  definition. That memory cost is small relative to UObject/package overhead
  and buys appropriate runtime lookup performance.
- Adding Planning Facts, Buildings, Technologies, or other module-owned typed
  categories is additive but verbose: input, Content Set, registry array/map,
  accessors, build traits, validation, and tests all change. This is acceptable
  type safety for known LivingWorldSim categories; it is not an arbitrary
  third-party category-extension system.
- The approved optional reverse dependency graph is not present
  (`PrimaryAssetDiscoveryArchitecture.md:307-315`). That does not block the
  Asset Manager loader, but reverse indexes or compiled planner data should be
  decided before planner registry consumption begins, or broad queries such as
  Actions-by-Goal will continue scanning large collections.

## Architecture Compliance

| Contract area | Assessment | Evidence and disposition |
|---|---|---|
| Registry contains resolved definitions only | Compliant | Input and stored fields contain resolved typed pointers; no soft loading or lookup (`LivingWorldDefinitionRegistry.h:37-84`, `139-204`). |
| Registry performs no loading | Compliant | Registry implementation has no Asset Manager, Asset Registry, or streamable dependency (`LivingWorldDefinitionRegistry.cpp:1-13`). |
| Registry is immutable after construction | Questionable; correct before Phase 3B | Collections/maps are private, but const views expose mutable pointees (M3). |
| No Asset Manager/subsystem/world/simulation-state dependency | Compliant | Includes are definition-only; plain services have no Phase 3A pipeline references. |
| Registry is non-Blueprint | Compliant | Registry and input use `USTRUCT()` without `BlueprintType` (`LivingWorldDefinitionRegistry.h:37`, `93`). Diagnostics are intentionally Blueprint-readable values. |
| Content Set is vocabulary only | Compliant | Only nested sets and nine typed definition arrays exist (`LivingWorldContentSetDefinition.h:47-87`). |
| Discovery settings are configuration only | Compliant with metadata concern | One config soft-reference array and category override; no runtime reader (`LivingWorldDefinitionDiscoverySettings.h:9-34`). |
| Diagnostics are structured/reusable | Mostly compliant | Stable codes and context exist; exact field/index/source provenance is incomplete (MOD5). |
| Construction is transactional | Compliant | Candidate is committed only after error check (`LivingWorldDefinitionRegistry.cpp:985-986`, `1194-1206`). |
| Validation is deterministic | Non-compliant; correct before Phase 3B | Valid output ordering is deterministic; conflicting invalid input is encounter-order dependent (M1). |
| Activation identity/provenance | Non-compliant; correct before Phase 3B | Required type checking and stored provenance are absent; relaxed transient IDs are mishandled (M2). |
| Existing authored-value validation unified | Acceptable Phase 3A deferral, not acceptable for loader integration | Current behavior restriction explains temporary dual validators; consolidation remains required (MOD2). |
| Rule priority and territory semantic ID | Acceptable temporary deviation | Current classes lack `ExecutionPriority` and `TerritoryRulesId`; implementation documents lexical Rule ID and asset/object-name fallbacks (`04_ImplementationArchitecture.md:82-89`). Correct in the next schema phase before registry authority. |
| Asset bundle contract | Questionable; correct before loader work | Soft-reference schema is correct, but the shared bundle-name constant/test is absent (MOD3). |

## API Review

### Diagnostic API

The explicit numeric diagnostic codes are suitable for automation and should
remain append-only (`LivingWorldDefinitionDiagnostics.h:17-40`). Keeping
messages alongside machine-readable fields is appropriate. The public static
`Less` comparator is useful across loader, tests, and UI. Its current field set
needs extension for precise editor navigation and source provenance, but it
does not expose mutable global state.

### Build mode and input API

The two modes express the correct conceptual distinction. The input's public
mutable fields are appropriate for a temporary construction DTO, and typed
arrays make wrong UObject classes unrepresentable in normal C++. The relaxed
default is unsafe (MOD1), and the input lacks the per-object provenance needed
by the approved loader/registry contract (M2).

### Registry API

`IsValid`, `IsEmpty`, typed semantic lookup, active-root access, and one
transactional `Build` entry point are a compact, Unreal-idiomatic surface
(`LivingWorldDefinitionRegistry.h:98-137`). Lookup methods return const
pointers. No public map or mutation operation leaks out.

The collection element constness must be corrected (M3). Apart from that issue,
the API can survive future category additions without redesign: additions are
new typed arrays/maps/getters rather than changes to existing identities. The
API is intentionally not generic enough for external plugins to invent new
definition categories without a LivingWorldSim module update; that is consistent
with the approved typed architecture.

### Content Set and settings API

The Content Set schema is designer-facing, typed, compositional, and avoids
activation policy. The settings class exposes exactly one project-level root
list. Neither API overreaches into loading or simulation. Bundle naming and
metadata should be corrected before the loader depends on them (MOD3).

## Unreal Review

- `UPrimaryDataAsset` is appropriate for independently meaningful Content Sets.
- `TSoftObjectPtr` is appropriate for outer activation edges and avoids hard
  cooking/loading closure.
- Private `UPROPERTY(Transient)` arrays/maps are correct for GC once the
  registry is installed as a reachable subsystem `UPROPERTY`. A stack-local
  `USTRUCT` is not independently a GC root; current synchronous construction
  therefore correctly relies on caller/load-handle ownership until commit.
- Forward declarations in public headers keep definition implementation
  dependencies out of the registry header.
- `DeveloperSettings` is correctly a public module dependency because the
  exported public settings class derives from it (`LivingWorldSim.Build.cs:11`).
- `Config=Game`, `DefaultConfig`, and a `Plugins` category are suitable project
  settings conventions (`LivingWorldDefinitionDiscoverySettings.h:10-17`;
  `LivingWorldDefinitionDiscoverySettings.cpp:3-6`).
- The registry remains a non-Blueprint type; reflected diagnostics and Content
  Set data are Blueprint-readable where designer/UI access is useful.
- `AssetBundles` metadata belongs on the Primary Data Asset schema, not on the
  Developer Settings root list under standard Asset Manager behavior (MOD3).

## Registry Review

### Ownership and lifetime

- Definition references and semantic indexes are owned by the registry value.
- GC visibility is provided by private reflected arrays/maps when the value is
  itself a reachable reflected property.
- The future subsystem remains the correct installed-registry lifetime owner;
  Phase 3A intentionally does not integrate it.
- Diagnostics are caller-owned output values and contain soft identity/path
  context rather than strong references, so reports do not extend asset
  lifetime.
- Temporary collision maps, active sets, cycle state, and candidate registry
  live only for the synchronous build call.
- Transient input ownership remains the caller's responsibility; this is
  correct for a resolved-object seam but should be explicit in future loader
  and test fixtures.

### Internal organization and extension

The private typed array-plus-map organization is direct and reliable. Adding a
new known category is mechanically additive. The 1,208-line implementation is
already approaching the point where category-local validators or private traits
would improve synchronization, but introducing a generic public base class or
untyped registry would be contrary to the approved design. Any modularization
should remain implementation-private.

The registry naturally supports loader and shadow-mode membership after M1-M3
are addressed. Planner consumption should continue receiving focused existing
views/data rather than the entire registry, as required by the architecture.

## Validation Review

Identity, dependency closure, cycle detection, writer conflicts, territory
selection, and current Scenario closure belong at registry construction because
they determine whether the resolved set is internally usable. No simulation
algorithm or mutable-state behavior has leaked into these checks.

The primary design risk is synchronization. Schema fields are accessed directly
through a single large function, while older subsystem validation remains live.
As Action, Scenario, rules, territory, and future definition schemas evolve,
every authored reference/value needs one authoritative validation owner and a
focused test. The loader must call this construction path rather than add a
second graph validator, and `ValidateDefinitions` must eventually adapt the
same diagnostic results rather than continue as a second ruleset.

Scenario validation is deliberately partial in this phase and correctly avoids
rebuilding `LoadScenarioDefinition`. Full geography/state staging belongs to
transactional Scenario activation. The current closure checks are appropriate;
their missing negative branches are a test issue, not misplaced business logic.

## Test Review

The tests are isolated, transient, synchronous, and asset-manager independent.
They validate observable success/failure, registry contents, typed lookups, and
diagnostic codes rather than private map layout. The transactional test is
especially valuable because it guards preservation of a previously valid
registry (`LivingWorldDefinitionRegistryTests.cpp:682-700`).

Coverage is broad but shallow across several repeated branches (MOD4). The
largest omission is deterministic invalid-input output, which allowed M1 to
pass. Phase 3B should add table-driven tests for every semantic category and
dependency edge, plus stable diagnostic fingerprints for shuffled invalid
graphs. Loader/editor tests should remain separate; Phase 3A correctly did not
pretend transient tests validate Asset Manager discovery, cooking, or bundles.

## Scalability Review

### Construction

For the projected catalog sizes, construction is healthy:

- Identity collection/deduplication: expected O(N).
- Canonical category sorting: O(N log N).
- Dependency closure: expected O(V+E) using pointer sets.
- Semantic lookups after construction: expected O(1).
- Active Content Set ID deduplication and sorting: O(S log S).
- Memory: O(N+E), with arrays and maps holding duplicated pointer references.

Thousands of Content Sets are a future loader graph problem, not a registry
problem. That loader should use canonical ID maps and iterative graph traversal
with explicit cycle state; nothing in the current registry forces an O(S^2)
design.

### Runtime

The registry introduces no per-tick Asset Manager work. The main future runtime
question is reverse dependency access. If planner adapters repeatedly answer
Actions-by-Goal or similar questions by scanning 2,000 Actions for many Goals,
the approved reverse/compiled dependency representation should be added before
registry-backed planning becomes authoritative. This can be private derived
data and does not require making the public registry generic.

## Future Readiness

| Area | Readiness | Assessment |
|---|---|---|
| Asset Manager | Partial | Correctly isolated from the registry, but strict type/provenance/root validation and bundle contract must be completed first. |
| Async loader | Not ready for implementation | The resolved-object seam is good, but M1 and M2 would make loader conflicts non-reproducible and source-poor. |
| Shadow mode | Partial | Transactional build and explicit mode are strong; transient synthesized-ID handling must be fixed before comparing legacy graphs reliably. |
| Scenario activation | Partial | Roots and closure hooks exist. Strict root requirements, full staged Scenario validation, and later Scenario schema remain outstanding by design. |
| Planner consumption | Structurally ready | Typed const lookups are sound; collection pointee constness and reverse-query strategy should be settled first. |
| Marketplace content packs | Partial | Typed Content Sets and soft edges are the right model. Required Primary Asset types and source provenance must be enforceable across plugins. |
| Editor tooling | Partial | Stable codes and paths are a good base; exact field/index/source context is insufficient for polished navigation and conflict reports. |
| Future categories | Additively ready | Known categories can be added without changing existing APIs, but each requires explicit typed schema, storage, validation, and tests. |

## Recommended Phase 3B Changes

### Required before Phase 3B begins

1. Make conflict collection and diagnostics independent of input ordering,
   including deterministic representative selection and suppression or
   canonicalization of cascading errors.
2. Complete the build-mode contract:
   - validate the required Primary Asset type per category;
   - omit unusable transient IDs in `ExplicitResolvedObjects`;
   - define strict Scenario/Geography root requirements;
   - store Primary Asset/provenance information, including contributing Content
     Set sources needed by future diagnostics.
3. Replace collection accessors with a const-pointee API so callers cannot
   mutate semantic identity or dependency fields behind validated indexes.
4. Make production identity validation fail-safe by removing the relaxed public
   default or defaulting to `AssetManagerActivation`.
5. Add focused regression coverage for the four items above, especially
   reversed invalid graphs, same-named transient objects under different
   outers, wrong Primary Asset types, missing strict roots, and API immutability.

### Recommended while Phase 3B is still small

1. Establish one shared `Definitions` bundle-name contract and a reflection
   test for all Content Set soft-reference properties; remove ineffective bundle
   metadata from Developer Settings.
2. Define the single validation ownership path for existing authored-value
   rules before adding more schema. Do not add validation independently to the
   future loader.
3. Extend structured diagnostics with expected category/type, precise property
   element/index, and per-definition source Content Set context.
4. Expand dependency tests to every implemented edge and semantic-ID getter.
5. Decide whether reverse dependency indexes belong in the registry or in
   compiled planner input before planner registry consumption, without adding
   generic future-category placeholders.

### Optional improvements

- Cache canonical comparison strings/keys during construction if profiling
  shows activation-time allocation pressure for large content packs.
- Reserve temporary arrays/maps/sets from known input counts.
- Use explicitly GC-rooted fixtures for future latent or asynchronous tests.
- Split the large implementation into private category validators/traits once
  the next schemas are known; keep the public typed API unchanged.

## Final Recommendation

Request changes before merge approval. The implementation's overall direction
is correct and should be preserved. No redesign of the subsystem facade,
simulation state, plain services, Content Set concept, or typed registry is
recommended. Address M1-M3 and the associated tests now; the remaining
recommendations can be sequenced with Phase 3B as noted above.
