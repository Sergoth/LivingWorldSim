#include "Simulation/DailySimulationRunner.h"

FDailySimulationRunner::FDailySimulationRunner(
	FLivingWorldSimulationState& InState,
	const FDailySimulationOperations& InOperations,
	const FDailySimulationLogging& InLogging
)
	: State(InState)
	, Operations(InOperations)
	, Logging(InLogging)
{
}

void FDailySimulationRunner::ResetPlanningScores(
	FFactionInstanceState& Faction
)
{
	for (FFactionGoalState& Goal : Faction.Goals)
	{
		Goal.UtilityScore = 0.f;
	}

	for (FFactionActionState& Action : Faction.Actions)
	{
		Action.Score = 0.f;
	}
}

void FDailySimulationRunner::RunDay() const
{
	// First, so everything that happens today is dated today.
	++State.SimulatedDayCount;

	if (Logging.bSimulationSummary)
	{
		UE_LOG(LogTemp, Warning, TEXT("----- LivingWorldSim Daily Tick -----"));
	}

	if (Operations.RegenerateSiteResources)
	{
		Operations.RegenerateSiteResources();
	}

	if (Operations.SyncDerivedStats)
	{
		for (FFactionInstanceState& Faction : State.Factions)
		{
			Operations.SyncDerivedStats(Faction);
		}
	}

	// All traits change before anybody observes or acts, and formulas see today's.
	if (Operations.AdvanceTraits)
	{
		Operations.AdvanceTraits();
	}

	if (Operations.RefreshBaseValues)
	{
		Operations.RefreshBaseValues();
	}

	// Yesterday's shortages have their effect today.
	if (Operations.RunTraitRules)
	{
		Operations.RunTraitRules();
	}

	// Before anybody pays upkeep or acts, so what a faction learns today does
	// not depend on whether its turn comes early or late.
	if (State.Knowledge.bEnabled && Operations.ObserveWorld)
	{
		Operations.ObserveWorld();
	}

	if (Logging.bPlanningSummary)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("----- Derived-Resource Faction Planning -----")
		);
	}

	for (FFactionInstanceState& Faction : State.Factions)
	{
		ResetPlanningScores(Faction);

		if (Operations.SyncDerivedStats)
		{
			Operations.SyncDerivedStats(Faction);
		}

		if (Logging.bSimulationSummary && Operations.LogFactionUnitSummary)
		{
			Operations.LogFactionUnitSummary(Faction);
		}

		if (Operations.ApplyRules)
		{
			Operations.ApplyRules(Faction, ESimulationRuleTiming::StartOfDay);
		}

		if (Operations.RefreshDailyCapacity)
		{
			Operations.RefreshDailyCapacity(Faction);
		}

		if (Operations.SyncDerivedStats)
		{
			Operations.SyncDerivedStats(Faction);
		}

		if (Operations.EvaluateWorldRules)
		{
			Operations.EvaluateWorldRules(Faction);
		}

		if (Operations.EvaluatePlanningInputs)
		{
			Operations.EvaluatePlanningInputs(Faction);
		}

		if (Logging.bPlanningSummary && Operations.LogPrePlanningDiagnostic)
		{
			Operations.LogPrePlanningDiagnostic(Faction);
		}

		const FFactionActionPlan Plan = Operations.GeneratePlan
			? Operations.GeneratePlan(Faction)
			: FFactionActionPlan();

		if (Operations.ExecutePlan)
		{
			Operations.ExecutePlan(Faction, Plan);
		}

		if (Operations.SyncDerivedStats)
		{
			Operations.SyncDerivedStats(Faction);
		}

		if (Operations.ProgressActions)
		{
			Operations.ProgressActions(Faction);
		}

		if (Operations.SyncDerivedStats)
		{
			Operations.SyncDerivedStats(Faction);
		}

		if (Operations.ApplyRules)
		{
			Operations.ApplyRules(Faction, ESimulationRuleTiming::EndOfDay);
		}

		if (Operations.SyncDerivedStats)
		{
			Operations.SyncDerivedStats(Faction);
		}

		if (Logging.bSimulationSummary)
		{
			LogFactionRecap(Faction, Plan);
		}
	}

	if (Logging.bWorldStateSummaries)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("----- World-State Simulation Summary -----")
		);

		if (Operations.LogSiteResourceSummary)
		{
			Operations.LogSiteResourceSummary();
		}

		if (Operations.LogUnitGroupSummary)
		{
			Operations.LogUnitGroupSummary();
		}
	}

	if (Logging.bSimulationSummary)
	{
		UE_LOG(LogTemp, Warning, TEXT("----- End of Daily Tick -----"));
	}
}

void FDailySimulationRunner::RunDays(int32 NumberOfDays) const
{
	for (int32 DayIndex = 0; DayIndex < NumberOfDays; ++DayIndex)
	{
		if (Logging.bSimulationSummary)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("========== SIMULATING DAY %d =========="),
				DayIndex + 1
			);
		}

		RunDay();
	}
}

void FDailySimulationRunner::LogFactionRecap(
	const FFactionInstanceState& Faction,
	const FFactionActionPlan& Plan
) const
{
	float FoodAmount = 0.f;
	float FoodDesiredAmount = 0.f;
	float FoodPressure = 0.f;
	float MilitaryAmount = 0.f;
	float MilitaryDesiredAmount = 0.f;
	float MilitaryPressure = 0.f;
	float LaborCapacityAmount = 0.f;
	float LaborCapacityDesiredAmount = 0.f;
	float LaborCapacityPressure = 0.f;

	for (const FResourceState& Resource : Faction.Resources)
	{
		if (Resource.ResourceId == TEXT("Food"))
		{
			FoodAmount = Resource.CurrentAmount;
			FoodDesiredAmount = Resource.DesiredAmount;
			FoodPressure = Resource.GetPressure();
		}
		else if (Resource.ResourceId == TEXT("MilitaryStrength"))
		{
			MilitaryAmount = Resource.CurrentAmount;
			MilitaryDesiredAmount = Resource.DesiredAmount;
			MilitaryPressure = Resource.GetPressure();
		}
		else if (Resource.ResourceId == TEXT("LaborCapacity"))
		{
			LaborCapacityAmount = Resource.CurrentAmount;
			LaborCapacityDesiredAmount = Resource.DesiredAmount;
			LaborCapacityPressure = Resource.GetPressure();
		}
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s | Food Current=%.1f Desired=%.1f Pressure=%.2f | MilitaryStrength Current=%.1f Desired=%.1f Pressure=%.2f | LaborCapacity Current=%.1f Desired=%.1f Pressure=%.2f | Planned Actions: %d | Plan Score: %.1f"),
		*Faction.FactionName,
		FoodAmount,
		FoodDesiredAmount,
		FoodPressure,
		MilitaryAmount,
		MilitaryDesiredAmount,
		MilitaryPressure,
		LaborCapacityAmount,
		LaborCapacityDesiredAmount,
		LaborCapacityPressure,
		Plan.Actions.Num(),
		Plan.PlanScore
	);
}
