#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameplayTagContainer.h"
#include "Types/KnowledgeQueryTypes.h"
#include "Types/LivingWorldSimTypes.h"
#include "Types/SimulationSave.h"
#include "Data/ResourceDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/ActionDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Data/TraitRuleDefinition.h"
#include "Definitions/LivingWorldDefinitionActivationTypes.h"
#include "Definitions/LivingWorldDefinitionDiagnostics.h"
#include "Definitions/LivingWorldDefinitionRegistry.h"
#include "Simulation/HorizonPlanner.h"
#include "LivingWorldSimSubsystem.generated.h"

class FLivingWorldDefinitionLoader;
struct FLivingWorldDefinitionLoadResult;
struct FScenarioStagingDefinitions;

/** Fired once per ActivateScenario request that reaches a final status. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FLivingWorldScenarioActivationCompleted,
	FPrimaryAssetId, ScenarioId,
	ELivingWorldDefinitionActivationStatus, Status
);


UCLASS()
class LIVINGWORLDSIM_API ULivingWorldSimSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:

	/**
	 * Returns the authoritative runtime state owned by this subsystem.
	 *
	 * Callers receive a read-only reference. Simulation mutations remain
	 * controlled through the subsystem facade and focused domain services.
	 */
	const FLivingWorldSimulationState& GetSimulationState() const;

	virtual void Deinitialize() override;

	/**
	 * Activates a Scenario through Asset Manager and its Content Sets.
	 *
	 * Asynchronous. The loader builds a strict registry, then the whole
	 * Scenario start is staged in a copy of the current state. The registry
	 * becomes the simulation's active definitions and the state is committed
	 * together with it, only if every step succeeds. Any failure leaves both
	 * exactly as they were. There is no fallback to manual definitions.
	 *
	 * A newer request supersedes an unfinished one. Returns false only when
	 * the request could not be started; OnScenarioActivationCompleted still
	 * fires with Failed in that case.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Scenario")
	bool ActivateScenario(FPrimaryAssetId ScenarioId);

	/**
	 * ActivateScenario for a Scenario picked from an asset dropdown. The asset
	 * must live in a scanned Scenario folder so it has a Primary Asset ID.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Scenario",
		meta = (DisplayName = "Activate Scenario (Asset)"))
	bool ActivateScenarioAsset(TSoftObjectPtr<UScenarioDefinition> Scenario);

	/** Message of the first Error from the latest finished activation, or empty. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Scenario")
	FString GetFirstScenarioActivationError() const;

	/** Cancels an unfinished ActivateScenario request. Installed state is kept. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Scenario")
	void CancelScenarioActivation();

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Scenario")
	ELivingWorldDefinitionActivationStatus GetScenarioActivationStatus() const;

	/** Diagnostics from the latest ActivateScenario request that finished. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Scenario")
	TArray<FLivingWorldDefinitionDiagnostic> GetScenarioActivationDiagnostics() const;

	/** True once an ActivateScenario request has committed a registry and state. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Scenario")
	bool HasActiveScenarioRegistry() const;

	/** Scenario of the committed registry, or an invalid ID. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Scenario")
	FPrimaryAssetId GetActiveScenarioId() const;

	/**
	 * The registry the simulation reads (C++ only). Installed by the latest
	 * successful SetSimulationDefinitions or ActivateScenario.
	 */
	const FLivingWorldDefinitionRegistry& GetActiveDefinitionRegistry() const;

	/** Which call installed the active registry. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Definitions")
	ELivingWorldDefinitionSource GetActiveDefinitionSource() const;

	/**
	 * Diagnostics from the latest SetSimulationDefinitions call. It is strict:
	 * any Error here means the call was rejected and the previous definitions
	 * are still active.
	 */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Definitions")
	TArray<FLivingWorldDefinitionDiagnostic> GetManualDefinitionDiagnostics() const;

	UPROPERTY(BlueprintAssignable, Category = "Living World Sim|Scenario")
	FLivingWorldScenarioActivationCompleted OnScenarioActivationCompleted;

	/**
	 * C++ only (tests and tools). Stages a Scenario against the active
	 * definitions and commits it transactionally. Blueprints use ActivateScenario.
	 */
	bool LoadScenarioDefinition(const UScenarioDefinition* ScenarioDefinition);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Testing")
	void InitializeTestFactions();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Testing")
	void InitializeTestWorldState();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Testing")
	void InitializeTestUnitGroups();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Testing")
	void TestClaimFirstUnownedClearedSite();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	void RunDailySimulationTick();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	void RunMultipleDailySimulationTicks(int32 NumberOfDays);

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography")
	FWorldState GetSimulationWorldState() const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography")
	TArray<FRegionState> GetWorldRegions() const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography")
	TArray<FDistrictState> GetWorldDistricts() const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography")
	TArray<FSiteState> GetWorldSites() const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography")
	TArray<FSiteConnectionState> GetSiteConnections() const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography")
	bool LoadGeographyData(const FWorldGeographyData& GeographyData);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography")
	bool LoadGeographyDefinition(const UWorldGeographyDefinition* GeographyDefinition);

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography|Graph")
	TArray<FName> GetAdjacentSiteIds(FName SiteId) const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography|Graph")
	bool AreSitesAdjacent(FName FirstSiteId, FName SecondSiteId) const;

	UFUNCTION(BlueprintPure, Category = "Living World Sim|Geography|Graph")
	int32 GetSiteHopDistance(FName StartSiteId, FName GoalSiteId) const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography|Graph")
	bool FindShortestSitePath(
		FName StartSiteId,
		FName GoalSiteId,
		TArray<FName>& OutPath,
		float& OutTotalCost
	) const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography|Debug")
	void LogShortestSitePath(
		FName StartSiteId,
		FName GoalSiteId
	) const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography|Debug")
	void LogSiteGraphSummary() const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Scenario|Debug")
	void LogScenarioStartSummary() const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Geography|Debug")
	bool ValidateWorldGeography() const;

	/**
	 * Manual mode. Prefer ActivateScenario with Content Sets.
	 *
	 * Builds a registry from these arrays through the same strict validation
	 * as ActivateScenario and installs it as the simulation's definitions.
	 * Empty array slots are ignored. If validation fails, nothing changes:
	 * the previous definitions stay active and the errors are logged and
	 * available from GetManualDefinitionDiagnostics. Array order never matters.
	 * The planning horizon is applied either way.
	 *
	 * C++ only since Stage 6 (tests and tools). Blueprints use ActivateScenario.
	 */
	void SetSimulationDefinitions(
		const TArray<UResourceDefinition*>& InResources,
		const TArray<UNeedDefinition*>& InNeeds,
		const TArray<UGoalDefinition*>& InGoals,
		const TArray<UActionDefinition*>& InActions,
		const TArray<UUnitDefinition*>& InUnits,
		const TArray<UStatDefinition*>& InStats,
		const TArray<USimulationRuleDefinition*>& InRules,
		UTerritoryControlRulesDefinition* InTerritoryControlRules,
		const TArray<UEvaluationRuleDefinition*>& InEvaluationRules,
		int32 InPlanningHorizonTicks,
		const TArray<UTraitDefinition*>& InTraits = {},
		const TArray<UTraitPackageDefinition*>& InTraitPackages = {},
		const TArray<UTraitRuleDefinition*>& InTraitRules = {}
	);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Planning")
	void SetHorizonPlannerSettings(
		int32 InPlanningHorizonTicks,
		int32 InMaxCandidatePlans,
		int32 InMaxBranchingActions,
		int32 InMaxActionsPerPlan
	);

	/**
	 * Time discount and plan-commitment settings for the horizon planner.
	 * Changing them drops every faction's committed plan.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Planning")
	void SetHorizonPlanCommitmentSettings(
		float InDayDiscountFactor,
		bool bInEnablePlanCommitment,
		float InReplanNeedChangeThreshold,
		float InReplanScoreScaleChangeThreshold = 0.01f
	);

	/**
	 * Drops every faction's committed plan and remembered unit conversions, so
	 * each one plans afresh on its next day.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Planning")
	void ClearPlanCommitments();

	/** The committed plan the daily simulation holds for a faction, or null. C++ only. */
	const FHorizonPlanCommitment* FindPlanCommitment(FName FactionId) const;

	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Logging")
	void SetSimulationLoggingSettings(
		bool bInLogSimulationSummary,
		bool bInLogPlanningSummary,
		bool bInLogPlanningDetails,
		bool bInLogEvaluationDetails,
		bool bInLogResourceDetails,
		bool bInLogWorldStateSummaries
	);

	/**
	 * Logs what every faction believes, once a day after observing and sharing:
	 * each report it holds and which reports decide each belief. Off by default.
	 * Prints nothing in a scenario with knowledge off.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Logging")
	void SetKnowledgeBookLogging(bool bInLogKnowledgeBooks);

	/**
	 * Logs what one faction believes right now, or every faction if FactionId is
	 * None. Works whether or not the daily log is on.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Logging")
	void LogKnowledgeBook(FName FactionId) const;

	// What factions know. Every answer comes from one faction's own reports and state, so it
	// never contains hidden units or another faction's real amounts. Answers are copies.

	/**
	 * What a faction believes about one fact, and how far it trusts that today. Of a
	 * measurement and an announcement it gives the more trusted one. A faction holds no
	 * reports about its own amounts, because it simply knows them.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge", meta = (ExpandEnumAsExecs = "ReturnValue"))
	EKnowledgeAnswer TryGetBelief(
		FName ObserverId,
		const FFactKey& Key,
		FKnowledgeReport& OutReport,
		float& OutConfidence
	) const;

	/**
	 * Every report a faction holds about one subject, or all of them if About has no ID.
	 * Sorted, and empty when there is none.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	TArray<FKnowledgeBelief> GetBeliefs(FName ObserverId, const FSubjectRef& About) const;

	/** The measured and the announced version of one amount, with where each comes from. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FMetricEvidence GetMetricEvidence(FName ObserverId, const FFactKey& Key) const;

	/** What an evaluation rule concludes for a faction today, and from which reports. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FKnowledgeEvaluation GetEvaluationEvidence(FName ObserverId, FName RuleId) const;

	/** How much of what a knowledge need counts is known, out of what the faction could find out. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FKnowledgeCoverage GetKnowledgeCoverage(FName ObserverId, FName NeedId) const;

	/** The sites a faction knows a way to, and which of them it could still survey. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FKnownFrontier GetKnownFrontier(FName ObserverId) const;

	/** Whom a faction could investigate, where it would look, and what it holds already. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FInvestigationTargets GetInvestigationTargets(FName ObserverId) const;

	/**
	 * Unfinished work on ways out, an owner, a kind of faction or an amount. Never on
	 * finding units: any answer would say whether somebody hides there.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	FDiscoveryProgress GetDiscoveryProgress(FName ObserverId, const FFactKey& Key) const;

	/**
	 * Gives a faction a report about a fact the scenario declares, for example that a permit
	 * was granted. It reads it the next morning, and may tell others from the day after.
	 * This is the game speaking, so call it from trusted code only.
	 *
	 * Refused for built-in facts and for anything a starting report could not say. OutError
	 * then says why, and nothing has changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	bool SubmitObservation(FName ObserverId, const FKnowledgeSeed& Seed, FString& OutError);

	/**
	 * Tells the simulation that a contact was made: a talk, a battle, a questioned prisoner,
	 * a searched camp. This is the one place where the game's own systems do that. The next
	 * morning ObserverId knows who TargetId is, and everything it had noted about the unknown
	 * group belongs to that faction from then on. If the others noticed, they know ObserverId
	 * as well.
	 *
	 * Takes the real faction, so it is for trusted code only: never pass on what it was
	 * called with to anything that plays a faction. How well a name is guarded does not
	 * matter here, that was for the calling system to decide. Nothing else follows from it:
	 * no losses, no prisoners, no change of mood.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Knowledge")
	bool ReportContact(FName ObserverId, FName TargetId, bool bNoticed, float Reliability, FString& OutError);

	/** Whether an ID from a faction's knowledge stands for a group it cannot name. */
	UFUNCTION(BlueprintPure, Category = "Living World Sim|Knowledge")
	static bool IsUnknownGroup(FName SubjectId);

	// Traits. An actor is a faction (kind Faction and its ID) or anybody added below. Changes
	// count from the next decision on. A refused one changes nothing, and OutError says why.

	/**
	 * Gives an actor a trait of its own, or gives it afresh if SourceId already gave it. It lasts
	 * as long as the trait's asset says. SourceId is any name for where it comes from. Traits
	 * from different sources add up.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool SetPersonalTrait(const FTraitActor& Actor, FName TraitId, FName SourceId, float Strength, FString& OutError);

	/**
	 * Gives an actor a trait of its own for a number of simulated days, starting with the next
	 * one. It is gone on the morning after the last. 0 is as long as the trait's asset says. If
	 * SourceId gave it before, the asset's WhenGivenAgain decides what becomes of both.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool GrantTrait(
		const FTraitActor& Actor, FName TraitId, FName SourceId, float Strength, int32 Days, FString& OutError);

	/** Takes back what one source gave, or what was kept from a package if SourceId is its ID. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool RemovePersonalTrait(const FTraitActor& Actor, FName TraitId, FName SourceId, FString& OutError);

	/**
	 * Makes an issuer hand out the package of an asset. If it already does, this sets the
	 * contents back to the asset's for everybody who receives it. An empty issuer is the scenario.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool PublishTraitPackage(const FTraitActor& Issuer, const UTraitPackageDefinition* Package, FString& OutError);

	/**
	 * The same with contents the game decides. An existing package is revised for everybody who
	 * receives it at once. PackageId needs no asset.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool PublishTraitPackageContents(
		const FTraitActor& Issuer, FName PackageId, const TArray<FTraitGrant>& Traits, FString& OutError);

	/** Lets an actor receive a published package, always as it is at the time and without end. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool AttachTraitPackage(const FTraitActor& Actor, const FTraitActor& Issuer, FName PackageId, FString& OutError);

	/**
	 * The same for a number of simulated days, starting with the next one, also for somebody who
	 * receives it already. 0 is without end.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool AttachTraitPackageForDays(
		const FTraitActor& Actor, const FTraitActor& Issuer, FName PackageId, int32 Days, FString& OutError);

	/** Ends that for this one actor. The package says what it keeps, until it joins again. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool DetachTraitPackage(const FTraitActor& Actor, const FTraitActor& Issuer, FName PackageId, FString& OutError);

	/** Adds somebody who is no faction, for example a person or an organization. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool AddTraitActor(const FTraitActor& Actor, const TArray<FTraitBaseValue>& BaseValues, FString& OutError);

	/** Removes an added actor and its traits. Others leave the packages it issued. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool RemoveTraitActor(const FTraitActor& Actor, FString& OutError);

	/**
	 * Runs the scenario's formulas now, for one actor or, if it is empty, for everybody. Call
	 * it after something they read has changed. It happens every morning anyway.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	bool RefreshBaseValues(const FTraitActor& Actor, FString& OutError);

	/** The actor's value with its traits. This is the number decisions use. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	float GetEffectiveValue(const FTraitActor& Actor, FGameplayTag Target) const;

	/** What the actor's traits make of a base value of yours. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	float GetModifiedValue(const FTraitActor& Actor, FGameplayTag Target, float BaseValue) const;

	/** How GetEffectiveValue comes about. For designers, never for anything that plays a faction. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	FTraitBreakdown GetTraitBreakdown(const FTraitActor& Actor, FGameplayTag Target) const;

	/**
	 * What the actor expects the value to be, starting with tomorrow, as its own planning sees
	 * it: known endings and fading happen, and its circumstances stay as they were this morning.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	TArray<float> GetTraitForecast(const FTraitActor& Actor, FGameplayTag Target, int32 Days = 7) const;

	/** Logs the same, one line a day. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Living World Sim|Traits")
	void LogTraitForecast(const FTraitActor& Actor, FGameplayTag Target, int32 Days = 7) const;

	/** How far each of the scenario's rules that apply to the actor has counted. For designers. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Traits")
	TArray<FTraitRuleProgress> GetTraitExposure(const FTraitActor& Actor) const;

	/** Logs every value of one actor with its breakdown, or everybody's if it is empty. */
	// Not pure: Actor is a reference, which counts as an output, so this const function would
	// become a node without execution pins that nothing ever runs.
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Living World Sim|Traits")
	void LogTraits(const FTraitActor& Actor) const;

	/**
	 * Copies the running simulation into OutSave, to be stored with the game's own save.
	 * Call it between days. False when no scenario is running.
	 *
	 * Planner and logging settings are not part of it: the game sets those itself.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Save")
	bool SaveSimulation(FLivingWorldSimulationSave& OutSave) const;

	/**
	 * Continues a saved simulation exactly where it was. Its scenario must be active, so
	 * call ActivateScenario with Save.ScenarioAssetId and wait for it to complete.
	 *
	 * Apply planner settings before this, not after: changing some of them drops the plans
	 * that were just restored. If the save does not fit the active content, OutError says
	 * why and nothing changes.
	 */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim|Save")
	bool RestoreSimulation(const FLivingWorldSimulationSave& Save, FString& OutError);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	void ValidateDefinitions();

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	void ApplySimulationRulesForFaction(FFactionInstanceState& Faction, ESimulationRuleTiming Timing);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	FFactionActionPlan GenerateGreedyActionPlan(const FFactionInstanceState& Faction);

	/** Stateless horizon plan: always searches and never touches plan commitments. */
	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	FFactionActionPlan GenerateHorizonActionPlan(const FFactionInstanceState& Faction);

	/**
	 * Horizon plan for the faction's next simulated day, following and updating
	 * its committed plan. Used by the daily simulation; each call advances the
	 * commitment by one day. C++ only.
	 */
	FFactionActionPlan GenerateCommittedHorizonActionPlan(const FFactionInstanceState& Faction);

	UFUNCTION(BlueprintCallable, Category = "Living World Sim")
	void ExecuteActionPlan(FFactionInstanceState& Faction, const FFactionActionPlan& Plan);

private:

	UPROPERTY(VisibleAnywhere, Category = "Living World Sim|State")
	FLivingWorldSimulationState SimulationState;

	/** The scenario SimulationState was started from. A save must return to the same one. */
	FName LoadedScenarioId = NAME_None;
	FPrimaryAssetId LoadedScenarioAssetId;

	void RememberScenario(const UScenarioDefinition& Scenario);

	/** The faction asked about, or null with the reason why there is no answer. */
	const FFactionInstanceState* FindObserver(FName ObserverId, EKnowledgeAnswer& OutAnswer) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UResourceDefinition>> ResourceDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNeedDefinition>> NeedDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UGoalDefinition>> GoalDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActionDefinition>> ActionDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UUnitDefinition>> UnitDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStatDefinition>> StatDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USimulationRuleDefinition>> SimulationRuleDefinitions;

	UPROPERTY(Transient)
	TObjectPtr<UTerritoryControlRulesDefinition> TerritoryControlRules = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UEvaluationRuleDefinition>>
		EvaluationRuleDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTraitDefinition>> TraitDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTraitPackageDefinition>> TraitPackageDefinitions;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTraitRuleDefinition>> TraitRuleDefinitions;

	/** The running scenario's formulas. */
	UPROPERTY(Transient)
	TArray<FBaseValueRule> BaseValueFormulas;

	/** The running scenario's rules, and whom they apply to. */
	UPROPERTY(Transient)
	TArray<FTraitRuleRow> TraitRules;

	/** While set, traits can be read but not changed. */
	bool bRunningBaseFormulas = false;

	bool CanChangeTraits(FString& OutError) const;
	bool CheckTraitActor(const FTraitActor& Actor, FString& OutError) const;

	/** Records what the formulas return for one actor, or for everybody if it is empty. */
	void RunBaseFormulas(const FTraitActor& Only);

	/** Right after a scenario has started: its formulas, and notes about traits that do nothing. */
	void StartScenarioTraits(const UScenarioDefinition& Scenario);

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning",
		meta = (ClampMin = "1", UIMin = "1", DisplayName = "Planning Horizon Ticks"))
	int32 PlanningHorizonTicks = 3;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "1", UIMin = "1", DisplayName = "Max Candidate Plans"))
	int32 HorizonPlannerMaxCandidatePlans = 1024;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "1", UIMin = "1", DisplayName = "Max Branching Actions"))
	int32 HorizonPlannerMaxBranchingActions = 4;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "1", UIMin = "1", DisplayName = "Max Actions Per Plan"))
	int32 HorizonPlannerMaxActionsPerPlan = 3;

	/** Weight of each later planned day relative to the one before it (1 = no time discount). */
	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "0.01", ClampMax = "1.0", UIMin = "0.01", UIMax = "1.0"))
	float HorizonPlannerDayDiscountFactor = 0.9f;

	/** Factions keep their multi-day plan and only replan when it runs out, fails, or the world changes. */
	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon")
	bool bEnablePlanCommitment = true;

	/** Relative need drift from the committed plan's forecast that triggers a replan. */
	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "0.0", UIMin = "0.0"))
	float ReplanNeedChangeThreshold = 0.25f;

	/** Relative change of what curiosity makes a knowledge need count that triggers a replan. */
	UPROPERTY(EditAnywhere, Category = "Living World Sim|Planning|Horizon",
		meta = (ClampMin = "0.0", UIMin = "0.0"))
	float ReplanScoreScaleChangeThreshold = 0.01f;

	/** Committed multi-day plans by faction id, advanced one day per daily tick. */
	TMap<FName, FHorizonPlanCommitment> PlanCommitments;

	/** Recent unit-conversion decisions by faction id, used to price reversals. */
	TMap<FName, TArray<FLivingWorldRecordedConversion>> ConversionMemory;

	void RecordConversionDecisions(
		const FFactionInstanceState& Faction,
		const FFactionActionPlan& Plan
	);

	FHorizonPlannerInput MakeHorizonPlannerInput(const FFactionInstanceState& Faction) const;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogSimulationSummary = true;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogPlanningSummary = true;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogPlanningDetails = false;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogEvaluationDetails = false;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogResourceDetails = false;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogWorldStateSummaries = false;

	UPROPERTY(EditAnywhere, Category = "Living World Sim|Logging")
	bool bLogKnowledgeBooks = false;

	/** The manual arrays as Scenario staging inputs (legacy load path). */
	FScenarioStagingDefinitions MakeLegacyStagingDefinitions() const;

	// Stage 4 transactional Scenario activation.

	/**
	 * The simulation's active definitions (Stage 5). The typed definition
	 * arrays above are a read cache refreshed from it in canonical order on
	 * every install; nothing else writes them. Stage 6 removes the cache.
	 */
	UPROPERTY(Transient)
	FLivingWorldDefinitionRegistry ActiveDefinitionRegistry;

	ELivingWorldDefinitionSource ActiveDefinitionSource =
		ELivingWorldDefinitionSource::None;

	UPROPERTY(Transient)
	TArray<FLivingWorldDefinitionDiagnostic> ManualDefinitionDiagnostics;

	/** Installs a valid registry and refreshes the definition cache from it. */
	void InstallDefinitionRegistry(
		const FLivingWorldDefinitionRegistry& Registry,
		ELivingWorldDefinitionSource Source
	);

	/** Strict manual-mode registration behind SetSimulationDefinitions. */
	void RegisterManualDefinitions(
		const TArray<UResourceDefinition*>& InResources,
		const TArray<UNeedDefinition*>& InNeeds,
		const TArray<UGoalDefinition*>& InGoals,
		const TArray<UActionDefinition*>& InActions,
		const TArray<UUnitDefinition*>& InUnits,
		const TArray<UStatDefinition*>& InStats,
		const TArray<USimulationRuleDefinition*>& InRules,
		UTerritoryControlRulesDefinition* InTerritoryControlRules,
		const TArray<UEvaluationRuleDefinition*>& InEvaluationRules,
		const TArray<UTraitDefinition*>& InTraits,
		const TArray<UTraitPackageDefinition*>& InTraitPackages,
		const TArray<UTraitRuleDefinition*>& InTraitRules
	);

	UPROPERTY(Transient)
	TArray<FLivingWorldDefinitionDiagnostic> ScenarioActivationDiagnostics;

	ELivingWorldDefinitionActivationStatus ScenarioActivationStatus =
		ELivingWorldDefinitionActivationStatus::Inactive;

	uint64 LastScenarioActivationToken = 0;
	uint64 ActiveScenarioActivationToken = 0;
	TSharedPtr<FLivingWorldDefinitionLoader> ActiveScenarioLoader;

	void HandleScenarioActivationLoadComplete(
		const FLivingWorldDefinitionLoadResult& Result
	);

	void FinishScenarioActivation(
		FPrimaryAssetId ScenarioId,
		ELivingWorldDefinitionActivationStatus Status,
		TArray<FLivingWorldDefinitionDiagnostic>&& Diagnostics
	);

#pragma region Helper Functions

	// Action effects.
	bool CanAffordActionWithResources(
		const UActionDefinition* ActionDef,
		const TArray<FResourceState>& SimulatedResources
	) const;

	void ApplyActionCostsToResources(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges = true
	) const;

	void ApplyActionReservationsToResources(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges = true
	) const;

	void ApplyActionOutputsToResources(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& Resources,
		bool bLogChanges = true
	) const;

	void ApplyActionToResourceSnapshot(
		const UActionDefinition* ActionDef,
		TArray<FResourceState>& SimulatedResources
	) const;

	void ApplyActionUnitConversions(
		const UActionDefinition* ActionDef,
		FFactionInstanceState& Faction
	);

	// Evaluation.
	void EvaluateFactionEvaluationRules(
		FFactionInstanceState& Faction
	);

	/** Today's passive observation for every faction. Used only when knowledge is on. */
	void ObserveWorldForAllFactions();

	/** The evaluation used when knowledge is on: reads only the faction's own reports. */
	void EvaluateBeliefsForFaction(FFactionInstanceState& Faction) const;

	/** Belief outputs for today and the next DaysAhead days. Empty when knowledge is off. */
	TArray<FBeliefForecastDay> MakeBeliefForecast(
		const FFactionInstanceState& Faction,
		int32 DaysAhead
	) const;

	/** What the faction could survey, from its own book and state. Empty when knowledge is off. */
	FExplorationView MakeExplorationView(const FFactionInstanceState& Faction, int32 DaysAhead = 0) const;

	/** How many days ahead a plan can look: to the report of a job started on its last day. */
	int32 GetPlannedDaysAhead() const;

	/** Writes how much the faction knows, and how much it could, for its knowledge needs. */
	void UpdateExplorationNeeds(FFactionInstanceState& Faction) const;

	void RefreshDailyCapacityResources(FFactionInstanceState& Faction);

	void EvaluateNeedsForResources(
		TArray<FFactionNeedState>& Needs,
		TArray<FResourceState>& Resources
	) const;

	/** Samples each need's tracked resource once per day and updates whether its income is stable. */
	void UpdateNeedIncomeHistory(FFactionInstanceState& Faction) const;

	void EvaluateGoalsForNeeds(
		TArray<FFactionGoalState>& Goals,
		const TArray<FFactionNeedState>& Needs
	) const;

	void EvaluateActionsForGoals(
		TArray<FFactionActionState>& Actions,
		const TArray<FFactionGoalState>& Goals
	) const;

	void LogPrePlanningThreatDiagnostic(
		const FFactionInstanceState& Faction
	) const;

	// Units and derived stats.
	FWorldUnitGroupState CreateUnitGroup(
		const FName& OwningFactionId,
		const FName& UnitTypeId,
		float Count,
		const FName& CurrentSiteId
	);

	bool DoesFactionMeetUnitRequirements(
		const FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef
	) const;

	bool CanFactionApplyUnitConversions(
		const FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef
	) const;

	bool AssignUnitsForAction(
		FFactionInstanceState& Faction,
		const UActionDefinition* ActionDef,
		TArray<FAssignedUnitAmount>& OutAssignedUnits
	);

	void ReleaseAssignedUnits(
		const FName& FactionId,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	);

	void ApplyAssignedUnitConversions(
		const FName& FactionId,
		const TArray<FAssignedUnitAmount>& AssignedUnits
	);

	bool AssignUnitsForActionToUnitGroups(
		const FName& FactionId,
		TArray<FWorldUnitGroupState>& AvailableGroups,
		const UActionDefinition* ActionDef,
		TArray<FAssignedUnitAmount>& OutAssignedUnits
	);

	float EvaluateDerivedStatFromUnits(
		const FName& FactionId,
		const FDerivedStatRule& Rule
	) const;

	float EvaluateFactionDerivedStat(
		const FName& FactionId,
		const UStatDefinition* StatDef
	) const;

	bool DoesResourceHaveDerivedStat(
		const FName& ResourceId
	) const;

	void SyncDerivedStatsToFactionResources(
		FFactionInstanceState& Faction
	);

	float GetReservedResourceAmountForFaction(
		const FFactionInstanceState& Faction,
		const FName& ResourceId
	) const;

	UUnitDefinition* FindUnitDefinitionById(
		const FName& UnitTypeId
	) const;

	bool UnitDefinitionHasTag(
		const UUnitDefinition* UnitDef,
		const FGameplayTag& UnitTag
	) const;

	FWorldUnitGroupState* FindCompatibleUnitGroup(
		const FName& FactionId,
		const FName& UnitTypeId,
		const FName& SiteId
	);

	bool AddOrMergeUnitGroup(
		const FName& FactionId,
		const FName& UnitTypeId,
		float Count,
		const FName& SiteId
	);

	bool RemoveFactionUnitsByType(
		const FName& FactionId,
		const FName& UnitTypeId,
		float Count
	);

	bool ConvertFactionUnits(
		const FName& FactionId,
		const FName& FromUnitTypeId,
		const FName& ToUnitTypeId,
		float Count
	);

	float GetFactionUnitCountByTag(
		const FName& FactionId,
		const FGameplayTag& UnitTag
	) const;

	float GetFactionUnitCountAtSiteByTag(
		const FName& FactionId,
		const FName& SiteId,
		const FGameplayTag& UnitTag
	) const;

	float GetFactionAttackStrength(
		const FName& FactionId
	) const;

	float GetFactionDefenseStrength(
		const FName& FactionId
	) const;

	float GetFactionAttackStrengthAtSite(
		const FName& FactionId,
		const FName& SiteId
	) const;

	float GetFactionDefenseStrengthAtSite(
		const FName& FactionId,
		const FName& SiteId
	) const;

	const UStatDefinition* FindStatDefinitionById(
		const FName& StatId
	) const;

	float GetUnitStatValue(
		const UUnitDefinition* UnitDef,
		const UStatDefinition* StatDef
	) const;

	float GetUnitStatValueById(
		const UUnitDefinition* UnitDef,
		const FName& StatId
	) const;

	void RecalculateUnitGroupStats(
		FWorldUnitGroupState& Group
	);

	// Runtime action execution.
	void ProgressActiveActionsForFaction(FFactionInstanceState& Faction);

	// Site resources.
	FSiteResourceState* FindSiteResource(
		const FName& SiteId,
		const FName& ResourceId
	);

	const FSiteResourceState* FindSiteResource(
		const FName& SiteId,
		const FName& ResourceId
	) const;

	bool ModifySiteResource(
		const FName& SiteId,
		const FName& ResourceId,
		float DeltaAmount
	);

	bool HarvestSiteResource(
		const FName& FactionId,
		const FName& SiteId,
		const FName& ResourceId,
		float Amount
	);

	void RegenerateSiteResources();

	void LogSiteResourceSummary() const;

	// Faction resources.
	FResourceState* FindResourceState(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	const FResourceState* FindResourceState(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	FResourceState* FindOrAddResourceState(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	float GetResourceAmount(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	float GetDesiredResourceAmount(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	float GetResourcePressure(
		const FFactionInstanceState& Faction,
		const UResourceDefinition* Resource
	) const;

	void SetResourceAmount(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource,
		float NewAmount
	) const;

	void ModifyResourceAmount(
		FFactionInstanceState& Faction,
		const UResourceDefinition* Resource,
		float Delta
	) const;

	FResourceState* FindFactionResource(
		const FName& FactionId,
		const FName& ResourceId
	);

	const FResourceState* FindFactionResource(
		const FName& FactionId,
		const FName& ResourceId
	) const;

	bool ModifyFactionResource(
		const FName& FactionId,
		const FName& ResourceId,
		float DeltaAmount
	);

	// Id generation.
	FName GenerateFactionId(const FName& FactionType);
	FName GenerateRegionId();
	FName GenerateDistrictId();
	FName GenerateSiteId();
	FName GenerateUnitGroupId();

	// Territory and geography.
	FSiteState* FindSite(
		const FName& SiteId);

	const FSiteState* FindSite(
		const FName& SiteId) const;

	bool IsSiteClaimable(const FSiteState& Site) const;

	bool ClaimSiteForFaction(
		const FName& SiteId,
		const FName& FactionId
	);

	bool CanFactionUseSite(
		const FName& FactionId,
		const FName& SiteId
	) const;

	FRegionState* GetRegionById(const FName& RegionId);

	FDistrictState* GetDistrictById(const FName& DistrictId);

	FSiteState* GetSiteById(const FName& SiteId);

	void RecalculateDistrictControl(FDistrictState& District);

	void RecalculateRegionControl(FRegionState& Region);

	void RecalculateAllTerritoryControl();

	void LogUnitGroupSummary() const;

	void LogFactionUnitSummary(
		const FFactionInstanceState& Faction
	) const;

#pragma endregion Helper Functions

};
