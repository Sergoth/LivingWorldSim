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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldHardTimesExampleTest,
	"LivingWorldSim.Traits.Example.ABriefAndALongShortage", LivingWorldTraitExampleTests::Flags)
bool FLivingWorldHardTimesExampleTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitExample;

	const FGameplayTag Curiosity = FKnowledgeExploration::GetCuriosityTarget();
	const TCHAR* const Path =
		TEXT("/Game/DataAssets/Scenarios/HardTimesExample/DA_Scenario_HardTimesExample.DA_Scenario_HardTimesExample");
	FTraitExample With;
	FTraitExample Without;
	if (!TestTrue(TEXT("The example is there"), With.LoadAssets(Path) && Without.LoadAssets(Path)))
	{
		return false;
	}
	Without.Scenario->TraitRules.Reset();
	if (!TestTrue(TEXT("It starts"), With.Begin() && Without.Begin()))
	{
		return false;
	}
	const ULivingWorldSimSubsystem& Sim = *With.Subsystem;
	const FTraitActor ClanActor = FActorTraits::MakeFaction(Clan);
	const FTraitActor LeagueActor = FActorTraits::MakeFaction(League);
	TArray<float> GuildDays;
	TArray<float> ClanDays;
	TArray<FString> ClanDid;
	bool bLeagueCalmsDown = true;
	float League1 = 1.f;
	for (int32 Day = 1; Day <= 20; ++Day)
	{
		const float Foreseen = Sim.GetTraitForecast(LeagueActor, Curiosity, 1)[0];
		ClanDid.Append(With.Live(1, Clan));
		GuildDays.Add(Sim.GetEffectiveValue(GuildActor(), Curiosity));
		ClanDays.Add(Sim.GetEffectiveValue(ClanActor, Curiosity));
		const float LeagueNow = Sim.GetEffectiveValue(LeagueActor, Curiosity);
		bLeagueCalmsDown &= LeagueNow == Foreseen && LeagueNow <= League1 && (Day == 1 || LeagueNow < League1);
		League1 = LeagueNow;
		if (Day == 5)
		{
			Sim.LogTraits(ClanActor);
		}
	}

	const auto Matches = [](const TArray<float>& Days, const int32 From, const int32 To, const float Value)
	{
		for (int32 Day = From; Day <= To; ++Day)
		{
			if (!FMath::IsNearlyEqual(Days[Day - 1], Value, 0.0001f))
			{
				return false;
			}
		}
		return true;
	};
	TestTrue(TEXT("The guild is itself before it is short"), Matches(GuildDays, 1, 1, 0.6f));
	TestTrue(TEXT("...desperate for three days"), Matches(GuildDays, 2, 4, 0.3f));
	TestTrue(TEXT("...and itself again for good"), Matches(GuildDays, 5, 20, 0.6f));
	TestTrue(TEXT("The clan starts the same way"), Matches(ClanDays, 1, 1, 0.6f) && Matches(ClanDays, 2, 4, 0.3f));
	TestTrue(TEXT("...on the fourth hungry morning it becomes frugal as well"), Matches(ClanDays, 5, 19, 0.15f));
	TestTrue(TEXT("...and stays that when the desperation is over"), Matches(ClanDays, 20, 20, 0.45f));
	TestTrue(TEXT("The league calms down day by day, as foreseen"), bLeagueCalmsDown && League1 > 0.2f && League1 < 0.3f);
	TestTrue(TEXT("The clan's scout goes out on another day than without the rules"),
		FString::Join(ClanDid, TEXT(" | ")) != FString::Join(Without.Live(20, Clan), TEXT(" | ")));
	return true;
}

#endif
