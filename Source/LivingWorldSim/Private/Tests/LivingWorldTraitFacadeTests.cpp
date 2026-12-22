#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/OutputDevice.h"
#include "Misc/ScopeLock.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// Everything a Blueprint can do with traits, the text a designer reads, and going on from a save.

namespace LivingWorldTraitFacadeTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** Collects what the log says about traits while it exists. */
	class FTraitLines : public FOutputDevice
	{
	public:
		FTraitLines() { GLog->AddOutputDevice(this); }
		virtual ~FTraitLines() override { GLog->RemoveOutputDevice(this); }

		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type, const FName& Category) override
		{
			const FString Line(Text);
			if (Category == TEXT("LogTemp") && (Line.StartsWith(TEXT("Traits |")) || Line.StartsWith(TEXT("  "))))
			{
				FScopeLock Lock(&Guard);
				Lines.Add(Line);
			}
		}

		FString Take()
		{
			GLog->Flush();
			FScopeLock Lock(&Guard);
			return FString::Join(MoveTemp(Lines), TEXT("\n"));
		}

	private:
		FCriticalSection Guard;
		TArray<FString> Lines;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitFacadeTest,
	"LivingWorldSim.Traits.Blueprint.ChangesAndRefusals", LivingWorldTraitFacadeTests::Flags)
bool FLivingWorldTraitFacadeTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitFacadeTests;

	FTraitedWorld World;
	World.AddOrder();
	World.Start().Curiosity = 0.2f;
	FTraitEffect& Bold = World.Inquisitive->Effects.AddDefaulted_GetRef();
	Bold.Target = Courage();
	Bold.Amount = 3.f;
	if (!TestTrue(TEXT("The scenario loads"), World.Load()))
	{
		return false;
	}
	ULivingWorldSimSubsystem& Sim = *World.Subsystem;
	FString Error;

	// A newcomer gets a package as it is now, not as it was.
	const FTraitActor Pupil(TEXT("Person"), TEXT("Pupil"));
	TestTrue(TEXT("The order revises"), Sim.PublishTraitPackageContents(Order(), TEXT("Teachings"),
		{ { TEXT("Learned"), 0.4f }, { TEXT("Inquisitive"), 1.f } }, Error));
	TestTrue(TEXT("Somebody joins later"), Sim.AddTraitActor(Pupil, {}, Error) &&
		Sim.AttachTraitPackage(Pupil, Order(), TEXT("Teachings"), Error));
	TestEqual(TEXT("...and has the revision"), World.Value(Pupil), 0.5f, 0.0001f);
	TestEqual(TEXT("...like the older members"), World.Value(), 0.7f, 0.0001f);
	TestTrue(TEXT("The asset can be published again"), Sim.PublishTraitPackage(Order(), World.Teachings.Get(), Error));
	TestEqual(TEXT("...which takes the revision back for all"), World.Value(Pupil), 0.25f, 0.0001f);
	TestEqual(TEXT("...as a third one"), World.TraitState().Packages[0].Revision, 3);
	TestEqual(TEXT("The asset is what it was"), World.Teachings->Traits[0].Strength, 0.25f);

	// A value only the game knows is not limited. Curiosity is.
	TestEqual(TEXT("The game's own value"), Sim.GetModifiedValue(Mira(), Courage(), 10.f), 13.f);
	TestEqual(TEXT("...or without a base"), Sim.GetEffectiveValue(Mira(), Courage()), 3.f);
	TestEqual(TEXT("Curiosity stays within its limits"), Sim.GetModifiedValue(Mira(), Curiosity(), 7.f), 1.f);

	AddExpectedMessage(TEXT("refused, nothing has changed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("There is no actor"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	const FTraitActor Nobody(TEXT("Person"), TEXT("Nobody"));
	UTraitPackageDefinition* Unknown = NewDefinition<UTraitPackageDefinition>();
	Unknown->PackageId = TEXT("Teachings");
	const TPair<const TCHAR*, TFunction<bool()>> Attempts[] = {
		{ TEXT("a trait for nobody"), [&]() { return Sim.SetPersonalTrait(Nobody, TEXT("Learned"), TEXT("X"), 1.f, Error); } },
		{ TEXT("an unknown trait"), [&]() { return Sim.SetPersonalTrait(Mira(), TEXT("Lernt"), TEXT("X"), 1.f, Error); } },
		{ TEXT("no strength"), [&]() { return Sim.SetPersonalTrait(Mira(), TEXT("Learned"), TEXT("X"), 0.f, Error); } },
		{ TEXT("taking what nobody gave"), [&]() { return Sim.RemovePersonalTrait(Mira(), TEXT("Learned"), TEXT("X"), Error); } },
		{ TEXT("a package asset that is not active"), [&]() { return Sim.PublishTraitPackage(Order(), Unknown, Error); } },
		{ TEXT("no package asset"), [&]() { return Sim.PublishTraitPackage(Order(), nullptr, Error); } },
		{ TEXT("a revision that is half right"), [&]() { return Sim.PublishTraitPackageContents(Order(), TEXT("Teachings"),
			{ { TEXT("Learned"), 0.9f }, { TEXT("Lernt"), 1.f } }, Error); } },
		{ TEXT("a package of somebody else"), [&]() { return Sim.AttachTraitPackage(Mira(), Pupil, TEXT("Teachings"), Error); } },
		{ TEXT("leaving what one never joined"), [&]() { return Sim.DetachTraitPackage(Mira(), Order(), TEXT("Teachings"), Error); } },
		{ TEXT("adding a faction"), [&]() { return Sim.AddTraitActor(FactionActor(TEXT("New")), {}, Error); } },
		{ TEXT("adding somebody twice"), [&]() { return Sim.AddTraitActor(Mira(), {}, Error); } },
		{ TEXT("removing a faction"), [&]() { return Sim.RemoveTraitActor(FactionActor(), Error); } },
		{ TEXT("refreshing nobody"), [&]() { return Sim.RefreshBaseValues(Nobody, Error); } },
	};
	const FString Before = World.DescribeTraits();
	for (const auto& Attempt : Attempts)
	{
		Error.Reset();
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Attempt.Key), Attempt.Value());
		TestFalse(*FString::Printf(TEXT("...with a reason: %s"), Attempt.Key), Error.IsEmpty());
		TestEqual(*FString::Printf(TEXT("...and nothing changed: %s"), Attempt.Key), World.DescribeTraits(), Before);
	}
	TestEqual(TEXT("Nobody's value is 0"), Sim.GetEffectiveValue(Nobody, Curiosity()), 0.f);

	TestTrue(TEXT("The order is dissolved"), Sim.RemoveTraitActor(Order(), Error));
	TestEqual(TEXT("...and its members keep only their own"), World.Value(), 0.2f, 0.0001f);
	World.Tick();
	TestEqual(TEXT("The next decision uses that"), World.Live().Needs[0].ScoreScaleMultiplier, 1.2f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitBreakdownTest,
	"LivingWorldSim.Traits.Blueprint.TheBreakdownTellsEverything", LivingWorldTraitFacadeTests::Flags)
bool FLivingWorldTraitBreakdownTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitFacadeTests;

	FTraitedWorld World(1.f);
	World.AddOrder();
	World.Start().Curiosity = 0.2f;
	const TStrongObjectPtr<UTraitDefinition> Rivalry(NewDefinition<UTraitDefinition>());
	FTraitedWorld::SetUp(*Rivalry, TEXT("Rivalry"), 0.05f);
	Rivalry->Effects[0].Conditions.AddDefaulted_GetRef().Trait = World.Inquisitive.Get();
	World.Traits.Add(Rivalry.Get());
	World.Give(World.Start().StartingTraits, *Rivalry);
	if (!TestTrue(TEXT("The scenario loads"), World.Load()))
	{
		return false;
	}

	const FTraitBreakdown Breakdown = World.Subsystem->GetTraitBreakdown(FactionActor(), Curiosity());
	double Sum = Breakdown.BaseValue;
	for (const FTraitContribution& Entry : Breakdown.Contributions)
	{
		Sum += Entry.bActive ? Entry.Amount : 0.0;
	}
	TestEqual(TEXT("The lines add up"), Sum, Breakdown.Sum);
	TestEqual(TEXT("...to more than is allowed"), Breakdown.Sum, 1.2, 0.0001);
	TestEqual(TEXT("...so the rest is cut off"), Breakdown.EffectiveValue, 1.f);
	const TArray<FString> Expected = {
		TEXT("Traits | Faction Explorers | LivingWorld.Modifier.Curiosity"),
		TEXT("  Base (authored)                                                         0.20"),
		TEXT("  Inactive  Personal  Rivalry  source Scenario  needs trait Inquisitive  (+0.05)"),
		TEXT("  Package   Teachings  Learned  issuer Organization Order  revision 1    +1.00"),
		TEXT("  Sum 1.20 | allowed 0 to 1 | effective 1.00"),
	};
	TestEqual(TEXT("The text a designer reads"),
		FString::Join(FTraitModel::Describe(Breakdown), TEXT("\n")), FString::Join(Expected, TEXT("\n")));

	World.Tick();
	TestEqual(TEXT("The need used that value"), World.Live().Needs[0].ScoreScaleMultiplier, 1.f + Breakdown.EffectiveValue);

	FTraitLines Log;
	World.Subsystem->LogTraits(FactionActor());
	TestEqual(TEXT("The log says the same"), Log.Take(), FString::Join(Expected, TEXT("\n")));
	World.Subsystem->LogTraits(FTraitActor());
	const FString Everybody = Log.Take();
	for (const TCHAR* Part : { TEXT("Faction Explorers | "), TEXT("Faction Rivals | "), TEXT("Person Mira | "),
		TEXT("Organization Order | no value is changed") })
	{
		TestTrue(*FString::Printf(TEXT("Without an actor it lists everybody: %s"), Part), Everybody.Contains(Part));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitStartNotesTest,
	"LivingWorldSim.Traits.Scenario.SetupsWithoutEffectAreNoted", LivingWorldTraitFacadeTests::Flags)
bool FLivingWorldTraitStartNotesTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitFacadeTests;

	auto Notes = [this](const bool bKnowledge, const bool bUnread)
	{
		FTraitedWorld World;
		World.AddOrder();
		World.Scenario->bEnableKnowledge = bKnowledge;
		if (bUnread)
		{
			World.Inquisitive->Effects[0].Target = Courage();
		}
		FTraitLines Log;
		TestTrue(TEXT("The scenario loads"), World.Load());
		return Log.Take();
	};
	const TCHAR* const Unread = TEXT("which nothing in the simulation reads");
	const TCHAR* const Off = TEXT("but Knowledge is off");

	const FString Usual = Notes(true, false);
	TestFalse(TEXT("The usual setup needs no note"), Usual.Contains(Unread) || Usual.Contains(Off));
	const FString GameOnly = Notes(true, true);
	TestTrue(TEXT("A value only the game reads is noted"), GameOnly.Contains(Unread) && !GameOnly.Contains(Off));
	const FString Without = Notes(false, false);
	TestTrue(TEXT("Curiosity without knowledge is noted"), Without.Contains(Off) && !Without.Contains(Unread));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitContinuationTest,
	"LivingWorldSim.Traits.Save.AContinuedRunMatchesAnUninterruptedOne", LivingWorldTraitFacadeTests::Flags)
bool FLivingWorldTraitContinuationTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitFacadeTests;
	const FFormulaInputs Inputs;
	ULivingWorldTestFormula::Intelligence.Add(Rival, 6.f);

	auto Make = []()
	{
		TUniquePtr<FTraitedWorld> World = MakeUnique<FTraitedWorld>(0.5f);
		World->Scenario->ScenarioId = TEXT("Scenario.Traits");
		World->DecisionDays = 3;
		World->FoodNeed->NeedScoreScale = 16.f;
		World->AddFood(1.f);
		World->AddOrder();
		World->AddFormula(FActorTraits::FactionKind, ULivingWorldTestFormula::StaticClass());
		World->Load();
		return World;
	};
	// A revision, somebody leaving, an attribute, and the order's end, each on its day.
	auto Live = [this](const FTraitedWorld& World, const int32 Day)
	{
		FString Error;
		bool bDone = true;
		if (Day == 2)
		{
			bDone = World.Subsystem->PublishTraitPackageContents(Order(), TEXT("Teachings"), { { TEXT("Learned"), 1.f } }, Error);
		}
		if (Day == 5)
		{
			bDone = World.Subsystem->DetachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error);
		}
		if (Day == 7)
		{
			bDone = World.Subsystem->SetPersonalTrait(FactionActor(), TEXT("Inquisitive"), TEXT("Quest"), 3.f, Error);
		}
		if (Day == 9)
		{
			bDone = World.Subsystem->RemoveTraitActor(Order(), Error);
		}
		TestTrue(*FString::Printf(TEXT("Day %d's change: %s"), Day, *Error), bDone);
		World.Tick();
	};
	auto Describe = [](const FTraitedWorld& World)
	{
		return World.DescribeMind() + World.DescribeMind(Rival) + World.DescribeTraits();
	};

	constexpr int32 LastDay = 14;
	const TUniquePtr<FTraitedWorld> Whole = Make();
	TArray<FString> Expected;
	TArray<FLivingWorldSimulationSave> Saves;
	Expected.SetNum(LastDay + 1);
	Saves.SetNum(LastDay + 1);
	for (int32 Day = 1; Day <= LastDay; ++Day)
	{
		Live(*Whole, Day);
		Expected[Day] = Describe(*Whole);
		TestTrue(TEXT("Saved"), Whole->Save(Saves[Day]));
	}
	for (int32 SavedOn = 1; SavedOn < LastDay; ++SavedOn)
	{
		const TUniquePtr<FTraitedWorld> Continued = Make();
		FString Error;
		if (!TestTrue(TEXT("Restored"), Continued->Subsystem->RestoreSimulation(Saves[SavedOn], Error)))
		{
			AddError(Error);
			return false;
		}
		for (int32 Day = SavedOn; Day <= LastDay; ++Day)
		{
			if (Day > SavedOn)
			{
				Live(*Continued, Day);
			}
			if (!TestEqual(*FString::Printf(TEXT("Saved on day %d, compared on day %d"), SavedOn, Day), Describe(*Continued), Expected[Day]))
			{
				return false;
			}
		}
	}
	return true;
}

#endif
