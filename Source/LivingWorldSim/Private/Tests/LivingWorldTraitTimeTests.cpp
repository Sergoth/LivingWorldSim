#if WITH_DEV_AUTOMATION_TESTS

#include "Data/TraitChangePreset.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// Traits that end, fade and grow, in a running simulation.

namespace LivingWorldTraitTimeTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** What the need used on each coming day, which is what the actor's decisions were made with. */
	static FString DecidedWith(const FTraitedWorld& World, const int32 Days, const FName Id = Explorer)
	{
		TArray<FString> Values;
		for (int32 Day = 0; Day < Days; ++Day)
		{
			World.Tick();
			Values.Add(FString::Printf(TEXT("%.2f"), World.Live(Id).Needs[0].ScoreScaleMultiplier - 1.f));
		}
		return FString::Join(Values, TEXT(" "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitDaysTest,
	"LivingWorldSim.Traits.Time.ThreeDaysAreThreeDaysOfDecisions", LivingWorldTraitTimeTests::Flags)
bool FLivingWorldTraitDaysTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitTimeTests;
	FString Error;

	{
		FTraitedWorld World;
		World.Give(World.Start().StartingTraits, *World.Inquisitive);
		World.Start().StartingTraits[0].Days = 3;
		TestTrue(TEXT("Loads"), World.Load());
		TestEqual(TEXT("It counts before the first day"), World.Value(), 0.1f, 0.0001f);
		TestEqual(TEXT("From the scenario, for the days of the row"), DecidedWith(World, 5), TEXT("0.10 0.10 0.10 0.00 0.00"));
		TestTrue(TEXT("Nothing is left of it"), World.TraitState().PersonalTraits.IsEmpty());
	}
	{
		FTraitedWorld World;
		World.Inquisitive->DurationDays = 3;
		World.Give(World.Start().StartingTraits, *World.Inquisitive);
		World.Give(World.Start(Rival).StartingTraits, *World.Inquisitive);
		World.Start(Rival).StartingTraits[0].Days = 1;
		TestTrue(TEXT("Loads"), World.Load());
		TestEqual(TEXT("For the days of the trait"), DecidedWith(World, 1), TEXT("0.10"));
		TestEqual(TEXT("A row of its own comes first"), DecidedWith(World, 1, Rival), TEXT("0.00"));
		TestEqual(TEXT("The third day"), DecidedWith(World, 2), TEXT("0.10 0.00"));
	}
	{
		FTraitedWorld World;
		TestTrue(TEXT("Loads"), World.Load());
		World.Tick();
		TestTrue(TEXT("Given by the game on the evening of day 1"),
			World.Subsystem->GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 2.f, 3, Error));
		TestEqual(TEXT("...it counts at once"), World.Value(), 0.2f, 0.0001f);
		TestEqual(TEXT("...and for three days"), DecidedWith(World, 4), TEXT("0.20 0.20 0.20 0.00"));

		World.Subsystem->GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 2.f, 3, Error);
		World.Tick();
		World.Subsystem->GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 1.f, 2, Error);
		TestEqual(TEXT("Given again it starts afresh"), DecidedWith(World, 3), TEXT("0.10 0.10 0.00"));

		World.Subsystem->GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 1.f, 2, Error);
		World.Subsystem->SetPersonalTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 1.f, Error);
		TestEqual(TEXT("AT1's function has no end, as the trait has none"), DecidedWith(World, 4), TEXT("0.10 0.10 0.10 0.10"));
	}

	// The day a morning rule gives something counts itself.
	{
		FTraitedWorld World;
		World.Load();
		FTraitWorldState State = World.TraitState();
		const TArray<TObjectPtr<UTraitDefinition>> Definitions = { World.Inquisitive.Get() };
		FTraitContext Context = FActorTraits::MakeContext(World.Subsystem->GetSimulationState(), Definitions);
		Context.Day = 5;
		FTraitModel::GrantTrait(State, Context, FactionActor(), TEXT("Inquisitive"), TEXT("Rule"), 1.f, 3, Error);
		FString Days;
		for (; Context.Day < 10; ++Context.Day)
		{
			FTraitModel::AdvanceDay(State, Context);
			Days += FString::FromInt(State.PersonalTraits.Num());
		}
		TestEqual(TEXT("Given on the morning of day 5: days 5 to 7"), Days, TEXT("11100"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitMembershipTest,
	"LivingWorldSim.Traits.Time.AMembershipCanEnd", LivingWorldTraitTimeTests::Flags)
bool FLivingWorldTraitMembershipTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitTimeTests;
	FString Error;

	FTraitedWorld World;
	// While it comes from a package, a trait's own days do not count.
	World.Learned->DurationDays = 1;
	World.AddOrder();
	World.Start().StartingPackages[0].Days = 2;
	TestTrue(TEXT("Loads"), World.Load());
	TestEqual(TEXT("Two days of membership"), DecidedWith(World, 3), TEXT("0.25 0.25 0.00"));
	TestEqual(TEXT("Another member stays"), World.Value(Rival), 0.25f, 0.0001f);
	TestTrue(TEXT("The package stays too"), FTraitModel::FindPackage(World.TraitState(), Order(), TEXT("Teachings")) != nullptr);

	ULivingWorldSimSubsystem& Sim = *World.Subsystem;
	TestTrue(TEXT("Joins again"), Sim.AttachTraitPackageForDays(FactionActor(), Order(), TEXT("Teachings"), 3, Error));
	World.Tick();
	TestTrue(TEXT("...and renews it"), Sim.AttachTraitPackageForDays(FactionActor(), Order(), TEXT("Teachings"), 2, Error));
	TestEqual(TEXT("...counted from then on"), DecidedWith(World, 3), TEXT("0.25 0.25 0.00"));
	Sim.AttachTraitPackageForDays(FactionActor(), Order(), TEXT("Teachings"), 1, Error);
	TestTrue(TEXT("Joining without a number"), Sim.AttachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error));
	TestEqual(TEXT("...has no end"), DecidedWith(World, 3), TEXT("0.25 0.25 0.25"));

	AddExpectedMessage(TEXT("refused, nothing has changed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	const FString Before = World.DescribeTraits();
	TestFalse(TEXT("Negative days for a package"),
		Sim.AttachTraitPackageForDays(FactionActor(), Order(), TEXT("Teachings"), -1, Error));
	TestFalse(TEXT("Negative days for a trait"),
		Sim.GrantTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 1.f, -1, Error));
	TestEqual(TEXT("Nothing changed"), World.DescribeTraits(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitChangeTest,
	"LivingWorldSim.Traits.Time.StrengthsFadeAndGrow", LivingWorldTraitTimeTests::Flags)
bool FLivingWorldTraitChangeTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitTimeTests;
	FString Error;

	auto Change = [](const ETraitChangeMode Mode, const float Goal, const float Speed)
	{
		FTraitChange Result;
		Result.Mode = Mode;
		Result.Goal = Goal;
		Result.PerDay = Speed;
		Result.HalvingDays = Speed;
		return Result;
	};
	struct FCase
	{
		const TCHAR* Name;
		FTraitChange Change;
		int32 Duration;
		float Strength;
		TArray<float> Expected;
	};
	constexpr ETraitChangeMode Steady = ETraitChangeMode::Steady;
	constexpr ETraitChangeMode Halves = ETraitChangeMode::Halves;
	const FCase Cases[] = {
		{ TEXT("fades steadily"), Change(Steady, 0.f, 0.3f), 0, 1.f, { 1.f, 0.7f, 0.4f, 0.1f, 0.f, 0.f } },
		{ TEXT("fades by half every day"), Change(Halves, 0.f, 1.f), 0, 1.f, { 1.f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f, 0.015625f, 0.f } },
		{ TEXT("fades by half every second day"), Change(Halves, 0.f, 2.f), 0, 1.f, { 1.f, 0.70711f, 0.5f, 0.35355f, 0.25f } },
		{ TEXT("grows steadily"), Change(Steady, 0.5f, 0.2f), 0, 0.2f, { 0.2f, 0.4f, 0.5f, 0.5f } },
		{ TEXT("grows by halves"), Change(Halves, 1.f, 1.f), 0, 0.2f, { 0.2f, 0.6f, 0.8f, 0.9f } },
		{ TEXT("sinks to a rest that stays"), Change(Steady, 0.5f, 0.4f), 0, 1.f, { 1.f, 0.6f, 0.5f, 0.5f } },
		{ TEXT("ends before it has faded"), Change(Steady, 0.f, 0.3f), 2, 1.f, { 1.f, 0.7f, 0.f } },
	};

	for (const FCase& Case : Cases)
	{
		FTraitedWorld World;
		World.Learned->OwnChange = Case.Change;
		World.Learned->DurationDays = Case.Duration;
		World.Give(World.Start().StartingTraits, *World.Learned, Case.Strength);
		TestTrue(TEXT("Loads"), World.Load());

		const TArray<float> Preview = FTraitModel::PreviewStrengths(*World.Learned, Case.Strength, Case.Expected.Num(), Error);
		for (int32 Index = 0; Index < Case.Expected.Num(); ++Index)
		{
			World.Tick();
			const FString What = FString::Printf(TEXT("%s, day %d"), Case.Name, Index + 1);
			TestEqual(*What, World.Value(), Case.Expected[Index], 0.0001f);
			TestEqual(*(What + TEXT(": the need used it")),
				World.Live().Needs[0].ScoreScaleMultiplier, 1.f + Case.Expected[Index], 0.0001f);
			TestEqual(*(What + TEXT(": the preview said so")),
				Preview.IsValidIndex(Index) ? Preview[Index] : 0.f, World.Value(), 0.f);
		}
		TestEqual(TEXT("Nothing is kept of a trait that is gone"),
			World.TraitState().PersonalTraits.Num(), Case.Expected.Last() > 0.f ? 1 : 0);
	}

	// In a package it does not change, and a preset is shared.
	{
		FTraitedWorld World;
		const TStrongObjectPtr<UTraitChangePreset> Preset(NewDefinition<UTraitChangePreset>());
		Preset->Change = Change(Steady, 0.f, 0.5f);
		World.Learned->ChangePreset = Preset.Get();
		World.Learned->OwnChange = Change(Steady, 0.f, 0.1f);
		World.Inquisitive->ChangePreset = Preset.Get();
		World.AddOrder();
		World.Give(World.Start().StartingTraits, *World.Inquisitive);
		TestTrue(TEXT("Loads"), World.Load());
		TestEqual(TEXT("Only the trait of its own fades"), DecidedWith(World, 3), TEXT("0.35 0.30 0.25"));

		FTraitLines Log;
		Preset->PreviewChange();
		World.Learned->PreviewChange();
		const FString Text = Log.Take();
		TestTrue(TEXT("The preview is in the log"), Text.Contains(TEXT("  Day  1  1.000")) &&
			Text.Contains(TEXT("  Day  2  0.500")) && Text.Contains(TEXT("  Day  3  gone")));
	}

	// Given before traits had days, or before this one had a change: it starts the next morning.
	{
		FTraitedWorld World;
		World.Scenario->ScenarioId = TEXT("Scenario.Traits");
		World.Give(World.Start().StartingTraits, *World.Learned, 0.8f);
		TestTrue(TEXT("Loads"), World.Load());
		World.Tick();
		World.Tick();
		FLivingWorldSimulationSave Old;
		TestTrue(TEXT("Saved"), World.Save(Old));
		Old.State.Traits.PersonalTraits[0].FirstDay = 0;
		World.Learned->DurationDays = 1;
		World.Learned->OwnChange = Change(Steady, 0.f, 0.2f);
		TestTrue(TEXT("Restored"), World.Subsystem->RestoreSimulation(Old, Error));
		TestEqual(TEXT("It fades, but its end was decided when it was given"), DecidedWith(World, 4), TEXT("0.60 0.40 0.20 0.00"));
	}

	// Numbers that cannot work.
	for (const FTraitChange& Bad : { Change(Steady, 0.f, 0.f), Change(Steady, -1.f, 0.1f), Change(Halves, 0.f, 0.f) })
	{
		FTraitedWorld World;
		World.Learned->OwnChange = Bad;
		TestFalse(TEXT("Has a problem"), FTraitModel::FindProblem(Bad).IsEmpty());
		TestTrue(TEXT("...so there is no preview"), FTraitModel::PreviewStrengths(*World.Learned, 1.f, 5, Error).IsEmpty() && !Error.IsEmpty());
	}
	return true;
}

#endif
