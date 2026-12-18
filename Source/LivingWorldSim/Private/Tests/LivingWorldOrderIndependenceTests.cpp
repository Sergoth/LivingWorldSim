#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldPhase3BContent.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// Stage 5, approved 2026-11-24: the simulation must not depend on the order in
// which definitions are registered. This runs FiveRegionTest for many days from
// the runner's order, alphabetical order, and reversed runner order, and
// requires identical world state after every day.

namespace LivingWorldOrderIndependenceTests
{
	using namespace LivingWorldPhase3BContent;

	constexpr int32 DaysToSimulate = 30;

	template <typename TDefinition, typename TGetId>
	void SortById(TArray<TDefinition*>& Definitions, TGetId GetId)
	{
		Definitions.RemoveAll([](const TDefinition* Definition) { return Definition == nullptr; });
		Definitions.Sort([&GetId](const TDefinition& A, const TDefinition& B)
		{
			return GetId(A).ToString() < GetId(B).ToString();
		});
	}

	FLegacyArrays Alphabetical(const FLegacyArrays& Source)
	{
		FLegacyArrays Result = Source;
		SortById(Result.Resources, [](const UResourceDefinition& D) { return D.ResourceId; });
		SortById(Result.Needs, [](const UNeedDefinition& D) { return D.NeedId; });
		SortById(Result.Goals, [](const UGoalDefinition& D) { return D.GoalId; });
		SortById(Result.Actions, [](const UActionDefinition& D) { return D.ActionId; });
		SortById(Result.Units, [](const UUnitDefinition& D) { return D.UnitTypeId; });
		SortById(Result.Stats, [](const UStatDefinition& D) { return D.StatId; });
		return Result;
	}

	FLegacyArrays Reversed(const FLegacyArrays& Source)
	{
		FLegacyArrays Result = Source;
		Algo::Reverse(Result.Resources);
		Algo::Reverse(Result.Needs);
		Algo::Reverse(Result.Goals);
		Algo::Reverse(Result.Actions);
		Algo::Reverse(Result.Units);
		Algo::Reverse(Result.Stats);
		return Result;
	}

	TStrongObjectPtr<ULivingWorldSimSubsystem> StartRun(const FLegacyArrays& Arrays)
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(
			NewObject<ULivingWorldSimSubsystem>(GetTransientPackage(), NAME_None, RF_Transient));
		Arrays.Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		Subsystem->LoadScenarioDefinition(Arrays.Scenario);
		return Subsystem;
	}
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldOrderIndependenceTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldRegistrationOrderIndependenceTest,
	"LivingWorldSim.Definitions.Order.SimulationIsIndependentOfRegistrationOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLivingWorldRegistrationOrderIndependenceTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Runner;
	if (!TestTrue(TEXT("Phase 3B content loads"), Runner.Load()))
	{
		return false;
	}

	struct FRun
	{
		const TCHAR* Label;
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem;
	};
	FRun Baseline{ TEXT("runner order"), StartRun(Runner) };
	FRun Others[] = {
		{ TEXT("alphabetical order"), StartRun(Alphabetical(Runner)) },
		{ TEXT("reversed runner order"), StartRun(Reversed(Runner)) }
	};

	for (int32 Day = 0; Day <= DaysToSimulate; ++Day)
	{
		if (Day > 0)
		{
			Baseline.Subsystem->RunDailySimulationTick();
			for (FRun& Run : Others)
			{
				Run.Subsystem->RunDailySimulationTick();
			}
		}

		const FString Expected = OrderInsensitiveFingerprint(Baseline.Subsystem->GetSimulationState());
		for (const FRun& Run : Others)
		{
			const FString Actual = OrderInsensitiveFingerprint(Run.Subsystem->GetSimulationState());
			if (Actual != Expected)
			{
				AddError(FString::Printf(TEXT("State diverges on day %d with %s.\n  runner: %s\n  %s: %s"),
					Day, Run.Label, *Expected, Run.Label, *Actual));
				return false;
			}
		}
	}

	TestTrue(TEXT("Factions exist after the run"), Baseline.Subsystem->GetSimulationState().Factions.Num() > 0);
	return true;
}

} // namespace LivingWorldOrderIndependenceTests

#endif
