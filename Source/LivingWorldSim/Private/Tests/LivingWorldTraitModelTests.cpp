#if WITH_DEV_AUTOMATION_TESTS

#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Misc/AutomationTest.h"
#include "Simulation/TraitModel.h"
#include "UObject/Package.h"

#include <limits>

namespace LivingWorldTraitModelTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// The model does not know what a target means, so any two tags will do.
	static FGameplayTag Wonder() { return FGameplayTag::RequestGameplayTag(TEXT("Unit.Recon")); }
	static FGameplayTag Courage() { return FGameplayTag::RequestGameplayTag(TEXT("Unit.Military")); }

	static const FTraitActor North(TEXT("Faction"), TEXT("North"));
	static const FTraitActor South(TEXT("Faction"), TEXT("South"));
	static const FTraitActor Guild(TEXT("Organization"), TEXT("Guild"));
	static const FTraitActor Mara(TEXT("Person"), TEXT("Mara"));
	static const FTraitActor Scenario;

	/** Two factions known from outside, a guild and a person, and a handful of traits. */
	struct FTraitWorld
	{
		TArray<TStrongObjectPtr<UTraitDefinition>> Keep;
		TArray<TObjectPtr<UTraitDefinition>> Traits;
		FTraitContext Context;
		FTraitWorldState State;
		FString Error;

		FTraitWorld()
		{
			// Curious is worth 0.10, Learned 0.15, Brave touches the other target, Mark nothing.
			Add(TEXT("Curious"), 0.10f, Wonder());
			Add(TEXT("Learned"), 0.15f, Wonder());
			Add(TEXT("Travelled"), 0.25f, Wonder());
			Add(TEXT("Brave"), 0.50f, Courage());
			Add(TEXT("Mark"), 0.f, FGameplayTag());
			// Scholar needs Mark.
			Add(TEXT("Scholar"), 0.30f, Wonder());
			Find(TEXT("Scholar"))->Effects[0].Conditions.AddDefaulted_GetRef().Trait = Find(TEXT("Mark"));
			Context.Traits = Traits;
			Context.ExternalActors = { North, South };
			FTraitModel::AddActor(State, Context, Guild, {}, Error);
			FTraitModel::AddActor(State, Context, Mara, {}, Error);
		}

		void Add(const FName Id, const float Amount, const FGameplayTag& Target)
		{
			UTraitDefinition* Trait = NewObject<UTraitDefinition>();
			Trait->TraitId = Id;
			if (Target.IsValid())
			{
				FTraitEffect& Effect = Trait->Effects.AddDefaulted_GetRef();
				Effect.Target = Target;
				Effect.Amount = Amount;
			}
			Keep.Emplace(Trait);
			Traits.Add(Trait);
		}

		UTraitDefinition* Find(const FName Id) const
		{
			const TObjectPtr<UTraitDefinition>* Found = Traits.FindByPredicate(
				[Id](const UTraitDefinition* Trait) { return Trait->TraitId == Id; });
			return Found ? Found->Get() : nullptr;
		}

		bool Give(const FTraitActor& Actor, const FName Trait, const FName Source, const float Strength = 1.f)
		{
			return FTraitModel::SetPersonalTrait(State, Context, Actor, Trait, Source, Strength, Error);
		}
		bool Publish(const FTraitActor& Issuer, const FName Package, TConstArrayView<FTraitGrant> Grants)
		{
			return FTraitModel::PublishPackage(State, Context, Issuer, Package, NAME_None, Grants, Error);
		}
		bool Attach(const FTraitActor& Actor, const FTraitActor& Issuer, const FName Package)
		{
			return FTraitModel::AttachPackage(State, Context, Actor, Issuer, Package, Error);
		}
		bool Detach(const FTraitActor& Actor, const FTraitActor& Issuer, const FName Package)
		{
			return FTraitModel::DetachPackage(State, Context, Actor, Issuer, Package, Error);
		}
		FTraitBreakdown Explain(const FTraitActor& Actor, const float Base = 0.2f) const
		{
			return FTraitModel::Explain(State, Traits, Actor, Wonder(), Base);
		}
		float Value(const FTraitActor& Actor, const float Base = 0.2f) const { return Explain(Actor, Base).EffectiveValue; }
		int32 Revision(const FTraitActor& Issuer, const FName Package) const
		{
			const FLiveTraitPackage* Found = FTraitModel::FindPackage(State, Issuer, Package);
			return Found ? Found->Revision : 0;
		}
		FString Text() const
		{
			FString Out;
			FTraitWorldState::StaticStruct()->ExportText(Out, &State, nullptr, nullptr, PPF_None, nullptr);
			return Out;
		}
		bool IsValid()
		{
			return FTraitModel::Validate(State, Context, {}, {}, Error);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitSharingTest, "LivingWorldSim.Traits.Model.SharedAndPrivatePackages", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitSharingTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;
	FTraitWorld World;

	TestEqual(TEXT("Without traits the value is the base"), World.Value(North), 0.2f);

	// The example of the plan: 0.20, a trait of its own, a private and a shared package.
	World.Give(North, TEXT("Curious"), TEXT("Birth"));
	World.Publish(Scenario, TEXT("Schooling"), { { TEXT("Learned"), 1.f } });
	World.Publish(Guild, TEXT("Charter"), { { TEXT("Travelled"), 1.f } });
	TestTrue(TEXT("A package can be private"), World.Attach(North, Scenario, TEXT("Schooling")));
	TestTrue(TEXT("...or shared"), World.Attach(North, Guild, TEXT("Charter")) && World.Attach(South, Guild, TEXT("Charter")));
	TestEqual(TEXT("Everything adds up"), World.Value(North), 0.70f, 0.0001f);
	TestEqual(TEXT("The other member gets the shared part only"), World.Value(South), 0.45f, 0.0001f);
	TestEqual(TEXT("...and a stranger nothing"), World.Value(Mara), 0.2f);

	TestTrue(TEXT("The guild revises its charter"), World.Publish(Guild, TEXT("Charter"), { { TEXT("Travelled"), 1.6f } }));
	TestEqual(TEXT("...which is a new revision"), World.Revision(Guild, TEXT("Charter")), 2);
	TestEqual(TEXT("...and reaches one member"), World.Value(North), 0.85f, 0.0001f);
	TestEqual(TEXT("...and the other"), World.Value(South), 0.60f, 0.0001f);
	TestTrue(TEXT("The same contents again are accepted"), World.Publish(Guild, TEXT("Charter"), { { TEXT("Travelled"), 1.6f } }));
	TestEqual(TEXT("...and are no new revision"), World.Revision(Guild, TEXT("Charter")), 2);

	TestTrue(TEXT("Attaching twice is harmless"), World.Attach(North, Guild, TEXT("Charter")));
	TestEqual(TEXT("...and counts once"), World.Value(North), 0.85f, 0.0001f);
	TestTrue(TEXT("One leaves"), World.Detach(North, Guild, TEXT("Charter")));
	TestEqual(TEXT("...and loses only that"), World.Value(North), 0.45f, 0.0001f);
	TestEqual(TEXT("...and nobody else does"), World.Value(South), 0.60f, 0.0001f);
	TestFalse(TEXT("It cannot leave twice"), World.Detach(North, Guild, TEXT("Charter")));

	// The same package ID of two issuers, and the same trait from two of them, stay apart.
	World.Publish(Scenario, TEXT("Charter"), { { TEXT("Travelled"), 1.f } });
	World.Attach(South, Scenario, TEXT("Charter"));
	TestEqual(TEXT("Packages with one name add up"), World.Value(South), 0.85f, 0.0001f);
	World.Detach(South, Guild, TEXT("Charter"));
	TestEqual(TEXT("...and are left one by one"), World.Value(South), 0.45f, 0.0001f);

	World.Publish(Guild, TEXT("Charter"), {});
	TestTrue(TEXT("A package may be empty"), World.Attach(Mara, Guild, TEXT("Charter")) && World.Value(Mara) == 0.2f);
	TestTrue(TEXT("The state is sound"), World.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitSourcesTest, "LivingWorldSim.Traits.Model.SourcesConditionsAndTargets", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitSourcesTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;
	FTraitWorld World;

	World.Give(Mara, TEXT("Curious"), TEXT("Birth"));
	World.Give(Mara, TEXT("Curious"), TEXT("Potion"), 2.f);
	TestEqual(TEXT("Two sources of one trait add up"), World.Value(Mara), 0.50f, 0.0001f);
	World.Give(Mara, TEXT("Curious"), TEXT("Potion"), 1.f);
	TestEqual(TEXT("Giving it again replaces the strength"), World.Value(Mara), 0.40f, 0.0001f);
	TestTrue(TEXT("One source ends"), FTraitModel::RemovePersonalTrait(World.State, Mara, TEXT("Curious"), TEXT("Potion"), World.Error));
	TestEqual(TEXT("...and the other stays"), World.Value(Mara), 0.30f, 0.0001f);
	TestFalse(TEXT("A trait cannot end twice"),
		FTraitModel::RemovePersonalTrait(World.State, Mara, TEXT("Curious"), TEXT("Potion"), World.Error));

	World.Give(Mara, TEXT("Scholar"), TEXT("Study"));
	FTraitBreakdown Breakdown = World.Explain(Mara);
	TestEqual(TEXT("A condition that does not hold adds nothing"), Breakdown.EffectiveValue, 0.30f, 0.0001f);
	TestTrue(TEXT("...and the breakdown says what is missing"), Breakdown.Contributions.Num() == 2 &&
		!Breakdown.Contributions[1].bActive && Breakdown.Contributions[1].MissingTraits == TArray<FName>{ TEXT("Mark") });
	World.Publish(Guild, TEXT("Seal"), { { TEXT("Mark"), 1.f } });
	World.Attach(Mara, Guild, TEXT("Seal"));
	TestEqual(TEXT("A trait from a package meets it too"), World.Value(Mara), 0.60f, 0.0001f);

	// Mark now needs Scholar: each has the other, so neither waits for the other to be active.
	FTraitEffect& Effect = World.Find(TEXT("Mark"))->Effects.AddDefaulted_GetRef();
	Effect.Target = Wonder();
	Effect.Amount = -0.05f;
	Effect.Conditions.AddDefaulted_GetRef().Trait = World.Find(TEXT("Scholar"));
	TestEqual(TEXT("Traits that need each other both count"), World.Value(Mara), 0.55f, 0.0001f);

	World.Give(Mara, TEXT("Brave"), TEXT("Birth"));
	TestEqual(TEXT("Another target is left alone"), World.Value(Mara), 0.55f, 0.0001f);
	TestEqual(TEXT("...and works the same way"),
		FTraitModel::Explain(World.State, World.Traits, Mara, Courage(), 1.f).EffectiveValue, 1.5f, 0.0001f);
	TestTrue(TEXT("Both targets are listed"), FTraitModel::FindTargets(World.State, World.Traits, Mara) ==
		TArray<FGameplayTag>{ Courage(), Wonder() });
	TestEqual(TEXT("The model sets no limit"), World.Value(Mara, 50.f), 50.35f, 0.001f);
	TestTrue(TEXT("The state is sound"), World.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitOrderTest, "LivingWorldSim.Traits.Model.OrderChangesNothing", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitOrderTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;

	// Amounts whose float sums depend on the order they are added in.
	auto Build = [](const bool bReversed)
	{
		FTraitWorld World;
		TArray<TFunction<void()>> Steps;
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const FName Name(*FString::Printf(TEXT("Entry%c"), TEXT('A') + Index));
			const float Strength = FMath::Pow(7.3f, static_cast<float>(Index % 5)) / 3.f;
			Steps.Add([&World, Name, Strength]() { World.Give(North, TEXT("Curious"), Name, Strength); });
			Steps.Add([&World, Name, Strength]()
			{
				World.Publish(Guild, Name, { { TEXT("Learned"), Strength }, { TEXT("Travelled"), 1.f / Strength } });
				World.Attach(North, Guild, Name);
			});
		}
		if (bReversed)
		{
			Algo::Reverse(Steps);
			Algo::Reverse(World.Traits);
			World.Context.Traits = World.Traits;
		}
		for (const TFunction<void()>& Step : Steps)
		{
			Step();
		}
		return World.Explain(North);
	};

	const FTraitBreakdown Forward = Build(false);
	const FTraitBreakdown Backward = Build(true);
	TestEqual(TEXT("All of it counts"), Forward.Contributions.Num(), 36);
	TestTrue(TEXT("The sum is the same to the last bit"), Forward.Sum == Backward.Sum);
	TestTrue(TEXT("...and so is the text"), FTraitModel::Describe(Forward) == FTraitModel::Describe(Backward));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitRefusalTest, "LivingWorldSim.Traits.Model.RefusalsChangeNothing", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitRefusalTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;
	FTraitWorld World;
	World.Give(North, TEXT("Curious"), TEXT("Birth"));
	World.Publish(Guild, TEXT("Charter"), { { TEXT("Learned"), 1.f } });
	World.Attach(North, Guild, TEXT("Charter"));

	const FTraitActor Nobody(TEXT("Person"), TEXT("Nobody"));
	const float NotANumber = std::numeric_limits<float>::quiet_NaN();
	int32 Lost = 0;

	const TPair<const TCHAR*, TFunction<bool()>> Attempts[] = {
		{ TEXT("a trait nobody defined"), [&]() { return World.Give(North, TEXT("Unknown"), TEXT("Birth")); } },
		{ TEXT("strength 0"), [&]() { return World.Give(North, TEXT("Curious"), TEXT("Birth"), 0.f); } },
		{ TEXT("negative strength"), [&]() { return World.Give(North, TEXT("Curious"), TEXT("Birth"), -1.f); } },
		{ TEXT("strength that is no number"), [&]() { return World.Give(North, TEXT("Curious"), TEXT("Birth"), NotANumber); } },
		{ TEXT("a trait for nobody"), [&]() { return World.Give(Nobody, TEXT("Curious"), TEXT("Birth")); } },
		{ TEXT("a trait for the scenario"), [&]() { return World.Give(Scenario, TEXT("Curious"), TEXT("Birth")); } },
		{ TEXT("a faction's ID under another kind"),
			[&]() { return World.Give(FTraitActor(TEXT("Person"), TEXT("North")), TEXT("Curious"), TEXT("Birth")); } },
		{ TEXT("a package without an ID"), [&]() { return World.Publish(Guild, NAME_None, {}); } },
		{ TEXT("a package of nobody"), [&]() { return World.Publish(Nobody, TEXT("Charter"), {}); } },
		{ TEXT("a package with a trait twice"),
			[&]() { return World.Publish(Guild, TEXT("Charter"), { { TEXT("Learned"), 1.f }, { TEXT("Learned"), 2.f } }); } },
		{ TEXT("a package whose second trait is unknown"),
			[&]() { return World.Publish(Guild, TEXT("Charter"), { { TEXT("Curious"), 1.f }, { TEXT("Unknown"), 1.f } }); } },
		{ TEXT("a package that was never published"), [&]() { return World.Attach(North, Guild, TEXT("Missing")); } },
		{ TEXT("a package for nobody"), [&]() { return World.Attach(Nobody, Guild, TEXT("Charter")); } },
		{ TEXT("an actor added twice"), [&]() { return FTraitModel::AddActor(World.State, World.Context, Mara, {}, World.Error); } },
		{ TEXT("an actor that is a faction"), [&]() { return FTraitModel::AddActor(World.State, World.Context, North, {}, World.Error); } },
		{ TEXT("an actor without a kind"),
			[&]() { return FTraitModel::AddActor(World.State, World.Context, FTraitActor(NAME_None, TEXT("X")), {}, World.Error); } },
		{ TEXT("a base value that is no number"), [&]()
			{
				FTraitBaseValue Base;
				Base.Target = Wonder();
				Base.Value = NotANumber;
				return FTraitModel::AddActor(World.State, World.Context, Nobody, { Base }, World.Error);
			} },
		{ TEXT("removing a faction"), [&]() { return FTraitModel::RemoveActor(World.State, World.Context, North, Lost, World.Error); } },
	};

	for (const auto& Attempt : Attempts)
	{
		const FString Before = World.Text();
		TestFalse(*FString::Printf(TEXT("Refused: %s"), Attempt.Key), Attempt.Value());
		TestFalse(*FString::Printf(TEXT("...with a reason: %s"), Attempt.Key), World.Error.IsEmpty());
		TestEqual(*FString::Printf(TEXT("...and nothing changed: %s"), Attempt.Key), World.Text(), Before);
	}

	// Removing somebody takes along what it had and what it handed out.
	World.Give(Guild, TEXT("Brave"), TEXT("Birth"));
	TestTrue(TEXT("The guild can be removed"), FTraitModel::RemoveActor(World.State, World.Context, Guild, Lost, World.Error));
	TestEqual(TEXT("...one member lost a package"), Lost, 1);
	TestEqual(TEXT("...and keeps its own trait"), World.Value(North), 0.30f, 0.0001f);
	TestFalse(TEXT("...nothing of the guild is left"), World.Text().Contains(TEXT("Guild")));
	TestTrue(TEXT("...and the state is sound"), World.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitValidateTest, "LivingWorldSim.Traits.Model.BrokenStatesAreFound", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitValidateTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;

	const TPair<const TCHAR*, TFunction<void(FTraitWorldState&)>> Damages[] = {
		{ TEXT("an actor twice"), [](FTraitWorldState& S) { S.OtherActors.Add(FTraitActorRecord(S.OtherActors[0])); } },
		{ TEXT("an actor that is a faction"), [](FTraitWorldState& S) { S.OtherActors[0].Actor = North; } },
		{ TEXT("a trait of nobody"), [](FTraitWorldState& S) { S.PersonalTraits[0].Actor.Id = TEXT("Nobody"); } },
		{ TEXT("an unknown trait"), [](FTraitWorldState& S) { S.PersonalTraits[0].TraitId = TEXT("Unknown"); } },
		{ TEXT("a trait twice"), [](FTraitWorldState& S) { S.PersonalTraits.Add(FPersonalTrait(S.PersonalTraits[0])); } },
		{ TEXT("an end before the start"), [](FTraitWorldState& S) { S.PersonalTraits[0].FirstDay = 3; S.PersonalTraits[0].LastDay = 2; } },
		{ TEXT("a negative first day"), [](FTraitWorldState& S) { S.PersonalTraits[0].FirstDay = -1; } },
		{ TEXT("a membership until a negative day"), [](FTraitWorldState& S) { S.Attachments[0].LastDay = -1; } },
		{ TEXT("a change that is no number"), [](FTraitWorldState& S)
			{
				S.PersonalTraits[0].Change.Mode = ETraitChangeMode::Halves;
				S.PersonalTraits[0].Change.HalvingDays = std::numeric_limits<float>::quiet_NaN();
			} },
		{ TEXT("a package that says nothing about how it fades"),
			[](FTraitWorldState& S) { S.Packages[0].Traits[0].OnLeaving = ETraitOnLeaving::Fades; } },
		{ TEXT("a negative instance"), [](FTraitWorldState& S) { S.PersonalTraits[0].Instance = -1; } },
		{ TEXT("no strength"), [](FTraitWorldState& S) { S.PersonalTraits[0].Strength = 0.f; } },
		{ TEXT("a package twice"), [](FTraitWorldState& S) { S.Packages.Add(FLiveTraitPackage(S.Packages[0])); } },
		{ TEXT("an unknown trait in a package"), [](FTraitWorldState& S) { S.Packages[0].Traits[0].TraitId = TEXT("Unknown"); } },
		{ TEXT("a package asset that is not active"), [](FTraitWorldState& S) { S.Packages[0].DefinitionId = TEXT("Unknown"); } },
		{ TEXT("a member of nothing"), [](FTraitWorldState& S) { S.Packages.Reset(); } },
		{ TEXT("a member twice"), [](FTraitWorldState& S) { S.Attachments.Add(FTraitAttachment(S.Attachments[0])); } },
		{ TEXT("a recorded base of nobody"), [](FTraitWorldState& S) { S.RecordedBases[0].Actor.Id = TEXT("Nobody"); } },
		{ TEXT("a recorded base twice"), [](FTraitWorldState& S) { S.RecordedBases.Add(FRecordedBaseValue(S.RecordedBases[0])); } },
		{ TEXT("a recorded base that is no number"),
			[](FTraitWorldState& S) { S.RecordedBases[0].Value = std::numeric_limits<float>::infinity(); } },
	};

	FTraitWorld World;
	World.Give(North, TEXT("Curious"), TEXT("Birth"));
	World.Publish(Guild, TEXT("Charter"), { { TEXT("Learned"), 1.f } });
	World.Attach(North, Guild, TEXT("Charter"));
	FRecordedBaseValue& Base = World.State.RecordedBases.AddDefaulted_GetRef();
	Base.Actor = North;
	Base.Target = Wonder();
	TestTrue(TEXT("The undamaged state passes"), World.IsValid());

	const FTraitWorldState Good = World.State;
	for (const auto& Damage : Damages)
	{
		World.State = Good;
		Damage.Value(World.State);
		TestFalse(*FString::Printf(TEXT("Found: %s"), Damage.Key), World.IsValid());
		TestFalse(*FString::Printf(TEXT("...with a reason: %s"), Damage.Key), World.Error.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitGivenAgainTest, "LivingWorldSim.Traits.Stacking.GivenAgain", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitGivenAgainTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;

	struct FGift
	{
		int32 Day;
		float Strength;
		int32 Days;
	};
	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(UTraitDefinition&)> SetUp;
		TArray<FGift> Gifts;
		/** The sum of strengths on days 1, 2 and so on. */
		TArray<float> Expected;
	};
	using EAgain = ETraitGivenAgain;
	auto Uses = [](const EAgain Policy, const float Limit = 0.f)
	{
		return [Policy, Limit](UTraitDefinition& Trait)
		{
			Trait.WhenGivenAgain = Policy;
			Trait.MaxDays = static_cast<int32>(Limit);
			Trait.MaxStrength = Limit;
			Trait.MaxInstances = FMath::Max(1, static_cast<int32>(Limit));
		};
	};
	const FCase Cases[] = {
		{ TEXT("afresh, weaker and shorter"), Uses(EAgain::StartAfresh), { { 1, 2.f, 5 }, { 2, 1.f, 2 } }, { 2, 1, 1, 0, 0 } },
		{ TEXT("refresh keeps the greater strength"), Uses(EAgain::Refresh), { { 1, 2.f, 3 }, { 3, 1.f, 3 } }, { 2, 2, 2, 2, 2, 0 } },
		{ TEXT("refresh takes the greater strength"), Uses(EAgain::Refresh), { { 1, 1.f, 3 }, { 3, 2.f, 3 } }, { 1, 1, 2, 2, 2, 0 } },
		{ TEXT("extend adds the days left"), Uses(EAgain::Extend), { { 1, 1.f, 3 }, { 2, 5.f, 2 } }, { 1, 1, 1, 1, 1, 0 } },
		{ TEXT("extend up to a limit"), Uses(EAgain::Extend, 3.f), { { 1, 1.f, 3 }, { 2, 1.f, 3 } }, { 1, 1, 1, 1, 0 } },
		{ TEXT("a limit takes nothing away"), Uses(EAgain::Extend, 2.f), { { 1, 1.f, 5 }, { 2, 1.f, 3 } }, { 1, 1, 1, 1, 1, 0 } },
		{ TEXT("extend something without end"), Uses(EAgain::Extend), { { 1, 1.f, 0 }, { 2, 1.f, 2 } }, { 1, 1, 1, 1, 1 } },
		{ TEXT("strengthen"), Uses(EAgain::Strengthen), { { 1, 1.f, 3 }, { 2, 1.5f, 3 } }, { 1, 2.5f, 2.5f, 2.5f, 0 } },
		{ TEXT("strengthen up to a limit"), Uses(EAgain::Strengthen, 2.f), { { 1, 1.f, 3 }, { 2, 1.5f, 3 } }, { 1, 2, 2, 2, 0 } },
		{ TEXT("separate"), Uses(EAgain::Separate, 3.f), { { 1, 1.f, 4 }, { 2, 2.f, 1 }, { 3, 4.f, 3 } }, { 1, 3, 5, 5, 4, 0 } },
		{ TEXT("separate, the one that ends soonest goes"), Uses(EAgain::Separate, 2.f),
			{ { 1, 1.f, 9 }, { 1, 2.f, 4 }, { 2, 4.f, 3 }, { 3, 8.f, 0 } }, { 3, 5, 9, 9, 9, 9, 9, 9, 9, 8 } },
		{ TEXT("strengthen what fades"), [](UTraitDefinition& Trait)
			{
				Trait.WhenGivenAgain = EAgain::Strengthen;
				Trait.OwnChange.Mode = ETraitChangeMode::Steady;
				Trait.OwnChange.PerDay = 0.5f;
			}, { { 1, 2.f, 0 }, { 3, 1.f, 0 } }, { 2, 1.5f, 2, 1.5f, 1, 0.5f, 0 } },
		{ TEXT("extend what fades"), [](UTraitDefinition& Trait)
			{
				Trait.WhenGivenAgain = EAgain::Extend;
				Trait.OwnChange.Mode = ETraitChangeMode::Steady;
				Trait.OwnChange.PerDay = 0.5f;
			}, { { 1, 3.f, 2 }, { 2, 3.f, 2 } }, { 3, 2.5f, 2, 1.5f, 0 } },
	};

	for (const FCase& Case : Cases)
	{
		FTraitWorld World;
		Case.SetUp(*World.Find(TEXT("Curious")));
		for (World.Context.Day = 1; World.Context.Day <= Case.Expected.Num(); ++World.Context.Day)
		{
			FTraitModel::AdvanceDay(World.State, World.Context);
			for (const FGift& Gift : Case.Gifts)
			{
				if (Gift.Day == World.Context.Day)
				{
					TestTrue(TEXT("Given"), FTraitModel::GrantTrait(World.State, World.Context, North,
						TEXT("Curious"), TEXT("Source"), Gift.Strength, Gift.Days, World.Error));
				}
			}
			// Curious is worth 0.10.
			TestEqual(*FString::Printf(TEXT("%s, day %d"), Case.Name, World.Context.Day),
				World.Value(North, 0.f) * 10.f, Case.Expected[World.Context.Day - 1], 0.0001f);
			TestTrue(TEXT("The state is sound"), World.IsValid());
		}
	}

	// SetPersonalTrait replaces all that a source gave, and removing takes all of it.
	FTraitWorld World;
	Uses(EAgain::Separate, 3.f)(*World.Find(TEXT("Curious")));
	auto Grant = [&World](const FName Source)
	{
		FTraitModel::GrantTrait(World.State, World.Context, North, TEXT("Curious"), Source, 1.f, 5, World.Error);
	};
	for (const TCHAR* Source : { TEXT("Fire"), TEXT("Fire"), TEXT("Fire"), TEXT("Rain") })
	{
		Grant(Source);
	}
	TestEqual(TEXT("Three and one"), World.Value(North, 0.f), 0.4f, 0.0001f);
	World.Give(North, TEXT("Curious"), TEXT("Fire"), 1.f);
	TestEqual(TEXT("Set afresh"), World.Value(North, 0.f), 0.2f, 0.0001f);
	Grant(TEXT("Fire"));
	TestTrue(TEXT("Removed"), FTraitModel::RemovePersonalTrait(World.State, North, TEXT("Curious"), TEXT("Fire"), World.Error));
	TestEqual(TEXT("All that the source gave is gone"), World.Value(North, 0.f), 0.1f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitStrongestTest, "LivingWorldSim.Traits.Stacking.OnlyTheStrongest", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitStrongestTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;

	auto Build = [](const bool bReversed)
	{
		TUniquePtr<FTraitWorld> World = MakeUnique<FTraitWorld>();
		World->Find(TEXT("Mark"))->WithSeveralSources = ETraitSources::StrongestCounts;
		World->Find(TEXT("Mark"))->Effects = World->Find(TEXT("Travelled"))->Effects;
		TArray<TFunction<void()>> Steps = {
			[&World]() { FTraitModel::GrantTrait(World->State, World->Context, North, TEXT("Mark"), TEXT("Long"), 1.f, 9, World->Error); },
			[&World]() { FTraitModel::GrantTrait(World->State, World->Context, North, TEXT("Mark"), TEXT("Strong"), 3.f, 2, World->Error); },
			[&World]() { FTraitModel::GrantTrait(World->State, World->Context, North, TEXT("Mark"), TEXT("Equal"), 3.f, 2, World->Error); },
			[&World]()
			{
				World->Publish(Guild, TEXT("Charter"), { { TEXT("Mark"), 2.f } });
				FTraitModel::AttachPackageForDays(World->State, World->Context, North, Guild, TEXT("Charter"), 3, World->Error);
			},
			[&World]() { World->Give(North, TEXT("Curious"), TEXT("Birth")); },
			[&World]() { World->Give(North, TEXT("Scholar"), TEXT("Birth")); },
		};
		if (bReversed)
		{
			Algo::Reverse(Steps);
		}
		for (const TFunction<void()>& Step : Steps)
		{
			Step();
		}
		return World;
	};
	const TUniquePtr<FTraitWorld> World = Build(false);
	const TUniquePtr<FTraitWorld> Other = Build(true);

	// Mark is worth 0.25, Curious 0.10 and Scholar 0.30 as long as there is any Mark.
	const TArray<float> Expected = { 0.4f + 0.75f, 0.4f + 0.75f, 0.4f + 0.5f, 0.4f + 0.25f };
	for (int32 Day = 1; Day <= Expected.Num(); ++Day)
	{
		for (FTraitWorld* Each : { World.Get(), Other.Get() })
		{
			Each->Context.Day = Day;
			FTraitModel::AdvanceDay(Each->State, Each->Context);
		}
		TestEqual(*FString::Printf(TEXT("Day %d"), Day), World->Value(North, 0.f), Expected[Day - 1], 0.0001f);
		TestTrue(TEXT("The order they came in makes no difference"),
			FTraitModel::Describe(World->Explain(North)) == FTraitModel::Describe(Other->Explain(North)));
	}

	const TUniquePtr<FTraitWorld> First = Build(false);
	const FTraitBreakdown Breakdown = First->Explain(North);
	int32 Waiting = 0;
	for (const FTraitContribution& Entry : Breakdown.Contributions)
	{
		Waiting += Entry.bWaiting ? 1 : 0;
		TestFalse(TEXT("What waits is not active"), Entry.bWaiting && Entry.bActive);
		TestTrue(TEXT("Of equals the first by name counts"),
			Entry.TraitId != TEXT("Mark") || Entry.bActive == (Entry.SourceId == TEXT("Equal")));
	}
	TestEqual(TEXT("The others are shown as waiting"), Waiting, 3);
	TestTrue(TEXT("...also in the text"),
		FString::Join(FTraitModel::Describe(Breakdown), TEXT("\n")).Contains(TEXT("Waiting   Personal  Mark  source Long")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldTraitLeavingTest, "LivingWorldSim.Traits.Stacking.LeavingAPackage", LivingWorldTraitModelTests::Flags)
bool FLivingWorldTraitLeavingTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitModelTests;

	// Of the package Learned is gone, Curious stays, and Travelled fades by 0.5 a day.
	auto Make = [](const int32 Days)
	{
		TUniquePtr<FTraitWorld> World = MakeUnique<FTraitWorld>();
		FTraitGrant Stays(TEXT("Curious"), 2.f);
		Stays.OnLeaving = ETraitOnLeaving::Stays;
		FTraitGrant Fades(TEXT("Travelled"), 1.f);
		Fades.OnLeaving = ETraitOnLeaving::Fades;
		Fades.ChangeOnLeaving.Mode = ETraitChangeMode::Steady;
		Fades.ChangeOnLeaving.PerDay = 0.5f;
		World->Publish(Guild, TEXT("Charter"), { Stays, FTraitGrant(TEXT("Learned"), 1.f), Fades });
		FTraitModel::AttachPackageForDays(World->State, World->Context, North, Guild, TEXT("Charter"), Days, World->Error);
		return World;
	};
	auto Live = [](FTraitWorld& World, const int32 Day)
	{
		World.Context.Day = Day;
		FTraitModel::AdvanceDay(World.State, World.Context);
	};
	const float All = 0.2f + 0.15f + 0.25f;

	// Leaves after day 3 in three ways. The clock of what is kept starts on day 4.
	int32 Lost = 0;
	TArray<FString> Kept;
	for (const int32 Way : { 0, 1, 2 })
	{
		const TUniquePtr<FTraitWorld> World = Make(Way == 0 ? 3 : 0);
		World->Find(TEXT("Curious"))->DurationDays = 3;
		for (int32 Day = 1; Day <= 3; ++Day)
		{
			Live(*World, Day);
			TestEqual(TEXT("A member has all of it, and nothing wears off"), World->Value(North, 0.f), All, 0.0001f);
		}
		World->Context.Day = 4;
		if (Way == 1)
		{
			TestTrue(TEXT("Leaves"), World->Detach(North, Guild, TEXT("Charter")));
		}
		if (Way == 2)
		{
			TestTrue(TEXT("The guild is gone"), FTraitModel::RemoveActor(World->State, World->Context, Guild, Lost, World->Error));
		}
		FString Text;
		const TArray<float> Expected = { 0.2f + 0.25f, 0.2f + 0.125f, 0.2f, 0.f };
		for (int32 Index = 0; Index < Expected.Num(); ++Index)
		{
			Live(*World, 4 + Index);
			const FTraitBreakdown Breakdown = World->Explain(North, 0.f);
			TestEqual(*FString::Printf(TEXT("Way %d, day %d"), Way, 4 + Index), Breakdown.EffectiveValue, Expected[Index], 0.0001f);
			Text += FString::Join(FTraitModel::Describe(Breakdown), TEXT("\n"));
			TestTrue(TEXT("The state is sound"), World->IsValid());
		}
		TestTrue(TEXT("It says where it is from"), Text.Contains(TEXT("Personal  Curious  kept from package Charter of Organization Guild")));
		Kept.Add(Text);
	}
	TestEqual(TEXT("Leaving is like running out"), Kept[1], Kept[0]);
	TestEqual(TEXT("...and like losing the issuer"), Kept[2], Kept[0]);

	// Leaving and joining again, over and over, gains nothing. Neither does another package take it.
	const TUniquePtr<FTraitWorld> World = Make(0);
	World->Publish(Scenario, TEXT("Charter"), { FTraitGrant(TEXT("Brave"), 1.f) });
	for (int32 Repeat = 0; Repeat < 3; ++Repeat)
	{
		World->Detach(North, Guild, TEXT("Charter"));
		TestEqual(TEXT("Outside"), World->Value(North, 0.f), 0.45f, 0.0001f);
		World->Attach(North, Scenario, TEXT("Charter"));
		TestEqual(TEXT("A package of the same name from somebody else takes nothing back"), World->Value(North, 0.f), 0.45f, 0.0001f);
		World->Attach(North, Guild, TEXT("Charter"));
		TestEqual(TEXT("A member again"), World->Value(North, 0.f), All, 0.0001f);
		TestEqual(TEXT("...with nothing left from before"), World->State.PersonalTraits.Num(), 0);
	}

	// The game can end what was kept, and a source of the same name stays apart.
	World->Detach(North, Guild, TEXT("Charter"));
	World->Give(North, TEXT("Curious"), TEXT("Charter"), 1.f);
	TestEqual(TEXT("Both count"), World->Value(North, 0.f), 0.55f, 0.0001f);
	TestTrue(TEXT("Taken back"), FTraitModel::RemovePersonalTrait(World->State, North, TEXT("Curious"), TEXT("Charter"), World->Error));
	TestEqual(TEXT("Only what fades is left"), World->Value(North, 0.f), 0.25f, 0.0001f);

	// A revision that drops a trait is no leaving, and one that only changes what is kept is a revision.
	const TUniquePtr<FTraitWorld> Revised = Make(0);
	const int32 First = Revised->Revision(Guild, TEXT("Charter"));
	FTraitGrant Stays(TEXT("Learned"), 1.f);
	Revised->Publish(Guild, TEXT("Charter"), { Stays });
	TestEqual(TEXT("Dropped traits just go"), Revised->Value(North, 0.f), 0.15f, 0.0001f);
	Stays.OnLeaving = ETraitOnLeaving::Stays;
	Revised->Publish(Guild, TEXT("Charter"), { Stays });
	TestEqual(TEXT("Two revisions"), Revised->Revision(Guild, TEXT("Charter")), First + 2);
	Revised->Detach(North, Guild, TEXT("Charter"));
	TestEqual(TEXT("The revised package decides what is kept"), Revised->Value(North, 0.f), 0.15f, 0.0001f);
	return true;
}

#endif
