#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Tests/LivingWorldKnowledgeExampleWorld.h"

// Questions about a faction's knowledge from outside, and reports handed in from outside.

namespace LivingWorldKnowledgeQueryTests
{
	constexpr EAutomationTestFlags QueryTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	using namespace LivingWorldKnowledgeExample;

	template <typename TStruct>
	FString Export(const TStruct& Value)
	{
		FString Text;
		TStruct::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
		return Text;
	}

	FSubjectRef Subject(FName Kind, FName Id)
	{
		FSubjectRef Ref;
		Ref.Kind = Kind;
		Ref.Id = Id;
		return Ref;
	}

	/** Every question that can be asked about one faction, with every answer. */
	TMap<FString, FString> AskEverything(const ULivingWorldSimSubsystem& Subsystem, FName ObserverId)
	{
		TMap<FString, FString> Answers;
		TArray<FFactKey> Keys;
		for (const TCHAR* SiteId : { TEXT("Harbor"), TEXT("Crossing"), TEXT("Hills"), TEXT("Ruins"), TEXT("Marsh"), TEXT("Pass"), TEXT("Fortress"), TEXT("Atlantis") })
		{
			for (const FName& FactId : { FKnowledgeModel::SiteExistsFactId, FKnowledgeModel::SiteExitsFactId,
				FKnowledgeModel::SiteOwnerFactId, FKnowledgeModel::SitePresenceFactId, FName(TollFact) })
			{
				Keys.Add(SiteKey(SiteId, FactId));
			}
		}
		for (const TCHAR* FactionId : { Guild, League, Clan, Hermits, TEXT("Nobody"), TEXT("Unknown.1"), TEXT("Unknown.2") })
		{
			for (const FName& FactId : { FKnowledgeModel::FactionExistsFactId, FKnowledgeModel::FactionTagsFactId, FKnowledgeModel::FactionIdentityFactId,
				FKnowledgeModel::FactionSightingFactId, FName(StrengthFact), FName(TEXT("Metric.Supplies")) })
			{
				Keys.Add(FactionKey(FactionId, FactId));
			}
		}
		for (const FFactKey& Key : Keys)
		{
			const FString Name = FKnowledgeModel::DescribeKey(Key);
			FKnowledgeReport Report;
			float Confidence = 0.f;
			const EKnowledgeAnswer Answer = Subsystem.TryGetBelief(ObserverId, Key, Report, Confidence);
			Answers.Add(TEXT("belief ") + Name, FString::Printf(TEXT("%d %.6f "), static_cast<int32>(Answer), Confidence) + Export(Report));
			Answers.Add(TEXT("metric ") + Name, Export(Subsystem.GetMetricEvidence(ObserverId, Key)));
			Answers.Add(TEXT("progress ") + Name, Export(Subsystem.GetDiscoveryProgress(ObserverId, Key)));
			FString About;
			for (const FKnowledgeBelief& Belief : Subsystem.GetBeliefs(ObserverId, Key.Subject))
			{
				About += Export(Belief);
			}
			Answers.Add(TEXT("about ") + Name, About);
		}
		FString All;
		for (const FKnowledgeBelief& Belief : Subsystem.GetBeliefs(ObserverId, {}))
		{
			All += Export(Belief);
		}
		Answers.Add(TEXT("everything"), All);
		for (const TCHAR* NeedId : { TEXT("KnowTheLand"), TEXT("KnowTheRivals"), TEXT("KnowTheBanners"), TEXT("StayInformed"), TEXT("Supply") })
		{
			Answers.Add(FString(TEXT("coverage ")) + NeedId, Export(Subsystem.GetKnowledgeCoverage(ObserverId, NeedId)));
		}
		Answers.Add(TEXT("rule"), Export(Subsystem.GetEvaluationEvidence(ObserverId, RivalRule)));
		Answers.Add(TEXT("frontier"), Export(Subsystem.GetKnownFrontier(ObserverId)));
		Answers.Add(TEXT("targets"), Export(Subsystem.GetInvestigationTargets(ObserverId)));
		return Answers;
	}

	FKnowledgeSeed TollSeed(float Number, int32 AgeDays = 0)
	{
		FKnowledgeSeed Seed;
		Seed.Key = SiteKey(TEXT("Marsh"), TollFact);
		Seed.Value.Number = Number;
		Seed.AgeDays = AgeDays;
		return Seed;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeQueryMatchTest,
	"LivingWorldSim.Knowledge.Queries.AnswersMatchTheBook", QueryTestFlags)

bool FLivingWorldKnowledgeQueryMatchTest::RunTest(const FString& Parameters)
{
	FExample Example;
	if (!TestTrue(TEXT("The example starts"), Example.LoadAndStart()))
	{
		return false;
	}
	const ULivingWorldSimSubsystem& Asked = *Example.Subsystem;
	int32 Independent = 0;
	int32 Announced = 0;
	int32 Both = 0;
	int32 Targets = 0;
	int32 Sites = 0;

	for (int32 Day = 1; Day <= 14; ++Day)
	{
		Example.Subsystem->RunDailySimulationTick();
		for (const TCHAR* ObserverId : { Guild, League, Clan, Hermits })
		{
			const FFactionInstanceState& Self = Live(Asked, ObserverId);
			const TArray<FKnowledgeBelief> Beliefs = Asked.GetBeliefs(ObserverId, {});
			TestEqual(TEXT("Every report is listed once"), Beliefs.Num(),
				Self.Knowledge.Claims.Num() + Self.Knowledge.Announcements.Num());
			for (const FKnowledgeBelief& Belief : Beliefs)
			{
				const FKnowledgeReport* Held = (Belief.bAnnouncement ? Self.Knowledge.Announcements : Self.Knowledge.Claims)
					.Find(Belief.Report.Key);
				(Belief.bAnnouncement ? Announced : Independent) += 1;
				if (!TestNotNull(TEXT("The listed report is held"), Held))
				{
					return false;
				}
				TestEqual(TEXT("It is an exact copy"), Export(Belief.Report), Export(*Held));

				FKnowledgeFactPolicy Policy;
				FKnowledgeModel::FindFactPolicy(Asked.GetSimulationState().Knowledge.Settings, Held->Key.FactId, Policy);
				TestEqual(TEXT("Trusted as much as the simulation trusts it"), Belief.Confidence,
					FKnowledgeModel::CalculateConfidence(*Held, Policy.HalfLifeDays, Day));

				FKnowledgeReport Best;
				float Confidence = 0.f;
				TestTrue(TEXT("The fact has an answer"),
					Asked.TryGetBelief(ObserverId, Held->Key, Best, Confidence) == EKnowledgeAnswer::Found);
				TestTrue(TEXT("The best report is at least as trusted"), Confidence >= Belief.Confidence);
				if (FKnowledgeModel::IsMetricFact(Held->Key.FactId))
				{
					const FMetricEvidence Evidence = Asked.GetMetricEvidence(ObserverId, Held->Key);
					TestEqual(TEXT("The evidence names the same source"),
						(Belief.bAnnouncement ? Evidence.Announcement : Evidence.Independent).Report.OriginId, Held->OriginId);
					Both += Evidence.bHasAnnouncement && Evidence.bHasIndependent ? 1 : 0;
				}
			}

			const FKnowledgeEvaluation Rule = Asked.GetEvaluationEvidence(ObserverId, RivalRule);
			TestEqual(TEXT("The rule concludes what the faction went by today"),
				Rule.Evidence.Output, Amount(Asked, ObserverId, RivalRule));
			TestEqual(TEXT("One reading for each that counted"), Rule.Readings.Num(), Rule.Evidence.ReadingCount);

			const FKnowledgeCoverage Coverage = Asked.GetKnowledgeCoverage(ObserverId, TEXT("KnowTheLand"));
			TestEqual(TEXT("Known, as the need sees it"), Coverage.Known, Amount(Asked, ObserverId, TEXT("KnownSites")));
			TestEqual(TEXT("Reachable, as the need sees it"), Coverage.Reachable, Amount(Asked, ObserverId, TEXT("ReachableSites")));

			const FKnownFrontier Frontier = Asked.GetKnownFrontier(ObserverId);
			for (const FKnownFrontierSite& Site : Frontier.Sites)
			{
				++Sites;
				TestEqual(TEXT("Exits are known if the book has them"), Site.bExitsKnown,
					Self.Knowledge.Claims.Contains(SiteKey(Site.SiteId, FKnowledgeModel::SiteExitsFactId)));
				TestTrue(TEXT("The way leads there"), !Site.bReachable || (Site.Route.Num() > 0 && Site.Route.Last() == Site.SiteId));
			}
			for (const FInvestigationTarget& Target : Asked.GetInvestigationTargets(ObserverId).Targets)
			{
				++Targets;
				TestTrue(TEXT("Somebody without a name, or one the book knows"), Target.SubjectId.IsNone() ||
					Self.Knowledge.Claims.Contains(FactionKey(Target.SubjectId, FKnowledgeModel::FactionExistsFactId)));
				TestTrue(TEXT("There is a place to look"), !Target.Whereabouts.IsEmpty());
			}
		}
	}
	TestTrue(TEXT("All kinds of answers occurred"),
		Independent > 0 && Announced > 0 && Both > 0 && Targets > 0 && Sites > 0);

	// No answer is not the same as a wrong question.
	FKnowledgeReport Report;
	float Confidence = 1.f;
	auto Ask = [&](FName ObserverId, const FFactKey& Key) { return Asked.TryGetBelief(ObserverId, Key, Report, Confidence); };
	TestTrue(TEXT("Never heard of a toll in the marsh"), Ask(Guild, SiteKey(TEXT("Marsh"), TollFact)) == EKnowledgeAnswer::NoEvidence);
	TestEqual(TEXT("Nothing is trusted then"), Confidence, 0.f);
	TestTrue(TEXT("No such faction"), Ask(TEXT("Nobody"), FactionKey(Clan, StrengthFact)) == EKnowledgeAnswer::UnknownFaction);
	TestTrue(TEXT("No such fact"), Ask(Guild, FactionKey(Clan, TEXT("Metric.Mood"))) == EKnowledgeAnswer::UnknownDefinition);
	TestTrue(TEXT("No such fact about sites"), Ask(Guild, SiteKey(TEXT("Hills"), StrengthFact)) == EKnowledgeAnswer::UnknownDefinition);
	TestTrue(TEXT("Not an amount"), Asked.GetMetricEvidence(Guild, SiteKey(TEXT("Marsh"), TollFact)).Answer == EKnowledgeAnswer::UnknownDefinition);
	TestTrue(TEXT("No such rule"), Asked.GetEvaluationEvidence(Guild, TEXT("Weather")).Answer == EKnowledgeAnswer::UnknownDefinition);
	TestTrue(TEXT("Not a knowledge need"), Asked.GetKnowledgeCoverage(Guild, TEXT("Supply")).Answer == EKnowledgeAnswer::UnknownDefinition);
	TestTrue(TEXT("The league has nobody to send"), Asked.GetKnownFrontier(League).Answer == EKnowledgeAnswer::NoEvidence);

	// Asking is free. Whoever looks must not change what happens.
	FExample Silent;
	Silent.LoadAndStart();
	FExample Questioned;
	Questioned.LoadAndStart();
	for (int32 Day = 1; Day <= 12; ++Day)
	{
		Silent.Subsystem->RunDailySimulationTick();
		Questioned.Subsystem->RunDailySimulationTick();
		AskEverything(*Questioned.Subsystem, Guild);
	}
	TestEqual(TEXT("Questions change nothing"), DescribeWorld(*Questioned.Subsystem), DescribeWorld(*Silent.Subsystem));

	FExample Off;
	Off.LoadAndStart(EWithout::Knowledge);
	TestTrue(TEXT("Without knowledge there is nothing to ask"),
		Off.Subsystem->TryGetBelief(Guild, FactionKey(Clan, StrengthFact), Report, Confidence) == EKnowledgeAnswer::KnowledgeOff &&
		Off.Subsystem->GetKnownFrontier(Guild).Answer == EKnowledgeAnswer::KnowledgeOff &&
		Off.Subsystem->GetBeliefs(Guild, {}).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeQueryLeakTest,
	"LivingWorldSim.Knowledge.Queries.NothingHiddenShows", QueryTestFlags)

bool FLivingWorldKnowledgeQueryLeakTest::RunTest(const FString& Parameters)
{
	// Two valleys that differ only in what the guild cannot know: whether anybody hides
	// in the ruins next door, and how strong everybody really is.
	FExample Hiding;
	FExample Empty;
	if (!TestTrue(TEXT("Assets load"), Hiding.LoadAssets() && Empty.LoadAssets()))
	{
		return false;
	}
	Empty.Scenario->FactionStarts.RemoveAll([](const FScenarioFactionStart& Start) { return Start.FactionId == Hermits; });
	FScenarioFactionStart* Strong = Empty.Scenario->FactionStarts.FindByPredicate(
		[](const FScenarioFactionStart& Start) { return Start.FactionId == Clan; });
	Strong->StartingUnits[1].StartingCount = 77.f;
	Strong->EntityTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Unit.Military")));
	if (!TestTrue(TEXT("Both start"), Hiding.Start() && Empty.Start()))
	{
		return false;
	}

	bool bWorkedOnHidden = false;
	int32 FirstDifference = 0;
	for (int32 Day = 0; Day <= 6; ++Day)
	{
		if (Day > 0)
		{
			Hiding.Subsystem->RunDailySimulationTick();
			Empty.Subsystem->RunDailySimulationTick();
		}
		const bool bFound = Hiding.Subsystem->GetSimulationState().Factions.ContainsByPredicate(
			[](const FFactionInstanceState& Faction)
			{
				const FKnowledgeReport* Presence =
					Faction.Knowledge.Claims.Find(SiteKey(TEXT("Ruins"), FKnowledgeModel::SitePresenceFactId));
				return Faction.FactionId == Guild && Presence && Presence->Value.bValue;
			});
		if (bFound)
		{
			FirstDifference = Day;
			break;
		}
		for (const TPair<FDiscoveryEffortKey, FDiscoveryEffort>& Entry :
			Hiding.Subsystem->GetSimulationState().Knowledge.EffortByObserver.FindRef(Guild).Entries)
		{
			bWorkedOnHidden |= Entry.Key.ControllerId == Hermits;
		}
		for (const TCHAR* ObserverId : { Guild, League })
		{
			const TMap<FString, FString> Left = AskEverything(*Hiding.Subsystem, ObserverId);
			const TMap<FString, FString> Right = AskEverything(*Empty.Subsystem, ObserverId);
			for (const TPair<FString, FString>& Answer : Left)
			{
				TestEqual(*FString::Printf(TEXT("Day %d, %s, %s"), Day, ObserverId, *Answer.Key), Right.FindRef(Answer.Key), Answer.Value);
			}
		}
	}
	TestTrue(TEXT("There was unfinished work on the hidden ones to leak"), bWorkedOnHidden);
	TestTrue(TEXT("They are found in the end, so the comparison was not empty"), FirstDifference > 1);

	// The refusal is the same wherever one asks, so it is no hint either.
	for (const TCHAR* SiteId : { TEXT("Ruins"), TEXT("Marsh"), TEXT("Atlantis") })
	{
		TestTrue(TEXT("Nothing is told about looking for units"),
			Hiding.Subsystem->GetDiscoveryProgress(Guild, SiteKey(SiteId, FKnowledgeModel::SitePresenceFactId)).Answer == EKnowledgeAnswer::NotTold);
	}
	TestTrue(TEXT("Progress on the clan needs having heard of it"),
		Hiding.Subsystem->GetDiscoveryProgress(League, FactionKey(Clan, StrengthFact)).Answer == EKnowledgeAnswer::NoEvidence);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeProgressTest,
	"LivingWorldSim.Knowledge.Queries.OwnProgressIsTold", QueryTestFlags)

bool FLivingWorldKnowledgeProgressTest::RunTest(const FString& Parameters)
{
	// Guarded more than one investigation can break, so work stays unfinished in between.
	FExample Example;
	if (!TestTrue(TEXT("Assets load"), Example.LoadAssets()))
	{
		return false;
	}
	FFactDefinition* Strength = Example.Scenario->Knowledge.Facts.FindByPredicate(
		[](const FFactDefinition& Fact) { return Fact.FactId == StrengthFact; });
	Strength->InformationControl = EInformationControl::Secret;
	if (!TestTrue(TEXT("The example starts"), Example.Start()))
	{
		return false;
	}
	const FFactKey Key = FactionKey(League, StrengthFact);
	TestEqual(TEXT("Nothing spent at first"), Example.Subsystem->GetDiscoveryProgress(Guild, Key).EffortSpent, 0);
	bool bHalfWay = false;
	for (int32 Day = 1; Day <= 12 && !bHalfWay; ++Day)
	{
		Example.Subsystem->RunDailySimulationTick();
		const FDiscoveryProgress Progress = Example.Subsystem->GetDiscoveryProgress(Guild, Key);
		bHalfWay = Progress.Answer == EKnowledgeAnswer::Found && Progress.EffortSpent == 2;
		if (bHalfWay)
		{
			TestEqual(TEXT("Four in all, the level everybody expects"), Progress.EffortExpected, 4);
			const FInvestigationTarget* Target = Example.Subsystem->GetInvestigationTargets(Guild).Targets.FindByPredicate(
				[](const FInvestigationTarget& Candidate) { return Candidate.SubjectId == League && Candidate.FactId == StrengthFact; });
			TestTrue(TEXT("The list of targets says the same"),
				Target && Target->EffortSpent == 2 && Target->EffortExpected == 4);
		}
	}
	TestTrue(TEXT("There was a day with half the work done"), bHalfWay);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeSubmitTest,
	"LivingWorldSim.Knowledge.Queries.TheGameCanReportDesignerFacts", QueryTestFlags)

bool FLivingWorldKnowledgeSubmitTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = SiteKey(TEXT("Marsh"), TollFact);
	auto Start = [this](FExample& Example, bool bReversed)
	{
		const bool bStarted = Example.LoadAndStart();
		Example.Subsystem->RunDailySimulationTick();
		TArray<FKnowledgeSeed> Seeds = { TollSeed(9.f, 1), TollSeed(7.f), TollSeed(3.f, 1) };
		if (bReversed)
		{
			Algo::Reverse(Seeds);
		}
		FString Error;
		for (const FKnowledgeSeed& Seed : Seeds)
		{
			TestTrue(TEXT("Accepted"), Example.Subsystem->SubmitObservation(Guild, Seed, Error));
		}
		return bStarted;
	};
	FExample Example;
	FExample Reversed;
	if (!TestTrue(TEXT("The example starts"), Start(Example, false) && Start(Reversed, true)))
	{
		return false;
	}

	FKnowledgeReport Report;
	float Confidence = 0.f;
	TestTrue(TEXT("Nobody knows before the morning"),
		Example.Subsystem->TryGetBelief(Guild, Key, Report, Confidence) == EKnowledgeAnswer::NoEvidence);
	Example.Subsystem->RunDailySimulationTick();
	Reversed.Subsystem->RunDailySimulationTick();
	TestTrue(TEXT("Then the guild does"), Example.Subsystem->TryGetBelief(Guild, Key, Report, Confidence) == EKnowledgeAnswer::Found);
	TestTrue(TEXT("The newest of three, dated when it was handed in"), Report.Value.Number == 7.f && Report.ObservedDay == 1 &&
		Report.ReceivedDay == 2 && Report.Method == EObservationMethod::External && Report.Hops == 0 && Confidence == 1.f);
	TestTrue(TEXT("The league is told a day later"),
		Example.Subsystem->TryGetBelief(League, Key, Report, Confidence) == EKnowledgeAnswer::NoEvidence);
	Example.Subsystem->RunDailySimulationTick();
	Reversed.Subsystem->RunDailySimulationTick();
	TestTrue(TEXT("By the guild"), Example.Subsystem->TryGetBelief(League, Key, Report, Confidence) == EKnowledgeAnswer::Found &&
		Report.OriginId == Guild && Report.Hops == 1);
	TestEqual(TEXT("The order of handing in does not matter"), DescribeWorld(*Reversed.Subsystem), DescribeWorld(*Example.Subsystem));
	TestTrue(TEXT("The toll the league started with has reached the guild"),
		Example.Subsystem->TryGetBelief(Guild, SiteKey(TEXT("Harbor"), TollFact), Report, Confidence) == EKnowledgeAnswer::Found &&
		Report.Value.Number == 5.f && Report.OriginId == League);

	// Whatever a starting report could not say is refused, and leaves no trace.
	AddExpectedError(TEXT("SubmitObservation refused"), EAutomationExpectedErrorFlags::Contains, 0);
	const FString Before = DescribeWorld(*Example.Subsystem);
	auto Refuse = [&](const TCHAR* What, FName ObserverId, const FKnowledgeSeed& Seed, const TCHAR* Named)
	{
		FString Error;
		TestFalse(What, Example.Subsystem->SubmitObservation(ObserverId, Seed, Error));
		TestTrue(*FString::Printf(TEXT("%s, and says so: %s"), What, *Error), Error.Contains(Named));
	};
	FKnowledgeSeed Bad = TollSeed(1.f);
	Refuse(TEXT("Unknown observer"), TEXT("Nobody"), Bad, TEXT("Nobody"));
	Bad.Key.FactId = StrengthFact;
	Refuse(TEXT("Built-in fact"), Guild, Bad, StrengthFact);
	Bad.Key.FactId = TEXT("Trade.Mood");
	Refuse(TEXT("Undeclared fact"), Guild, Bad, TEXT("Trade.Mood"));
	Bad = TollSeed(1.f);
	Bad.Value.Kind = EFactValue::Bool;
	Refuse(TEXT("Wrong kind of value"), Guild, Bad, TollFact);
	Bad = TollSeed(1.f);
	Bad.Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
	Refuse(TEXT("Wrong kind of subject"), Guild, Bad, TollFact);
	Bad = TollSeed(1.f, -1);
	Refuse(TEXT("From the future"), Guild, Bad, TollFact);
	Bad = TollSeed(1.f);
	Bad.Reliability = 2.f;
	Refuse(TEXT("Impossible trust"), Guild, Bad, TollFact);
	Example.Subsystem->RunDailySimulationTick();
	Reversed.Subsystem->RunDailySimulationTick();
	TestEqual(TEXT("Refused reports change nothing"), DescribeWorld(*Example.Subsystem), DescribeWorld(*Reversed.Subsystem));

	FExample Off;
	Off.LoadAndStart(EWithout::Knowledge);
	FString Error;
	TestFalse(TEXT("Nobody keeps a book without knowledge"), Off.Subsystem->SubmitObservation(Guild, TollSeed(1.f), Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeDeclarationTest,
	"LivingWorldSim.Knowledge.Queries.WrongFactsAreNamedAndKeepTheOldWorld", QueryTestFlags)

bool FLivingWorldKnowledgeDeclarationTest::RunTest(const FString& Parameters)
{
	FExample Example;
	if (!TestTrue(TEXT("The example starts"), Example.LoadAndStart()))
	{
		return false;
	}
	Example.Subsystem->RunDailySimulationTick();
	const FString Before = DescribeWorld(*Example.Subsystem);

	auto Refuse = [&](const TCHAR* What, TFunctionRef<void(FFactDefinition&)> Change)
	{
		TStrongObjectPtr<UScenarioDefinition> Broken(DuplicateObject<UScenarioDefinition>(Example.Scenario.Get(), GetTransientPackage()));
		FFactDefinition Fact;
		Fact.FactId = TEXT("Trade.Broken");
		Fact.SubjectKind = TEXT("Faction");
		Change(Fact);
		Broken->Knowledge.Facts.Add(Fact);
		AddExpectedError(FString::Printf(TEXT("LoadScenarioDefinition failed: .*%s"), *Fact.FactId.ToString()),
			EAutomationExpectedErrorFlags::Contains, 1);
		TestFalse(What, Example.Subsystem->LoadScenarioDefinition(Broken.Get()));
		TestEqual(TEXT("The old world goes on"), DescribeWorld(*Example.Subsystem), Before);
	};
	Refuse(TEXT("A fact declared twice"), [](FFactDefinition& Fact) { Fact.FactId = TollFact; });
	Refuse(TEXT("A kind of value that does not exist"),
		[](FFactDefinition& Fact) { Fact.ValueKind = static_cast<EFactValue>(200); });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeBlueprintTest,
	"LivingWorldSim.Knowledge.Queries.BlueprintsCanUseAllOfIt", QueryTestFlags)

bool FLivingWorldKnowledgeBlueprintTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Name : { TEXT("TryGetBelief"), TEXT("GetBeliefs"), TEXT("GetMetricEvidence"), TEXT("GetEvaluationEvidence"),
		TEXT("GetKnowledgeCoverage"), TEXT("GetKnownFrontier"), TEXT("GetInvestigationTargets"), TEXT("GetDiscoveryProgress"),
		TEXT("SubmitObservation"), TEXT("ReportContact"), TEXT("IsUnknownGroup"), TEXT("SaveSimulation"), TEXT("RestoreSimulation") })
	{
		const UFunction* Function = ULivingWorldSimSubsystem::StaticClass()->FindFunctionByName(Name);
		TestTrue(*FString::Printf(TEXT("%s can be called"), Name), Function && Function->HasAnyFunctionFlags(FUNC_BlueprintCallable));
	}

	// Only what may be written gets a pin on a Make node. Without it a Blueprint could
	// call the functions but had nothing to ask them with.
	for (const UScriptStruct* Input : { FSubjectRef::StaticStruct(), FFactKey::StaticStruct(), FFactValue::StaticStruct(),
		FKnownRoute::StaticStruct(), FKnowledgeSeed::StaticStruct() })
	{
		for (TFieldIterator<FProperty> Property(Input); Property; ++Property)
		{
			TestTrue(*FString::Printf(TEXT("%s.%s can be filled in"), *Input->GetName(), *Property->GetName()),
				Property->HasAnyPropertyFlags(CPF_BlueprintVisible) && !Property->HasAnyPropertyFlags(CPF_BlueprintReadOnly));
		}
	}

	// The save holds everybody's secrets. A Blueprint may carry it around, not read it.
	for (const TCHAR* Name : { TEXT("State"), TEXT("PlanCommitments"), TEXT("ConversionMemory") })
	{
		const FProperty* Property = FLivingWorldSimulationSave::StaticStruct()->FindPropertyByName(Name);
		TestTrue(*FString::Printf(TEXT("%s is saved but not shown"), Name),
			Property && !Property->HasAnyPropertyFlags(CPF_BlueprintVisible | CPF_Transient));
	}
	return true;
}

} // namespace LivingWorldKnowledgeQueryTests

#endif
