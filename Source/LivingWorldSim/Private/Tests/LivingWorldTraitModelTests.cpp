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
			return FTraitModel::DetachPackage(State, Actor, Issuer, Package, Error);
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
			return FTraitModel::Validate(State, Context, {}, Error);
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
		{ TEXT("removing a faction"), [&]() { return FTraitModel::RemoveActor(World.State, North, Lost, World.Error); } },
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
	TestTrue(TEXT("The guild can be removed"), FTraitModel::RemoveActor(World.State, Guild, Lost, World.Error));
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

#endif
