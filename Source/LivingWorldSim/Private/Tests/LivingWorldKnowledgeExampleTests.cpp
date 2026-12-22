#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Data/WorldGeographyDefinition.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/LivingWorldKnowledgeExampleWorld.h"

// The knowledge example as a player of it would run it, and why each part of it matters.

namespace LivingWorldKnowledgeExampleTests
{
	constexpr EAutomationTestFlags ExampleTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeExample;
	using EStatus = ELivingWorldDefinitionActivationStatus;

	/** When things happened to one faction. 0 means never. */
	struct FHistory
	{
		int32 FirstSurvey = 0;
		int32 FirstReading = 0;
		/** The clan under any name, and under its own. */
		int32 HeardOfClan = 0;
		int32 NamedClan = 0;
		/** The strength was known while the clan was still a stranger. */
		bool bCountedStranger = false;
		/** Nothing is left under the stand-in once there is a name, and the reports kept their dates. */
		bool bCarriedOver = true;
		int32 StrengthDay = MIN_int32;
		int32 KnewStrength = 0;
		int32 FirstTraining = 0;
		int32 HungryDays = 0;
		TMap<FName, int32> Actions;
		TMap<int32, FString> Coverage;

		void Read(const ULivingWorldSimSubsystem& Subsystem, FName FactionId, int32 Day)
		{
			auto Mark = [Day](int32& When, bool bNow)
			{
				When = When == 0 && bNow ? Day : When;
			};
			for (const FName& ActionId : Started(Subsystem, FactionId))
			{
				++Actions.FindOrAdd(ActionId);
			}
			FKnowledgeReport Report;
			float Confidence = 0.f;
			auto Holds = [&](FName SubjectId, FName FactId)
			{
				return Subsystem.TryGetBelief(FactionId, FactionKey(SubjectId, FactId), Report, Confidence) == EKnowledgeAnswer::Found;
			};
			const FName ClanName = Called(Subsystem, FactionId, Clan);
			Mark(HeardOfClan, FactionId != Clan && Holds(ClanName, FKnowledgeModel::FactionExistsFactId));
			Mark(NamedClan, FactionId != Clan && ClanName == Clan);
			if (FactionId != Clan && Holds(ClanName, StrengthFact))
			{
				Mark(KnewStrength, true);
				bCountedStranger |= FKnowledgeIdentity::IsStandIn(ClanName);
				bCarriedOver &= Report.ObservedDay >= StrengthDay;
				StrengthDay = Report.ObservedDay;
			}
			else if (KnewStrength > 0)
			{
				bCarriedOver = false;
			}
			if (NamedClan == Day)
			{
				int32 Strangers = 0;
				for (const FKnowledgeBelief& Belief : Subsystem.GetBeliefs(FactionId, {}))
				{
					FKnowledgeIdentity::ForEachGroup(Belief.Report, [&](const FName Id)
					{
						Strangers += FKnowledgeIdentity::IsStandIn(Id) && Id != Called(Subsystem, FactionId, Hermits) ? 1 : 0;
					});
				}
				bCarriedOver &= Strangers == 0;
			}
			Mark(FirstSurvey, Actions.Contains(TEXT("Survey")));
			Mark(FirstTraining, Actions.Contains(TEXT("TrainGuard")));
			for (const TCHAR* Other : { Guild, League, Clan, Hermits })
			{
				Mark(FirstReading, FactionId != Other && Holds(Called(Subsystem, FactionId, Other), StrengthFact) &&
					Report.Method == EObservationMethod::Investigation && Report.Hops == 0);
			}
			HungryDays += Amount(Subsystem, FactionId, TEXT("Supplies")) <= 0.f ? 1 : 0;
			if (Day == 1 || Day == 10 || Day == 20 || Day == 30)
			{
				const FKnowledgeCoverage Land = Subsystem.GetKnowledgeCoverage(FactionId, TEXT("KnowTheLand"));
				const FKnowledgeCoverage Rivals = Subsystem.GetKnowledgeCoverage(FactionId, TEXT("KnowTheRivals"));
				Coverage.Add(Day, FString::Printf(TEXT("land %.0f/%.0f, rivals %.2g/%.0f"),
					Land.Known, Land.Reachable, Rivals.Known, Rivals.Reachable));
			}
		}
	};

	struct FRun
	{
		TMap<FName, FHistory> Factions;
		TArray<FString> Lines;
		TArray<double> Milliseconds;
	};

	const TArray<FName>& Everybody()
	{
		static const TArray<FName> Ids = { Guild, League, Clan, Hermits };
		return Ids;
	}

	bool RunThirtyDays(EWithout Without, FRun& Run, int32 PlanningDays = 3)
	{
		FExample Example;
		if (!Example.LoadAndStart(Without))
		{
			return false;
		}
		if (PlanningDays != 3)
		{
			Example.Subsystem->SetHorizonPlannerSettings(PlanningDays, 1024, 4, 3);
		}
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			const double Before = FPlatformTime::Seconds();
			Example.Subsystem->RunDailySimulationTick();
			Run.Milliseconds.Add((FPlatformTime::Seconds() - Before) * 1000.0);
			for (const FName& FactionId : Everybody())
			{
				Run.Factions.FindOrAdd(FactionId).Read(*Example.Subsystem, FactionId, Day);
				Run.Lines.Add(DescribeDay(*Example.Subsystem, FactionId));
			}
		}
		Run.Milliseconds.Sort();
		return true;
	}

	FString Summarize(const TCHAR* Title, const FRun& Run)
	{
		FString Text = FString::Printf(TEXT("%s%s"), Title, LINE_TERMINATOR);
		auto When = [](int32 Day) { return Day == 0 ? FString(TEXT("never")) : FString::Printf(TEXT("day %d"), Day); };
		for (const FName& FactionId : Everybody())
		{
			const FHistory& History = Run.Factions[FactionId];
			TArray<FString> Counts;
			for (const TPair<FName, int32>& Entry : History.Actions)
			{
				Counts.Add(FString::Printf(TEXT("%s %d"), *Entry.Key.ToString(), Entry.Value));
			}
			Counts.Sort();
			TArray<FString> Coverage;
			for (const TPair<int32, FString>& Entry : History.Coverage)
			{
				Coverage.Add(FString::Printf(TEXT("day %d %s"), Entry.Key, *Entry.Value));
			}
			Text += FString::Printf(
				TEXT("  %-12s | first survey %s, first own measurement %s | hears of the clan %s, of its strength %s, who it is %s | first guard trained %s | days without supplies %d | started %s | %s%s"),
				*FactionId.ToString(), *When(History.FirstSurvey), *When(History.FirstReading), *When(History.HeardOfClan),
				*When(History.KnewStrength), *When(History.NamedClan), *When(History.FirstTraining), History.HungryDays,
				*FString::Join(Counts, TEXT(", ")), *FString::Join(Coverage, TEXT("; ")), LINE_TERMINATOR);
		}
		Text += FString::Printf(TEXT("  A day takes %.1f ms in the middle and %.1f ms at the 95th percentile.%s%s"),
			Run.Milliseconds[14], Run.Milliseconds[28], LINE_TERMINATOR, LINE_TERMINATOR);
		return Text;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeExampleStoryTest,
	"LivingWorldSim.Knowledge.Example.EveryPartChangesADecision", ExampleTestFlags)

bool FLivingWorldKnowledgeExampleStoryTest::RunTest(const FString& Parameters)
{
	FRun Full;
	FRun NoSharing;
	FRun NoSurveys;
	FRun NoInvestigations;
	FRun NoContacts;
	FRun NoKnowledge;
	if (!TestTrue(TEXT("All six versions run"),
		RunThirtyDays(EWithout::Nothing, Full) && RunThirtyDays(EWithout::Sharing, NoSharing) &&
		RunThirtyDays(EWithout::Surveys, NoSurveys) && RunThirtyDays(EWithout::Investigations, NoInvestigations) &&
		RunThirtyDays(EWithout::Contacts, NoContacts) && RunThirtyDays(EWithout::Knowledge, NoKnowledge)))
	{
		return false;
	}

	// The guild surveys its way to the clan, measures it, and arms itself.
	const FHistory& GuildStory = Full.Factions[Guild];
	const FHistory& LeagueStory = Full.Factions[League];
	TestTrue(TEXT("The clan is found by surveying, then measured, then answered"),
		GuildStory.FirstSurvey > 0 && GuildStory.HeardOfClan > GuildStory.FirstSurvey &&
		GuildStory.KnewStrength > GuildStory.HeardOfClan && GuildStory.FirstTraining >= GuildStory.KnewStrength);

	// All of that about an unknown banner. An envoy finds out whose it is.
	TestTrue(TEXT("The clan is a threat before anybody knows its name"),
		GuildStory.bCountedStranger && LeagueStory.bCountedStranger && GuildStory.FirstTraining < GuildStory.NamedClan);
	TestTrue(TEXT("The envoy brings the name, and what was known stays known"),
		GuildStory.Actions.Contains(TEXT("SendEnvoy")) && GuildStory.bCarriedOver);
	TestTrue(TEXT("The league gets the name from the guild one day later, without ever having met the clan"),
		LeagueStory.NamedClan == GuildStory.NamedClan + 1 && LeagueStory.bCarriedOver && !LeagueStory.Actions.Contains(TEXT("SendEnvoy")));

	// The league is told the day after, and does the same without ever having looked.
	TestTrue(TEXT("The league never leaves its harbor"),
		LeagueStory.FirstSurvey == 0 && LeagueStory.FirstReading == 0);
	TestEqual(TEXT("The league hears of it one day later"), LeagueStory.KnewStrength, GuildStory.KnewStrength + 1);
	TestTrue(TEXT("The league trains because of it"), LeagueStory.FirstTraining >= LeagueStory.KnewStrength);

	// Take one part away, and the decision that hangs on it is gone.
	TestTrue(TEXT("Without sharing the guild arms itself and the league does not"),
		NoSharing.Factions[Guild].FirstTraining > 0 && NoSharing.Factions[League].FirstTraining == 0);
	TestTrue(TEXT("Without surveys nobody finds the clan, and nobody trains against it"),
		NoSurveys.Factions[Guild].HeardOfClan == 0 && NoSurveys.Factions[Guild].FirstTraining == 0 &&
		NoSurveys.Factions[League].FirstTraining == 0);
	TestTrue(TEXT("Without investigations the clan is found, but nobody knows it is strong"),
		NoInvestigations.Factions[Guild].HeardOfClan > 0 && NoInvestigations.Factions[Guild].KnewStrength == 0 &&
		NoInvestigations.Factions[Guild].FirstTraining == 0 && NoInvestigations.Factions[League].FirstTraining == 0);
	TestTrue(TEXT("Without contacts both arm themselves all the same, and never learn against whom"),
		NoContacts.Factions[Guild].FirstTraining > 0 && NoContacts.Factions[League].FirstTraining > 0 &&
		NoContacts.Factions[Guild].NamedClan == 0 && NoContacts.Factions[League].NamedClan == 0);
	TestEqual(TEXT("With knowledge off everybody simply knows, and trains at once"), NoKnowledge.Factions[Guild].FirstTraining, 1);

	const FString Path = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectSavedDir() / TEXT("LivingWorldSim") / TEXT("KnowledgeExample.txt"));
	const FString Report =
		Summarize(TEXT("With everything"), Full) + Summarize(TEXT("Without sharing"), NoSharing) +
		Summarize(TEXT("Without surveys"), NoSurveys) + Summarize(TEXT("Without investigations"), NoInvestigations) +
		Summarize(TEXT("Without contacts"), NoContacts) +
		Summarize(TEXT("Without knowledge, where everybody knows everything"), NoKnowledge) +
		TEXT("Day by day, with everything") + LINE_TERMINATOR + FString::Join(Full.Lines, LINE_TERMINATOR) + LINE_TERMINATOR;
	TestTrue(TEXT("The report is written"), FFileHelper::SaveStringToFile(Report, *Path));
	AddInfo(FString::Printf(TEXT("Thirty days, readable: %s"), *Path));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeExampleLengthTest,
	"LivingWorldSim.Knowledge.Example.TheStoryHoldsForLongerPlans", ExampleTestFlags)

bool FLivingWorldKnowledgeExampleLengthTest::RunTest(const FString& Parameters)
{
	// Longer plans send the ranger to the hidden hermits first. That must not keep it
	// there for ever, and every part must still change a decision.
	for (int32 PlanningDays = 3; PlanningDays <= 7; ++PlanningDays)
	{
		TMap<EWithout, FRun> Runs;
		for (const EWithout Without : { EWithout::Nothing, EWithout::Sharing, EWithout::Surveys, EWithout::Investigations, EWithout::Contacts, EWithout::Knowledge })
		{
			if (!TestTrue(TEXT("The example runs"), RunThirtyDays(Without, Runs.Add(Without), PlanningDays)))
			{
				return false;
			}
		}
		const FString Name = FString::Printf(TEXT("Planning %d days: "), PlanningDays);
		const FHistory& GuildStory = Runs[EWithout::Nothing].Factions[Guild];
		const FHistory& LeagueStory = Runs[EWithout::Nothing].Factions[League];
		TestTrue(*(Name + TEXT("the guild surveys, finds the clan, measures it and trains")),
			GuildStory.FirstSurvey > 0 && GuildStory.HeardOfClan > GuildStory.FirstSurvey &&
			GuildStory.KnewStrength > GuildStory.HeardOfClan && GuildStory.FirstTraining >= GuildStory.KnewStrength);
		TestTrue(*(Name + TEXT("the league is told and trains")),
			LeagueStory.KnewStrength == GuildStory.KnewStrength + 1 && LeagueStory.FirstTraining >= LeagueStory.KnewStrength);
		TestTrue(*(Name + TEXT("the guild finds out who they are and tells the league")),
			GuildStory.NamedClan > GuildStory.HeardOfClan && GuildStory.bCarriedOver &&
			LeagueStory.NamedClan == GuildStory.NamedClan + 1 && LeagueStory.bCarriedOver);
		TestTrue(*(Name + TEXT("without contacts both train, and nobody learns the name")),
			Runs[EWithout::Contacts].Factions[Guild].FirstTraining > 0 && Runs[EWithout::Contacts].Factions[League].FirstTraining > 0 &&
			Runs[EWithout::Contacts].Factions[Guild].NamedClan == 0 && Runs[EWithout::Contacts].Factions[League].NamedClan == 0);
		TestTrue(*(Name + TEXT("without sharing the league does not train")),
			Runs[EWithout::Sharing].Factions[Guild].FirstTraining > 0 && Runs[EWithout::Sharing].Factions[League].FirstTraining == 0);
		TestTrue(*(Name + TEXT("without surveys nobody finds the clan")),
			Runs[EWithout::Surveys].Factions[Guild].HeardOfClan == 0 && Runs[EWithout::Surveys].Factions[Guild].FirstTraining == 0);
		TestTrue(*(Name + TEXT("without investigations nobody knows its strength")),
			Runs[EWithout::Investigations].Factions[Guild].HeardOfClan > 0 && Runs[EWithout::Investigations].Factions[Guild].KnewStrength == 0 &&
			Runs[EWithout::Investigations].Factions[Guild].FirstTraining == 0);
		TestEqual(*(Name + TEXT("without knowledge it trains at once")), Runs[EWithout::Knowledge].Factions[Guild].FirstTraining, 1);
		AddInfo(FString::Printf(TEXT("%sguild surveys day %d, hears of the clan %d, knows its strength %d, its name %d, trains %d; league trains %d; guild investigates %d times and sends %d envoys"),
			*Name, GuildStory.FirstSurvey, GuildStory.HeardOfClan, GuildStory.KnewStrength, GuildStory.NamedClan, GuildStory.FirstTraining,
			LeagueStory.FirstTraining, GuildStory.Actions.FindRef(TEXT("Investigate")), GuildStory.Actions.FindRef(TEXT("SendEnvoy"))));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeExampleOrderTest,
	"LivingWorldSim.Knowledge.Example.OrderDoesNotMatter", ExampleTestFlags)

bool FLivingWorldKnowledgeExampleOrderTest::RunTest(const FString& Parameters)
{
	FExample Forward;
	FExample Backward;
	if (!TestTrue(TEXT("Assets load"), Forward.LoadAndStart() && Backward.LoadAssets()))
	{
		return false;
	}
	Algo::Reverse(Backward.Resources);
	Algo::Reverse(Backward.Needs);
	Algo::Reverse(Backward.Goals);
	Algo::Reverse(Backward.Actions);
	Algo::Reverse(Backward.Units);
	Algo::Reverse(Backward.Stats);
	Algo::Reverse(Backward.Scenario->FactionStarts);
	Algo::Reverse(Backward.Scenario->Knowledge.Facts);
	const TStrongObjectPtr<UWorldGeographyDefinition> Geography(
		DuplicateObject<UWorldGeographyDefinition>(Backward.Scenario->AuthoredGeography, GetTransientPackage()));
	Algo::Reverse(Geography->Geography.SiteConnections);
	for (FRegionDefinition& Region : Geography->Geography.Regions)
	{
		Algo::Reverse(Region.Districts);
		for (FDistrictDefinition& District : Region.Districts)
		{
			Algo::Reverse(District.Sites);
		}
	}
	Backward.Scenario->AuthoredGeography = Geography.Get();
	if (!TestTrue(TEXT("The reversed example starts"), Backward.Start()))
	{
		return false;
	}
	for (int32 Day = 1; Day <= 30; ++Day)
	{
		Forward.Subsystem->RunDailySimulationTick();
		Backward.Subsystem->RunDailySimulationTick();
		if (!TestEqual(*FString::Printf(TEXT("Day %d"), Day), DescribeWorld(*Backward.Subsystem), DescribeWorld(*Forward.Subsystem)))
		{
			return false;
		}
	}
	TestEqual(TEXT("The clan knows who sent the envoy"), Called(*Forward.Subsystem, Clan, Guild), FName(Guild));
	TestEqual(TEXT("...and nobody told it about the league"), Called(*Forward.Subsystem, Clan, League), FName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeExampleActivationTest,
	"LivingWorldSim.Knowledge.Example.StartsFromItsAssetsAndLoadsASave", ExampleTestFlags)

bool FLivingWorldKnowledgeExampleActivationTest::RunTest(const FString& Parameters)
{
	// The way a game starts it: by name, with everything found through its content set.
	using FSubsystemRef = TSharedRef<TStrongObjectPtr<ULivingWorldSimSubsystem>>;
	auto Activate = [this](FPrimaryAssetId ScenarioId)
	{
		FSubsystemRef Subsystem = MakeShared<TStrongObjectPtr<ULivingWorldSimSubsystem>>(NewDefinition<ULivingWorldSimSubsystem>());
		FExample::Configure(**Subsystem);
		TestTrue(TEXT("Activation starts"), (*Subsystem)->ActivateScenario(ScenarioId));
		const double Begin = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Subsystem, Begin]()
		{
			if ((*Subsystem)->GetScenarioActivationStatus() != EStatus::Loading)
			{
				return true;
			}
			if (FPlatformTime::Seconds() - Begin > 60.0)
			{
				AddError(TEXT("Timed out waiting for the example."));
				return true;
			}
			return false;
		}));
		return Subsystem;
	};
	FSubsystemRef First = Activate(ScenarioAssetId());
	FSubsystemRef Second = Activate(ScenarioAssetId());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, First, Second]()
	{
		FExample Direct;
		if (!TestTrue(TEXT("The example is active"), (*First)->HasActiveScenarioRegistry() && (*Second)->HasActiveScenarioRegistry()) ||
			!TestTrue(TEXT("The example starts directly"), Direct.LoadAndStart()))
		{
			return true;
		}
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : (*First)->GetScenarioActivationDiagnostics())
		{
			AddError(FString::Printf(TEXT("The example is not clean: %s"), *Diagnostic.Message));
		}
		for (int32 Day = 1; Day <= 12; ++Day)
		{
			(*First)->RunDailySimulationTick();
			Direct.Subsystem->RunDailySimulationTick();
		}
		TestEqual(TEXT("Both ways to start lead to the same world"), DescribeWorld(**First), DescribeWorld(*Direct.Subsystem));

		FLivingWorldSimulationSave Save;
		FString Error;
		TestTrue(TEXT("Saved"), (*First)->SaveSimulation(Save));
		TestTrue(TEXT("The save says what to activate"), Save.ScenarioAssetId == ScenarioAssetId());
		TestTrue(TEXT("Loaded into the second game"), (*Second)->RestoreSimulation(Save, Error));
		for (int32 Day = 13; Day <= 30; ++Day)
		{
			(*First)->RunDailySimulationTick();
			(*Second)->RunDailySimulationTick();
		}
		TestEqual(TEXT("Both games end the same"), DescribeWorld(**Second), DescribeWorld(**First));
		return true;
	}));
	return true;
}

} // namespace LivingWorldKnowledgeExampleTests

#endif
