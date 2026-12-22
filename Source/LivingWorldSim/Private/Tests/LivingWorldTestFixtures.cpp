#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/LivingWorldTestFixtures.h"

#include "Data/ScenarioDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Simulation/ActionExecutor.h"
#include "Simulation/HorizonPlanner.h"

namespace LivingWorldTestFixtures
{
	template <typename TObjectType>
	TObjectType* NewTransientDefinition(UObject* Outer)
	{
		return NewObject<TObjectType>(Outer, NAME_None, RF_Transient);
	}
}

FLivingWorldPlannerTestFixture::FLivingWorldPlannerTestFixture()
	: Subsystem(NewObject<ULivingWorldSimSubsystem>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient
	))
{
	Subsystem->SetSimulationLoggingSettings(
		false,
		false,
		false,
		false,
		false,
		false
	);
}

UResourceDefinition* FLivingWorldPlannerTestFixture::AddResource(
	FName ResourceId,
	float MinValue,
	float MaxValue
)
{
	UResourceDefinition* Resource =
		LivingWorldTestFixtures::NewTransientDefinition<UResourceDefinition>(
			Subsystem.Get()
		);

	Resource->ResourceId = ResourceId;
	Resource->DisplayName = FText::FromName(ResourceId);
	Resource->MinValue = MinValue;
	Resource->MaxValue = MaxValue;
	Resources.Add(Resource);
	return Resource;
}

UNeedDefinition* FLivingWorldPlannerTestFixture::AddNeed(
	FName NeedId,
	UResourceDefinition* TrackedResource,
	UResourceDefinition* BaselineResource,
	float DesiredCoverageRatio,
	float NeedScoreScale
)
{
	UNeedDefinition* Need =
		LivingWorldTestFixtures::NewTransientDefinition<UNeedDefinition>(
			Subsystem.Get()
		);

	Need->NeedId = NeedId;
	Need->DisplayName = FText::FromName(NeedId);
	Need->TrackedResource = TrackedResource;
	Need->BaselineResource = BaselineResource;
	Need->DesiredCoverageRatio = DesiredCoverageRatio;
	Need->NeedScoreScale = NeedScoreScale;
	Needs.Add(Need);
	return Need;
}

UGoalDefinition* FLivingWorldPlannerTestFixture::AddGoal(
	FName GoalId,
	UNeedDefinition* RelevantNeed,
	float UtilityWeight
)
{
	UGoalDefinition* Goal =
		LivingWorldTestFixtures::NewTransientDefinition<UGoalDefinition>(
			Subsystem.Get()
		);

	Goal->GoalId = GoalId;
	Goal->DisplayName = FText::FromName(GoalId);
	Goal->UtilityWeight = UtilityWeight;

	if (RelevantNeed)
	{
		Goal->RelevantNeeds.Add(RelevantNeed);
	}

	Goals.Add(Goal);
	return Goal;
}

UActionDefinition* FLivingWorldPlannerTestFixture::AddAction(
	FName ActionId,
	UGoalDefinition* Goal,
	int32 DurationDays
)
{
	UActionDefinition* Action =
		LivingWorldTestFixtures::NewTransientDefinition<UActionDefinition>(
			Subsystem.Get()
		);

	Action->ActionId = ActionId;
	Action->DisplayName = FText::FromName(ActionId);
	Action->LinkedGoal = Goal;
	Action->DurationDays = DurationDays;
	Action->MinimumPlanScore = 0.01f;

	if (Goal)
	{
		FActionGoalInfluence Influence;
		Influence.Goal = Goal;
		Influence.Weight = 1.0f;
		Action->GoalInfluences.Add(Influence);
	}

	Actions.Add(Action);
	return Action;
}

UStatDefinition* FLivingWorldPlannerTestFixture::AddStat(FName StatId)
{
	UStatDefinition* Stat =
		LivingWorldTestFixtures::NewTransientDefinition<UStatDefinition>(
			Subsystem.Get()
		);

	Stat->StatId = StatId;
	Stat->DisplayName = FText::FromName(StatId);
	Stats.Add(Stat);
	return Stat;
}

UUnitDefinition* FLivingWorldPlannerTestFixture::AddUnit(
	FName UnitTypeId,
	UStatDefinition* Stat,
	float StatValue
)
{
	UUnitDefinition* Unit =
		LivingWorldTestFixtures::NewTransientDefinition<UUnitDefinition>(
			Subsystem.Get()
		);

	Unit->UnitTypeId = UnitTypeId;
	Unit->DisplayName = FText::FromName(UnitTypeId);

	if (Stat)
	{
		FStatValue Value;
		Value.Stat = Stat;
		Value.Value = StatValue;
		Unit->UnitStats.Add(Value);
	}

	Units.Add(Unit);
	return Unit;
}

void FLivingWorldPlannerTestFixture::AddCost(
	UActionDefinition* Action,
	UResourceDefinition* Resource,
	float Amount
)
{
	FResourceAmount Cost;
	Cost.Resource = Resource;
	Cost.Amount = Amount;
	Action->ResourceCosts.Add(Cost);
}

void FLivingWorldPlannerTestFixture::AddReservation(
	UActionDefinition* Action,
	UResourceDefinition* Resource,
	float Amount
)
{
	FResourceAmount Reservation;
	Reservation.Resource = Resource;
	Reservation.Amount = Amount;
	Action->ResourceReservations.Add(Reservation);
}

void FLivingWorldPlannerTestFixture::AddOutput(
	UActionDefinition* Action,
	UResourceDefinition* Resource,
	float Amount
)
{
	FResourceAmount Output;
	Output.Resource = Resource;
	Output.Amount = Amount;
	Action->ResourceOutputs.Add(Output);
}

void FLivingWorldPlannerTestFixture::AddUnitStatRequirement(
	UActionDefinition* Action,
	UStatDefinition* Stat,
	float RequiredAmount
)
{
	FUnitStatRequirement Requirement;
	Requirement.RequiredStat = Stat;
	Requirement.RequiredAmount = RequiredAmount;
	Action->UnitStatRequirements.Add(Requirement);
}

void FLivingWorldPlannerTestFixture::CommitDefinitions(
	int32 InHorizonTicks,
	int32 InMaxCandidatePlans,
	int32 InMaxBranchingActions,
	int32 InMaxActionsPerPlan
)
{
	HorizonTicks = InHorizonTicks;
	MaxCandidatePlans = InMaxCandidatePlans;
	MaxBranchingActions = InMaxBranchingActions;
	MaxActionsPerPlan = InMaxActionsPerPlan;

	TArray<USimulationRuleDefinition*> Rules;
	TArray<UEvaluationRuleDefinition*> EvaluationRules;

	Subsystem->SetSimulationDefinitions(
		Resources,
		Needs,
		Goals,
		Actions,
		Units,
		Stats,
		Rules,
		nullptr,
		EvaluationRules,
		InHorizonTicks
	);

	Subsystem->SetHorizonPlannerSettings(
		InHorizonTicks,
		InMaxCandidatePlans,
		InMaxBranchingActions,
		InMaxActionsPerPlan
	);
}

FFactionInstanceState FLivingWorldPlannerTestFixture::MakeFaction(
	FName FactionId
) const
{
	FFactionInstanceState Faction;
	Faction.FactionId = FactionId;
	Faction.FactionType = TEXT("Test");
	Faction.FactionName = FactionId.ToString();
	return Faction;
}

void FLivingWorldPlannerTestFixture::AddResourceState(
	FFactionInstanceState& Faction,
	UResourceDefinition* Resource,
	float CurrentAmount
) const
{
	FResourceState State;
	State.Resource = Resource;
	State.ResourceId = Resource->ResourceId;
	State.CurrentAmount = CurrentAmount;
	Faction.Resources.Add(State);
}

void FLivingWorldPlannerTestFixture::AddMotivationState(
	FFactionInstanceState& Faction,
	UNeedDefinition* Need,
	UGoalDefinition* Goal,
	UActionDefinition* Action
) const
{
	FFactionNeedState NeedState;
	NeedState.NeedId = Need->NeedId;
	Faction.Needs.Add(NeedState);

	FFactionGoalState GoalState;
	GoalState.GoalId = Goal->GoalId;
	Faction.Goals.Add(GoalState);

	AddActionState(Faction, Goal, Action);
}

void FLivingWorldPlannerTestFixture::AddActionState(
	FFactionInstanceState& Faction,
	UGoalDefinition* Goal,
	UActionDefinition* Action
) const
{
	FFactionActionState ActionState;
	ActionState.ActionId = Action->ActionId;
	ActionState.LinkedGoalId = Goal->GoalId;

	FFactionActionGoalInfluenceState Influence;
	Influence.GoalId = Goal->GoalId;
	Influence.Weight = 1.0f;
	ActionState.GoalInfluences.Add(Influence);
	Faction.Actions.Add(ActionState);
}

bool FLivingWorldPlannerTestFixture::SeedUnitsThroughScenario(
	FName FactionId,
	UUnitDefinition* Unit,
	float Count
)
{
	UWorldGeographyDefinition* Geography =
		LivingWorldTestFixtures::NewTransientDefinition<UWorldGeographyDefinition>(
			Subsystem.Get()
		);

	Geography->Geography.WorldId = TEXT("World.AutomationTest");
	Geography->Geography.DisplayName =
		FText::FromString(TEXT("Automation Test World"));

	FSiteDefinition Site;
	Site.SiteId = TEXT("Site.AutomationTest");
	Site.DisplayName = FText::FromString(TEXT("Automation Test Site"));

	FDistrictDefinition District;
	District.DistrictId = TEXT("District.AutomationTest");
	District.DisplayName = FText::FromString(TEXT("Automation Test District"));
	District.Sites.Add(Site);

	FRegionDefinition Region;
	Region.RegionId = TEXT("Region.AutomationTest");
	Region.DisplayName = FText::FromString(TEXT("Automation Test Region"));
	Region.Districts.Add(District);

	Geography->Geography.Regions.Add(Region);

	UScenarioDefinition* Scenario =
		LivingWorldTestFixtures::NewTransientDefinition<UScenarioDefinition>(
			Subsystem.Get()
		);

	Scenario->AuthoredGeography = Geography;

	FScenarioFactionStart FactionStart;
	FactionStart.FactionId = FactionId;
	FactionStart.FactionType = TEXT("Test");
	FactionStart.FactionName = FactionId.ToString();
	FactionStart.StartingSiteId = Site.SiteId;
	FactionStart.bClaimsStartingSite = true;

	FScenarioUnitStart UnitStart;
	UnitStart.UnitDefinition = Unit;
	UnitStart.StartingCount = Count;
	FactionStart.StartingUnits.Add(UnitStart);

	Scenario->FactionStarts.Add(FactionStart);
	return Subsystem->LoadScenarioDefinition(Scenario);
}

FFactionActionPlan FLivingWorldPlannerTestFixture::GeneratePlan(
	const FFactionInstanceState& Faction
) const
{
	return GeneratePlan(Faction, MakePlannerSettings());
}

FHorizonPlannerSettings FLivingWorldPlannerTestFixture::MakePlannerSettings() const
{
	FHorizonPlannerSettings Settings;
	Settings.HorizonTicks = HorizonTicks;
	Settings.MaxCandidatePlans = MaxCandidatePlans;
	Settings.MaxBranchingActions = MaxBranchingActions;
	Settings.MaxActionsPerPlan = MaxActionsPerPlan;
	return Settings;
}

FFactionActionPlan FLivingWorldPlannerTestFixture::GeneratePlan(
	const FFactionInstanceState& Faction,
	const FHorizonPlannerSettings& Settings,
	FHorizonPlanCommitment* Commitment,
	const TArray<FHorizonConversionMemory>& ConversionMemory
) const
{
	FHorizonPlannerInput Input;
	Input.ConversionMemory = ConversionMemory;
	Input.Faction = &Faction;
	Input.PlanningData.UnitGroups =
		Subsystem->GetSimulationState().UnitGroups;

	for (UNeedDefinition* Definition : Needs)
	{
		Input.PlanningData.NeedDefinitions.Add(Definition);
	}

	for (UGoalDefinition* Definition : Goals)
	{
		Input.PlanningData.GoalDefinitions.Add(Definition);
	}

	for (UActionDefinition* Definition : Actions)
	{
		Input.PlanningData.ActionDefinitions.Add(Definition);
	}

	for (UUnitDefinition* Definition : Units)
	{
		Input.PlanningData.UnitDefinitions.Add(Definition);
	}

	for (UStatDefinition* Definition : Stats)
	{
		Input.PlanningData.StatDefinitions.Add(Definition);
	}

	Input.Settings = Settings;

	return FHorizonPlanner().GeneratePlan(Input, Commitment);
}

FFactionActionPlan FLivingWorldPlannerTestFixture::GenerateFacadePlan(
	const FFactionInstanceState& Faction
) const
{
	return Subsystem->GenerateHorizonActionPlan(Faction);
}

void FLivingWorldPlannerTestFixture::ExecutePlanDirect(
	FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan,
	TArray<FWorldUnitGroupState>& UnitGroups
) const
{
	FActionExecutionData Data;
	Data.UnitGroups = &UnitGroups;
	Data.NextUnitGroupIdNumber = &ExecutionNextUnitGroupIdNumber;

	for (UActionDefinition* Definition : Actions)
	{
		Data.ActionDefinitions.Add(Definition);
	}

	for (UUnitDefinition* Definition : Units)
	{
		Data.UnitDefinitions.Add(Definition);
	}

	for (UStatDefinition* Definition : Stats)
	{
		Data.StatDefinitions.Add(Definition);
	}

	FActionExecutor(Data).ExecutePlan(Faction, Plan);
}

void FLivingWorldPlannerTestFixture::ProgressActionsDirect(
	FFactionInstanceState& Faction,
	TArray<FWorldUnitGroupState>& UnitGroups
) const
{
	FActionExecutionData Data;
	Data.UnitGroups = &UnitGroups;
	Data.NextUnitGroupIdNumber = &ExecutionNextUnitGroupIdNumber;

	for (UActionDefinition* Definition : Actions)
	{
		Data.ActionDefinitions.Add(Definition);
	}

	for (UUnitDefinition* Definition : Units)
	{
		Data.UnitDefinitions.Add(Definition);
	}

	for (UStatDefinition* Definition : Stats)
	{
		Data.StatDefinitions.Add(Definition);
	}

	FActionExecutor(Data).ProgressActiveActions(Faction);
}

void FLivingWorldPlannerTestFixture::ExecutePlanFacade(
	FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan
) const
{
	Subsystem->ExecuteActionPlan(Faction, Plan);
}

const ULivingWorldSimSubsystem&
FLivingWorldPlannerTestFixture::GetSubsystem() const
{
	return *Subsystem;
}

const FLivingWorldSimulationState&
FLivingWorldPlannerTestFixture::GetState() const
{
	return Subsystem->GetSimulationState();
}

FString FLivingWorldPlannerTestFixture::DescribePlan(
	const FFactionActionPlan& Plan
)
{
	TArray<FString> ActionsInPlan;

	for (const FPlannedFactionAction& Action : Plan.Actions)
	{
		ActionsInPlan.Add(FString::Printf(
			TEXT("%s(%.3f)"),
			*Action.ActionId.ToString(),
			Action.Score
		));
	}

	return FString::Printf(
		TEXT("[%s] score=%.3f"),
		*FString::Join(ActionsInPlan, TEXT(" -> ")),
		Plan.PlanScore
	);
}

FString FLivingWorldPlannerTestFixture::FingerprintPlan(
	const FFactionActionPlan& Plan
)
{
	return DescribePlan(Plan);
}

FString FLivingWorldPlannerTestFixture::FingerprintFaction(
	const FFactionInstanceState& Faction
)
{
	FString Fingerprint = FString::Printf(
		TEXT("%s|%s|%s"),
		*Faction.FactionId.ToString(),
		*Faction.FactionType.ToString(),
		*Faction.FactionName
	);

	for (const FResourceState& Resource : Faction.Resources)
	{
		Fingerprint += FString::Printf(
			TEXT("|R:%s:%.6f:%.6f:%.6f"),
			*Resource.ResourceId.ToString(),
			Resource.CurrentAmount,
			Resource.DesiredAmount,
			Resource.Trend
		);
	}

	for (const FFactionNeedState& Need : Faction.Needs)
	{
		Fingerprint += FString::Printf(
			TEXT("|N:%s:%.6f"),
			*Need.NeedId.ToString(),
			Need.Value
		);
	}

	for (const FFactionGoalState& Goal : Faction.Goals)
	{
		Fingerprint += FString::Printf(
			TEXT("|G:%s:%.6f"),
			*Goal.GoalId.ToString(),
			Goal.UtilityScore
		);
	}

	for (const FFactionActionState& Action : Faction.Actions)
	{
		Fingerprint += FString::Printf(
			TEXT("|A:%s:%.6f"),
			*Action.ActionId.ToString(),
			Action.Score
		);
	}

	for (const FActiveFactionAction& ActiveAction : Faction.ActiveActions)
	{
		Fingerprint += FString::Printf(
			TEXT("|X:%s:%s:%d"),
			*ActiveAction.ActionInstanceId.ToString(),
			*ActiveAction.ActionId.ToString(),
			ActiveAction.RemainingDays
		);
	}

	// Sorted, because a map's order is not part of the state.
	TArray<FString> Claims;

	TArray<TPair<FFactKey, FKnowledgeReport>> HeldReports = Faction.Knowledge.Claims.Array();
	HeldReports.Append(Faction.Knowledge.Announcements.Array());

	for (const TPair<FFactKey, FKnowledgeReport>& Claim : HeldReports)
	{
		const FKnowledgeReport& Report = Claim.Value;
		FString Routes;
		for (const FKnownRoute& Route : Report.Value.Routes)
		{
			Routes += FString::Printf(TEXT("%s=%.6f,"), *Route.ToSiteId.ToString(), Route.Cost);
		}
		Claims.Add(FString::Printf(
			TEXT("|K:%s:%s:%s:%d:%.6f:%d:%s:%s:%s:%s:%s:%d:%.6f:%.6f:%d:%d:%s:%d:%d"),
			*Claim.Key.Subject.Kind.ToString(),
			*Claim.Key.Subject.Id.ToString(),
			*Claim.Key.FactId.ToString(),
			static_cast<int32>(Report.Value.Kind),
			Report.Value.Number,
			Report.Value.bValue ? 1 : 0,
			*Report.Value.Tags.ToStringSimple(),
			*Report.Value.Entity.Kind.ToString(),
			*Report.Value.Entity.Id.ToString(),
			*Routes,
			*Report.OriginId.ToString(),
			Report.ObservedDay,
			Report.SourceReliability,
			Report.PathReliability,
			static_cast<int32>(Report.Method),
			Report.Hops,
			*Report.ViaId.ToString(),
			Report.ReceivedDay,
			static_cast<int32>(Report.InformationControl)
		));
	}

	Claims.Sort();
	Fingerprint += FString::Join(Claims, TEXT(""));

	return Fingerprint;
}

FString FLivingWorldPlannerTestFixture::FingerprintExecutionState(
	const FFactionInstanceState& Faction,
	const TArray<FWorldUnitGroupState>& UnitGroups
)
{
	TArray<FString> GroupParts;

	for (const FWorldUnitGroupState& Group : UnitGroups)
	{
		GroupParts.Add(FString::Printf(
			TEXT("%s:%s:%s:%.3f"),
			*Group.GroupId.ToString(),
			*Group.OwningFactionId.ToString(),
			*Group.UnitTypeId.ToString(),
			Group.Count
		));
	}

	GroupParts.Sort();
	return FString::Printf(
		TEXT("%s|Units=%s"),
		*FingerprintFaction(Faction),
		*FString::Join(GroupParts, TEXT(","))
	);
}

FString FLivingWorldPlannerTestFixture::FingerprintSimulationState(
	const FLivingWorldSimulationState& State
)
{
	FString Fingerprint = FString::Printf(
		TEXT("W:%s|C:%d:%d:%d:%d:%d:%d|I:%d:%d:%d:%d"),
		*State.WorldState.WorldId.ToString(),
		State.Regions.Num(),
		State.Districts.Num(),
		State.Sites.Num(),
		State.SiteConnections.Num(),
		State.Factions.Num(),
		State.UnitGroups.Num(),
		State.NextRegionIdNumber,
		State.NextDistrictIdNumber,
		State.NextSiteIdNumber,
		State.NextUnitGroupIdNumber
	);

	for (const FRegionState& Region : State.Regions)
	{
		Fingerprint += FString::Printf(
			TEXT("|R:%s:%s:%s:%d"),
			*Region.RegionId.ToString(),
			*Region.ParentWorldId.ToString(),
			*Region.OwningFactionId.ToString(),
			Region.DistrictIds.Num()
		);
	}

	for (const FDistrictState& District : State.Districts)
	{
		Fingerprint += FString::Printf(
			TEXT("|D:%s:%s:%s:%d"),
			*District.DistrictId.ToString(),
			*District.ParentRegionId.ToString(),
			*District.OwningFactionId.ToString(),
			District.SiteIds.Num()
		);
	}

	for (const FSiteState& Site : State.Sites)
	{
		Fingerprint += FString::Printf(
			TEXT("|S:%s:%s:%s:%.6f:%.6f:%d"),
			*Site.SiteId.ToString(),
			*Site.ParentDistrictId.ToString(),
			*Site.OwningFactionId.ToString(),
			Site.ControlPercent,
			Site.ThreatLevel,
			Site.LocalResources.Num()
		);
	}

	for (const FFactionInstanceState& Faction : State.Factions)
	{
		Fingerprint += TEXT("|") + FingerprintFaction(Faction);
	}

	for (const FWorldUnitGroupState& UnitGroup : State.UnitGroups)
	{
		Fingerprint += FString::Printf(
			TEXT("|U:%s:%s:%s:%s:%.6f"),
			*UnitGroup.GroupId.ToString(),
			*UnitGroup.OwningFactionId.ToString(),
			*UnitGroup.UnitTypeId.ToString(),
			*UnitGroup.CurrentSiteId.ToString(),
			UnitGroup.Count
		);
	}

	TArray<FName> FactionTypes;
	State.FactionTypeCounters.GetKeys(FactionTypes);
	FactionTypes.Sort(
		[](const FName& Left, const FName& Right)
		{
			return Left.ToString() < Right.ToString();
		}
	);

	for (const FName& FactionType : FactionTypes)
	{
		Fingerprint += FString::Printf(
			TEXT("|FC:%s:%d"),
			*FactionType.ToString(),
			State.FactionTypeCounters.FindRef(FactionType)
		);
	}

	return Fingerprint;
}

#endif
