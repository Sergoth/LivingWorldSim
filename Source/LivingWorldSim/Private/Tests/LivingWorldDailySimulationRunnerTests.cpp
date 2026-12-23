#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Simulation/DailySimulationRunner.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldDailySimulationOrderTest,
	"LivingWorldSim.Orchestration.PreservesDailyOperationOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldDailySimulationOrderTest::RunTest(
	const FString& Parameters
)
{
	FLivingWorldSimulationState State;
	State.Factions.AddDefaulted();
	State.Factions[0].FactionId = TEXT("TestFaction");

	TArray<FString> Calls;
	auto Record = [&Calls](const TCHAR* Name) { Calls.Add(Name); };

	FDailySimulationOperations Operations;
	Operations.RegenerateSiteResources =
		[&Record]() { Record(TEXT("RegenerateSites")); };
	Operations.SyncDerivedStats =
		[&Record](FFactionInstanceState&) { Record(TEXT("Sync")); };
	Operations.AdvanceTraits =
		[&Record]() { Record(TEXT("AdvanceTraits")); };
	Operations.RefreshBaseValues =
		[&Record]() { Record(TEXT("BaseValues")); };
	Operations.RunTraitRules =
		[&Record]() { Record(TEXT("TraitRules")); };
	Operations.ObserveWorld =
		[&Record]() { Record(TEXT("Observe")); };
	State.Knowledge.bEnabled = true;
	Operations.ApplyRules =
		[&Record](FFactionInstanceState&, ESimulationRuleTiming Timing)
		{
			Record(
				Timing == ESimulationRuleTiming::StartOfDay
					? TEXT("StartRules")
					: TEXT("EndRules")
			);
		};
	Operations.RefreshDailyCapacity =
		[&Record](FFactionInstanceState&) { Record(TEXT("Refresh")); };
	Operations.EvaluateWorldRules =
		[&Record](FFactionInstanceState&) { Record(TEXT("EvaluateWorld")); };
	Operations.EvaluatePlanningInputs =
		[&Record](FFactionInstanceState&) { Record(TEXT("EvaluatePlanning")); };
	Operations.GeneratePlan =
		[&Record](const FFactionInstanceState&)
		{
			Record(TEXT("Generate"));
			return FFactionActionPlan();
		};
	Operations.ExecutePlan =
		[&Record](FFactionInstanceState&, const FFactionActionPlan&)
		{
			Record(TEXT("Execute"));
		};
	Operations.ProgressActions =
		[&Record](FFactionInstanceState&) { Record(TEXT("Progress")); };

	FDailySimulationRunner(State, Operations, FDailySimulationLogging()).RunDay();

	const TArray<FString> Expected = {
		TEXT("RegenerateSites"),
		TEXT("Sync"),
		TEXT("AdvanceTraits"),
		TEXT("BaseValues"),
		TEXT("TraitRules"),
		TEXT("Observe"),
		TEXT("Sync"),
		TEXT("StartRules"),
		TEXT("Refresh"),
		TEXT("Sync"),
		TEXT("EvaluateWorld"),
		TEXT("EvaluatePlanning"),
		TEXT("Generate"),
		TEXT("Execute"),
		TEXT("Sync"),
		TEXT("Progress"),
		TEXT("Sync"),
		TEXT("EndRules"),
		TEXT("Sync")
	};

	TestEqual(
		TEXT("Every daily operation is invoked once in the established order"),
		FString::Join(Calls, TEXT(">")),
		FString::Join(Expected, TEXT(">"))
	);
	return true;
}

#endif
