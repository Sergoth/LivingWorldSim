#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldPhase3BContent.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// Records what every faction of FiveRegionTest does over 30 days, so a code
// change that should not affect the simulation can be proved not to:
//
//   1. Before the change, run this test and keep Saved/LivingWorldSim/ThirtyDayRecord.txt.
//   2. After it, run with -LivingWorldCompareRecord=<that file>. The test fails
//      on the first line that differs.
//
// The record is not checked in: tuning content is supposed to change it.

namespace LivingWorldThirtyDayRecordTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldThirtyDayRecordTest,
	"LivingWorldSim.Record.FiveRegionThirtyDays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLivingWorldThirtyDayRecordTest::RunTest(const FString& Parameters)
{
	LivingWorldPhase3BContent::FLegacyArrays Content;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Content.Load()))
	{
		return false;
	}

	TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(
		NewObject<ULivingWorldSimSubsystem>(GetTransientPackage(), NAME_None, RF_Transient));
	Content.Register(*Subsystem);
	Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
	// The planner limits BP_SimRunner uses in SimTest.
	Subsystem->SetHorizonPlannerSettings(3, 1024, 5, 20);
	if (!TestTrue(TEXT("Scenario loads"), Subsystem->LoadScenarioDefinition(Content.Scenario)))
	{
		return false;
	}

	TArray<FString> Lines;
	for (int32 Day = 0; Day <= 30; ++Day)
	{
		if (Day > 0)
		{
			Subsystem->RunDailySimulationTick();
		}

		const FLivingWorldSimulationState& State = Subsystem->GetSimulationState();
		Lines.Add(FString::Printf(TEXT("Day %d | State | %s"), Day,
			*LivingWorldPhase3BContent::OrderInsensitiveFingerprint(State)));

		for (const FFactionInstanceState& Faction : State.Factions)
		{
			FString Line = FString::Printf(TEXT("Day %d | %s | Actions:"), Day, *Faction.FactionId.ToString());
			const FHorizonPlanCommitment* Plan = Subsystem->FindPlanCommitment(Faction.FactionId);
			if (Plan && Plan->Days.IsValidIndex(Plan->NextDayIndex - 1))
			{
				for (const FName& ActionId : Plan->Days[Plan->NextDayIndex - 1].ActionIds)
				{
					Line += TEXT(" ") + ActionId.ToString();
				}
				Line += FString::Printf(TEXT(" | Score: %.6f | Drift: %.6f | Replan: %s"),
					Plan->PlanScore, Plan->LastNeedChange, *Plan->LastReplanReason);
			}
			for (const FFactionNeedState& Need : Faction.Needs)
			{
				Line += FString::Printf(TEXT(" | %s: %.6f exposure %.6f"),
					*Need.NeedId.ToString(), Need.Value, Need.DeficitExposure);
			}
			Lines.Add(Line);
		}
	}

	const FString RecordPath = FPaths::ProjectSavedDir() / TEXT("LivingWorldSim/ThirtyDayRecord.txt");
	TestTrue(TEXT("Record is written"), FFileHelper::SaveStringArrayToFile(Lines, *RecordPath));

	FString ComparePath;
	if (!FParse::Value(FCommandLine::Get(), TEXT("LivingWorldCompareRecord="), ComparePath))
	{
		return true;
	}

	TArray<FString> Expected;
	if (!TestTrue(TEXT("Comparison record loads"), FFileHelper::LoadFileToStringArray(Expected, *ComparePath)))
	{
		return false;
	}
	TestEqual(TEXT("Same number of lines"), Lines.Num(), Expected.Num());
	for (int32 Index = 0; Index < FMath::Min(Lines.Num(), Expected.Num()); ++Index)
	{
		if (!Lines[Index].Equals(Expected[Index], ESearchCase::CaseSensitive))
		{
			AddError(FString::Printf(TEXT("First difference on line %d.\n  expected: %s\n  actual:   %s"),
				Index + 1, *Expected[Index], *Lines[Index]));
			return false;
		}
	}
	AddInfo(FString::Printf(TEXT("All %d lines match %s"), Lines.Num(), *ComparePath));
	return true;
}

} // namespace LivingWorldThirtyDayRecordTests

#endif
