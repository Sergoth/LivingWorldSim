#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"
#include "UObject/StructOnScope.h"

// Real Blueprint graphs, in a world as a game would have it. Scripts/CreateTraitBlueprintChecks.py
// creates them.

namespace LivingWorldTraitBlueprintTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** A running game world, whose subsystem the traited world uses instead of its own. */
	struct FGameWorld
	{
		UWorld* World = nullptr;

		explicit FGameWorld(FTraitedWorld& Traited)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("TraitBlueprintChecks"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			// Actors run no graphs before this.
			World->InitializeActorsForPlay(FURL());
			Traited.Subsystem.Reset(World->GetSubsystem<ULivingWorldSimSubsystem>());
			Traited.Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		}

		~FGameWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	struct FAnswer
	{
		bool bFound = false;
		bool bDone = false;
		TArray<double> Values;
	};

	/** Calls a function of BP_CheckTraitCalls with the package and curiosity. */
	FAnswer Call(UWorld& World, const FName Name, UTraitPackageDefinition* Package)
	{
		FAnswer Answer;
		UClass* Class = LoadClass<AActor>(nullptr, TEXT("/Game/Blueprints/Checks/BP_CheckTraitCalls.BP_CheckTraitCalls_C"));
		AActor* Caller = Class ? World.SpawnActor<AActor>(Class) : nullptr;
		UFunction* Function = Caller ? Caller->FindFunction(Name) : nullptr;
		if (!Function)
		{
			return Answer;
		}
		FStructOnScope Parameters(Function);
		uint8* Memory = Parameters.GetStructMemory();
		const FObjectProperty* PackageField = FindFProperty<FObjectProperty>(Function, TEXT("Package"));
		const FStructProperty* TargetField = FindFProperty<FStructProperty>(Function, TEXT("Target"));
		const FBoolProperty* DoneField = FindFProperty<FBoolProperty>(Function, TEXT("Done"));
		const FArrayProperty* ValuesField = FindFProperty<FArrayProperty>(Function, TEXT("Values"));
		if (!PackageField || !TargetField || !DoneField || !ValuesField || !ValuesField->Inner->IsA<FDoubleProperty>())
		{
			return Answer;
		}
		PackageField->SetObjectPropertyValue_InContainer(Memory, Package);
		*TargetField->ContainerPtrToValuePtr<FGameplayTag>(Memory) = Curiosity();
		Caller->ProcessEvent(Function, Memory);
		Answer.bFound = true;
		Answer.bDone = DoneField->GetPropertyValue_InContainer(Memory);
		Answer.Values = *ValuesField->ContainerPtrToValuePtr<TArray<double>>(Memory);
		return Answer;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRealGraphsTest,
	"LivingWorldSim.Traits.Blueprint.RealGraphs", LivingWorldTraitBlueprintTests::Flags)
bool FLivingWorldTraitRealGraphsTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitBlueprintTests;

	UClass* Formula = LoadClass<UBaseValueFormula>(nullptr, TEXT("/Game/Blueprints/Checks/BP_CheckTraitFormula.BP_CheckTraitFormula_C"));
	if (!TestNotNull(TEXT("The formula is there"), Formula))
	{
		return false;
	}

	FTraitedWorld World;
	const FGameWorld Game(World);
	World.AddOrder();
	World.Start().Curiosity = 0.2f;
	World.AddFormula(NAME_None, Formula);
	const TStrongObjectPtr<UTraitRuleDefinition> Rule(NewDefinition<UTraitRuleDefinition>());
	Rule->RuleId = TEXT("NeverMet");
	Rule->When.Watches = ETraitCircumstance::BaseValue;
	Rule->When.BaseValue = Curiosity();
	Rule->When.Threshold = 5.f;
	Rule->Trait = World.Learned.Get();
	World.TraitRules = { Rule.Get() };
	World.Scenario->TraitRules.AddDefaulted_GetRef().Rule = Rule.Get();
	if (!TestTrue(TEXT("The scenario loads"), World.Load()))
	{
		return false;
	}

	// 0.25 more for factions, on top of what the order teaches.
	TestEqual(TEXT("The formula runs for a faction"), World.Value(), 0.2f + 0.25f + 0.25f, 0.0001f);
	TestEqual(TEXT("...and knows a person when it sees one"), World.Value(Mira()), 0.3f + 0.1f, 0.0001f);
	World.Tick();
	TestEqual(TEXT("The next decision uses it"), World.Live().Needs[0].ScoreScaleMultiplier, 1.7f, 0.0001f);

	AddExpectedMessage(TEXT("There is no actor"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	FTraitLines Log;
	const FAnswer Fixed = Call(*Game.World, TEXT("FixedTraits"), World.Teachings.Get());
	TestTrue(TEXT("The graph runs"), Fixed.bFound);
	TestTrue(TEXT("The log node is among them"), Log.Take().Contains(TEXT("Traits | Person Pupil")));
	TestTrue(TEXT("Every node did what it should"), Fixed.bDone);
	const TArray<double> Expected = {
		0.55, // 0.30 and the package
		0.90, // the revised package and a trait of its own at strength 2
		0.60, // the same without a base
		0.30, // all of it taken back
	};
	if (TestEqual(TEXT("It returns every value"), Fixed.Values.Num(), Expected.Num()))
	{
		for (int32 Index = 0; Index < Expected.Num(); ++Index)
		{
			TestEqual(*FString::Printf(TEXT("Value %d"), Index), Fixed.Values[Index], Expected[Index], 0.0001);
		}
	}
	TestFalse(TEXT("The pupil is gone again"), World.DescribeTraits().Contains(TEXT("Pupil")));

	// The same for what ends: a day of membership, two days of a trait, and one rule.
	AddExpectedMessage(TEXT("-1 days is not possible"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const FAnswer Timed = Call(*Game.World, TEXT("TimedTraits"), World.Teachings.Get());
	TestTrue(TEXT("The second graph runs, and every node did what it should"), Timed.bFound && Timed.bDone);
	TestTrue(TEXT("The forecast is in the log"), Log.Take().Contains(TEXT("expected after day 1, with 0.75 today")));
	const TArray<double> Coming = { 0.75, 0.75, 0.50, 0.30, 1.0 };
	if (TestEqual(TEXT("It returns every value of the second graph"), Timed.Values.Num(), Coming.Num()))
	{
		for (int32 Index = 0; Index < Coming.Num(); ++Index)
		{
			TestEqual(*FString::Printf(TEXT("Second graph, value %d"), Index), Timed.Values[Index], Coming[Index], 0.0001);
		}
	}
	return true;
}

#endif
