#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitExampleWorld.h"

namespace LivingWorldTraitExampleTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Days = 12;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitExampleTest,
	"LivingWorldSim.Traits.Example.TeachingsChangeAPlanAndLeavingRestoresIt", LivingWorldTraitExampleTests::Flags)
bool FLivingWorldTraitExampleTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitExample;
	using LivingWorldTraitExampleTests::Days;

	const FGameplayTag Curiosity = FKnowledgeExploration::GetCuriosityTarget();
	FTraitExample With;
	FTraitExample Without;
	FTraitExample Left;
	if (!TestTrue(TEXT("The example is there"), With.LoadAssets() && Without.LoadAssets() && Left.LoadAssets()))
	{
		return false;
	}
	Without.Start(Guild).StartingPackages.RemoveAll([](const FScenarioTraitPackageStart& Row) { return Row.Issuer.IsSet(); });
	if (!TestTrue(TEXT("It starts"), With.Begin() && Without.Begin() && Left.Begin()))
	{
		return false;
	}

	// 0.20 of its own, a personal trait, a private package and the shared one.
	ULivingWorldSimSubsystem& Sim = *Left.Subsystem;
	TestEqual(TEXT("The guild's curiosity"), Sim.GetEffectiveValue(GuildActor(), Curiosity), 0.7f, 0.0001f);
	TestEqual(TEXT("The league follows the same clan"),
		Sim.GetEffectiveValue(FActorTraits::MakeFaction(League), Curiosity), 0.25f, 0.0001f);
	TestEqual(TEXT("So does a single person"),
		Sim.GetEffectiveValue(FTraitActor(TEXT("Person"), TEXT("Mira")), Curiosity), 0.65f, 0.0001f);
	TestEqual(TEXT("The clan itself does not"), Sim.GetEffectiveValue(RiverClan(), Curiosity), 0.f);
	Sim.LogTraits(GuildActor());

	FString Error;
	TestTrue(TEXT("The guild leaves the clan"), Sim.DetachTraitPackage(GuildActor(), RiverClan(), ClanTeachings, Error));
	TestEqual(TEXT("...and is less curious"), Sim.GetEffectiveValue(GuildActor(), Curiosity), 0.45f, 0.0001f);
	TestEqual(TEXT("...which nobody else notices"),
		Sim.GetEffectiveValue(FActorTraits::MakeFaction(League), Curiosity), 0.25f, 0.0001f);

	const TArray<FString> Taught = With.Live(Days);
	const TArray<FString> Untaught = Without.Live(Days);
	TestTrue(TEXT("With the teachings the scout leaves on the first day"), Taught[0].Contains(TEXT("Investigate")));
	TestEqual(TEXT("Without them everybody gathers first"), Untaught[0], TEXT("Gather+Gather+Gather"));
	TestTrue(TEXT("...and the scout leaves a day later"), Untaught[1].Contains(TEXT("Investigate")));
	TestEqual(TEXT("Having left is like never having followed"),
		FString::Join(Left.Live(Days), TEXT(" | ")), FString::Join(Untaught, TEXT(" | ")));
	return true;
}

#endif
