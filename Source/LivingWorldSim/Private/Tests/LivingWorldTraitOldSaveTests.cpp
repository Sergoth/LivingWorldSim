#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// A save written by the code of 4822df6, before traits could change over time, and what that
// code did next. Both files are checked in and never written again:
//
//   -LivingWorldWriteTraitSave=<folder>   writes new ones there

namespace LivingWorldTraitOldSaveTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	constexpr int32 SavedOn = 4;
	constexpr int32 LastDay = 14;

	static TUniquePtr<FTraitedWorld> Make()
	{
		TUniquePtr<FTraitedWorld> World = MakeUnique<FTraitedWorld>(0.5f);
		World->Scenario->ScenarioId = TEXT("Scenario.Traits");
		World->DecisionDays = 3;
		World->FoodNeed->NeedScoreScale = 16.f;
		World->AddFood(1.f);
		World->AddOrder();
		World->Load();
		return World;
	}

	/** One day with what the game does on it, as text. */
	static FString Live(const FTraitedWorld& World, const int32 Day)
	{
		FString Error;
		if (Day == 2)
		{
			World.Subsystem->SetPersonalTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 3.f, Error);
		}
		if (Day == 6)
		{
			World.Subsystem->PublishTraitPackageContents(Order(), TEXT("Teachings"), { { TEXT("Learned"), 0.1f } }, Error);
		}
		if (Day == 9)
		{
			World.Subsystem->DetachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error);
		}
		if (Day == 12)
		{
			World.Subsystem->RemoveTraitActor(Order(), Error);
		}
		World.Tick();

		FString Text = FString::Printf(TEXT("Day %d%s"), Day, *Error);
		for (const FTraitActor& Actor : { FactionActor(), FactionActor(Rival), Mira() })
		{
			Text += TEXT(" | ") + FString::Join(
				FTraitModel::Describe(World.Subsystem->GetTraitBreakdown(Actor, Curiosity())), TEXT("; "));
		}
		return Text + World.DescribeMind() + World.DescribeMind(Rival);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitOldSaveTest,
	"LivingWorldSim.Traits.Save.ASaveFromBeforeTraitsHadTimeContinuesAsItDid", LivingWorldTraitOldSaveTests::Flags)
bool FLivingWorldTraitOldSaveTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitOldSaveTests;

	FString Folder;
	if (FParse::Value(FCommandLine::Get(), TEXT("LivingWorldWriteTraitSave="), Folder))
	{
		const TUniquePtr<FTraitedWorld> World = Make();
		const TStrongObjectPtr<ULivingWorldTestSaveGame> Written(NewDefinition<ULivingWorldTestSaveGame>());
		TArray<uint8> Bytes;
		TArray<FString> Days;
		for (int32 Day = 1; Day <= LastDay; ++Day)
		{
			const FString Text = Live(*World, Day);
			if (Day == SavedOn)
			{
				World->Subsystem->SaveSimulation(Written->Simulation);
				UGameplayStatics::SaveGameToMemory(Written.Get(), Bytes);
			}
			if (Day > SavedOn)
			{
				Days.Add(Text);
			}
		}
		return TestTrue(TEXT("Written"), FFileHelper::SaveArrayToFile(Bytes, *(Folder / TEXT("TraitsWithoutTime.sav"))) &&
			FFileHelper::SaveStringArrayToFile(Days, *(Folder / TEXT("TraitsWithoutTime.txt"))));
	}

	Folder = FPaths::GameSourceDir() / TEXT("LivingWorldSim/Private/Tests/Data");
	TArray<uint8> Bytes;
	TArray<FString> Expected;
	if (!TestTrue(TEXT("The files are there"), FFileHelper::LoadFileToArray(Bytes, *(Folder / TEXT("TraitsWithoutTime.sav"))) &&
		FFileHelper::LoadFileToStringArray(Expected, *(Folder / TEXT("TraitsWithoutTime.txt")))))
	{
		return false;
	}
	const TStrongObjectPtr<ULivingWorldTestSaveGame> Read(
		Cast<ULivingWorldTestSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
	const TUniquePtr<FTraitedWorld> World = Make();
	FString Error;
	if (!TestTrue(TEXT("It loads"), Read && World->Subsystem->RestoreSimulation(Read->Simulation, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Every day is there"), Expected.Num(), LastDay - SavedOn);
	for (int32 Index = 0; Index < Expected.Num(); ++Index)
	{
		if (!TestEqual(*FString::Printf(TEXT("Day %d"), SavedOn + 1 + Index), Live(*World, SavedOn + 1 + Index), Expected[Index]))
		{
			return false;
		}
	}
	return true;
}

#endif
