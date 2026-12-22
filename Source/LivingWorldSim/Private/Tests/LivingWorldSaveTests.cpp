#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldDefinitionRegistryTestTypes.h"
#include "Tests/LivingWorldKnowledgeExampleWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

// Saving a running simulation through the engine's own save format, and going on from it.

namespace LivingWorldSaveTests
{
	constexpr EAutomationTestFlags SaveTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeExample;
	using LivingWorldPhase3BContent::FLegacyArrays;
	using LivingWorldPhase3BContent::OrderInsensitiveFingerprint;

	/** To bytes and back, as writing and reading a slot would. */
	bool PassThroughDisk(const ULivingWorldSimSubsystem& From, FLivingWorldSimulationSave& OutSave, int32& OutBytes)
	{
		const TStrongObjectPtr<ULivingWorldTestSaveGame> Written(NewDefinition<ULivingWorldTestSaveGame>());
		TArray<uint8> Bytes;
		if (!From.SaveSimulation(Written->Simulation) || !UGameplayStatics::SaveGameToMemory(Written.Get(), Bytes))
		{
			return false;
		}
		OutBytes = Bytes.Num();
		const TStrongObjectPtr<ULivingWorldTestSaveGame> Read(
			Cast<ULivingWorldTestSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
		if (!Read)
		{
			return false;
		}
		OutSave = Read->Simulation;
		return true;
	}

	/** The example with a second ranger, so that jobs overlap. */
	bool StartBusy(FExample& Example, bool bReversed = false)
	{
		if (!Example.LoadAssets())
		{
			return false;
		}
		for (FScenarioFactionStart& Start : Example.Scenario->FactionStarts)
		{
			if (Start.FactionId == Guild)
			{
				Start.StartingUnits.Last().StartingCount = 2.f;
			}
		}
		if (bReversed)
		{
			Algo::Reverse(Example.Resources);
			Algo::Reverse(Example.Needs);
			Algo::Reverse(Example.Goals);
			Algo::Reverse(Example.Actions);
			Algo::Reverse(Example.Units);
			Algo::Reverse(Example.Stats);
			Algo::Reverse(Example.Scenario->FactionStarts);
		}
		return Example.Start();
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSaveContinuationTest,
	"LivingWorldSim.Save.AContinuedRunMatchesAnUninterruptedOne", SaveTestFlags)

bool FLivingWorldSaveContinuationTest::RunTest(const FString& Parameters)
{
	constexpr int32 LastDay = 40;
	const FFactKey Toll = SiteKey(TEXT("Marsh"), TollFact);
	auto HandIn = [&Toll](FExample& Example, int32 Day)
	{
		// A report that waits for the next morning while the game is saved.
		FKnowledgeSeed Seed;
		Seed.Key = Toll;
		Seed.Value.Number = static_cast<float>(Day);
		FString Error;
		return Example.Subsystem->SubmitObservation(League, Seed, Error);
	};

	FExample Whole;
	if (!TestTrue(TEXT("The example starts"), StartBusy(Whole)))
	{
		return false;
	}
	TMap<int32, FString> Expected;
	TMap<int32, TMap<FName, TArray<FName>>> Choices;
	TMap<int32, FLivingWorldSimulationSave> Saves;
	int32 Bytes = 0;
	int32 PendingAndRunning = INDEX_NONE;
	for (int32 Day = 0; Day <= LastDay; ++Day)
	{
		if (Day > 0)
		{
			Whole.Subsystem->RunDailySimulationTick();
		}
		if (Day <= 10)
		{
			TestTrue(TEXT("Handed in"), HandIn(Whole, Day));
			if (!TestTrue(TEXT("Saved"), PassThroughDisk(*Whole.Subsystem, Saves.Add(Day), Bytes)))
			{
				return false;
			}
			const FLivingWorldSimulationState& State = Whole.Subsystem->GetSimulationState();
			if (!State.Knowledge.PendingObservations.IsEmpty() && Live(*Whole.Subsystem, Guild).ActiveActions.ContainsByPredicate(
				[](const FActiveFactionAction& Active) { return Active.KnowledgeJob.IsSet(); }))
			{
				PendingAndRunning = Day;
			}
		}
		Expected.Add(Day, DescribeWorld(*Whole.Subsystem));
		for (const TCHAR* FactionId : { Guild, League, Clan, Hermits })
		{
			Choices.FindOrAdd(Day).Add(FactionId, Started(*Whole.Subsystem, FactionId));
		}
	}
	TestTrue(TEXT("One save has a finished job waiting and another one running"), PendingAndRunning != INDEX_NONE);

	int32 WithoutPlans = 0;
	for (const TPair<int32, FLivingWorldSimulationSave>& Save : Saves)
	{
		TestTrue(TEXT("Definitions are saved by name only"), !Save.Value.State.Knowledge.Settings.SightStat &&
			!Save.Value.State.Factions[0].Resources[0].Resource && Save.Value.SightStatId == TEXT("Sight"));

		// Everything registered and stored the other way round, in a simulation that
		// has already been somewhere else.
		FExample Continued;
		StartBusy(Continued, true);
		Continued.Subsystem->RunDailySimulationTick();
		FLivingWorldSimulationSave Mixed = Save.Value;
		Algo::Reverse(Mixed.State.Factions);
		Algo::Reverse(Mixed.State.UnitGroups);
		Algo::Reverse(Mixed.State.SiteConnections);
		Algo::Reverse(Mixed.State.Knowledge.PendingObservations);
		FString Error;
		if (!TestTrue(TEXT("Restored"), Continued.Subsystem->RestoreSimulation(Mixed, Error)))
		{
			AddError(Error);
			return false;
		}
		for (int32 Day = Save.Key; Day <= LastDay; ++Day)
		{
			if (Day > Save.Key)
			{
				Continued.Subsystem->RunDailySimulationTick();
				if (Day <= 10)
				{
					HandIn(Continued, Day);
				}
			}
			if (!TestEqual(*FString::Printf(TEXT("Saved on day %d, compared on day %d"), Save.Key, Day),
				DescribeWorld(*Continued.Subsystem), Expected[Day]))
			{
				return false;
			}
		}

		// Is saving the plans needed at all?
		FExample Forgetful;
		StartBusy(Forgetful);
		FLivingWorldSimulationSave Bare = Save.Value;
		Bare.PlanCommitments.Reset();
		Forgetful.Subsystem->RestoreSimulation(Bare, Error);
		bool bSame = true;
		for (int32 Day = Save.Key + 1; Day <= LastDay && bSame; ++Day)
		{
			Forgetful.Subsystem->RunDailySimulationTick();
			if (Day <= 10)
			{
				HandIn(Forgetful, Day);
			}
			for (const TCHAR* FactionId : { Guild, League, Clan, Hermits })
			{
				bSame &= Started(*Forgetful.Subsystem, FactionId) == Choices[Day].FindRef(FactionId);
			}
		}
		WithoutPlans += bSame ? 0 : 1;
	}
	AddInfo(FString::Printf(TEXT("A save of the example takes %d bytes. Without the plans, %d of %d continued runs decide something else within the run."),
		Bytes, WithoutPlans, Saves.Num()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSaveWithoutKnowledgeTest,
	"LivingWorldSim.Save.WorksWithoutKnowledgeToo", SaveTestFlags)

bool FLivingWorldSaveWithoutKnowledgeTest::RunTest(const FString& Parameters)
{
	FLegacyArrays Arrays;
	if (!TestTrue(TEXT("Content loads"), Arrays.Load()))
	{
		return false;
	}
	auto Make = [&Arrays]()
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Arrays.Register(*Subsystem);
		FExample::Configure(*Subsystem);
		Subsystem->LoadScenarioDefinition(Arrays.Scenario);
		return Subsystem;
	};
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Whole = Make();
	TArray<TStrongObjectPtr<ULivingWorldSimSubsystem>> Continued;
	int32 Bytes = 0;
	int32 Remembered = 0;
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Whole->RunDailySimulationTick();
		for (const TStrongObjectPtr<ULivingWorldSimSubsystem>& Other : Continued)
		{
			Other->RunDailySimulationTick();
			if (!TestEqual(*FString::Printf(TEXT("Continued run, day %d"), Day),
				OrderInsensitiveFingerprint(Other->GetSimulationState()), OrderInsensitiveFingerprint(Whole->GetSimulationState())))
			{
				return false;
			}
		}
		if (Day == 4 || Day == 9 || Day == 15)
		{
			FLivingWorldSimulationSave Save;
			FString Error;
			Continued.Add(Make());
			TestTrue(TEXT("Saved"), PassThroughDisk(*Whole, Save, Bytes));
			TestTrue(TEXT("Restored"), Continued.Last()->RestoreSimulation(Save, Error));
			Remembered += Save.ConversionMemory.Num();
			TestFalse(TEXT("Knowledge stays off"), Continued.Last()->GetSimulationState().Knowledge.bEnabled);
		}
	}
	TestTrue(TEXT("There were conversions to remember"), Remembered > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldSaveRefusalTest,
	"LivingWorldSim.Save.WhatDoesNotFitChangesNothing", SaveTestFlags)

bool FLivingWorldSaveRefusalTest::RunTest(const FString& Parameters)
{
	FExample Source;
	FExample Target;
	if (!TestTrue(TEXT("Both start"), StartBusy(Source) && StartBusy(Target)))
	{
		return false;
	}
	for (int32 Day = 0; Day < 5; ++Day)
	{
		Source.Subsystem->RunDailySimulationTick();
	}
	Target.Subsystem->RunDailySimulationTick();
	FLivingWorldSimulationSave Good;
	int32 Bytes = 0;
	TestTrue(TEXT("Saved"), PassThroughDisk(*Source.Subsystem, Good, Bytes));
	TestTrue(TEXT("A load menu can show what it is"), Good.SimulatedDay == 5 &&
		Good.ScenarioId == TEXT("Scenario.KnowledgeExample") && Good.SchemaVersion == FLivingWorldSimulationSave::CurrentSchemaVersion);

	AddExpectedError(TEXT("RestoreSimulation refused"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("SaveSimulation: no scenario is running"), EAutomationExpectedErrorFlags::Contains, 1);
	const FString Before = DescribeWorld(*Target.Subsystem);
	auto Refuse = [&](const TCHAR* What, const FLivingWorldSimulationSave& Save, const TCHAR* Named)
	{
		FString Error;
		TestFalse(What, Target.Subsystem->RestoreSimulation(Save, Error));
		TestTrue(*FString::Printf(TEXT("%s, and says so: %s"), What, *Error), Error.Contains(Named));
		TestEqual(TEXT("The running game is untouched"), DescribeWorld(*Target.Subsystem), Before);
	};
	Refuse(TEXT("Empty"), FLivingWorldSimulationSave(), TEXT("empty"));
	FLivingWorldSimulationSave Bad = Good;
	Bad.SchemaVersion = 99;
	Refuse(TEXT("From another version"), Bad, TEXT("99"));
	Bad = Good;
	Bad.ScenarioId = TEXT("Scenario.Elsewhere");
	Refuse(TEXT("Of another scenario"), Bad, TEXT("Scenario.Elsewhere"));
	Bad = Good;
	Bad.State.UnitGroups[0].UnitTypeId = TEXT("Dragon");
	Refuse(TEXT("With a unit that is gone"), Bad, TEXT("Dragon"));
	Bad = Good;
	Bad.SightStatId = TEXT("Smell");
	Refuse(TEXT("With a stat that is gone"), Bad, TEXT("Smell"));

	// Content that lost an action since the save was made.
	FExample Poorer;
	TestTrue(TEXT("The poorer content starts"), Poorer.LoadAndStart(EWithout::Surveys));
	FString Error;
	TestFalse(TEXT("With content that is gone"), Poorer.Subsystem->RestoreSimulation(Good, Error));

	// Content that gained something is fine. The old game does not use it.
	FExample Richer;
	Richer.LoadAssets();
	const TStrongObjectPtr<UResourceDefinition> Gold(NewDefinition<UResourceDefinition>());
	Gold->ResourceId = TEXT("Gold");
	Richer.Resources.Add(Gold.Get());
	TestTrue(TEXT("The richer content starts"), Richer.Start());
	TestTrue(TEXT("A new resource is no obstacle"), Richer.Subsystem->RestoreSimulation(Good, Error));
	Richer.Subsystem->RunDailySimulationTick();
	Source.Subsystem->RunDailySimulationTick();
	TestEqual(TEXT("And the game goes on as before"), DescribeWorld(*Richer.Subsystem), DescribeWorld(*Source.Subsystem));

	TestTrue(TEXT("The good save still fits"), Target.Subsystem->RestoreSimulation(Good, Error));
	FLivingWorldSimulationSave Nothing;
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Idle(NewDefinition<ULivingWorldSimSubsystem>());
	TestFalse(TEXT("Nothing runs, nothing is saved"), Idle->SaveSimulation(Nothing));
	return true;
}

} // namespace LivingWorldSaveTests

#endif
