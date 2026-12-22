#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldTraitTestWorld.h"

// What traits do to decisions: curiosity, and plans that were made before it changed.

namespace LivingWorldTraitCuriosityTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldTraitTestWorld;

	/** Where the explorers' curiosity comes from. */
	enum class EFrom : uint8 { Nowhere, Authored, Package, Formula, PackageThatLeft };

	/** The world of the exploration score test: gathering and surveying are a close call. */
	TUniquePtr<FTraitedWorld> Make(const EFrom From, const bool bFood, const int32 Days = 1)
	{
		TUniquePtr<FTraitedWorld> World = MakeUnique<FTraitedWorld>(1.f);
		World->Scenario->FactionStarts.RemoveAll([](const FScenarioFactionStart& Start) { return Start.FactionId == Rival; });
		World->Scenario->OtherActors.AddDefaulted_GetRef().Actor = Order();
		World->DecisionDays = Days;
		if (bFood)
		{
			World->FoodNeed->NeedScoreScale = 16.f;
			World->AddFood(2.f);
		}
		if (From == EFrom::Authored)
		{
			World->Start().Curiosity = 1.f;
		}
		if (From == EFrom::Package || From == EFrom::PackageThatLeft)
		{
			World->Give(World->Start().StartingPackages, *World->Teachings, Order());
		}
		if (From == EFrom::Formula)
		{
			ULivingWorldTestFormula::Intelligence.Add(Explorer, 20.f);
			World->AddFormula(FActorTraits::FactionKind, ULivingWorldTestFormula::StaticClass());
		}
		World->Load();
		if (From == EFrom::PackageThatLeft)
		{
			FString Error;
			World->Subsystem->DetachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error);
		}
		return World;
	}

	/** Need, what it does, and every planned day with its scores. */
	FString Decide(const FTraitedWorld& World)
	{
		const FHorizonPlanCommitment* Plan = World.Subsystem->FindPlanCommitment(Explorer);
		FString Text = FString::Printf(TEXT("%.6f surveys '%s'"), World.NeedValue(), *World.Finished());
		for (const FHorizonPlanCommitmentDay& Day : Plan ? Plan->Days : TArray<FHorizonPlanCommitmentDay>())
		{
			for (int32 Index = 0; Index < Day.ActionIds.Num(); ++Index)
			{
				Text += FString::Printf(TEXT(" | %s %s %.6f"), *Day.ActionIds[Index].ToString(),
					*Day.KnowledgeJobs[Index].SiteId.ToString(), Day.ActionScores[Index]);
			}
		}
		return Text;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitCuriositySourceTest,
	"LivingWorldSim.Traits.Curiosity.DecidesTheSameWhereverItComesFrom", LivingWorldTraitCuriosityTests::Flags)
bool FLivingWorldTraitCuriositySourceTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitCuriosityTests;
	const FFormulaInputs Inputs;

	for (const bool bFood : { false, true })
	{
		for (const int32 Days : { 1, 3 })
		{
			const TUniquePtr<FTraitedWorld> Authored = Make(EFrom::Authored, bFood, Days);
			const TUniquePtr<FTraitedWorld> Package = Make(EFrom::Package, bFood, Days);
			const TUniquePtr<FTraitedWorld> Formula = Make(EFrom::Formula, bFood, Days);
			const TUniquePtr<FTraitedWorld> Never = Make(EFrom::Nowhere, bFood, Days);
			const TUniquePtr<FTraitedWorld> Left = Make(EFrom::PackageThatLeft, bFood, Days);
			for (int32 Day = 1; Day <= 6; ++Day)
			{
				for (const TUniquePtr<FTraitedWorld>* World : { &Authored, &Package, &Formula, &Never, &Left })
				{
					(*World)->Tick();
				}
				const FString Case = FString::Printf(TEXT(", food %d, horizon %d, day %d"), bFood, Days, Day);
				TestEqual(*(TEXT("A package of 1 is as good as an authored 1") + Case), Decide(*Package), Decide(*Authored));
				TestEqual(*(TEXT("So is a formula that returns 1") + Case), Decide(*Formula), Decide(*Authored));
				TestEqual(*(TEXT("A package that was taken back leaves nothing") + Case), Decide(*Left), Decide(*Never));
				if (Day == 1)
				{
					TestNotEqual(*(TEXT("Curiosity matters here") + Case), Decide(*Authored), Decide(*Never));
				}
			}
			TestEqual(TEXT("The authored number was never written"), Package->Live().Curiosity, 0.f);
			TestEqual(TEXT("...not by a formula either"), Formula->Live().Curiosity, 0.f);
		}
	}

	// The numbers of the exploration score test, from a package.
	const TUniquePtr<FTraitedWorld> World = Make(EFrom::Package, false);
	World->Tick();
	const FHorizonPlanCommitment* Plan = World->Subsystem->FindPlanCommitment(Explorer);
	TestEqual(TEXT("Half known is half of a need twice as large"), World->NeedValue(), 20.f);
	TestTrue(TEXT("The hand-calculated gain"), Plan && Plan->Days.Num() == 1 && Plan->Days[0].ActionScores.Num() == 1 &&
		FMath::IsNearlyEqual(Plan->Days[0].ActionScores[0], 14.375f, 0.001f));
	TestEqual(TEXT("The breakdown adds up to what the need used"),
		World->Subsystem->GetTraitBreakdown(FactionActor(), Curiosity()).EffectiveValue,
		World->Live().Needs[0].ScoreScaleMultiplier - 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitReplanTest,
	"LivingWorldSim.Traits.Curiosity.ARealChangeReplansAndAnEquivalentOneDoesNot", LivingWorldTraitCuriosityTests::Flags)
bool FLivingWorldTraitReplanTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitCuriosityTests;
	const TCHAR* const Reason = TEXT("curiosity changed");
	FString Error;

	auto Plan = [](const FTraitedWorld& World) { return World.Subsystem->FindPlanCommitment(Explorer); };
	auto HasMore = [&Plan](const FTraitedWorld& World) { return Plan(World) && Plan(World)->HasRemainingDays(); };

	// Not curious, and one day into a plan of several. Then a package arrives.
	const TUniquePtr<FTraitedWorld> World = Make(EFrom::Nowhere, true, 3);
	World->Tick();
	if (!TestTrue(TEXT("The plan goes on tomorrow"), HasMore(*World)))
	{
		return false;
	}
	TestTrue(TEXT("The order publishes"), World->Subsystem->PublishTraitPackage(Order(), World->Teachings.Get(), Error) &&
		World->Subsystem->AttachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error));

	// A forecast before the morning already uses it, and changes nothing itself.
	const FString Mind = World->DescribeMind();
	const FString Before = World->DescribeTraits();
	const FFactionActionPlan First = World->Subsystem->GenerateHorizonActionPlan(World->Live());
	const FFactionActionPlan Second = World->Subsystem->GenerateHorizonActionPlan(World->Live());
	TestTrue(TEXT("Asking twice gives the same"), First.PlanScore == Second.PlanScore && First.Actions.Num() == Second.Actions.Num());
	TestTrue(TEXT("...and leaves no trace"), World->DescribeMind() == Mind && World->DescribeTraits() == Before);

	World->Tick();
	TestTrue(*FString::Printf(TEXT("The plan is dropped, and says why: %s"), *Plan(*World)->LastReplanReason),
		Plan(*World)->LastReplanReason.Contains(Reason) && Plan(*World)->LastReplanReason.Contains(TEXT("Exploration")));

	// The same value from somewhere else is no change.
	bool bFollowed = false;
	for (int32 Day = 0; Day < 6 && !bFollowed; ++Day)
	{
		if (HasMore(*World))
		{
			TestTrue(TEXT("A trait of its own replaces the package"),
				World->Subsystem->DetachTraitPackage(FactionActor(), Order(), TEXT("Teachings"), Error) &&
				World->Subsystem->SetPersonalTrait(FactionActor(), TEXT("Learned"), TEXT("Practice"), 1.f, Error));
			World->Tick();
			bFollowed = true;
			TestTrue(*FString::Printf(TEXT("The plan stands: %s"), *Plan(*World)->LastReplanReason),
				Plan(*World)->bLastCallFollowedCommitment);
		}
		else
		{
			World->Tick();
		}
	}
	TestTrue(TEXT("There was a plan to follow"), bFollowed);

	// The threshold is what decides, and nothing else would have noticed.
	for (const float Threshold : { 0.01f, 10.f })
	{
		const TUniquePtr<FTraitedWorld> Known = Make(EFrom::Nowhere, true, 3);
		// Nearly satisfied: hardly any pressure at any curiosity.
		Known->Content.Need->DesiredCoverageRatio = 0.5f;
		Known->Subsystem->SetHorizonPlanCommitmentSettings(0.9f, true, 0.25f, Threshold);
		Known->Tick();
		TestTrue(TEXT("The plan goes on tomorrow"), HasMore(*Known));
		Known->Subsystem->SetPersonalTrait(FactionActor(), TEXT("Learned"), TEXT("Practice"), 1.f, Error);
		Known->Tick();
		TestEqual(*FString::Printf(TEXT("At threshold %.2f: %s"), Threshold, *Plan(*Known)->LastReplanReason),
			Plan(*Known)->LastReplanReason.Contains(Reason), Threshold < 1.f);
		TestEqual(TEXT("...and without the rule it goes on"), Plan(*Known)->bLastCallFollowedCommitment, Threshold > 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldTraitPrivacyTest,
	"LivingWorldSim.Traits.Curiosity.NobodyElseCanTell", LivingWorldTraitCuriosityTests::Flags)
bool FLivingWorldTraitPrivacyTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldTraitCuriosityTests;

	// The rivals sit where they learn nothing from what the explorers do on the first day.
	FTraitedWorld Plain(1.f);
	FTraitedWorld Traited(1.f);
	Traited.AddOrder();
	Traited.Start(Rival).StartingPackages.Reset();
	Traited.Give(Traited.Start().StartingTraits, *Traited.Inquisitive);
	TestTrue(TEXT("Both load"), Plain.Load() && Traited.Load());

	for (const TCHAR* Id : { Explorer, Rival })
	{
		TestTrue(*FString::Printf(TEXT("%s is numbered the same"), Id), Plain.Live(Id).BannerKey == Traited.Live(Id).BannerKey);
	}
	TestEqual(TEXT("The rivals start with the same mind"), Traited.DescribeMind(Rival), Plain.DescribeMind(Rival));
	Plain.Tick();
	Traited.Tick();
	TestEqual(TEXT("...and make the same plan"), Traited.DescribeMind(Rival), Plain.DescribeMind(Rival));
	TestNotEqual(TEXT("The explorers do not"), Traited.DescribeMind(), Plain.DescribeMind());

	// Nothing about traits is in any book.
	FString Books;
	for (const FFactionInstanceState& Faction : Traited.Subsystem->GetSimulationState().Factions)
	{
		FFactionInstanceState::StaticStruct()->ExportText(Books, &Faction, nullptr, nullptr, PPF_None, nullptr);
	}
	for (const TCHAR* Word : { TEXT("Inquisitive"), TEXT("Learned"), TEXT("Teachings"), TEXT("Order\""), TEXT("Mira") })
	{
		TestFalse(*FString::Printf(TEXT("No faction holds '%s'"), Word), Books.Contains(Word));
	}
	return true;
}

#endif
