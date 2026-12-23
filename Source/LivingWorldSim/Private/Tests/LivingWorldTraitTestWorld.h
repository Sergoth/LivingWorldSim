#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/OutputDevice.h"
#include "Misc/ScopeLock.h"
#include "Simulation/ActorTraits.h"
#include "Tests/LivingWorldDefinitionRegistryTestTypes.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"

// The exploring world with traits: two explorers, an order that hands out a package, and a
// person who holds traits without being able to plan anything.

namespace LivingWorldTraitTestWorld
{
	using namespace LivingWorldKnowledgeTestWorld;

	inline const TCHAR* const Rival = TEXT("Rivals");

	inline FTraitActor FactionActor(const FName Id = Explorer) { return FActorTraits::MakeFaction(Id); }
	inline FTraitActor Order() { return FTraitActor(TEXT("Organization"), TEXT("Order")); }
	inline FTraitActor Mira() { return FTraitActor(TEXT("Person"), TEXT("Mira")); }
	inline FGameplayTag Curiosity() { return FKnowledgeExploration::GetCuriosityTarget(); }

	/** A value nothing in the simulation reads. */
	inline FGameplayTag Courage() { return FGameplayTag::RequestGameplayTag(TEXT("Unit.Military")); }

	struct FTraitedWorld : FExploringWorld
	{
		TStrongObjectPtr<UTraitDefinition> Inquisitive{ NewDefinition<UTraitDefinition>() };
		TStrongObjectPtr<UTraitDefinition> Learned{ NewDefinition<UTraitDefinition>() };
		TStrongObjectPtr<UTraitPackageDefinition> Teachings{ NewDefinition<UTraitPackageDefinition>() };

		/** Inquisitive is worth 0.10 and Learned 1.00. The package holds Learned at Strength. */
		explicit FTraitedWorld(const float Strength = 0.25f)
			: FExploringWorld({ TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D") })
		{
			Connect(TEXT("A"), TEXT("B"));
			Connect(TEXT("B"), TEXT("C"));
			Connect(TEXT("B"), TEXT("D"));
			AddFaction(Explorer, TEXT("A"), true, Scout.Get());
			AddFaction(Rival, TEXT("D"), true, Scout.Get());

			SetUp(*Inquisitive, TEXT("Inquisitive"), 0.10f);
			SetUp(*Learned, TEXT("Learned"), 1.f);
			Teachings->PackageId = TEXT("Teachings");
			FTraitPackageEntry& Entry = Teachings->Traits.AddDefaulted_GetRef();
			Entry.Trait = Learned.Get();
			Entry.Strength = Strength;
			Traits = { Inquisitive.Get(), Learned.Get() };
			TraitPackages = { Teachings.Get() };
		}

		static void SetUp(UTraitDefinition& Trait, const FName Id, const float Amount)
		{
			Trait.TraitId = Id;
			FTraitEffect& Effect = Trait.Effects.AddDefaulted_GetRef();
			Effect.Target = Curiosity();
			Effect.Amount = Amount;
		}

		FScenarioFactionStart& Start(const FName Id = Explorer) const
		{
			return *Scenario->FactionStarts.FindByPredicate(
				[Id](const FScenarioFactionStart& Candidate) { return Candidate.FactionId == Id; });
		}

		/** Adds the order and Mira, and lets both factions follow the order. */
		void AddOrder() const
		{
			Scenario->OtherActors.AddDefaulted_GetRef().Actor = Order();
			FScenarioTraitActorStart& Person = Scenario->OtherActors.AddDefaulted_GetRef();
			Person.Actor = Mira();
			FTraitBaseValue Base;
			Base.Target = Curiosity();
			Base.Value = 0.3f;
			Person.BaseValues = { Base };
			Give(Person.StartingTraits, *Inquisitive);
			for (const TCHAR* Id : { Explorer, Rival })
			{
				Give(Start(Id).StartingPackages, *Teachings, Order());
			}
		}

		static void Give(TArray<FScenarioTraitStart>& Rows, UTraitDefinition& Trait, const float Strength = 1.f)
		{
			FScenarioTraitStart& Row = Rows.AddDefaulted_GetRef();
			Row.Trait = &Trait;
			Row.Strength = Strength;
		}

		static void Give(TArray<FScenarioTraitPackageStart>& Rows, UTraitPackageDefinition& Package, const FTraitActor& Issuer)
		{
			FScenarioTraitPackageStart& Row = Rows.AddDefaulted_GetRef();
			Row.Package = &Package;
			Row.Issuer = Issuer;
		}

		void AddFormula(const FName Kind, UClass* Formula) const
		{
			FBaseValueRule& Rule = Scenario->BaseValueFormulas.AddDefaulted_GetRef();
			Rule.Target = Curiosity();
			Rule.ActorKind = Kind;
			Rule.Formula = Formula;
		}

		const FTraitWorldState& TraitState() const { return Subsystem->GetSimulationState().Traits; }

		float Value(const FTraitActor& Actor) const { return Subsystem->GetEffectiveValue(Actor, Curiosity()); }
		float Value(const FName Id = Explorer) const { return Value(FactionActor(Id)); }

		/** Everything about traits as text. */
		FString DescribeTraits() const
		{
			FString Text;
			FTraitWorldState::StaticStruct()->ExportText(Text, &TraitState(), nullptr, nullptr, PPF_None, nullptr);
			return Text;
		}

		/** To bytes and back, as writing and reading a slot would. */
		bool Save(FLivingWorldSimulationSave& OutSave) const
		{
			const TStrongObjectPtr<ULivingWorldTestSaveGame> Written(NewDefinition<ULivingWorldTestSaveGame>());
			TArray<uint8> Bytes;
			if (!Subsystem->SaveSimulation(Written->Simulation) || !UGameplayStatics::SaveGameToMemory(Written.Get(), Bytes))
			{
				return false;
			}
			const TStrongObjectPtr<ULivingWorldTestSaveGame> Read(
				Cast<ULivingWorldTestSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
			OutSave = Read ? Read->Simulation : FLivingWorldSimulationSave();
			return Read.IsValid();
		}
	};

	/** The test formula's inputs are static, so every test leaves them empty. */
	struct FFormulaInputs
	{
		FFormulaInputs() { Reset(); }
		~FFormulaInputs() { Reset(); }
		static void Reset()
		{
			ULivingWorldTestFormula::Intelligence.Reset();
			ULivingWorldTestFormula::Runs = 0;
			ULivingWorldTestFormula::Meanwhile.Reset();
		}
	};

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
			const FString Text = FString::Join(Lines, TEXT("\n"));
			Lines.Reset();
			return Text;
		}

	private:
		FCriticalSection Guard;
		TArray<FString> Lines;
	};
}

#endif
