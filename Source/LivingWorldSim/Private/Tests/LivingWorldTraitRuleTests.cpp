#if WITH_DEV_AUTOMATION_TESTS

#include "Data/TraitRuleDefinition.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"

#include <limits>

// Traits that actors get because of what they go through.

namespace LivingWorldTraitRuleTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** The example of the plan: hard times make desperate at once, and long hunger makes frugal for good. */
	struct FHungryWorld : FTraitedWorld
	{
		TStrongObjectPtr<UTraitDefinition> Desperate{ NewDefinition<UTraitDefinition>() };
		TStrongObjectPtr<UTraitDefinition> Frugal{ NewDefinition<UTraitDefinition>() };
		TStrongObjectPtr<UTraitRuleDefinition> HardTimes{ NewDefinition<UTraitRuleDefinition>() };
		TStrongObjectPtr<UTraitRuleDefinition> LongHunger{ NewDefinition<UTraitRuleDefinition>() };

		explicit FHungryWorld(const bool bWithRules = true)
		{
			Scenario->ScenarioId = TEXT("Scenario.Hungry");
			AddFood(4.f);
			Start().Curiosity = 0.6f;
			SetUp(*Desperate, TEXT("Desperate"), -0.30f);
			SetUp(*Frugal, TEXT("Frugal"), -0.15f);
			SetUp(*HardTimes, TEXT("HardTimes"), *Desperate, 0.5f, 1, 2);
			SetUp(*LongHunger, TEXT("LongHunger"), *Frugal, 0.8f, 4, 0);
			Traits.Append({ Desperate.Get(), Frugal.Get() });
			TraitRules = { HardTimes.Get(), LongHunger.Get() };
			if (bWithRules)
			{
				Apply(*HardTimes);
				Apply(*LongHunger);
			}
		}

		using FTraitedWorld::SetUp;
		void SetUp(UTraitRuleDefinition& Rule, const FName Id, UTraitDefinition& Trait,
			const float Threshold, const int32 DaysNeeded, const int32 Days) const
		{
			Rule.RuleId = Id;
			Rule.When.Need = FoodNeed.Get();
			Rule.When.Threshold = Threshold;
			Rule.DaysNeeded = DaysNeeded;
			Rule.Trait = &Trait;
			Rule.Days = Days;
		}

		FTraitRuleRow& Apply(UTraitRuleDefinition& Rule, const FName Kind = NAME_None, const FName Id = NAME_None) const
		{
			FTraitRuleRow& Row = Scenario->TraitRules.AddDefaulted_GetRef();
			Row.Rule = &Rule;
			Row.ActorKind = Kind;
			Row.ActorId = Id;
			return Row;
		}

		/** A day on which the explorers judge that this share of their food is missing. */
		void TickWith(const float Shortfall) const
		{
			for (FResourceState& Resource : const_cast<FFactionInstanceState&>(Live()).Resources)
			{
				if (Resource.ResourceId == Food->ResourceId)
				{
					Resource.CurrentAmount = 4.f * (1.f - Shortfall);
				}
			}
			Tick();
		}

		int32 Counted(const FName RuleId, const FTraitActor& Actor = FactionActor()) const
		{
			const FTraitExposure* Entry = TraitState().Exposure.FindByPredicate(
				[&](const FTraitExposure& Candidate) { return Candidate.Actor == Actor && Candidate.RuleId == RuleId; });
			return Entry ? Entry->Days : 0;
		}

		TArray<float> Expect(const int32 Days) const
		{
			const TArray<TObjectPtr<UTraitDefinition>> Definitions(Traits);
			return FActorTraits::Forecast(
				Subsystem->GetSimulationState(), Definitions, Scenario->TraitRules, FactionActor(), Curiosity(), Days);
		}

		/** The factor the explorers' knowledge need had on the last day, less 1. */
		float DecidedWith() const { return Live().Needs[0].ScoreScaleMultiplier - 1.f; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitShortageTest,
	"LivingWorldSim.Traits.Rules.ABriefAndASevereShortage", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitShortageTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;

	struct FCase
	{
		const TCHAR* Name;
		TArray<float> Shortfall;
		TArray<float> Curiosity;
		TArray<int32> Hunger;
	};
	const FCase Cases[] = {
		{ TEXT("Brief"), { 0.9f, 0.6f, 0.2f, 0.2f, 0.2f, 0.2f }, { 0.6f, 0.3f, 0.3f, 0.3f, 0.6f, 0.6f }, { 0, 1, 0, 0, 0, 0 } },
		{ TEXT("Severe"), { 0.9f, 0.9f, 0.9f, 0.9f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f },
			{ 0.6f, 0.3f, 0.3f, 0.3f, 0.15f, 0.15f, 0.45f, 0.45f, 0.45f, 0.45f }, { 0, 1, 2, 3, 4, 3, 2, 1, 0, 0 } },
	};
	for (const FCase& Case : Cases)
	{
		// The second world goes through a save after every single day.
		const FHungryWorld World;
		const FHungryWorld Saved;
		TestTrue(TEXT("Both load"), World.Load() && Saved.Load());
		for (int32 Index = 0; Index < Case.Shortfall.Num(); ++Index)
		{
			const FString Label = FString::Printf(TEXT("%s, day %d"), Case.Name, Index + 1);
			World.TickWith(Case.Shortfall[Index]);
			Saved.TickWith(Case.Shortfall[Index]);
			TestEqual(*(Label + TEXT(": curiosity")), World.Value(), Case.Curiosity[Index], 0.0001f);
			TestEqual(*(Label + TEXT(": decided with it")), World.DecidedWith(), Case.Curiosity[Index], 0.0001f);
			TestEqual(*(Label + TEXT(": hunger")), World.Counted(TEXT("LongHunger")), Case.Hunger[Index]);
			TestEqual(*(Label + TEXT(": the rivals have enough")), World.TraitState().PersonalTraits.ContainsByPredicate(
				[](const FPersonalTrait& Entry) { return Entry.Actor != FactionActor(); }), false);

			FLivingWorldSimulationSave Save;
			FString Error;
			TestTrue(*(Label + TEXT(": saved")), Saved.Save(Save));
			TestTrue(*(Label + TEXT(": loaded activates afresh")), Saved.Load() && Saved.TraitState().Exposure.IsEmpty() &&
				Saved.TraitState().Circumstances.IsEmpty() && Saved.TraitState().PersonalTraits.IsEmpty());
			TestTrue(*(Label + TEXT(": restored ") + Error), Saved.Subsystem->RestoreSimulation(Save, Error));
			TestEqual(*(Label + TEXT(": the same after a save")), Saved.DescribeTraits(), World.DescribeTraits());
		}
	}

	// In words, on the day of both.
	const FHungryWorld World;
	World.Load();
	for (int32 Day = 0; Day < 5; ++Day)
	{
		World.TickWith(0.9f);
	}
	const FString Text = FString::Join(FTraitModel::Describe(
		World.Subsystem->GetTraitBreakdown(FactionActor(), Curiosity())), TEXT("\n"));
	TestTrue(TEXT("It names the rules"),
		Text.Contains(TEXT("Personal  Desperate  rule HardTimes")) && Text.Contains(TEXT("Personal  Frugal  rule LongHunger")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRulePlanTest,
	"LivingWorldSim.Traits.Rules.AShortageThatGoesOnIsExpected", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRulePlanTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;
	const TCHAR* const Reason = TEXT("curiosity changed");

	FHungryWorld World;
	World.DecisionDays = 3;
	World.FoodNeed->NeedScoreScale = 16.f;
	TestTrue(TEXT("Loads"), World.Load());
	auto Replanned = [&World, Reason]()
	{
		return World.Subsystem->FindPlanCommitment(Explorer)->LastReplanReason.Contains(Reason);
	};

	World.TickWith(0.9f);
	TestTrue(TEXT("It planned on"), World.Subsystem->FindPlanCommitment(Explorer)->HasRemainingDays());
	TestEqual(TEXT("On day 1 it does not know yet what the shortage will do"), World.Expect(3)[3], 0.6f, 0.0001f);
	World.TickWith(0.9f);
	TestTrue(TEXT("The first effect is a surprise"), Replanned());

	// Day 2. From here on the shortage only goes on, and even the frugality of day 5 was foreseen.
	const TArray<float> Foreseen = World.Expect(5);
	const TArray<float> ByHand = { 0.3f, 0.3f, 0.3f, 0.15f, 0.15f, 0.15f };
	const FString Before = World.DescribeTraits();
	World.Subsystem->GenerateHorizonActionPlan(World.Live());
	TestEqual(TEXT("Looking ahead leaves no trace"), World.DescribeTraits(), Before);
	for (int32 Day = 1; Day < ByHand.Num(); ++Day)
	{
		TestEqual(*FString::Printf(TEXT("Foreseen, %d days ahead"), Day), Foreseen[Day], ByHand[Day], 0.0001f);
		World.TickWith(0.9f);
		TestEqual(TEXT("...and so it came"), World.Value(), Foreseen[Day], 0.f);
		TestFalse(*FString::Printf(TEXT("Nothing unexpected on day %d"), 2 + Day), Replanned());
	}

	// It ends. The desperation is not renewed, which the plan did not know.
	World.TickWith(0.f);
	World.TickWith(0.f);
	World.TickWith(0.f);
	TestEqual(TEXT("Only frugality is left"), World.Value(), 0.45f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRuleCountTest,
	"LivingWorldSim.Traits.Rules.CountsByHandInAnyOrder", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRuleCountTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(UTraitRuleDefinition&)> SetUp;
		/** Measured each morning. Below 0 nothing was. */
		TArray<float> Measured;
		TArray<int32> Counted;
		/** 1 on mornings the trait was given. */
		TArray<int32> Given;
	};
	const FCase Cases[] = {
		{ TEXT("one back for a good day"), [](UTraitRuleDefinition& R) { R.DaysNeeded = 3; },
			{ 1, 1, 0, 1, 1, 1, 0, 0, 0, 0 }, { 1, 2, 1, 2, 3, 3, 2, 1, 0, 0 }, { 0, 0, 0, 0, 1, 1, 0, 0, 0, 0 } },
		{ TEXT("starts over after a good day"), [](UTraitRuleDefinition& R) { R.DaysNeeded = 3; R.RecoveryPerGoodDay = 99; },
			{ 1, 1, 0, 1, 1, 1 }, { 1, 2, 0, 1, 2, 3 }, { 0, 0, 0, 0, 0, 1 } },
		{ TEXT("never forgets"), [](UTraitRuleDefinition& R) { R.DaysNeeded = 3; R.RecoveryPerGoodDay = 0; },
			{ 1, 0, 0, 1, 0, 1, 0 }, { 1, 1, 1, 2, 2, 3, 3 }, { 0, 0, 0, 0, 0, 1, 0 } },
		{ TEXT("once per episode"), [](UTraitRuleDefinition& R) { R.DaysNeeded = 2; R.bOncePerEpisode = true; },
			{ 1, 1, 1, 0, 1, 0, 0, 1, 1 }, { 1, 2, 2, 1, 2, 1, 0, 1, 2 }, { 0, 1, 0, 0, 0, 0, 0, 0, 1 } },
		{ TEXT("exactly at the threshold"), [](UTraitRuleDefinition&) {}, { 0.5f, 0.49f }, { 1, 0 }, { 1, 0 } },
		{ TEXT("at most"), [](UTraitRuleDefinition& R) { R.When.Comparison = ETraitComparison::AtMost; },
			{ 0.5f, 0.51f, 0, -1 }, { 1, 0, 1, 0 }, { 1, 0, 1, 0 } },
		{ TEXT("not known is not so"), [](UTraitRuleDefinition&) {}, { -1, 1, -1 }, { 0, 1, 0 }, { 0, 1, 0 } },
	};

	FHungryWorld World;
	const TArray<TObjectPtr<UTraitDefinition>> Definitions(World.Traits);
	for (const FCase& Case : Cases)
	{
		const TStrongObjectPtr<UTraitRuleDefinition> Rule(NewDefinition<UTraitRuleDefinition>());
		World.SetUp(*Rule, TEXT("Tried"), *World.Desperate, 0.5f, 1, 1);
		Case.SetUp(*Rule);
		FTraitRuleRow Row;
		Row.Rule = Rule.Get();
		FTraitContext Context;
		Context.Traits = Definitions;
		Context.Rules = MakeArrayView(&Row, 1);
		Context.ExternalActors = { FactionActor() };
		FTraitWorldState State;
		for (int32 Index = 0; Index < Case.Measured.Num(); ++Index, ++Context.Day)
		{
			FTraitModel::AdvanceDay(State, Context);
			State.Circumstances.Reset();
			if (Case.Measured[Index] >= 0.f)
			{
				State.Circumstances.Add({ FactionActor(), Rule->When.GetKey(), Case.Measured[Index] });
			}
			FTraitModel::RunRules(State, Context);
			const FString Label = FString::Printf(TEXT("%s, day %d"), Case.Name, Index + 1);
			TestEqual(*(Label + TEXT(": counted")), State.Exposure.IsEmpty() ? 0 : State.Exposure[0].Days, Case.Counted[Index]);
			// It lasts one day, so having it means it was given today.
			TestEqual(*(Label + TEXT(": given")), State.PersonalTraits.Num(), Case.Given[Index]);
		}
	}

	// Many actors, both rules, overlapping rows: whatever the order of the lists, the same state.
	auto Run = [&](const bool bReversed)
	{
		TArray<FTraitRuleRow> Rows;
		Rows.Add_GetRef({}).Rule = World.HardTimes.Get();
		Rows.Add_GetRef({}).Rule = World.LongHunger.Get();
		FTraitRuleRow& Again = Rows.Add_GetRef({});
		Again.Rule = World.LongHunger.Get();
		Again.ActorKind = FActorTraits::FactionKind;
		FTraitContext Context;
		Context.Traits = Definitions;
		TArray<FRecordedCircumstance> Measured;
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const FTraitActor Actor = FActorTraits::MakeFaction(FName(*FString::Printf(TEXT("F%d"), Index * 7 % 12)));
			Context.ExternalActors.Add(Actor);
			Measured.Add({ Actor, World.HardTimes->When.GetKey(), Index % 3 * 0.45f });
		}
		if (bReversed)
		{
			Algo::Reverse(Rows);
			Algo::Reverse(Context.ExternalActors);
			Algo::Reverse(Measured);
		}
		Context.Rules = Rows;
		FTraitWorldState State;
		for (; Context.Day <= 6; ++Context.Day)
		{
			FTraitModel::AdvanceDay(State, Context);
			State.Circumstances = Measured;
			FTraitModel::RunRules(State, Context);
		}
		State.Circumstances.Reset();
		TestEqual(TEXT("Overlapping rows count once"), State.Exposure.Num(), 8);
		FString Text;
		FTraitWorldState::StaticStruct()->ExportText(Text, &State, nullptr, nullptr, PPF_None, nullptr);
		return Text;
	};
	TestEqual(TEXT("The order leaves no trace"), Run(true), Run(false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRulePersonTest,
	"LivingWorldSim.Traits.Rules.APersonThroughABaseValue", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRulePersonTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;
	const FFormulaInputs Inputs;

	// The formula makes 0.05 of each point. Two days at 0.5 or more teach Mira something.
	FHungryWorld World(false);
	World.AddOrder();
	World.Scenario->OtherActors[1].StartingTraits.Reset();
	World.AddFormula(TEXT("Person"), ULivingWorldTestFormula::StaticClass());
	const TStrongObjectPtr<UTraitRuleDefinition> Rule(NewDefinition<UTraitRuleDefinition>());
	World.SetUp(*Rule, TEXT("Studies"), *World.Inquisitive, 0.5f, 2, 0);
	Rule->When.Watches = ETraitCircumstance::BaseValue;
	Rule->When.BaseValue = Curiosity();
	World.TraitRules.Add(Rule.Get());
	World.Apply(*Rule, TEXT("Person"), TEXT("Mira"));
	TestTrue(TEXT("Loads"), World.Load());

	const TArray<float> Points = { 9.f, 10.f, 8.f, 12.f, 12.f, 2.f };
	const TArray<float> Expected = { 0.45f, 0.5f, 0.4f, 0.6f, 0.7f, 0.2f };
	const TArray<int32> Counted = { 0, 1, 0, 1, 2, 1 };
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		ULivingWorldTestFormula::Intelligence.Add(TEXT("Mira"), Points[Index]);
		World.Tick();
		TestEqual(*FString::Printf(TEXT("Day %d"), Index + 1), World.Value(Mira()), Expected[Index], 0.0001f);
		TestEqual(TEXT("...counted"), World.Counted(TEXT("Studies"), Mira()), Counted[Index]);
	}
	TestEqual(TEXT("Nobody else"), World.TraitState().Exposure.Num(), 1);

	// Whoever is removed leaves nothing behind.
	FString Error;
	TestTrue(TEXT("Removed"), World.Subsystem->RemoveTraitActor(Mira(), Error));
	TestTrue(TEXT("...with all that was recorded"), World.TraitState().Exposure.IsEmpty() &&
		!World.TraitState().Circumstances.ContainsByPredicate([](const FRecordedCircumstance& Entry) { return Entry.Actor == Mira(); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitCircumstanceTest,
	"LivingWorldSim.Traits.Rules.AnEffectWhileInNeed", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitCircumstanceTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;

	// Inquisitive counts only for those who were short of food the day before.
	FHungryWorld World(false);
	World.DecisionDays = 3;
	FTraitCondition& Condition = World.Inquisitive->Effects[0].Conditions.AddDefaulted_GetRef();
	Condition.Needs = ETraitConditionKind::Circumstance;
	Condition.Circumstance.Need = World.FoodNeed.Get();
	World.Give(World.Start().StartingTraits, *World.Inquisitive);
	TestTrue(TEXT("Loads"), World.Load());

	const TArray<float> Shortfall = { 0.9f, 0.f, 0.5f, 0.4f, 0.f };
	const TArray<float> Expected = { 0.6f, 0.7f, 0.6f, 0.7f, 0.6f };
	for (int32 Index = 0; Index < Shortfall.Num(); ++Index)
	{
		World.TickWith(Shortfall[Index]);
		const FString Label = FString::Printf(TEXT("Day %d"), Index + 1);
		// The faction judged its needs anew during the day, and the value did not move with that.
		TestEqual(*Label, World.Value(), Expected[Index], 0.0001f);
		TestEqual(*(Label + TEXT(", the need")), World.DecidedWith(), Expected[Index], 0.0001f);
		TestEqual(*(Label + TEXT(", the plan")), World.Subsystem->FindPlanCommitment(Explorer)->Days[0].ExpectedNeeds[0].ScoreScaleMultiplier,
			1.f + Expected[Index], 0.0001f);
	}
	TestTrue(TEXT("It says what is missing"), FString::Join(FTraitModel::Describe(World.Subsystem->GetTraitBreakdown(
		FactionActor(), Curiosity())), TEXT("\n")).Contains(TEXT("needs Supply shortfall at least 0.50")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRulePrivacyTest,
	"LivingWorldSim.Traits.Rules.NobodyElseCanTell", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRulePrivacyTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;

	// The same hunger with and without rules. The rivals live too far away to see what comes of it.
	const FHungryWorld Plain(false);
	const FHungryWorld Ruled;
	TestTrue(TEXT("Both load"), Plain.Load() && Ruled.Load());
	for (const TCHAR* Id : { Explorer, Rival })
	{
		TestTrue(*FString::Printf(TEXT("%s is numbered the same"), Id), Plain.Live(Id).BannerKey == Ruled.Live(Id).BannerKey);
	}
	for (int32 Day = 0; Day < 2; ++Day)
	{
		Plain.TickWith(0.9f);
		Ruled.TickWith(0.9f);
	}
	TestEqual(TEXT("The explorers have changed"), Ruled.Value(), 0.3f, 0.0001f);
	TestEqual(TEXT("The rivals think and plan the same"), Ruled.DescribeMind(Rival), Plain.DescribeMind(Rival));

	FString Factions;
	for (const FFactionInstanceState& Faction : Ruled.Subsystem->GetSimulationState().Factions)
	{
		FFactionInstanceState::StaticStruct()->ExportText(Factions, &Faction, nullptr, nullptr, PPF_None, nullptr);
	}
	for (const TCHAR* Word : { TEXT("Desperate"), TEXT("HardTimes"), TEXT("LongHunger") })
	{
		TestFalse(*FString::Printf(TEXT("No faction holds '%s'"), Word), Factions.Contains(Word));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRuleRefusalTest,
	"LivingWorldSim.Traits.Rules.WhatDoesNotFitIsRefused", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRuleRefusalTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;
	FString Error;

	// Scenarios.
	{
		const TFunction<void(FHungryWorld&)> Wrong[] = {
			[](FHungryWorld& W) { W.Scenario->TraitRules.AddDefaulted(); },
			[](FHungryWorld& W) { W.Apply(*W.HardTimes); },
			[](FHungryWorld& W) { W.TraitRules.Remove(W.LongHunger.Get()); },
			[](FHungryWorld& W) { W.Apply(*W.HardTimes, NAME_None, Explorer); },
			[](FHungryWorld& W) { W.Apply(*W.HardTimes, FActorTraits::FactionKind, TEXT("Nobody")); },
			[](FHungryWorld& W) { W.Apply(*W.HardTimes, TEXT("Person")); },
		};
		for (const TFunction<void(FHungryWorld&)>& Break : Wrong)
		{
			FHungryWorld World;
			Break(World);
			AddExpectedMessage(TEXT("TraitRules"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
			AddExpectedError(TEXT("LoadScenarioDefinition"), EAutomationExpectedErrorFlags::Contains, -1);
			TestFalse(TEXT("Refused"), World.Load());
		}
		FHungryWorld World;
		World.Apply(*World.HardTimes, FActorTraits::FactionKind, Explorer);
		TestTrue(TEXT("Overlapping rows are fine"), World.Load());
	}

	// Saves.
	const FHungryWorld World;
	World.Load();
	World.TickWith(0.9f);
	World.TickWith(0.9f);
	FLivingWorldSimulationSave Good;
	TestTrue(TEXT("Saved"), World.Save(Good) && Good.State.Traits.Exposure.Num() == 2);
	const FString Before = World.DescribeTraits();
	const TFunction<void(FTraitWorldState&)> Broken[] = {
		[](FTraitWorldState& S) { S.Exposure[0].RuleId = TEXT("Unknown"); },
		[](FTraitWorldState& S) { S.Exposure[0].Days = -3; },
		[](FTraitWorldState& S) { S.Exposure.Add(FTraitExposure(S.Exposure[0])); },
		[](FTraitWorldState& S) { S.Exposure[0].Actor = Mira(); },
		[](FTraitWorldState& S) { S.Circumstances[0].Value = std::numeric_limits<float>::quiet_NaN(); },
		[](FTraitWorldState& S) { S.Circumstances.Add(FRecordedCircumstance(S.Circumstances[0])); },
		[](FTraitWorldState& S) { S.PersonalTraits[0].SourceId = TEXT("Unknown"); },
	};
	for (const TFunction<void(FTraitWorldState&)>& Break : Broken)
	{
		FLivingWorldSimulationSave Bad = Good;
		Break(Bad.State.Traits);
		AddExpectedMessage(TEXT("RestoreSimulation refused"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
		TestFalse(TEXT("Refused"), World.Subsystem->RestoreSimulation(Bad, Error));
		TestEqual(TEXT("Nothing has changed"), World.DescribeTraits(), Before);
	}

	// The same scenario without one of its rules: its count goes, and what it gave stays.
	const FHungryWorld Fewer(false);
	Fewer.Apply(*Fewer.LongHunger);
	Fewer.Load();
	TestTrue(*(TEXT("Restores: ") + Error), Fewer.Subsystem->RestoreSimulation(Good, Error));
	TestEqual(TEXT("Still counted"), Fewer.Counted(TEXT("LongHunger")), 1);
	TestEqual(TEXT("Dropped"), Fewer.Counted(TEXT("HardTimes")), 0);
	TestEqual(TEXT("Still desperate"), Fewer.Value(), 0.3f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitRuleWordsTest,
	"LivingWorldSim.Traits.Rules.WhatADesignerSees", LivingWorldTraitRuleTests::Flags)
bool FLivingWorldTraitRuleWordsTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitRuleTests;

	const FHungryWorld World;
	World.Load();
	const ULivingWorldSimSubsystem& Sim = *World.Subsystem;
	TArray<FTraitRuleProgress> Rules = Sim.GetTraitExposure(FactionActor());
	TestTrue(TEXT("Both rules are listed before anything has counted"), Rules.Num() == 2 &&
		Rules[0].RuleId == TEXT("HardTimes") && Rules[1].DaysCounted == 0 && Rules[1].DaysNeeded == 4 && !Rules[1].bMeasured);
	for (int32 Day = 0; Day < 4; ++Day)
	{
		World.TickWith(0.9f);
	}
	const TArray<float> Tomorrow = Sim.GetTraitForecast(FactionActor(), Curiosity(), 3);
	World.TickWith(0.2f);
	Rules = Sim.GetTraitExposure(FactionActor());
	TestTrue(TEXT("Counted, measured and given"), Rules[1].DaysCounted == 4 && Rules[1].bHasGiven && Rules[1].bMeasured &&
		FMath::IsNearlyEqual(Rules[1].Measured, 0.9f, 0.0001f));
	if (TestEqual(TEXT("A forecast begins with tomorrow"), Tomorrow.Num(), 3))
	{
		TestEqual(TEXT("...which came true"), Tomorrow[0], World.Value(), 0.f);
	}
	TestTrue(TEXT("It is the planner's"), World.Expect(3)[1] == Sim.GetTraitForecast(FactionActor(), Curiosity(), 3)[0]);

	const FTraitBreakdown Breakdown = Sim.GetTraitBreakdown(FactionActor(), Curiosity());
	double Sum = Breakdown.BaseValue;
	for (const FTraitContribution& Entry : Breakdown.Contributions)
	{
		Sum += Entry.bActive ? Entry.Amount : 0.0;
	}
	TestEqual(TEXT("It adds up to what the need used"), static_cast<float>(Sum), World.DecidedWith(), 0.0001f);

	FTraitLines Log;
	Sim.LogTraits(FactionActor());
	const FString Expected =
		TEXT("Traits | Faction Explorers | LivingWorld.Modifier.Curiosity | day 5\n")
		TEXT("  Base (authored)                                   0.60\n")
		TEXT("  Personal  Desperate  rule HardTimes  last day 6  -0.30\n")
		TEXT("  Personal  Frugal  rule LongHunger  no end        -0.15\n")
		TEXT("  Sum 0.15 | allowed 0 to 1 | effective 0.15\n")
		TEXT("  Rule HardTimes: 1 of 1 days, Supply shortfall 0.90, needs at least 0.50\n")
		TEXT("  Rule LongHunger: 4 of 4 days, Supply shortfall 0.90, needs at least 0.80");
	TestEqual(TEXT("The log tells time and reason"), Log.Take(), Expected);
	Sim.LogTraitForecast(FactionActor(), Curiosity(), 2);
	TestEqual(TEXT("The log of what is expected"), Log.Take(),
		TEXT("Traits | Faction Explorers | LivingWorld.Modifier.Curiosity | expected after day 5, with 0.15 today\n  Day 6  0.15\n  Day 7  0.15"));

	AddExpectedMessage(TEXT("There is no actor"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessage(TEXT("At least 1 day"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	TestTrue(TEXT("Nobody expects nothing"), Sim.GetTraitForecast(Mira(), Curiosity(), 3).IsEmpty());
	TestTrue(TEXT("...and has no rules"), Sim.GetTraitExposure(Mira()).IsEmpty());
	TestTrue(TEXT("No days, no forecast"), Sim.GetTraitForecast(FactionActor(), Curiosity(), 0).IsEmpty());
	return true;
}

#endif
