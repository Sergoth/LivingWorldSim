#include "Simulation/KnowledgeExploration.h"

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/ScenarioModel.h"

namespace LivingWorldExploration
{
	/** Less than this is rounding, not something left to learn. */
	constexpr double SmallCredit = 1.e-6;

	static const UActionDefinition* FindAction(
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		const FName ActionId
	)
	{
		const TObjectPtr<UActionDefinition>* Found = Actions.FindByPredicate(
			[ActionId](const UActionDefinition* Action) { return Action && Action->ActionId == ActionId; });
		return Found ? Found->Get() : nullptr;
	}

	static FFactKey MakeSiteKey(const FName SiteId, const FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::SiteSubjectKind;
		Key.Subject.Id = SiteId;
		Key.FactId = FactId;
		return Key;
	}

	/** Shortest believed ways from all presences at once. */
	class FRouteSearch
	{
	public:
		struct FReached
		{
			double Cost = 0.0;
			int32 Hops = 0;
			FName Previous = NAME_None;
		};

		TMap<FName, FReached> Reached;

		FRouteSearch(const FKnowledgeBook& Book, const TSet<FName>& Presences, const float MaxRouteCost)
		{
			struct FOpen
			{
				double Cost = 0.0;
				int32 Hops = 0;
				FName SiteId;
			};
			TArray<FOpen> Open;
			auto Nearer = [](const FOpen& Left, const FOpen& Right)
			{
				return Left.Cost != Right.Cost ? Left.Cost < Right.Cost : Left.Hops < Right.Hops;
			};

			for (const FName& SiteId : Presences)
			{
				Reached.Add(SiteId);
				Open.HeapPush({ 0.0, 0, SiteId }, Nearer);
			}

			while (!Open.IsEmpty())
			{
				FOpen Current;
				Open.HeapPop(Current, Nearer);
				const FReached& Here = Reached[Current.SiteId];

				if (Current.Cost != Here.Cost || Current.Hops != Here.Hops)
				{
					continue;
				}

				// Unknown ways out are not followed, and nothing is assumed about them.
				const FKnowledgeReport* Exits =
					Book.Claims.Find(MakeSiteKey(Current.SiteId, FKnowledgeModel::SiteExitsFactId));

				if (!Exits)
				{
					continue;
				}

				for (const FKnownRoute& Exit : Exits->Value.Routes)
				{
					const double Cost = Current.Cost + Exit.Cost;

					if (!FKnowledgeExploration::IsWithinRouteLimit(Cost, MaxRouteCost))
					{
						continue;
					}

					const int32 Hops = Current.Hops + 1;
					FReached* Known = Reached.Find(Exit.ToSiteId);

					if (!Known)
					{
						Reached.Add(Exit.ToSiteId, { Cost, Hops, Current.SiteId });
						Open.HeapPush({ Cost, Hops, Exit.ToSiteId }, Nearer);
					}
					else if (Cost < Known->Cost || (Cost == Known->Cost && Hops < Known->Hops))
					{
						*Known = { Cost, Hops, Current.SiteId };
						Open.HeapPush({ Cost, Hops, Exit.ToSiteId }, Nearer);
					}
					else if (
						Cost == Known->Cost && Hops == Known->Hops && Known->Previous != Current.SiteId &&
						IsRouteBefore(Current.SiteId, Known->Previous)
					)
					{
						Known->Previous = Current.SiteId;
					}
				}
			}
		}

	private:
		TArray<FString> DescribeRoute(FName SiteId) const
		{
			TArray<FString> Names;

			while (!SiteId.IsNone())
			{
				Names.Insert(SiteId.ToString(), 0);
				SiteId = Reached[SiteId].Previous;
			}

			return Names;
		}

		/** Decides between equally long ways, so that the order of reports never does. */
		bool IsRouteBefore(const FName Left, const FName Right) const
		{
			const TArray<FString> LeftNames = DescribeRoute(Left);
			const TArray<FString> RightNames = DescribeRoute(Right);

			for (int32 Index = 0; Index < FMath::Min(LeftNames.Num(), RightNames.Num()); ++Index)
			{
				if (LeftNames[Index] != RightNames[Index])
				{
					return LeftNames[Index] < RightNames[Index];
				}
			}

			return LeftNames.Num() < RightNames.Num();
		}
	};

	static void ReadKnowledge(
		const FKnowledgeBook& Book,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		FFrontierSite& Site
	)
	{
		auto ReadFact = [&](const FName FactId, bool& bKnown, int32& Spent, int32& Required)
		{
			const FFactKey Key = MakeSiteKey(Site.SiteId, FactId);

			// Any report counts, however old: a stale owner calls for a second
			// look, not for exploring the place again.
			bKnown = Book.Claims.Contains(Key);

			FDiscoveryEffortKey EffortKey;
			EffortKey.Fact = Key;
			const FDiscoveryEffort* Entry = Effort ? Effort->Entries.Find(EffortKey) : nullptr;
			Spent = Entry ? Entry->Effort : 0;

			// The level the scenario sets for everybody. Work that has not succeeded
			// yet needs at least one more unit, whatever was expected.
			Required = FMath::Max(
				FKnowledgeModel::GetRequiredEffort(Settings, FKnowledgeModel::ResolveControl(Settings, FactId, {})),
				Spent + 1);
		};

		ReadFact(FKnowledgeModel::SiteExitsFactId, Site.bExitsKnown, Site.ExitsEffort, Site.ExitsRequired);
		ReadFact(FKnowledgeModel::SiteOwnerFactId, Site.bOwnerKnown, Site.OwnerEffort, Site.OwnerRequired);
	}

	static int32 GetAddedEffort(TConstArrayView<FProjectedSurvey> Progress, const int32 SiteIndex)
	{
		const FProjectedSurvey* Entry = Progress.FindByPredicate(
			[SiteIndex](const FProjectedSurvey& Candidate) { return Candidate.FrontierIndex == SiteIndex; });
		return Entry ? Entry->AddedEffort : 0;
	}

	static double GetTotalCredit(const FExplorationView& View, TConstArrayView<FProjectedSurvey> Progress)
	{
		double Total = View.KnownCredit;

		for (const FProjectedSurvey& Entry : Progress)
		{
			const FFrontierSite& Site = View.Sites[Entry.FrontierIndex];
			Total += Site.GetCredit(Entry.AddedEffort) - Site.GetCredit(0);
		}

		return Total;
	}

	/** What is known once everything under way has been completed as well. */
	static TArray<FProjectedSurvey> CompleteActiveSurveys(
		const FExplorationView& View,
		TConstArrayView<FProjectedSurvey> Progress,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions
	)
	{
		TArray<FProjectedSurvey> Completed(Progress);

		for (const FActiveFactionAction& Active : ActiveActions)
		{
			if (Active.KnowledgeJob.IsSet())
			{
				if (const UActionDefinition* Survey = FindAction(Actions, Active.ActionId))
				{
					FKnowledgeExploration::AddProgress(View, *Survey, Active.KnowledgeJob, Completed);
				}
			}
		}

		return Completed;
	}

	/** How many more sites the most demanding need wants known. */
	static double GetWantedCredit(const FExplorationView& View, const double KnownCredit)
	{
		double Wanted = 0.0;

		for (const FExplorationNeed& Need : View.Needs)
		{
			Wanted = FMath::Max(Wanted, Need.DesiredCoverage * View.Sites.Num() - KnownCredit);
		}

		return Wanted;
	}

	static bool IsBooked(TConstArrayView<FActiveFactionAction> ActiveActions, const FName SiteId)
	{
		return ActiveActions.ContainsByPredicate(
			[SiteId](const FActiveFactionAction& Active) { return Active.KnowledgeJob.SiteId == SiteId; });
	}

	/** Why the amount cannot be left to a knowledge need, or empty. */
	static FString FindOtherUse(
		const UResourceDefinition& Resource,
		const UNeedDefinition& Owner,
		const UScenarioDefinition& Scenario,
		const FScenarioStagingDefinitions& Definitions
	)
	{
		const FName Id = Resource.ResourceId;
		auto Is = [Id](const UResourceDefinition* Other) { return Other && Other->ResourceId == Id; };
		auto Lists = [&Is](const TArray<FResourceAmount>& Amounts)
		{
			return Amounts.ContainsByPredicate([&Is](const FResourceAmount& Entry) { return Is(Entry.Resource); });
		};

		if (Resource.bRefreshesEachDay || Resource.bCanDecay)
		{
			return TEXT("it refreshes or decays");
		}

		for (const UNeedDefinition* Need : Definitions.Needs)
		{
			if (Need && Need != &Owner && (Is(Need->TrackedResource) || Is(Need->BaselineResource)))
			{
				return FString::Printf(TEXT("need '%s' uses it"), *Need->NeedId.ToString());
			}
		}

		for (const UActionDefinition* Action : Definitions.Actions)
		{
			if (Action && (
				Lists(Action->ResourceCosts) || Lists(Action->ResourceReservations) || Lists(Action->ResourceOutputs)))
			{
				return FString::Printf(TEXT("action '%s' uses it"), *Action->ActionId.ToString());
			}
		}

		for (const UEvaluationRuleDefinition* Rule : Definitions.EvaluationRules)
		{
			if (Rule && (Is(Rule->OutputResource) || Is(Rule->MetricDefinition)))
			{
				return FString::Printf(TEXT("evaluation rule '%s' uses it"), *Rule->RuleId.ToString());
			}
		}

		for (const USimulationRuleDefinition* Rule : Definitions.SimulationRules)
		{
			if (Rule && Is(Rule->AffectedResource))
			{
				return FString::Printf(TEXT("simulation rule '%s' changes it"), *Rule->RuleId.ToString());
			}
		}

		for (const UStatDefinition* Stat : Definitions.Stats)
		{
			if (Stat && Stat->StatId == Id && !Stat->DerivedRules.IsEmpty())
			{
				return TEXT("it is derived from units");
			}
		}

		for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
		{
			if (Start.StartingResources.ContainsByPredicate(
				[&Is](const FScenarioFactionResourceStart& Entry) { return Is(Entry.ResourceDefinition); }))
			{
				return FString::Printf(TEXT("faction '%s' starts with an amount of it"), *Start.FactionId.ToString());
			}
		}

		return FString();
	}

	static bool Serves(
		const UActionDefinition& Action,
		const UNeedDefinition& Need,
		TConstArrayView<TObjectPtr<UGoalDefinition>> Goals
	)
	{
		auto GoalWants = [&Need, Goals](const UGoalDefinition* Goal)
		{
			return Goal && Goal->UtilityWeight > 0.f &&
				Goal->RelevantNeeds.ContainsByPredicate([&Need](const UNeedDefinition* Relevant)
				{
					return Relevant && Relevant->NeedId == Need.NeedId;
				}) &&
				Goals.ContainsByPredicate([Goal](const UGoalDefinition* Active)
				{
					return Active && Active->GoalId == Goal->GoalId;
				});
		};

		return Action.GoalInfluences.IsEmpty()
			? GoalWants(Action.LinkedGoal)
			: Action.GoalInfluences.ContainsByPredicate([&GoalWants](const FActionGoalInfluence& Influence)
			{
				return Influence.Weight > 0.f && GoalWants(Influence.Goal);
			});
	}

	static bool ValidateSurvey(const UActionDefinition& Action, FString& OutError)
	{
		const FKnowledgeEffect& Effect = Action.KnowledgeEffect;

		if (Effect.Mode > EKnowledgeMode::Survey)
		{
			OutError = TEXT("has an unknown KnowledgeEffect.Mode.");
		}
		else if (Action.TargetMode != EActionTargetMode::None)
		{
			OutError = TEXT("needs TargetMode None. The planner chooses the site of a survey.");
		}
		else if (Action.DurationDays < 1)
		{
			OutError = TEXT("needs DurationDays of at least 1. Its result arrives the morning after it ends.");
		}
		else if (!FMath::IsFinite(Effect.Reliability) || Effect.Reliability <= 0.f || Effect.Reliability > 1.f)
		{
			OutError = TEXT("needs a KnowledgeEffect.Reliability above 0 and at most 1.");
		}
		else if (!FMath::IsFinite(Effect.MaxRouteCost) || Effect.MaxRouteCost < 0.f)
		{
			OutError = TEXT("needs a finite KnowledgeEffect.MaxRouteCost of at least 0.");
		}
		else if (Effect.DiscoveryEffort < 1)
		{
			OutError = TEXT("needs a KnowledgeEffect.DiscoveryEffort of at least 1.");
		}

		return OutError.IsEmpty();
	}

	static bool ValidateKnowledgeNeed(
		const UNeedDefinition& Need,
		const UScenarioDefinition& Scenario,
		const FScenarioStagingDefinitions& Definitions,
		FString& OutError
	)
	{
		TSet<ECoverageMode> Modes;

		for (const FCoverageTerm& Term : Need.KnowledgeTerms)
		{
			if (Term.Mode > ECoverageMode::Surveyed || Modes.Contains(Term.Mode))
			{
				OutError = TEXT("has an unknown or repeated KnowledgeTerms mode.");
				return false;
			}

			if (!FMath::IsFinite(Term.Weight) || Term.Weight <= 0.f)
			{
				OutError = TEXT("needs KnowledgeTerms weights above 0.");
				return false;
			}

			Modes.Add(Term.Mode);
		}

		if (!FMath::IsFinite(Need.DesiredCoverageRatio) ||
			Need.DesiredCoverageRatio <= 0.f || Need.DesiredCoverageRatio > 1.f)
		{
			OutError = TEXT("needs a DesiredCoverageRatio above 0 and at most 1. Nobody can know more than there is.");
			return false;
		}

		if (!FMath::IsFinite(Need.NeedScoreScale) || Need.NeedScoreScale <= 0.f ||
			!FMath::IsFinite(Need.CuriosityWeight) || Need.CuriosityWeight < 0.f)
		{
			OutError = TEXT("needs a NeedScoreScale above 0 and a CuriosityWeight of at least 0.");
			return false;
		}

		if (!Need.TrackedResource || !Need.BaselineResource ||
			Need.TrackedResource->ResourceId == Need.BaselineResource->ResourceId)
		{
			OutError = TEXT("needs two different resources, for how much is known and how much there is to know.");
			return false;
		}

		for (const UResourceDefinition* Resource : { Need.TrackedResource.Get(), Need.BaselineResource.Get() })
		{
			const FString OtherUse = FindOtherUse(*Resource, Need, Scenario, Definitions);

			if (!OtherUse.IsEmpty())
			{
				OutError = FString::Printf(TEXT("cannot use resource '%s', because %s."),
					*Resource->ResourceId.ToString(), *OtherUse);
				return false;
			}
		}

		if (!Definitions.Actions.ContainsByPredicate([&Need, &Definitions](const UActionDefinition* Action)
		{
			return FKnowledgeExploration::IsSurvey(Action) && Serves(*Action, Need, Definitions.Goals);
		}))
		{
			OutError = TEXT("counts surveyed sites, but no survey action serves an active goal with this need.");
			return false;
		}

		return true;
	}
}

double FFrontierSite::GetCredit(const int32 AddedEffort) const
{
	auto GetPart = [AddedEffort](const bool bKnown, const int32 Spent, const int32 Required)
	{
		return bKnown ? 1.0 : FMath::Min(1.0, static_cast<double>(Spent + AddedEffort) / Required);
	};

	// A site counts for what is known least about it.
	return FMath::Min(
		GetPart(bExitsKnown, ExitsEffort, ExitsRequired),
		GetPart(bOwnerKnown, OwnerEffort, OwnerRequired));
}

int32 FExplorationView::FindSite(const FName SiteId) const
{
	return Sites.IndexOfByPredicate([SiteId](const FFrontierSite& Site) { return Site.SiteId == SiteId; });
}

TArray<FName> FExplorationView::MakeRoute(int32 SiteIndex) const
{
	TArray<FName> Route;

	while (Sites.IsValidIndex(SiteIndex))
	{
		Route.Insert(Sites[SiteIndex].SiteId, 0);
		SiteIndex = Sites[SiteIndex].PreviousIndex;
	}

	return Route;
}

bool FKnowledgeExploration::IsSurvey(const UActionDefinition* Action)
{
	return Action && Action->KnowledgeEffect.Mode != EKnowledgeMode::None;
}

bool FKnowledgeExploration::IsKnowledgeNeed(const UNeedDefinition* Need)
{
	return Need && !Need->KnowledgeTerms.IsEmpty();
}

float FKnowledgeExploration::GetScoreScaleMultiplier(const UNeedDefinition* Need, const float Curiosity)
{
	return IsKnowledgeNeed(Need)
		? 1.f + FMath::Max(0.f, Need->CuriosityWeight) * FMath::Clamp(Curiosity, 0.f, 1.f)
		: 1.f;
}

TSet<FName> FKnowledgeExploration::FindPresences(
	const FLivingWorldSimulationState& State,
	const FFactionInstanceState& Self
)
{
	TSet<FName> Presences;

	for (const FSiteState& Site : State.Sites)
	{
		if (Site.OwningFactionId == Self.FactionId)
		{
			Presences.Add(Site.SiteId);
		}
	}

	for (const FWorldUnitGroupState& Group : State.UnitGroups)
	{
		if (Group.OwningFactionId == Self.FactionId && Group.Count > 0.f && !Group.CurrentSiteId.IsNone())
		{
			Presences.Add(Group.CurrentSiteId);
		}
	}

	for (const FActiveFactionAction& Active : Self.ActiveActions)
	{
		for (const FAssignedUnitAmount& Assigned : Active.AssignedUnits)
		{
			if (Assigned.Count > 0.f && !Assigned.SiteId.IsNone())
			{
				Presences.Add(Assigned.SiteId);
			}
		}
	}

	return Presences;
}

FExplorationView FKnowledgeExploration::BuildView(
	const FFactionInstanceState& Self,
	const TSet<FName>& Presences,
	const FDiscoveryLedger* Effort,
	const FKnowledgeSettings& Settings,
	TConstArrayView<TObjectPtr<UNeedDefinition>> Needs,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	TConstArrayView<const UActionDefinition*> UsableSurveys
)
{
	using namespace LivingWorldExploration;

	FExplorationView View;

	for (const UNeedDefinition* Need : Needs)
	{
		if (!IsKnowledgeNeed(Need) || !Need->TrackedResource || !Need->BaselineResource)
		{
			continue;
		}

		FExplorationNeed& Entry = View.Needs.AddDefaulted_GetRef();
		Entry.NeedId = Need->NeedId;
		Entry.KnownResourceId = Need->TrackedResource->ResourceId;
		Entry.ReachableResourceId = Need->BaselineResource->ResourceId;
		Entry.Weight = Need->KnowledgeTerms[0].Weight;
		Entry.DesiredCoverage = Need->DesiredCoverageRatio;
	}

	if (View.Needs.IsEmpty())
	{
		return View;
	}

	// A survey under way counts as a method too: the faction is doing something
	// about the need, even if it could not start another one today.
	TArray<const UActionDefinition*> Methods(UsableSurveys);

	for (const FActiveFactionAction& Active : Self.ActiveActions)
	{
		const UActionDefinition* Action = Active.KnowledgeJob.IsSet() ? FindAction(Actions, Active.ActionId) : nullptr;

		if (Action)
		{
			Methods.AddUnique(Action);
		}
	}

	if (Methods.IsEmpty())
	{
		return View;
	}

	// As far as the method with the longest reach. 0 is no limit.
	float MaxRouteCost = Methods[0]->KnowledgeEffect.MaxRouteCost;

	for (const UActionDefinition* Method : Methods)
	{
		const float Limit = Method->KnowledgeEffect.MaxRouteCost;
		MaxRouteCost = MaxRouteCost <= 0.f || Limit <= 0.f ? 0.f : FMath::Max(MaxRouteCost, Limit);
	}

	const FRouteSearch Search(Self.Knowledge, Presences, MaxRouteCost);
	View.Presences = Presences;

	for (const TPair<FName, FRouteSearch::FReached>& Reached : Search.Reached)
	{
		FFrontierSite& Site = View.Sites.AddDefaulted_GetRef();
		Site.SiteId = Reached.Key;
		Site.RouteCost = Reached.Value.Cost;
		Site.Hops = Reached.Value.Hops;
	}

	View.Sites.Sort([](const FFrontierSite& Left, const FFrontierSite& Right)
	{
		return Left.RouteCost != Right.RouteCost
			? Left.RouteCost < Right.RouteCost
			: Left.SiteId.ToString() < Right.SiteId.ToString();
	});

	// Still counted until it reports, or the need would swing while it is away.
	TArray<FName> LostTargets;

	for (const FActiveFactionAction& Active : Self.ActiveActions)
	{
		if (Active.KnowledgeJob.IsSet() && !Search.Reached.Contains(Active.KnowledgeJob.SiteId))
		{
			LostTargets.AddUnique(Active.KnowledgeJob.SiteId);
		}
	}

	LostTargets.Sort([](const FName& Left, const FName& Right) { return Left.ToString() < Right.ToString(); });

	for (const FName& SiteId : LostTargets)
	{
		FFrontierSite& Site = View.Sites.AddDefaulted_GetRef();
		Site.SiteId = SiteId;
		Site.bReachable = false;
	}

	TMap<FName, int32> IndexById;

	for (int32 Index = 0; Index < View.Sites.Num(); ++Index)
	{
		IndexById.Add(View.Sites[Index].SiteId, Index);
	}

	for (int32 Index = 0; Index < View.Sites.Num(); ++Index)
	{
		FFrontierSite& Site = View.Sites[Index];
		ReadKnowledge(Self.Knowledge, Effort, Settings, Site);
		const double Credit = Site.GetCredit(0);
		View.KnownCredit += Credit;

		if (!Site.bReachable)
		{
			continue;
		}

		const FName Previous = Search.Reached[Site.SiteId].Previous;
		Site.PreviousIndex = Previous.IsNone() ? INDEX_NONE : IndexById[Previous];

		if (Credit < 1.0)
		{
			View.OpenSites.Add(Index);
		}

		if (const FKnowledgeReport* Exits =
			Self.Knowledge.Claims.Find(MakeSiteKey(Site.SiteId, FKnowledgeModel::SiteExitsFactId)))
		{
			View.KnownExits.Add(Site.SiteId, Exits->Value.Routes);
		}
	}

	return View;
}

void FKnowledgeExploration::WriteCoverage(
	const FExplorationView& View,
	TConstArrayView<FProjectedSurvey> Progress,
	TArray<FResourceState>& Resources
)
{
	if (View.Needs.IsEmpty())
	{
		return;
	}

	const double Known = LivingWorldExploration::GetTotalCredit(View, Progress);

	for (const FExplorationNeed& Need : View.Needs)
	{
		for (FResourceState& Resource : Resources)
		{
			if (Resource.ResourceId == Need.KnownResourceId)
			{
				Resource.CurrentAmount = static_cast<float>(Need.Weight * Known);
			}
			else if (Resource.ResourceId == Need.ReachableResourceId)
			{
				Resource.CurrentAmount = static_cast<float>(Need.Weight * View.Sites.Num());
			}
		}
	}
}

bool FKnowledgeExploration::ChooseJob(
	const FExplorationView& View,
	TConstArrayView<FProjectedSurvey> Progress,
	TConstArrayView<FActiveFactionAction> ActiveActions,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	const UActionDefinition& Survey,
	FKnowledgeJob& OutJob
)
{
	using namespace LivingWorldExploration;

	OutJob = FKnowledgeJob();

	if (View.OpenSites.IsEmpty())
	{
		return false;
	}

	const TArray<FProjectedSurvey> Completed = CompleteActiveSurveys(View, Progress, ActiveActions, Actions);
	const double Wanted = GetWantedCredit(View, GetTotalCredit(View, Completed));
	const FKnowledgeEffect& Effect = Survey.KnowledgeEffect;
	int32 BestIndex = INDEX_NONE;
	double BestGain = SmallCredit;

	// Every need falls as more is known, so the site with the larger gain is the
	// better one for all of them. Beyond what is wanted, more gains nothing.
	for (const int32 SiteIndex : View.OpenSites)
	{
		const FFrontierSite& Site = View.Sites[SiteIndex];

		// Nearest first, so everything after this is out of reach as well.
		if (!IsWithinRouteLimit(Site.RouteCost, Effect.MaxRouteCost))
		{
			break;
		}

		if (IsBooked(ActiveActions, Site.SiteId))
		{
			continue;
		}

		const int32 Added = GetAddedEffort(Completed, SiteIndex);
		const double Gain = FMath::Min(
			Wanted, Site.GetCredit(Added + Effect.DiscoveryEffort) - Site.GetCredit(Added));

		if (Gain > BestGain + (BestIndex == INDEX_NONE ? 0.0 : SmallCredit))
		{
			BestIndex = SiteIndex;
			BestGain = Gain;

			if (BestGain >= FMath::Min(1.0, Wanted))
			{
				break;
			}
		}
	}

	if (BestIndex == INDEX_NONE)
	{
		return false;
	}

	OutJob.SiteId = View.Sites[BestIndex].SiteId;
	OutJob.Route = View.MakeRoute(BestIndex);
	return true;
}

bool FKnowledgeExploration::IsJobUseful(
	const FExplorationView& View,
	TConstArrayView<FProjectedSurvey> Progress,
	TConstArrayView<FActiveFactionAction> ActiveActions,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	const UActionDefinition& Survey,
	const FKnowledgeJob& Job,
	FString& OutReason
)
{
	using namespace LivingWorldExploration;

	const FString SiteName = Job.SiteId.ToString();

	if (!Job.IsSet() || Job.Route.IsEmpty() || Job.Route.Last() != Job.SiteId)
	{
		OutReason = TEXT("the survey has no site");
		return false;
	}

	if (IsBooked(ActiveActions, Job.SiteId))
	{
		OutReason = FString::Printf(TEXT("%s is already being surveyed"), *SiteName);
		return false;
	}

	const int32 SiteIndex = View.FindSite(Job.SiteId);
	bool bBelieved = SiteIndex != INDEX_NONE && View.Presences.Contains(Job.Route[0]);
	double Cost = 0.0;

	for (int32 Leg = 1; bBelieved && Leg < Job.Route.Num(); ++Leg)
	{
		const TArray<FKnownRoute>* Exits = View.KnownExits.Find(Job.Route[Leg - 1]);
		const FKnownRoute* Exit = Exits ? Exits->FindByPredicate(
			[&Job, Leg](const FKnownRoute& Route) { return Route.ToSiteId == Job.Route[Leg]; }) : nullptr;
		bBelieved = Exit != nullptr;
		Cost += Exit ? Exit->Cost : 0.f;
	}

	if (!bBelieved || !IsWithinRouteLimit(Cost, Survey.KnowledgeEffect.MaxRouteCost))
	{
		OutReason = FString::Printf(TEXT("the planned way to %s is no longer open as far as is known"), *SiteName);
		return false;
	}

	const TArray<FProjectedSurvey> Completed = CompleteActiveSurveys(View, Progress, ActiveActions, Actions);

	if (
		View.Sites[SiteIndex].GetCredit(GetAddedEffort(Completed, SiteIndex)) >= 1.0 ||
		GetWantedCredit(View, GetTotalCredit(View, Completed)) <= SmallCredit
	)
	{
		OutReason = FString::Printf(TEXT("there is nothing left to learn from surveying %s"), *SiteName);
		return false;
	}

	return true;
}

void FKnowledgeExploration::AddProgress(
	const FExplorationView& View,
	const UActionDefinition& Survey,
	const FKnowledgeJob& Job,
	TArray<FProjectedSurvey>& InOutProgress
)
{
	const int32 SiteIndex = View.FindSite(Job.SiteId);

	if (SiteIndex == INDEX_NONE)
	{
		return;
	}

	FProjectedSurvey* Entry = InOutProgress.FindByPredicate(
		[SiteIndex](const FProjectedSurvey& Candidate) { return Candidate.FrontierIndex == SiteIndex; });

	if (!Entry)
	{
		Entry = &InOutProgress.AddDefaulted_GetRef();
		Entry->FrontierIndex = SiteIndex;
	}

	Entry->AddedEffort += Survey.KnowledgeEffect.DiscoveryEffort;
}

bool FKnowledgeExploration::IsWithinRouteLimit(const double Cost, const float MaxRouteCost)
{
	return MaxRouteCost <= 0.f || Cost <= static_cast<double>(MaxRouteCost) * (1.0 + 1.e-6);
}

bool FKnowledgeExploration::ValidateSetup(
	const UScenarioDefinition& Scenario,
	const FScenarioStagingDefinitions& Definitions,
	FString& OutError
)
{
	using namespace LivingWorldExploration;

	OutError.Reset();
	FString Problem;

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		if (!FMath::IsFinite(Start.Curiosity) || Start.Curiosity < 0.f || Start.Curiosity > 1.f)
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' needs a Curiosity between 0 and 1."), *Start.FactionId.ToString());
			return false;
		}
	}

	for (const UActionDefinition* Action : Definitions.Actions)
	{
		if (IsSurvey(Action) && !ValidateSurvey(*Action, Problem))
		{
			OutError = FString::Printf(TEXT("Survey action '%s' %s"), *Action->ActionId.ToString(), *Problem);
			return false;
		}
	}

	for (const UNeedDefinition* Need : Definitions.Needs)
	{
		if (!Need)
		{
			continue;
		}

		if (!IsKnowledgeNeed(Need))
		{
			if (Need->CuriosityWeight != 0.f)
			{
				OutError = FString::Printf(
					TEXT("Need '%s' has a CuriosityWeight but no KnowledgeTerms."), *Need->NeedId.ToString());
				return false;
			}
		}
		else if (!ValidateKnowledgeNeed(*Need, Scenario, Definitions, Problem))
		{
			OutError = FString::Printf(TEXT("Knowledge need '%s' %s"), *Need->NeedId.ToString(), *Problem);
			return false;
		}
	}

	return true;
}
