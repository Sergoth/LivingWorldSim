#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "GameplayTagContainer.h"
#include "Misc/AutomationTest.h"
#include "Simulation/KnowledgeModel.h"
#include "Subsystems/LivingWorldSimSubsystem.h"
#include "Tests/LivingWorldPhase3BContent.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// Factions act on dated reports instead of reading each other directly.

namespace LivingWorldKnowledgeTests
{
	constexpr EAutomationTestFlags KnowledgeTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const FName StrengthId(TEXT("Strength"));
	const FName ThreatId(TEXT("PerceivedThreat"));
	const FName LaborId(TEXT("Labor"));
	const FName RivalId(TEXT("Rival"));

	template <typename TDefinition>
	TDefinition* NewDefinition()
	{
		return NewObject<TDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	}

	FFactKey FactionKey(FName FactionId, FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = FactionId;
		Key.FactId = FactId;
		return Key;
	}

	FKnowledgeSeed MetricSeed(FName FactionId, float Amount, int32 AgeDays = 0, FName ResourceId = StrengthId)
	{
		FKnowledgeSeed Seed;
		Seed.Key = FactionKey(FactionId, FKnowledgeModel::MakeMetricFactId(ResourceId));
		Seed.Value.Number = Amount;
		Seed.AgeDays = AgeDays;
		return Seed;
	}

	FKnowledgeSeed ExistsSeed(FName FactionId)
	{
		FKnowledgeSeed Seed;
		Seed.Key = FactionKey(FactionId, FKnowledgeModel::FactionExistsFactId);
		Seed.Value.Kind = EFactValue::Bool;
		Seed.Value.bValue = true;
		return Seed;
	}

	FKnowledgeReport ToReport(const FKnowledgeSeed& Seed, FName OriginId = TEXT("Observer"))
	{
		FKnowledgeReport Report;
		Report.Key = Seed.Key;
		Report.Value = Seed.Value;
		Report.OriginId = OriginId;
		Report.ObservedDay = -Seed.AgeDays;
		Report.SourceReliability = Seed.Reliability;
		return Report;
	}

	FKnowledgeBook MakeBook(const TArray<FKnowledgeSeed>& Seeds, const FKnowledgeSettings& Settings = FKnowledgeSettings())
	{
		TArray<FKnowledgeReport> Reports;
		for (const FKnowledgeSeed& Seed : Seeds)
		{
			Reports.Add(ToReport(Seed));
		}
		FKnowledgeBook Book;
		FKnowledgeModel::MergeReports(Book, Settings, Reports);
		return Book;
	}

	/** The "hostile world" threat rule: 40 is assumed about anybody unknown. */
	struct FThreatRule
	{
		TStrongObjectPtr<UResourceDefinition> Strength{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Threat{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UEvaluationRuleDefinition> Rule{ NewDefinition<UEvaluationRuleDefinition>() };

		FThreatRule()
		{
			Strength->ResourceId = StrengthId;
			Strength->MaxValue = 1000.f;
			Threat->ResourceId = ThreatId;
			Threat->MaxValue = 1000.f;
			Rule->RuleId = TEXT("LargestThreat");
			Rule->MetricDefinition = Strength.Get();
			Rule->OutputResource = Threat.Get();
			Rule->AggregationMode = EEvaluationAggregationMode::Max;
			Rule->UnknownMetricPrior = 40.f;
			Rule->bUsePriorWhenEmpty = true;
			Rule->MinimumOutputValue = 40.f;
		}

		FEvaluationEvidence Evaluate(const TArray<FKnowledgeSeed>& Seeds, int32 Day = 0) const
		{
			return FKnowledgeModel::EvaluateRule(
				*Rule, TEXT("Observer"), MakeBook(Seeds), FKnowledgeSettings(), Day);
		}
	};

	/**
	 * Two factions that differ only in their starting reports about a rival,
	 * plus the rival itself. Each has 70 strength, wants to match the threat it
	 * perceives, and has the labor to train (+20 strength) once.
	 */
	struct FPairedObservers
	{
		FThreatRule Threat;
		TStrongObjectPtr<UResourceDefinition> Labor{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UNeedDefinition> Need{ NewDefinition<UNeedDefinition>() };
		TStrongObjectPtr<UGoalDefinition> Goal{ NewDefinition<UGoalDefinition>() };
		TStrongObjectPtr<UActionDefinition> Train{ NewDefinition<UActionDefinition>() };
		TStrongObjectPtr<UWorldGeographyDefinition> Geography{ NewDefinition<UWorldGeographyDefinition>() };
		TStrongObjectPtr<UScenarioDefinition> Scenario{ NewDefinition<UScenarioDefinition>() };
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem{ NewDefinition<ULivingWorldSimSubsystem>() };

		FPairedObservers(const TArray<FKnowledgeSeed>& ReportsOfA, const TArray<FKnowledgeSeed>& ReportsOfB, float RivalStrength = 120.f)
		{
			Labor->ResourceId = LaborId;
			Labor->MaxValue = 1000.f;

			Need->NeedId = TEXT("Defense");
			Need->TrackedResource = Threat.Strength.Get();
			Need->BaselineResource = Threat.Threat.Get();
			Need->DesiredCoverageRatio = 1.f;
			Need->NeedScoreScale = 100.f;
			Need->MaxSurplusValue = 0.f;

			Goal->GoalId = TEXT("Defend");
			Goal->RelevantNeeds.Add(Need.Get());

			Train->ActionId = TEXT("Train");
			Train->LinkedGoal = Goal.Get();
			Train->DurationDays = 0;
			Train->MinimumPlanScore = 0.01f;
			Train->ResourceCosts.Add(Amount(Labor.Get(), 1.f));
			Train->ResourceOutputs.Add(Amount(Threat.Strength.Get(), 20.f));

			FDistrictDefinition District;
			District.DistrictId = TEXT("District.Knowledge");
			District.DisplayName = FText::FromString(TEXT("Knowledge District"));
			for (const TCHAR* SiteId : { TEXT("Site.A"), TEXT("Site.B"), TEXT("Site.Rival") })
			{
				FSiteDefinition Site;
				Site.SiteId = SiteId;
				Site.DisplayName = FText::FromString(SiteId);
				District.Sites.Add(Site);
			}
			FRegionDefinition Region;
			Region.RegionId = TEXT("Region.Knowledge");
			Region.DisplayName = FText::FromString(TEXT("Knowledge Region"));
			Region.Districts.Add(District);
			Geography->Geography.WorldId = TEXT("World.Knowledge");
			Geography->Geography.DisplayName = FText::FromString(TEXT("Knowledge World"));
			Geography->Geography.Regions.Add(Region);
			// Geography validation rejects a map with unreachable sites.
			for (const TCHAR* SiteId : { TEXT("Site.A"), TEXT("Site.B") })
			{
				FSiteConnectionDefinition Connection;
				Connection.FromSiteId = SiteId;
				Connection.ToSiteId = TEXT("Site.Rival");
				Geography->Geography.SiteConnections.Add(Connection);
			}

			Scenario->AuthoredGeography = Geography.Get();
			Scenario->bEnableKnowledge = true;
			AddStart(TEXT("A"), TEXT("Site.A"), 70.f, ReportsOfA);
			AddStart(TEXT("B"), TEXT("Site.B"), 70.f, ReportsOfB);
			AddStart(RivalId, TEXT("Site.Rival"), RivalStrength, {});

			Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
			Subsystem->SetSimulationDefinitions(
				{ Threat.Strength.Get(), Threat.Threat.Get(), Labor.Get() },
				{ Need.Get() }, { Goal.Get() }, { Train.Get() }, {}, {}, {}, nullptr,
				{ Threat.Rule.Get() }, 3);
		}

		static FResourceAmount Amount(UResourceDefinition* Resource, float Value)
		{
			FResourceAmount Result;
			Result.Resource = Resource;
			Result.Amount = Value;
			return Result;
		}

		void AddStart(FName FactionId, FName SiteId, float Strength, const TArray<FKnowledgeSeed>& Reports)
		{
			FScenarioFactionStart Start;
			Start.FactionId = FactionId;
			Start.FactionType = TEXT("Test");
			Start.FactionName = FactionId.ToString();
			Start.StartingSiteId = SiteId;
			Start.StartingReports = Reports;
			FScenarioFactionResourceStart Resource;
			Resource.ResourceDefinition = Threat.Strength.Get();
			Resource.StartingAmount = Strength;
			Start.StartingResources.Add(Resource);
			Resource.ResourceDefinition = Labor.Get();
			Resource.StartingAmount = 1.f;
			Start.StartingResources.Add(Resource);
			Scenario->FactionStarts.Add(Start);
		}

		bool Load() const
		{
			return Subsystem->LoadScenarioDefinition(Scenario.Get());
		}

		float GetAmount(FName FactionId, FName ResourceId) const
		{
			for (const FFactionInstanceState& Faction : Subsystem->GetSimulationState().Factions)
			{
				if (Faction.FactionId == FactionId)
				{
					for (const FResourceState& Resource : Faction.Resources)
					{
						if (Resource.ResourceId == ResourceId)
						{
							return Resource.CurrentAmount;
						}
					}
				}
			}
			return -1.f;
		}
	};

	// Functions, not constants: they need names another source file initializes.
	TArray<FKnowledgeSeed> StaleWeakReport()
	{
		return { ExistsSeed(RivalId), MetricSeed(RivalId, 80.f, 4) };
	}

	TArray<FKnowledgeSeed> FreshStrongReport()
	{
		return { ExistsSeed(RivalId), MetricSeed(RivalId, 120.f) };
	}
}

// Test bodies live inside the helper namespace so unity builds cannot mix up
// same-named helpers from other test files.
namespace LivingWorldKnowledgeTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeChangesDecisionTest,
	"LivingWorldSim.Knowledge.DifferentReportsLeadToDifferentChoices", KnowledgeTestFlags)

bool FLivingWorldKnowledgeChangesDecisionTest::RunTest(const FString& Parameters)
{
	{
		FPairedObservers World(StaleWeakReport(), FreshStrongReport());
		if (!TestTrue(TEXT("Scenario loads"), World.Load()))
		{
			return false;
		}
		World.Subsystem->RunDailySimulationTick();
		TestEqual(TEXT("The clock starts on day 1"), World.Subsystem->GetSimulationState().SimulatedDayCount, 1);
		TestEqual(TEXT("The faction with the old, weak report waits"), World.GetAmount(TEXT("A"), StrengthId), 70.f);
		TestEqual(TEXT("The faction with the fresh, strong report trains"), World.GetAmount(TEXT("B"), StrengthId), 90.f);
		TestEqual(TEXT("With no report the floor applies, whatever the others really have"), World.GetAmount(RivalId, ThreatId), 40.f);
		TestTrue(TEXT("A day-old report has begun to age"),
			FMath::IsNearlyEqual(World.GetAmount(TEXT("B"), ThreatId), 107.27f, 0.01f));
	}
	{
		FPairedObservers World(FreshStrongReport(), StaleWeakReport());
		if (!TestTrue(TEXT("Swapped scenario loads"), World.Load()))
		{
			return false;
		}
		World.Subsystem->RunDailySimulationTick();
		TestEqual(TEXT("Swapping only the reports makes A train"), World.GetAmount(TEXT("A"), StrengthId), 90.f);
		TestEqual(TEXT("Swapping only the reports makes B wait"), World.GetAmount(TEXT("B"), StrengthId), 70.f);
	}
	{
		// Same reports, very different truth: nobody has seen it, so nobody reacts.
		FPairedObservers World(StaleWeakReport(), FreshStrongReport(), 900.f);
		if (!TestTrue(TEXT("Scenario with a hidden giant loads"), World.Load()))
		{
			return false;
		}
		World.Subsystem->RunDailySimulationTick();
		TestEqual(TEXT("A still waits"), World.GetAmount(TEXT("A"), StrengthId), 70.f);
		TestEqual(TEXT("A's estimate is unchanged"),
			World.GetAmount(TEXT("A"), ThreatId), World.Threat.Evaluate(StaleWeakReport(), 1).Output);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeForecastAgingTest,
	"LivingWorldSim.Knowledge.PlansExpectReportsToAge", KnowledgeTestFlags)

bool FLivingWorldKnowledgeForecastAgingTest::RunTest(const FString& Parameters)
{
	FThreatRule Threat;
	const TArray<TObjectPtr<UEvaluationRuleDefinition>> Rules = { Threat.Rule.Get() };
	const TArray<FBeliefForecastDay> Forecast = FKnowledgeModel::BuildForecast(
		Rules, TEXT("Observer"), MakeBook(FreshStrongReport()), FKnowledgeSettings(), 0, 4);
	TestEqual(TEXT("Today plus four days"), Forecast.Num(), 5);
	TestEqual(TEXT("Today is the reported amount"), Forecast[0].AmountByResource.FindRef(ThreatId), 120.f);
	TestTrue(TEXT("Tomorrow is a little closer to the prior"),
		FMath::IsNearlyEqual(Forecast[1].AmountByResource.FindRef(ThreatId), 107.27f, 0.01f));
	TestTrue(TEXT("After one half-life it is halfway there"),
		FMath::IsNearlyEqual(Forecast[4].AmountByResource.FindRef(ThreatId), 80.f, 0.0001f));

	// If plans froze beliefs at today's value, aging alone would look like a
	// surprise (58% drift on day 2 here) and force a new plan every day.
	FPairedObservers World(StaleWeakReport(), FreshStrongReport());
	if (!TestTrue(TEXT("Scenario loads"), World.Load()))
	{
		return false;
	}
	World.Subsystem->RunDailySimulationTick();
	for (int32 Day = 2; Day <= 3; ++Day)
	{
		World.Subsystem->RunDailySimulationTick();
		for (const TCHAR* FactionId : { TEXT("A"), TEXT("B") })
		{
			const FHorizonPlanCommitment* Plan = World.Subsystem->FindPlanCommitment(FactionId);
			if (TestNotNull(TEXT("The faction holds a plan"), Plan))
			{
				TestTrue(*FString::Printf(TEXT("%s keeps its plan on day %d"), FactionId, Day), Plan->bLastCallFollowedCommitment);
				TestTrue(*FString::Printf(TEXT("%s forecast day %d exactly (drift %f)"), FactionId, Day, Plan->LastNeedChange),
					FMath::IsNearlyZero(Plan->LastNeedChange, 0.0001f));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeEvaluationTest,
	"LivingWorldSim.Knowledge.EvaluationFollowsTheEvidence", KnowledgeTestFlags)

bool FLivingWorldKnowledgeEvaluationTest::RunTest(const FString& Parameters)
{
	FThreatRule Threat;

	TestEqual(TEXT("A fresh 120 is believed"), Threat.Evaluate(FreshStrongReport()).Output, 120.f);
	TestTrue(TEXT("An 80 at half confidence is estimated at 60"),
		FMath::IsNearlyEqual(Threat.Evaluate(StaleWeakReport()).Output, 60.f, 0.0001f));

	const FEvaluationEvidence Nothing = Threat.Evaluate({});
	TestEqual(TEXT("No report gives the prior"), Nothing.Output, 40.f);
	TestTrue(TEXT("No report is recorded as a fallback"), Nothing.bUsedFallback && Nothing.ReadingCount == 0);
	const FEvaluationEvidence Zero = Threat.Evaluate({ ExistsSeed(RivalId), MetricSeed(RivalId, 0.f) });
	TestEqual(TEXT("A verified zero is held up by the floor"), Zero.Output, 40.f);
	TestTrue(TEXT("A verified zero is evidence, not a fallback"),
		!Zero.bUsedFallback && Zero.ReadingCount == 1 && Zero.Raw == 0.f && Zero.bFloorRaisedResult);
	TestEqual(TEXT("A verified 15 is held up by the floor"),
		Threat.Evaluate({ ExistsSeed(RivalId), MetricSeed(RivalId, 15.f) }).Output, 40.f);
	TestTrue(TEXT("A report about the observer itself is ignored"),
		Threat.Evaluate({ MetricSeed(TEXT("Observer"), 500.f) }).bUsedFallback);

	// Aggregation of 2 and 6 with floor 3 and scalar 2.
	UEvaluationRuleDefinition& Rule = *Threat.Rule;
	Rule.UnknownMetricPrior = 0.f;
	Rule.bUsePriorWhenEmpty = false;
	Rule.MinimumOutputValue = 3.f;
	Rule.EvaluationScalar = 2.f;
	const TArray<FKnowledgeSeed> TwoAndSix = { MetricSeed(TEXT("Two"), 2.f), MetricSeed(TEXT("Six"), 6.f) };
	const TPair<EEvaluationAggregationMode, float> Expected[] = {
		{ EEvaluationAggregationMode::Max, 12.f }, { EEvaluationAggregationMode::Min, 6.f },
		{ EEvaluationAggregationMode::Sum, 16.f }, { EEvaluationAggregationMode::Average, 8.f } };
	for (const TPair<EEvaluationAggregationMode, float>& Case : Expected)
	{
		Rule.AggregationMode = Case.Key;
		TestEqual(*FString::Printf(TEXT("Aggregation mode %d"), static_cast<int32>(Case.Key)),
			Threat.Evaluate(TwoAndSix).Output, Case.Value);
	}
	TestEqual(TEXT("Empty uses the floor"), Threat.Evaluate({}).Output, 6.f);
	Rule.UnknownMetricPrior = 5.f;
	Rule.bUsePriorWhenEmpty = true;
	TestEqual(TEXT("Empty uses the prior when asked to"), Threat.Evaluate({}).Output, 10.f);

	// Missing evidence is not a zero.
	Rule.AggregationMode = EEvaluationAggregationMode::Average;
	Rule.UnknownMetricPrior = 0.f;
	Rule.MinimumOutputValue = 0.f;
	Rule.EvaluationScalar = 1.f;
	const TArray<FKnowledgeSeed> Mixed = {
		MetricSeed(TEXT("Rumored"), 20.f),
		ExistsSeed(TEXT("Harmless")), MetricSeed(TEXT("Harmless"), 0.f),
		ExistsSeed(TEXT("Unmeasured")) };
	const FEvaluationEvidence Permissive = Threat.Evaluate(Mixed);
	TestEqual(TEXT("Permissive average counts the rumor and the zero"), Permissive.Output, 10.f);
	TestTrue(TEXT("Permissive counts"), Permissive.EligibleCount == 3 && Permissive.ReadingCount == 2);
	Rule.bOnlyKnownEntities = true;
	const FEvaluationEvidence Strict = Threat.Evaluate(Mixed);
	TestEqual(TEXT("Strict average ignores the rumor"), Strict.Output, 0.f);
	TestTrue(TEXT("Strict counts"), Strict.EligibleCount == 2 && Strict.ReadingCount == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeTagFilterTest,
	"LivingWorldSim.Knowledge.TagFiltersNeedAnObservedClassification", KnowledgeTestFlags)

bool FLivingWorldKnowledgeTagFilterTest::RunTest(const FString& Parameters)
{
	// Any two registered tags do; these are the project's own.
	const FGameplayTag Military = FGameplayTag::RequestGameplayTag(TEXT("Unit.Military"), false);
	const FGameplayTag Civilian = FGameplayTag::RequestGameplayTag(TEXT("Unit.Civilian"), false);
	if (!TestTrue(TEXT("Test tags are registered"), Military.IsValid() && Civilian.IsValid()))
	{
		return false;
	}

	auto TagsSeed = [](FName FactionId, const FGameplayTagContainer& Tags)
	{
		FKnowledgeSeed Seed;
		Seed.Key = FactionKey(FactionId, FKnowledgeModel::FactionTagsFactId);
		Seed.Value.Kind = EFactValue::Tags;
		Seed.Value.Tags = Tags;
		return Seed;
	};

	FThreatRule Threat;
	const TArray<FKnowledgeSeed> Seeds = {
		MetricSeed(TEXT("Soldiers"), 100.f), TagsSeed(TEXT("Soldiers"), FGameplayTagContainer(Military)),
		MetricSeed(TEXT("Farmers"), 200.f), TagsSeed(TEXT("Farmers"), FGameplayTagContainer(Civilian)),
		MetricSeed(TEXT("Untagged"), 300.f), TagsSeed(TEXT("Untagged"), FGameplayTagContainer()),
		MetricSeed(TEXT("Unclassified"), 400.f) };

	TestEqual(TEXT("Without filters everybody counts"), Threat.Evaluate(Seeds).Output, 400.f);
	Threat.Rule->RequiredEntityTags.AddTag(Military);
	TestEqual(TEXT("Required tags must have been observed"), Threat.Evaluate(Seeds).Output, 100.f);
	Threat.Rule->RequiredEntityTags.Reset();
	Threat.Rule->ExcludedEntityTags.AddTag(Civilian);
	TestEqual(TEXT("A known empty set passes an exclusion, an unknown one does not"), Threat.Evaluate(Seeds).Output, 300.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeMergeTest,
	"LivingWorldSim.Knowledge.ConflictingReportsKeepTheMostTrusted", KnowledgeTestFlags)

bool FLivingWorldKnowledgeMergeTest::RunTest(const FString& Parameters)
{
	const FKnowledgeSettings Settings;
	const FFactKey Key = FactionKey(RivalId, FKnowledgeModel::MakeMetricFactId(StrengthId));

	FKnowledgeReport Old = ToReport(MetricSeed(RivalId, 80.f, 4), TEXT("OldSource"));
	FKnowledgeReport Rumor = ToReport(MetricSeed(RivalId, 150.f), TEXT("Rumor"));
	Rumor.SourceReliability = 0.4f;
	FKnowledgeReport Direct = ToReport(MetricSeed(RivalId, 100.f), TEXT("Direct"));

	auto Winner = [&Settings, &Key](TArray<FKnowledgeReport> Reports, bool bOneAtATime)
	{
		FKnowledgeBook Book;
		if (bOneAtATime)
		{
			for (const FKnowledgeReport& Report : Reports)
			{
				FKnowledgeModel::MergeReports(Book, Settings, { Report });
			}
		}
		else
		{
			FKnowledgeModel::MergeReports(Book, Settings, Reports);
		}
		return Book.Claims.FindChecked(Key);
	};

	for (const bool bOneAtATime : { false, true })
	{
		TestEqual(TEXT("Half-trusted 80 beats a newer 40% rumor"), Winner({ Old, Rumor }, bOneAtATime).Value.Number, 80.f);
		TestEqual(TEXT("...in either order"), Winner({ Rumor, Old }, bOneAtATime).Value.Number, 80.f);
		TestEqual(TEXT("A direct reading replaces both"), Winner({ Old, Rumor, Direct }, bOneAtATime).Value.Number, 100.f);
		TestEqual(TEXT("...in any order"), Winner({ Direct, Rumor, Old }, bOneAtATime).Value.Number, 100.f);

		// A perfect tie on everything but the source is broken by its name.
		FKnowledgeReport Twin = Direct;
		Twin.OriginId = TEXT("Another");
		Twin.Value.Number = 101.f;
		TestEqual(TEXT("Ties do not depend on order"),
			Winner({ Direct, Twin }, bOneAtATime).OriginId, Winner({ Twin, Direct }, bOneAtATime).OriginId);
	}

	TestTrue(TEXT("Confidence halves every four days"),
		FMath::IsNearlyEqual(FKnowledgeModel::CalculateConfidence(Direct, 4.f, 8), 0.25f, 0.0001f));
	TestEqual(TEXT("Asking twice does not age it twice"),
		FKnowledgeModel::CalculateConfidence(Direct, 4.f, 8), FKnowledgeModel::CalculateConfidence(Direct, 4.f, 8));

	// A fact that never ages: only the faction's own newer look may override a
	// more trusted old report. A newer rumor may not.
	FKnowledgeSettings Designer;
	FFactDefinition Permit;
	Permit.FactId = TEXT("Permit.Open");
	Permit.SubjectKind = TEXT("Site");
	Permit.ValueKind = EFactValue::Bool;
	Designer.Facts.Add(Permit);

	FKnowledgeReport Outdated;
	Outdated.Key.Subject.Kind = TEXT("Site");
	Outdated.Key.Subject.Id = TEXT("Gate");
	Outdated.Key.FactId = Permit.FactId;
	Outdated.Value.Kind = EFactValue::Bool;
	Outdated.Value.bValue = true;
	Outdated.ObservedDay = -10;
	FKnowledgeReport Newer = Outdated;
	Newer.Value.bValue = false;
	Newer.ObservedDay = 5;
	Newer.SourceReliability = 0.9f;

	FKnowledgeBook Book;
	FKnowledgeModel::MergeReports(Book, Designer, { Outdated, Newer });
	TestTrue(TEXT("A newer but less trusted report does not replace a stable fact"),
		Book.Claims.FindChecked(Outdated.Key).Value.bValue);
	Newer.Method = EObservationMethod::Survey;
	FKnowledgeModel::MergeReports(Book, Designer, { Newer });
	TestFalse(TEXT("The faction's own newer survey does"),
		Book.Claims.FindChecked(Outdated.Key).Value.bValue);
	FKnowledgeModel::MergeReports(Book, Designer, { Outdated });
	TestFalse(TEXT("The outdated report cannot come back"),
		Book.Claims.FindChecked(Outdated.Key).Value.bValue);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeTieTest,
	"LivingWorldSim.Knowledge.FirstHandObservationsWinTies", KnowledgeTestFlags)

bool FLivingWorldKnowledgeTieTest::RunTest(const FString& Parameters)
{
	const FFactKey Key = FactionKey(RivalId, FKnowledgeModel::MakeMetricFactId(StrengthId));

	// Every combination of source, method, day, trust and retelling. The value is
	// the position in the list, so that the winner can be recognised.
	TArray<FKnowledgeReport> All;
	for (const TCHAR* OriginId : { TEXT("Another"), TEXT("Observer") })
	{
		for (const EObservationMethod Method : { EObservationMethod::Seed, EObservationMethod::Local,
			EObservationMethod::Survey, EObservationMethod::Investigation })
		{
			for (const int32 Day : { 0, 1 })
			{
				for (const float Reliability : { 0.5f, 1.f })
				{
					for (const int32 Hops : { 0, 1 })
					{
						FKnowledgeReport& Report = All.AddDefaulted_GetRef();
						Report.Key = Key;
						Report.Value.Number = static_cast<float>(All.Num() - 1);
						Report.OriginId = OriginId;
						Report.Method = Method;
						Report.ObservedDay = Day;
						Report.SourceReliability = Reliability;
						Report.Hops = Hops;
						Report.ViaId = Hops > 0 ? FName(TEXT("Messenger")) : NAME_None;
					}
				}
			}
		}
	}

	for (const float HalfLifeDays : { 0.f, 4.f })
	{
		FKnowledgeSettings Settings;
		FFactDefinition Row;
		Row.FactId = Key.FactId;
		Row.SubjectKind = Key.Subject.Kind;
		Row.HalfLifeDays = HalfLifeDays;
		Settings.Facts.Add(Row);
		auto Winner = [&Settings, &Key](const TArray<FKnowledgeReport>& Reports)
		{
			FKnowledgeBook Book;
			FKnowledgeModel::MergeReports(Book, Settings, Reports);
			return Book.Claims.FindChecked(Key).Value.Number;
		};

		int32 Disagreements = 0;
		int32 WrongTies = 0;
		int32 Ties = 0;
		for (const FKnowledgeReport& Left : All)
		{
			for (const FKnowledgeReport& Right : All)
			{
				if (&Left == &Right)
				{
					continue;
				}
				const bool bLeftWins = Winner({ Left, Right }) == Left.Value.Number;
				Disagreements += bLeftWins != (Winner({ Right, Left }) == Left.Value.Number) ? 1 : 0;
				Disagreements += bLeftWins != FKnowledgeModel::WouldReplace(
					FReportStanding(Left, HalfLifeDays), FReportStanding(Right, HalfLifeDays), HalfLifeDays) ? 1 : 0;

				// The same but for who saw it and how.
				if (
					Left.ObservedDay == Right.ObservedDay && Left.SourceReliability == Right.SourceReliability &&
					Left.Hops == 0 && Right.Hops == 0 &&
					Left.Method != EObservationMethod::Seed && Right.Method == EObservationMethod::Seed
				)
				{
					++Ties;
					WrongTies += bLeftWins ? 0 : 1;
				}
			}
		}
		TestEqual(*FString::Printf(TEXT("Merging in either order and WouldReplace agree, half-life %.0f"), HalfLifeDays), Disagreements, 0);
		TestTrue(TEXT("There are ties to decide"), Ties > 0);
		TestEqual(*FString::Printf(TEXT("First-hand observations win every tie, half-life %.0f"), HalfLifeDays), WrongTies, 0);

		TArray<FKnowledgeReport> Reversed = All;
		Algo::Reverse(Reversed);
		TestEqual(TEXT("The winner of all does not depend on order"), Winner(Reversed), Winner(All));
	}

	// Once passed on, what the sender saw itself is a report like any other: only
	// the names decide between two retellings that are otherwise equal.
	FKnowledgeReport Seen = ToReport(MetricSeed(RivalId, 1.f), TEXT("Sender"));
	Seen.Method = EObservationMethod::Local;
	FKnowledgeReport Held = ToReport(MetricSeed(RivalId, 2.f), TEXT("Earlier"));
	Held.Hops = 1;
	Held.ViaId = TEXT("Sender");
	const FReportStanding Offer = FReportStanding::Relayed(Seen, 4.f, 1.f, TEXT("Sender"), 0);
	TestFalse(TEXT("A retold observation has no advantage"),
		FKnowledgeModel::WouldReplace(Offer, FReportStanding(Held, 4.f), 4.f));
	Seen.Hops = 1;
	Seen.ViaId = TEXT("Sender");
	FKnowledgeBook Book;
	FKnowledgeModel::MergeReports(Book, FKnowledgeSettings(), { Seen, Held });
	TestEqual(TEXT("...and merging agrees"), Book.Claims.FindChecked(Key).Value.Number, 2.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeValidationTest,
	"LivingWorldSim.Knowledge.InvalidSetupIsRejectedAsAWhole", KnowledgeTestFlags)

bool FLivingWorldKnowledgeValidationTest::RunTest(const FString& Parameters)
{
	const FGameplayTag AnyTag = FGameplayTag::RequestGameplayTag(TEXT("Unit.Military"), false);
	struct FCase
	{
		const TCHAR* Label;
		TFunction<void(FPairedObservers&)> Break;
	};
	const FCase Cases[] = {
		{ TEXT("unknown faction"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].Key.Subject.Id = TEXT("Nobody"); } },
		{ TEXT("unknown fact"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].Key.FactId = TEXT("Rumor"); } },
		{ TEXT("metric without a resource"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].Key.FactId = TEXT("Metric.Ghosts"); } },
		{ TEXT("wrong value kind"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].Value.Kind = EFactValue::Bool; } },
		{ TEXT("negative age"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].AgeDays = -1; } },
		{ TEXT("zero reliability"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[1].Reliability = 0.f; } },
		{ TEXT("claim of non-existence"), [](FPairedObservers& W) { W.Scenario->FactionStarts[0].StartingReports[0].Value.bValue = false; } },
		{ TEXT("reserved fact prefix"), [](FPairedObservers& W)
			{
				FFactDefinition Row;
				Row.FactId = TEXT("Faction.Mood");
				Row.SubjectKind = TEXT("Faction");
				W.Scenario->Knowledge.Facts.Add(Row);
			} },
		{ TEXT("relationship filter"), [AnyTag](FPairedObservers& W) { W.Threat.Rule->RequiredRelationshipTags.AddTag(AnyTag); } },
	};

	AddExpectedError(TEXT("LoadScenarioDefinition failed"), EAutomationExpectedErrorFlags::Contains, 0);

	for (const FCase& Case : Cases)
	{
		FPairedObservers World(StaleWeakReport(), FreshStrongReport());
		TestTrue(*FString::Printf(TEXT("Loads before the mistake: %s"), Case.Label), World.Load());
		World.Subsystem->RunDailySimulationTick();
		const FString Before = FLivingWorldPlannerTestFixture::FingerprintSimulationState(World.Subsystem->GetSimulationState());

		Case.Break(World);
		TestFalse(*FString::Printf(TEXT("Rejected: %s"), Case.Label), World.Load());
		TestEqual(*FString::Printf(TEXT("The running world is untouched: %s"), Case.Label),
			FLivingWorldPlannerTestFixture::FingerprintSimulationState(World.Subsystem->GetSimulationState()), Before);
		TestEqual(*FString::Printf(TEXT("The clock is untouched: %s"), Case.Label),
			World.Subsystem->GetSimulationState().SimulatedDayCount, 1);

		// With knowledge off the same data is ignored, as it always was.
		World.Scenario->bEnableKnowledge = false;
		TestTrue(*FString::Printf(TEXT("Ignored when knowledge is off: %s"), Case.Label), World.Load());
		TestFalse(TEXT("Knowledge is off"), World.Subsystem->GetSimulationState().Knowledge.bEnabled);
		TestEqual(TEXT("A new world starts at day 0"), World.Subsystem->GetSimulationState().SimulatedDayCount, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldKnowledgeFiveRegionTest,
	"LivingWorldSim.Knowledge.FiveRegionThirtyDaysOffAndOn", KnowledgeTestFlags)

bool FLivingWorldKnowledgeFiveRegionTest::RunTest(const FString& Parameters)
{
	using namespace LivingWorldPhase3BContent;

	FLegacyArrays Original;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Original.Load()))
	{
		return false;
	}

	// The real scenario with everybody misinformed about everybody else.
	TStrongObjectPtr<UScenarioDefinition> Informed(
		DuplicateObject<UScenarioDefinition>(Original.Scenario, GetTransientPackage()));
	Informed->SetFlags(RF_Transient);
	const FName MetricResourceId = Original.EvaluationRules[0]->MetricDefinition->ResourceId;
	for (FScenarioFactionStart& Observer : Informed->FactionStarts)
	{
		int32 Age = 0;
		for (const FScenarioFactionStart& Subject : Original.Scenario->FactionStarts)
		{
			if (Subject.FactionId != Observer.FactionId)
			{
				Observer.StartingReports.Add(ExistsSeed(Subject.FactionId));
				Observer.StartingReports.Add(MetricSeed(Subject.FactionId, 25.f + 30.f * Age, Age, MetricResourceId));
				++Age;
			}
		}
	}

	auto Start = [](const FLegacyArrays& Arrays, const UScenarioDefinition* Scenario)
	{
		TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Arrays.Register(*Subsystem);
		Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
		Subsystem->LoadScenarioDefinition(Scenario);
		return Subsystem;
	};
	auto SameForThirtyDays = [this](const TCHAR* Label, ULivingWorldSimSubsystem& Left, ULivingWorldSimSubsystem& Right)
	{
		for (int32 Day = 0; Day <= 30; ++Day)
		{
			if (Day > 0)
			{
				Left.RunDailySimulationTick();
				Right.RunDailySimulationTick();
			}
			if (!TestEqual(*FString::Printf(TEXT("%s, day %d"), Label, Day),
				OrderInsensitiveFingerprint(Right.GetSimulationState()),
				OrderInsensitiveFingerprint(Left.GetSimulationState())))
			{
				return;
			}
		}
	};

	// Off: authored reports have no effect at all.
	{
		const TStrongObjectPtr<ULivingWorldSimSubsystem> Plain = Start(Original, Original.Scenario);
		const TStrongObjectPtr<ULivingWorldSimSubsystem> Ignored = Start(Original, Informed.Get());
		SameForThirtyDays(TEXT("Reports are ignored when knowledge is off"), *Plain, *Ignored);
		TestTrue(TEXT("Books stay empty when knowledge is off"),
			Ignored->GetSimulationState().Factions[0].Knowledge.Claims.IsEmpty());
	}

	// On: the outcome does not depend on the order of definitions or reports.
	Informed->bEnableKnowledge = true;
	FLegacyArrays Reordered = Original;
	Algo::Reverse(Reordered.Resources);
	Algo::Reverse(Reordered.Needs);
	Algo::Reverse(Reordered.Goals);
	Algo::Reverse(Reordered.Actions);
	TStrongObjectPtr<UScenarioDefinition> Shuffled(
		DuplicateObject<UScenarioDefinition>(Informed.Get(), GetTransientPackage()));
	Shuffled->SetFlags(RF_Transient);
	for (FScenarioFactionStart& Observer : Shuffled->FactionStarts)
	{
		Algo::Reverse(Observer.StartingReports);
	}
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Forward = Start(Original, Informed.Get());
	const TStrongObjectPtr<ULivingWorldSimSubsystem> Backward = Start(Reordered, Shuffled.Get());
	TestTrue(TEXT("Knowledge is on"), Forward->GetSimulationState().Knowledge.bEnabled);
	SameForThirtyDays(TEXT("Order does not matter when knowledge is on"), *Forward, *Backward);
	return true;
}

} // namespace LivingWorldKnowledgeTests

#endif
