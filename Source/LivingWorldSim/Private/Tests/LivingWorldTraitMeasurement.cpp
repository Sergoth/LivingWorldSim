#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// A measurement, not a check: what traits cost with many actors. It does nothing unless asked:
//
//   -LivingWorldMeasureTraits=<name>   writes Saved/LivingWorldSim/MeasureTraits_<name>.csv
//
// Run it in a process of its own, and compare numbers of the same machine and build only.

namespace LivingWorldTraitMeasurement
{
	using namespace LivingWorldTraitTestWorld;

	constexpr int32 TraitKinds = 25;

	/** Milliseconds per run of Work, repeated for a while so that short ones can be measured. */
	template <typename TWork>
	double Time(TWork Work)
	{
		const double Start = FPlatformTime::Seconds();
		int32 Runs = 0;
		double Elapsed = 0.0;
		do
		{
			Work();
			++Runs;
			Elapsed = FPlatformTime::Seconds() - Start;
		}
		while (Elapsed < 0.2 && Runs < 10000);
		return Elapsed * 1000.0 / Runs;
	}

	FName TraitName(const int32 Index) { return FName(TEXT("Measured"), Index + 1); }

	/** Persons with four fifths of their traits of their own and the rest from one shared package. */
	void Fill(FTraitWorldState& State, const int32 Actors, const int32 Each)
	{
		const int32 Shared = Each / 5;
		FLiveTraitPackage& Package = State.Packages.AddDefaulted_GetRef();
		Package.PackageId = TEXT("MeasuredPackage");
		for (int32 Index = 0; Index < Shared; ++Index)
		{
			Package.Traits.Add({ TraitName(TraitKinds - 1 - Index), 1.f });
		}
		Package.Traits.Sort([](const FTraitGrant& A, const FTraitGrant& B) { return A.TraitId.LexicalLess(B.TraitId); });

		for (int32 Index = 0; Index < Actors; ++Index)
		{
			const FTraitActor Actor(TEXT("Person"), FName(TEXT("Measured"), Index + 1));
			State.OtherActors.AddDefaulted_GetRef().Actor = Actor;
			for (int32 Trait = 0; Trait < Each - Shared; ++Trait)
			{
				FPersonalTrait& Entry = State.PersonalTraits.AddDefaulted_GetRef();
				Entry.Actor = Actor;
				Entry.TraitId = TraitName(Trait);
				Entry.SourceId = TEXT("Birth");
			}
			FTraitAttachment& Attachment = State.Attachments.AddDefaulted_GetRef();
			Attachment.Actor = Actor;
			Attachment.PackageId = Package.PackageId;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitMeasurement,
	"LivingWorldSim.Measurement.Traits", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLivingWorldTraitMeasurement::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitMeasurement;

	FString Name;
	if (!FParse::Value(FCommandLine::Get(), TEXT("LivingWorldMeasureTraits="), Name))
	{
		AddInfo(TEXT("Skipped: runs only with -LivingWorldMeasureTraits=<name>."));
		return true;
	}

	TArray<FString> Lines = { TEXT("actors,traits each,one value ms,morning ms,morning with a formula ms,morning with a rule for all as well ms,planning ms,checking a save ms,save bytes") };
	for (const int32 Actors : { 10, 100, 1000, 10000 })
	{
		for (const int32 Each : { 5, 10, 20 })
		{
			// The planner decides for one faction. The others are there to be searched through.
			FTraitedWorld World;
			World.Scenario->ScenarioId = TEXT("Scenario.MeasuredTraits");
			World.DecisionDays = 3;
			World.FoodNeed->NeedScoreScale = 16.f;
			World.AddFood(2.f);
			World.Give(World.Start().StartingTraits, *World.Inquisitive);
			TArray<TStrongObjectPtr<UTraitDefinition>> Keep;
			for (int32 Index = 0; Index < TraitKinds; ++Index)
			{
				UTraitDefinition* Trait = NewDefinition<UTraitDefinition>();
				FTraitedWorld::SetUp(*Trait, TraitName(Index), 0.01f);
				// Every fifth one is stepped each morning, and stays at 1 however often that is timed.
				Trait->OwnChange.Mode = Index % 5 == 0 ? ETraitChangeMode::Halves : ETraitChangeMode::None;
				Trait->OwnChange.Goal = 1.f;
				Keep.Emplace(Trait);
				World.Traits.Add(Trait);
			}

			auto Prepare = [&](const bool bFormula, FLivingWorldSimulationSave& Save)
			{
				World.Scenario->BaseValueFormulas.Reset();
				if (bFormula)
				{
					World.AddFormula(NAME_None, ULivingWorldTestConstantFormula::StaticClass());
				}
				bool bReady = World.Load() && World.Subsystem->SaveSimulation(Save);
				Fill(Save.State.Traits, Actors, Each);
				FString Error;
				bReady = bReady && World.Subsystem->RestoreSimulation(Save, Error);
				TestTrue(*FString::Printf(TEXT("%d actors are ready: %s"), Actors, *Error), bReady);
			};

			const FTraitActor All;
			const FTraitActor Middle(TEXT("Person"), FName(TEXT("Measured"), Actors / 2 + 1));
			FString Error;
			FLivingWorldSimulationSave Save;
			Prepare(false, Save);
			const double Value = Time([&]() { World.Subsystem->GetEffectiveValue(Middle, Curiosity()); });
			const TArray<TObjectPtr<UTraitDefinition>> Definitions(World.Traits);
			auto Morning = [&]()
			{
				FActorTraits::BeginDay(Save.State, Definitions);
				World.Subsystem->RefreshBaseValues(All, Error);
			};
			const double Plain = Time(Morning);
			const double Planning = Time([&]() { World.Subsystem->GenerateHorizonActionPlan(World.Live()); });
			const double Checking = Time([&]() { FActorTraits::Validate(Save.State, Definitions, {}, {}, Error); });
			TestTrue(*Error, Error.IsEmpty());
			const TStrongObjectPtr<ULivingWorldTestSaveGame> Written(NewDefinition<ULivingWorldTestSaveGame>());
			TArray<uint8> Bytes;
			World.Subsystem->SaveSimulation(Written->Simulation);
			UGameplayStatics::SaveGameToMemory(Written.Get(), Bytes);

			FLivingWorldSimulationSave WithFormula;
			Prepare(true, WithFormula);
			const double Formula = Time(Morning);

			// The worst case: one that gives everybody its trait anew every morning.
			const TStrongObjectPtr<UTraitRuleDefinition> Rule(NewDefinition<UTraitRuleDefinition>());
			Rule->RuleId = TEXT("Measured");
			Rule->When.Watches = ETraitCircumstance::BaseValue;
			Rule->When.BaseValue = Curiosity();
			Rule->When.Threshold = -1.f;
			Rule->Trait = World.Learned.Get();
			Rule->Days = 2;
			FTraitRuleRow Row;
			Row.Rule = Rule.Get();
			World.Subsystem->SaveSimulation(WithFormula);
			const double Rules = Time([&]()
			{
				Morning();
				FActorTraits::RunRules(WithFormula.State, Definitions, MakeArrayView(&Row, 1));
			});
			TestTrue(TEXT("The rule reached everybody"), WithFormula.State.Traits.Exposure.Num() >= Actors);

			Lines.Add(FString::Printf(TEXT("%d,%d,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f,%d"),
				Actors, Each, Value, Plain, Formula, Rules, Planning, Checking, Bytes.Num()));
			UE_LOG(LogTemp, Display, TEXT("Measure | %s"), *Lines.Last());
		}
	}
	TestTrue(TEXT("Written"), FFileHelper::SaveStringArrayToFile(Lines,
		*(FPaths::ProjectSavedDir() / FString::Printf(TEXT("LivingWorldSim/MeasureTraits_%s.csv"), *Name))));
	return true;
}

#endif
