#if WITH_DEV_AUTOMATION_TESTS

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

#endif
