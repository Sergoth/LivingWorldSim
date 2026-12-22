#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"

#include <limits>

// Traits in a running simulation: how they start, where base values come from, and saving.

namespace LivingWorldActorTraitsTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitScenarioStartTest,
	"LivingWorldSim.Traits.Scenario.StartsWithExactlyWhatItSays", LivingWorldActorTraitsTests::Flags)
bool FLivingWorldTraitScenarioStartTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldActorTraitsTests;

	FTraitedWorld World;
	World.AddOrder();
	World.Start().Curiosity = 0.2f;
	World.Give(World.Start().StartingTraits, *World.Inquisitive, 2.f);
	if (!TestTrue(TEXT("The scenario loads"), World.Load()))
	{
		return false;
	}
	TestEqual(TEXT("Authored 0.20, own 0.20, package 0.25"), World.Value(), 0.65f, 0.0001f);
	TestEqual(TEXT("The other follower has the package only"), World.Value(Rival), 0.25f, 0.0001f);
	TestEqual(TEXT("A person has values without a faction"), World.Value(Mira()), 0.4f, 0.0001f);
	TestEqual(TEXT("The issuer gets nothing from its own package"), World.Value(Order()), 0.f);
	TestTrue(TEXT("There is one package at revision 1 for both"), World.TraitState().Packages.Num() == 1 &&
		World.TraitState().Packages[0].Revision == 1 && World.TraitState().Attachments.Num() == 2);
	TestEqual(TEXT("The authored number is still what it was"), World.Live().Curiosity, 0.2f);

	// Which assets and rows come first makes no difference.
	FTraitedWorld Reversed;
	Reversed.AddOrder();
	Reversed.Start().Curiosity = 0.2f;
	Reversed.Give(Reversed.Start().StartingTraits, *Reversed.Inquisitive, 2.f);
	Algo::Reverse(Reversed.Scenario->FactionStarts);
	Algo::Reverse(Reversed.Scenario->OtherActors);
	Algo::Reverse(Reversed.Traits);
	TestTrue(TEXT("The scenario loads backwards"), Reversed.Load());
	for (const FTraitActor& Actor : { FactionActor(), FactionActor(Rival), Mira() })
	{
		TestTrue(*FString::Printf(TEXT("%s explains itself the same way"), *Actor.ToString()),
			FTraitModel::Describe(World.Subsystem->GetTraitBreakdown(Actor, Curiosity())) ==
			FTraitModel::Describe(Reversed.Subsystem->GetTraitBreakdown(Actor, Curiosity())));
	}

	// A mistake refuses the whole start and leaves the running one alone.
	const FString Before = World.DescribeTraits();
	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);
	UTraitDefinition* Stranger = NewDefinition<UTraitDefinition>();
	Stranger->TraitId = TEXT("Inquisitive");
	const TPair<const TCHAR*, TFunction<void(UScenarioDefinition&)>> Mistakes[] = {
		{ TEXT("an inactive trait"), [&](UScenarioDefinition& S) { World.Give(S.FactionStarts[0].StartingTraits, *Stranger); } },
		{ TEXT("an empty trait row"), [](UScenarioDefinition& S) { S.FactionStarts[0].StartingTraits.AddDefaulted(); } },
		{ TEXT("a trait twice"), [&](UScenarioDefinition& S) { World.Give(S.FactionStarts[0].StartingTraits, *World.Inquisitive); } },
		{ TEXT("no strength"), [](UScenarioDefinition& S) { S.FactionStarts[0].StartingTraits[0].Strength = 0.f; } },
		{ TEXT("an empty package row"), [](UScenarioDefinition& S) { S.FactionStarts[0].StartingPackages.AddDefaulted(); } },
		{ TEXT("a package twice"), [&](UScenarioDefinition& S) { World.Give(S.FactionStarts[0].StartingPackages, *World.Teachings, Order()); } },
		{ TEXT("a misspelt issuer"), [](UScenarioDefinition& S) { S.FactionStarts[0].StartingPackages[0].Issuer.Id = TEXT("Ordr"); } },
		{ TEXT("an actor of the reserved kind"), [](UScenarioDefinition& S) { S.OtherActors[1].Actor.Kind = TEXT("Faction"); } },
		{ TEXT("an actor twice"), [](UScenarioDefinition& S) { S.OtherActors[1].Actor = S.OtherActors[0].Actor; } },
		{ TEXT("a formula row without a formula"), [&](UScenarioDefinition&) { World.AddFormula(NAME_None, nullptr); } },
		{ TEXT("an abstract formula"), [&](UScenarioDefinition&) { World.AddFormula(NAME_None, UBaseValueFormula::StaticClass()); } },
		{ TEXT("two formulas for one kind"), [&](UScenarioDefinition&)
			{
				World.AddFormula(TEXT("Person"), ULivingWorldTestFormula::StaticClass());
				World.AddFormula(TEXT("Person"), ULivingWorldTestConstantFormula::StaticClass());
			} },
	};
	for (const auto& Mistake : Mistakes)
	{
		const TArray<FScenarioFactionStart> Starts = World.Scenario->FactionStarts;
		const TArray<FScenarioTraitActorStart> Others = World.Scenario->OtherActors;
		Mistake.Value(*World.Scenario);
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Mistake.Key), World.Subsystem->LoadScenarioDefinition(World.Scenario.Get()));
		TestEqual(*FString::Printf(TEXT("...and nothing changed: %s"), Mistake.Key), World.DescribeTraits(), Before);
		World.Scenario->FactionStarts = Starts;
		World.Scenario->OtherActors = Others;
		World.Scenario->BaseValueFormulas.Reset();
	}

	// The next scenario is another world.
	World.Scenario->OtherActors.Reset();
	for (FScenarioFactionStart& Start : World.Scenario->FactionStarts)
	{
		Start.StartingTraits.Reset();
		Start.StartingPackages.Reset();
	}
	TestTrue(TEXT("Another scenario loads"), World.Subsystem->LoadScenarioDefinition(World.Scenario.Get()));
	TestTrue(TEXT("...without anything of the first one"), World.TraitState().OtherActors.IsEmpty() &&
		World.TraitState().PersonalTraits.IsEmpty() && World.TraitState().Packages.IsEmpty() &&
		World.TraitState().Attachments.IsEmpty() && World.TraitState().RecordedBases.IsEmpty());
	TestEqual(TEXT("...so only the authored number is left"), World.Value(), 0.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitFormulaTest,
	"LivingWorldSim.Traits.BaseValues.FormulasAreRecordedOnce", LivingWorldActorTraitsTests::Flags)
bool FLivingWorldTraitFormulaTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldActorTraitsTests;
	const FFormulaInputs Inputs;
	using FFormula = ULivingWorldTestFormula;

	// A hundred people and no planner among them.
	FTraitedWorld World;
	World.Start().Curiosity = 0.2f;
	World.AddOrder();
	TArray<FTraitActor> People;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		FScenarioTraitActorStart& Start = World.Scenario->OtherActors.AddDefaulted_GetRef();
		Start.Actor = FTraitActor(TEXT("Person"), *FString::Printf(TEXT("Villager%c%c"), TEXT('A') + Index / 10, TEXT('A') + Index % 10));
		FFormula::Intelligence.Add(Start.Actor.Id, 0.1f * Index);
		People.Add(Start.Actor);
	}
	World.AddFormula(TEXT("Person"), FFormula::StaticClass());
	if (!TestTrue(TEXT("The scenario loads"), World.Load()))
	{
		return false;
	}
	bool bAll = true;
	for (int32 Index = 0; Index < People.Num(); ++Index)
	{
		bAll &= FMath::IsNearlyEqual(World.Value(People[Index]), 0.1f * Index / 20.f, 0.0001f);
	}
	TestTrue(TEXT("One row serves them all from the start"), bAll);
	TestEqual(TEXT("...each once"), FFormula::Runs, 101);
	TestEqual(TEXT("Who has no attribute keeps the authored value, plus the trait"), World.Value(Mira()), 0.4f, 0.0001f);
	TestEqual(TEXT("A faction is of another kind"), World.Value(), 0.45f, 0.0001f);

	// The attribute changes. Nothing follows until the formula runs again.
	const FTraitActor Someone = People[40];
	FString Error;
	FFormula::Intelligence.Add(Someone.Id, 16.f);
	TestEqual(TEXT("The record stands"), World.Value(Someone), 0.2f, 0.0001f);
	FFormula::Runs = 0;
	TestTrue(TEXT("The game can ask for it"), World.Subsystem->RefreshBaseValues(Someone, Error));
	TestEqual(TEXT("...and gets the new number"), World.Value(Someone), 0.8f, 0.0001f);
	TestEqual(TEXT("...for that one only"), FFormula::Runs, 1);
	FFormula::Intelligence.Add(Someone.Id, 12.f);
	FFormula::Runs = 0;
	World.Tick();
	TestEqual(TEXT("Otherwise it follows in the morning"), World.Value(Someone), 0.6f, 0.0001f);
	TestEqual(TEXT("A whole day with planning runs each formula once"), FFormula::Runs, 101);

	// An invalid result.
	AddExpectedMessage(TEXT("returned no valid number"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	FFormula::Intelligence.Add(Someone.Id, std::numeric_limits<float>::quiet_NaN());
	World.Tick();
	TestEqual(TEXT("The last valid result stays"), World.Value(Someone), 0.6f, 0.0001f);

	// Somebody new, with a formula at once.
	const FTraitActor Newcomer(TEXT("Person"), TEXT("Newcomer"));
	FFormula::Intelligence.Add(Newcomer.Id, 10.f);
	TestTrue(TEXT("Somebody arrives"), World.Subsystem->AddTraitActor(Newcomer, {}, Error));
	TestEqual(TEXT("...with a value"), World.Value(Newcomer), 0.5f, 0.0001f);
	FFormula::Intelligence.Add(TEXT("Broken"), std::numeric_limits<float>::infinity());
	TestTrue(TEXT("Somebody without a valid result yet arrives"),
		World.Subsystem->AddTraitActor(FTraitActor(TEXT("Person"), TEXT("Broken")), {}, Error));
	TestEqual(TEXT("...with the authored value"), World.Value(FTraitActor(TEXT("Person"), TEXT("Broken"))), 0.f);
	TestTrue(TEXT("Somebody leaves"), World.Subsystem->RemoveTraitActor(Newcomer, Error));
	TestTrue(TEXT("...and no record stays"),
		!FTraitModel::FindRecordedBase(World.TraitState(), Newcomer, Curiosity()));
	TestFalse(TEXT("Nobody can be refreshed who does not exist"), World.Subsystem->RefreshBaseValues(Newcomer, Error));

	// A formula may look but not touch.
	const FString Before = World.DescribeTraits();
	int32 Allowed = 0;
	FFormula::Meanwhile = [&World, &Allowed]()
	{
		FString Why;
		Allowed += World.Subsystem->SetPersonalTrait(Mira(), TEXT("Learned"), TEXT("Formula"), 1.f, Why) ? 1 : 0;
		Allowed += World.Subsystem->RefreshBaseValues(FTraitActor(), Why) ? 1 : 0;
	};
	TestTrue(TEXT("It runs"), World.Subsystem->RefreshBaseValues(Mira(), Error));
	FFormula::Meanwhile.Reset();
	TestEqual(TEXT("...and is refused every change"), Allowed, 0);
	TestEqual(TEXT("...so there is none"), World.DescribeTraits(), Before);

	// A row for a kind wins over the row for all, wherever it stands.
	for (const bool bKindFirst : { true, false })
	{
		FTraitedWorld Both;
		Both.AddOrder();
		Both.Start().Curiosity = 0.2f;
		FFormula::Intelligence.Add(TEXT("Mira"), 8.f);
		if (bKindFirst)
		{
			Both.AddFormula(TEXT("Person"), FFormula::StaticClass());
		}
		Both.AddFormula(NAME_None, ULivingWorldTestConstantFormula::StaticClass());
		if (!bKindFirst)
		{
			Both.AddFormula(TEXT("Person"), FFormula::StaticClass());
		}
		TestTrue(TEXT("Both rows load"), Both.Load());
		TestEqual(TEXT("The person's own row"), Both.Value(Mira()), 0.5f, 0.0001f);
		const FTraitBreakdown Breakdown = Both.Subsystem->GetTraitBreakdown(FactionActor(), Curiosity());
		TestTrue(TEXT("Everybody else gets the general one"), Breakdown.BaseValue == 0.75f &&
			Breakdown.BaseSource == ETraitBaseSource::Formula);
		TestEqual(TEXT("The authored number is still there"), Both.Live().Curiosity, 0.2f);
		TestEqual(TEXT("...and in the scenario too"), Both.Start().Curiosity, 0.2f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitSaveTest,
	"LivingWorldSim.Traits.Save.RoundTripAndRefusals", LivingWorldActorTraitsTests::Flags)
bool FLivingWorldTraitSaveTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldActorTraitsTests;
	const FFormulaInputs Inputs;
	ULivingWorldTestFormula::Intelligence.Add(TEXT("Mira"), 10.f);

	auto Make = []()
	{
		TUniquePtr<FTraitedWorld> World = MakeUnique<FTraitedWorld>();
		World->Scenario->ScenarioId = TEXT("Scenario.Traits");
		World->AddOrder();
		World->AddFormula(TEXT("Person"), ULivingWorldTestFormula::StaticClass());
		World->Load();
		return World;
	};
	const TUniquePtr<FTraitedWorld> Source = Make();
	FString Error;
	Source->Tick();
	TestTrue(TEXT("The order revises its teachings"),
		Source->Subsystem->PublishTraitPackageContents(Order(), TEXT("Teachings"), { { TEXT("Learned"), 0.4f } }, Error));
	TestTrue(TEXT("...and one faction leaves"),
		Source->Subsystem->DetachTraitPackage(FactionActor(Rival), Order(), TEXT("Teachings"), Error));
	TestTrue(TEXT("Mira learns something"),
		Source->Subsystem->SetPersonalTrait(Mira(), TEXT("Learned"), TEXT("School"), 0.2f, Error));
	FLivingWorldSimulationSave Good;
	TestTrue(TEXT("Saved"), Source->Save(Good));
	TestEqual(TEXT("The version is unchanged, so older saves still load"), Good.SchemaVersion, 1);

	const TUniquePtr<FTraitedWorld> Target = Make();
	ULivingWorldTestFormula::Runs = 0;
	TestTrue(TEXT("Restored"), Target->Subsystem->RestoreSimulation(Good, Error));
	TestEqual(TEXT("...without running a formula"), ULivingWorldTestFormula::Runs, 0);
	TestEqual(TEXT("...to exactly the same"), Target->DescribeTraits(), Source->DescribeTraits());
	TestEqual(TEXT("...with the revised package"), Target->Value(), 0.4f, 0.0001f);
	TestEqual(TEXT("...the recorded base and both traits"), Target->Value(Mira()), 0.8f, 0.0001f);

	AddExpectedMessage(TEXT("RestoreSimulation refused"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	const FString Before = Target->DescribeTraits();
	const TPair<const TCHAR*, TFunction<void(FLivingWorldSimulationState&)>> Damages[] = {
		{ TEXT("Dragonslayer"), [](FLivingWorldSimulationState& S) { S.Traits.PersonalTraits[0].TraitId = TEXT("Dragonslayer"); } },
		{ TEXT("Edda"), [](FLivingWorldSimulationState& S) { S.Traits.Packages[0].DefinitionId = TEXT("Edda"); } },
		{ TEXT("Nobody"), [](FLivingWorldSimulationState& S) { S.Traits.Attachments[0].Actor.Id = TEXT("Nobody"); } },
		{ TEXT("Teachings"), [](FLivingWorldSimulationState& S) { S.Traits.Packages.Reset(); } },
		{ TEXT("Ghosts"), [](FLivingWorldSimulationState& S) { S.Traits.OtherActors[0].Actor = FactionActor(TEXT("Ghosts")); } },
		{ TEXT("recorded base"), [](FLivingWorldSimulationState& S)
			{ S.Traits.RecordedBases[0].Value = std::numeric_limits<float>::quiet_NaN(); } },
	};
	for (const auto& Damage : Damages)
	{
		FLivingWorldSimulationSave Bad = Good;
		Damage.Value(Bad.State);
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Damage.Key), Target->Subsystem->RestoreSimulation(Bad, Error));
		TestTrue(*FString::Printf(TEXT("...and named: %s"), *Error), Error.Contains(Damage.Key));
		TestEqual(TEXT("...with nothing changed"), Target->DescribeTraits(), Before);
	}

	// A save from before traits existed has none of this.
	FLivingWorldSimulationSave Old = Good;
	Old.State.Traits = FTraitWorldState();
	TestTrue(TEXT("An old save loads"), Target->Subsystem->RestoreSimulation(Old, Error));
	TestEqual(TEXT("...and nobody has traits"), Target->Value(), 0.f);
	return true;
}

#endif
