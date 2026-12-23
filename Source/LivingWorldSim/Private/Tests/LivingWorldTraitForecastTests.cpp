#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// What a faction expects of its own curiosity, and what its plans make of that.

namespace LivingWorldTraitForecastTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** Gathering and surveying are a close call here, and plans last several days. */
	static TUniquePtr<FTraitedWorld> Make(const bool bFades, const float Strength = 1.f, const int32 Days = 0)
	{
		TUniquePtr<FTraitedWorld> World = MakeUnique<FTraitedWorld>(1.f);
		World->Scenario->ScenarioId = TEXT("Scenario.Traits");
		World->DecisionDays = 3;
		World->FoodNeed->NeedScoreScale = 16.f;
		World->AddFood(2.f);
		World->Learned->DurationDays = Days;
		if (bFades)
		{
			World->Learned->OwnChange.Mode = ETraitChangeMode::Steady;
			World->Learned->OwnChange.PerDay = 0.1f;
		}
		World->Give(World->Start().StartingTraits, *World->Learned, Strength);
		World->Load();
		return World;
	}

	static const FHorizonPlanCommitment& Plan(const FTraitedWorld& World)
	{
		return *World.Subsystem->FindPlanCommitment(Explorer);
	}

	static TArray<float> Expect(const FTraitedWorld& World, const int32 Days)
	{
		TArray<TObjectPtr<UTraitDefinition>> Definitions(World.Traits);
		return FActorTraits::Forecast(
			World.Subsystem->GetSimulationState(), Definitions, {}, FactionActor(), Curiosity(), Days);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitScheduleTest,
	"LivingWorldSim.Traits.Forecast.OnlyTheUnexpectedReplans", LivingWorldTraitForecastTests::Flags)
bool FLivingWorldTraitScheduleTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitForecastTests;
	const TCHAR* const Reason = TEXT("curiosity changed");
	constexpr int32 Days = 12;
	FString Error;

	struct FCase
	{
		const TCHAR* Name;
		bool bFades;
		float Strength;
		int32 Duration;
	};
	for (const FCase& Case : { FCase{ TEXT("fading"), true, 1.f, 0 }, FCase{ TEXT("ending"), false, 0.8f, 5 },
		FCase{ TEXT("fading and ending"), true, 0.9f, 4 } })
	{
		const TUniquePtr<FTraitedWorld> World = Make(Case.bFades, Case.Strength, Case.Duration);
		const TArray<float> Expected = Expect(*World, Days);
		int32 Changes = 0;
		int32 Followed = 0;
		float Last = World->Value();
		for (int32 Day = 1; Day <= Days; ++Day)
		{
			World->Tick();
			Changes += FMath::Abs(World->Value() - Last) > 0.05f ? 1 : 0;
			Followed += Plan(*World).bLastCallFollowedCommitment ? 1 : 0;
			Last = World->Value();
			TestEqual(*FString::Printf(TEXT("%s: what was expected of day %d happened"), Case.Name, Day),
				Last, Expected[Day], 0.f);
			TestFalse(*FString::Printf(TEXT("%s: day %d replanned: %s"), Case.Name, Day, *Plan(*World).LastReplanReason),
				Plan(*World).LastReplanReason.Contains(Reason));
			TestEqual(TEXT("The need used today's"), World->Live().Needs[0].ScoreScaleMultiplier, 1.f + Last, 0.0001f);
		}
		TestTrue(TEXT("Something changed"), Changes > 0);
		TestTrue(TEXT("Plans were followed"), Followed > 0);
	}

	// The same trait taken away or given in the middle of a plan.
	for (const bool bTaken : { true, false })
	{
		const TUniquePtr<FTraitedWorld> World = Make(true, 0.5f);
		World->Tick();
		if (!TestTrue(TEXT("The plan goes on tomorrow"), Plan(*World).HasRemainingDays()))
		{
			return false;
		}
		TestTrue(TEXT("Changed"), bTaken
			? World->Subsystem->RemovePersonalTrait(FactionActor(), TEXT("Learned"), TEXT("Scenario"), Error)
			: World->Subsystem->GrantTrait(FactionActor(), TEXT("Learned"), TEXT("Quest"), 0.3f, 2, Error));
		World->Tick();
		TestTrue(*FString::Printf(TEXT("The plan is dropped: %s"), *Plan(*World).LastReplanReason),
			Plan(*World).LastReplanReason.Contains(Reason));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitForecastTest,
	"LivingWorldSim.Traits.Forecast.LooksAheadWithoutATrace", LivingWorldTraitForecastTests::Flags)
bool FLivingWorldTraitForecastTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitForecastTests;
	FString Error;

	// Everything that can end or fade, at once.
	const TUniquePtr<FTraitedWorld> World = Make(true, 0.3f);
	World->Subsystem->AddTraitActor(Order(), {}, Error);
	World->Subsystem->PublishTraitPackageContents(Order(), TEXT("Teachings"), { { TEXT("Inquisitive"), 2.f } }, Error);
	World->Subsystem->AttachTraitPackageForDays(FactionActor(), Order(), TEXT("Teachings"), 3, Error);
	World->Subsystem->GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 1.f, 2, Error);
	World->Subsystem->GrantTrait(FactionActor(Rival), TEXT("Learned"), TEXT("Quest"), 1.f, 2, Error);

	const FString Before = World->DescribeTraits();
	const FString Mind = World->DescribeMind();
	const TArray<float> Expected = Expect(*World, 6);
	const TArray<float> ByHand = { 0.6f, 0.6f, 0.5f, 0.3f, 0.f, 0.f, 0.f };
	for (int32 Day = 0; Day < ByHand.Num(); ++Day)
	{
		TestEqual(*FString::Printf(TEXT("By hand, day %d"), Day), Expected[Day], ByHand[Day], 0.0001f);
	}
	for (int32 Repeat = 0; Repeat < 3; ++Repeat)
	{
		World->Subsystem->GenerateHorizonActionPlan(World->Live());
		World->Subsystem->GenerateGreedyActionPlan(World->Live());
		TestTrue(TEXT("The same every time"), Expect(*World, 6) == Expected);
	}
	TestEqual(TEXT("No trace in the traits"), World->DescribeTraits(), Before);
	TestEqual(TEXT("...or in the faction"), World->DescribeMind(), Mind);

	// A plan knows how much the need will count on each of its days.
	World->Tick();
	const FHorizonPlanCommitment& Made = Plan(*World);
	TestTrue(TEXT("The plan has several days"), Made.Days.Num() > 1);
	for (int32 Index = 0; Index < Made.Days.Num(); ++Index)
	{
		TestEqual(*FString::Printf(TEXT("Planned day %d"), Index + 1),
			Made.Days[Index].ExpectedNeeds[0].ScoreScaleMultiplier, 1.f + ByHand[Index + 1], 0.0001f);
	}

	// Whom to visit is judged by the day the report arrives.
	FExplorationNeed Need;
	Need.BaseScoreScale = 40.f;
	Need.ScoreScaleMultipliers = { 1.5f, 1.25f, 1.f };
	TestEqual(TEXT("Today"), Need.GetScoreScale(0), 60.0);
	TestEqual(TEXT("In two days"), Need.GetScoreScale(2), 40.0);
	TestEqual(TEXT("Later than was worked out"), Need.GetScoreScale(9), 40.0);
	return true;
}

#endif
