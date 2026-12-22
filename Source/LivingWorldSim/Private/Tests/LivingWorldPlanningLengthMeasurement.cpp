#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/LivingWorldKnowledgeExampleWorld.h"
#include "Tests/LivingWorldKnowledgeExploringWorld.h"
#include "Tests/LivingWorldPhase3BContent.h"

// A measurement, not a check: what planning further ahead does to FiveRegionTest.
// It does nothing unless asked, so that it costs the full suite no time:
//
//   -LivingWorldMeasure=<name>   writes Saved/LivingWorldSim/Measure_<name>.csv
//   -MeasureLengths=3+7          days of planning
//   -MeasurePlans=1024           candidate plans the search may score
//   -MeasureSetups=0+1+2+3       knowledge off, on, with surveys, with investigations too
//   -MeasureFrom=-10 -MeasureTo=10  starting food, in steps of 2
//   -MeasureDays=30
//   -MeasurePlanning             also time planning every faction from scratch each day
//   -MeasureTraceDay=13          3 days of planning until then, the given length after, with a log
//   -MeasureExample              the knowledge example instead
//   -MeasureEffort=4             there: discovery effort of an investigation

namespace LivingWorldPlanningLengthMeasurement
{
	using namespace LivingWorldKnowledgeTestWorld;
	using LivingWorldPhase3BContent::FLegacyArrays;

	TArray<int32> ReadList(const TCHAR* Name, const TCHAR* Default)
	{
		FString Text = Default;
		FParse::Value(FCommandLine::Get(), Name, Text, false);
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT("+"));
		TArray<int32> Values;
		for (const FString& Part : Parts)
		{
			Values.Add(FCString::Atoi(*Part));
		}
		return Values;
	}

	int32 ReadNumber(const TCHAR* Name, int32 Default)
	{
		FParse::Value(FCommandLine::Get(), Name, Default);
		return Default;
	}

	FString DescribeUnits(const ULivingWorldSimSubsystem& Subsystem, FName FactionId)
	{
		TMap<FName, float> Units;
		for (const FWorldUnitGroupState& Group : Subsystem.GetSimulationState().UnitGroups)
		{
			if (Group.OwningFactionId == FactionId)
			{
				Units.FindOrAdd(Group.UnitTypeId) += Group.Count;
			}
		}
		TArray<FString> Parts;
		for (const TPair<FName, float>& Unit : Units)
		{
			Parts.Add(FString::Printf(TEXT("%s %.0f"), *Unit.Key.ToString(), Unit.Value));
		}
		Parts.Sort();
		return FString::Join(Parts, TEXT(" "));
	}

	/** The knowledge example with one part missing at a time, reduced to the days its story hangs on. */
	bool MeasureExample(int32 Length, int32 Plans, TArray<FString>& Lines)
	{
		using namespace LivingWorldKnowledgeExample;
		const TCHAR* Names[] = { TEXT("everything"), TEXT("no sharing"), TEXT("no surveys"), TEXT("no investigations"), TEXT("no knowledge") };
		const EWithout Parts[] = { EWithout::Nothing, EWithout::Sharing, EWithout::Surveys, EWithout::Investigations, EWithout::Knowledge };
		TArray<FString> Story;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
		{
			FExample Example;
			if (!Example.LoadAssets(Parts[Index]))
			{
				return false;
			}
			// Only in memory, and put back below: what if one visit were always enough?
			UActionDefinition** Look = Example.Actions.FindByPredicate(
				[](const UActionDefinition* Action) { return Action->ActionId == TEXT("Investigate"); });
			const int32 UsualEffort = Look ? (*Look)->KnowledgeEffect.DiscoveryEffort : 0;
			ON_SCOPE_EXIT
			{
				if (Look)
				{
					(*Look)->KnowledgeEffect.DiscoveryEffort = UsualEffort;
				}
			};
			if (Look)
			{
				(*Look)->KnowledgeEffect.DiscoveryEffort = ReadNumber(TEXT("MeasureEffort="), UsualEffort);
			}
			if (!Example.Start())
			{
				return false;
			}
			Example.Subsystem->SetHorizonPlannerSettings(Length, Plans, 4, 3);
			TMap<FString, int32> First;
			for (int32 Day = 1; Day <= 30; ++Day)
			{
				// Everything the simulation can say about knowledge, up to the traced day.
				const bool bLog = Index == 0 && Day <= ReadNumber(TEXT("MeasureTraceDay="), 0);
				Example.Subsystem->SetSimulationLoggingSettings(false, bLog, false, bLog, false, false);
				Example.Subsystem->RunDailySimulationTick();
				if (Index == 0)
				{
					for (const FName FactionId : { FName(Guild), FName(League) })
					{
						FString Needs;
						for (const FFactionNeedState& Need : Live(*Example.Subsystem, FactionId).Needs)
						{
							Needs += FString::Printf(TEXT(" %s=%.1f"), *Need.NeedId.ToString(), Need.Value);
						}
						const FHorizonPlanCommitment& Plan = *Example.Subsystem->FindPlanCommitment(FactionId);
						Story.Add(FString::Printf(TEXT("%d | %s | new %d %s | score %.1f |%s"), Length, *DescribeDay(*Example.Subsystem, FactionId),
							Plan.bLastCallFollowedCommitment ? 0 : 1, *Plan.LastReplanReason, Plan.PlanScore, *Needs));
					}
				}
				for (const FName FactionId : { FName(Guild), FName(League) })
				{
					const FString Name = FactionId.ToString();
					const TArray<FName> Actions = Started(*Example.Subsystem, FactionId);
					FKnowledgeReport Report;
					float Confidence = 0.f;
					auto Holds = [&](FName FactId)
					{
						return Example.Subsystem->TryGetBelief(FactionId, FactionKey(Clan, FactId), Report, Confidence) == EKnowledgeAnswer::Found;
					};
					auto Mark = [&](const TCHAR* What, bool bNow)
					{
						int32& When = First.FindOrAdd(Name + TEXT(" ") + What);
						When = When == 0 && bNow ? Day : When;
					};
					Mark(TEXT("surveys"), Actions.Contains(TEXT("Survey")));
					Mark(TEXT("hears of clan"), Holds(FKnowledgeModel::FactionExistsFactId));
					Mark(TEXT("knows strength"), Holds(StrengthFact));
					Mark(TEXT("trains"), Actions.Contains(TEXT("TrainGuard")));
				}
			}
			FString Text = FString::Printf(TEXT("%d,%s"), Length, Names[Index]);
			for (const TPair<FString, int32>& Entry : First)
			{
				Text += FString::Printf(TEXT(",%s %d"), *Entry.Key, Entry.Value);
			}
			Lines.Add(Text);
		}
		Lines.Append(Story);
		return true;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldPlanningLengthMeasurement,
	"LivingWorldSim.Measurement.PlanningLength", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLivingWorldPlanningLengthMeasurement::RunTest(const FString& Parameters)
{
	FString Name;
	if (!FParse::Value(FCommandLine::Get(), TEXT("LivingWorldMeasure="), Name))
	{
		AddInfo(TEXT("Skipped: runs only with -LivingWorldMeasure=<name>."));
		return true;
	}
	const TArray<int32> Lengths = ReadList(TEXT("MeasureLengths="), TEXT("3"));
	const TArray<int32> PlanLimits = ReadList(TEXT("MeasurePlans="), TEXT("1024"));
	const TArray<int32> Setups = ReadList(TEXT("MeasureSetups="), TEXT("0"));
	const int32 From = ReadNumber(TEXT("MeasureFrom="), 0);
	const int32 To = ReadNumber(TEXT("MeasureTo="), 0);
	const int32 Days = ReadNumber(TEXT("MeasureDays="), 30);
	const int32 TraceDay = ReadNumber(TEXT("MeasureTraceDay="), 0);
	const bool bTimePlanning = FParse::Param(FCommandLine::Get(), TEXT("MeasurePlanning"));
	const bool bQuiet = bTimePlanning;
	const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("LivingWorldSim/Measure_%s.csv"), *Name);
	TArray<FString> Lines;

	if (FParse::Param(FCommandLine::Get(), TEXT("MeasureExample")))
	{
		for (const int32 Length : Lengths)
		{
			TestTrue(TEXT("The example runs"), MeasureExample(Length, PlanLimits[0], Lines));
		}
		return TestTrue(TEXT("The measurement is written"), FFileHelper::SaveStringArrayToFile(Lines, *Path));
	}

	FLegacyArrays Plain;
	if (!TestTrue(TEXT("FiveRegionTest content loads"), Plain.Load()))
	{
		return false;
	}
	// The same additions as Planning.Forecast.FiveRegionReview.
	const FExplorationContent Mapping;
	const FInvestigationContent Knowing(FKnowledgeModel::MakeMetricFactId(Plain.EvaluationRules[0]->MetricDefinition->ResourceId));
	for (UActionDefinition* Action : { Mapping.Survey.Get(), Knowing.Investigate.Get() })
	{
		Action->UnitStatRequirements = Plain.Actions[0]->UnitStatRequirements;
		Action->RequiredUnitTags = Plain.Actions[0]->RequiredUnitTags;
		Action->ResourceReservations = Plain.Actions[0]->ResourceReservations;
	}
	FLegacyArrays Exploring = Plain;
	Exploring.Resources.Append({ Mapping.Known.Get(), Mapping.Reachable.Get() });
	Exploring.Needs.Add(Mapping.Need.Get());
	Exploring.Goals.Add(Mapping.Goal.Get());
	Exploring.Actions.Add(Mapping.Survey.Get());
	FLegacyArrays Investigating = Exploring;
	Investigating.Resources.Append({ Knowing.Read.Get(), Knowing.Readable.Get(), Knowing.Fresh.Get(), Knowing.Refreshable.Get() });
	Investigating.Needs.Append({ Knowing.Discover.Get(), Knowing.Refresh.Get() });
	Investigating.Goals.Add(Knowing.Goal.Get());
	Investigating.Actions.Add(Knowing.Investigate.Get());
	const FLegacyArrays* Contents[] = { &Plain, &Plain, &Exploring, &Investigating };

	const FName FoodId = Plain.Resources[0]->ResourceId;
	const FName StrengthId = Plain.Resources[1]->ResourceId;
	const FName FoodNeedId = Plain.Needs[0]->NeedId;
	const FName SecurityNeedId = Plain.Needs[1]->NeedId;
	Lines.Add(TEXT("setup,length,plans,start,day,faction,food_need,security_need,other_need,exposure,food,strength,idle,new_plan,day_ms,planning_ms,units,reason,actions"));

	for (const int32 Setup : Setups)
	for (const int32 Limit : PlanLimits)
	for (const int32 Length : Lengths)
	for (int32 Start = From; Start <= To; ++Start)
	{
		const TStrongObjectPtr<UScenarioDefinition> Scenario(DuplicateObject<UScenarioDefinition>(Plain.Scenario, GetTransientPackage()));
		Scenario->bEnableKnowledge = Setup > 0;
		Scenario->Knowledge.ContactCost = 6.f;
		for (FScenarioFactionStart& FactionStart : Scenario->FactionStarts)
		{
			for (FScenarioFactionResourceStart& Resource : FactionStart.StartingResources)
			{
				if (Resource.ResourceDefinition && Resource.ResourceDefinition->ResourceId == FoodId)
				{
					Resource.StartingAmount = FMath::Max(0.f, Resource.StartingAmount + Start * 2.f);
				}
			}
		}
		const TStrongObjectPtr<ULivingWorldSimSubsystem> Subsystem(NewDefinition<ULivingWorldSimSubsystem>());
		Contents[Setup]->Register(*Subsystem);
		// The summary says how many candidate plans a search scored.
		Subsystem->SetSimulationLoggingSettings(false, !bQuiet && TraceDay == 0, false, false, false, false);
		Subsystem->SetHorizonPlannerSettings(TraceDay > 1 ? 3 : Length, Limit, 5, 20);
		if (!TestTrue(TEXT("The scenario loads"), Subsystem->LoadScenarioDefinition(Scenario.Get())))
		{
			return false;
		}
		UE_LOG(LogTemp, Warning, TEXT("MEASURE setup %d length %d plans %d start %d"), Setup, Length, Limit, Start);

		for (int32 Day = 1; Day <= Days; ++Day)
		{
			if (TraceDay > 0 && Day == TraceDay)
			{
				// Changing the settings makes everybody forget past conversions. The save brings them back.
				FLivingWorldSimulationSave Save;
				FString Problem;
				TestTrue(TEXT("The day before is saved"), Subsystem->SaveSimulation(Save));
				Subsystem->SetHorizonPlannerSettings(Length, Limit, 5, 20);
				TestTrue(*FString::Printf(TEXT("It is restored: %s"), *Problem), Subsystem->RestoreSimulation(Save, Problem));
				Subsystem->SetSimulationLoggingSettings(false, true, true, false, false, false);
			}
			double Began = FPlatformTime::Seconds();
			Subsystem->RunDailySimulationTick();
			const double DayMs = (FPlatformTime::Seconds() - Began) * 1000.0;
			if (TraceDay > 0 && Day == TraceDay)
			{
				Subsystem->SetSimulationLoggingSettings(false, false, false, false, false, false);
			}
			const TArray<FFactionInstanceState> Factions = Subsystem->GetSimulationState().Factions;
			for (const FFactionInstanceState& Faction : Factions)
			{
				double PlanningMs = 0.0;
				if (bTimePlanning)
				{
					Began = FPlatformTime::Seconds();
					Subsystem->GenerateHorizonActionPlan(Faction);
					PlanningMs = (FPlatformTime::Seconds() - Began) * 1000.0;
				}
				const FHorizonPlanCommitment& Plan = *Subsystem->FindPlanCommitment(Faction.FactionId);
				const TArray<FName>& Today = Plan.Days[Plan.NextDayIndex - 1].ActionIds;
				float FoodNeed = 0.f, SecurityNeed = 0.f, OtherNeed = 0.f, Exposure = 0.f, Food = 0.f, Strength = 0.f;
				for (const FFactionNeedState& Need : Faction.Needs)
				{
					(Need.NeedId == FoodNeedId ? FoodNeed : Need.NeedId == SecurityNeedId ? SecurityNeed : OtherNeed) += FMath::Max(0.f, Need.Value);
					Exposure += Need.DeficitExposure;
				}
				for (const FResourceState& Resource : Faction.Resources)
				{
					Food = Resource.ResourceId == FoodId ? Resource.CurrentAmount : Food;
					Strength = Resource.ResourceId == StrengthId ? Resource.CurrentAmount : Strength;
				}
				Lines.Add(FString::Printf(TEXT("%d,%d,%d,%d,%d,%s,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%d,%d,%.3f,%.3f,%s,%s,%s"),
					Setup, Length, Limit, Start, Day, *Faction.FactionId.ToString(), FoodNeed, SecurityNeed, OtherNeed, Exposure, Food, Strength,
					Today.IsEmpty() && Faction.ActiveActions.IsEmpty() ? 1 : 0, Plan.bLastCallFollowedCommitment ? 0 : 1, DayMs, PlanningMs,
					*DescribeUnits(*Subsystem, Faction.FactionId),
					Plan.bLastCallFollowedCommitment ? TEXT("") : *Plan.LastReplanReason.Replace(TEXT(","), TEXT(";")),
					*FString::JoinBy(Today, TEXT("+"), [](FName Id) { return Id.ToString(); })));
			}
		}
	}
	return TestTrue(TEXT("The measurement is written"), FFileHelper::SaveStringArrayToFile(Lines, *Path));
}

} // namespace LivingWorldPlanningLengthMeasurement

#endif
