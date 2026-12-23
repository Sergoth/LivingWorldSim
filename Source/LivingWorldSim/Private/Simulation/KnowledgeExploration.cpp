#include "Simulation/KnowledgeExploration.h"

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "NativeGameplayTags.h"
#include "Simulation/KnowledgeIdentity.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/ScenarioModel.h"

namespace LivingWorldExploration
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(CuriosityTarget, "LivingWorld.Modifier.Curiosity",
		"How much an actor wants to know, from 0 to 1. Raises the worth of needs with a CuriosityWeight.");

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

	static double Decay(const double Trust, const int32 AgeDays, const double HalfLifeDays)
	{
		return HalfLifeDays > 0.0 ? Trust * FMath::Pow(2.0, -FMath::Max(0, AgeDays) / HalfLifeDays) : Trust;
	}

	/** What a faction expects to hold about one target on one day. */
	struct FOutlook
	{
		bool bHasReading = false;
		double Confidence = 0.0;

		/** Share of the work towards the next report that is done. */
		double PartDone = 0.0;
	};

	static FOutlook GetOutlook(
		const FReadingTarget& Target,
		const FProjectedReading* Expected,
		const int32 ForecastDay
	)
	{
		const bool bReported = Expected && Expected->ReportDay != INDEX_NONE;
		FOutlook Outlook;
		Outlook.bHasReading = Target.bHasReading || bReported;
		Outlook.Confidence = Target.GetConfidence(ForecastDay);

		if (bReported)
		{
			Outlook.Confidence = FMath::Max(Outlook.Confidence,
				Decay(Expected->Reliability, ForecastDay - Expected->ReportDay, Target.HalfLifeDays));
		}

		// A report uses up the work that led to it. The next one starts from nothing.
		const int32 Spent = (bReported ? 0 : Target.Spent) + (Expected ? Expected->AddedEffort : 0);
		const int32 Required = bReported ? Target.RequiredAfterwards : Target.Required;
		Outlook.PartDone = FMath::Min(1.0, static_cast<double>(Spent) / Required);
		return Outlook;
	}

	static const FProjectedReading* FindExpected(const FProjectedKnowledge& Progress, const int32 TargetIndex)
	{
		return Progress.Readings.FindByPredicate(
			[TargetIndex](const FProjectedReading& Candidate) { return Candidate.TargetIndex == TargetIndex; });
	}

	static int32 FindTarget(const FExplorationView& View, const FKnowledgeJob& Job)
	{
		return View.Targets.IndexOfByPredicate([&Job](const FReadingTarget& Target)
		{
			return Target.FactId == Job.FactId && Target.SubjectId == Job.SubjectId &&
				(!Job.SubjectId.IsNone() || Target.SiteId == Job.SiteId);
		});
	}

	/** What is known once everything under way has been completed as well. */
	static FProjectedKnowledge CompleteActiveWork(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		const int32 ForecastDay,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions
	)
	{
		FProjectedKnowledge Completed = Progress;

		for (const FActiveFactionAction& Active : ActiveActions)
		{
			if (Active.KnowledgeJob.IsSet())
			{
				if (const UActionDefinition* Action = FindAction(Actions, Active.ActionId))
				{
					FKnowledgeExploration::AddProgress(
						View, *Action, Active.KnowledgeJob, ForecastDay + Active.RemainingDays, Completed);
				}
			}
		}

		return Completed;
	}

	/** How many more surveyed sites the most demanding need wants, if sites were all that changed. */
	static double GetWantedSites(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		const int32 ForecastDay
	)
	{
		double Wanted = 0.0;

		for (const FExplorationNeed& Need : View.Needs)
		{
			const FExplorationTerm* Sites = Need.Terms.FindByPredicate(
				[](const FExplorationTerm& Term) { return Term.Mode == ECoverageMode::Surveyed; });

			if (Sites)
			{
				double Known = 0.0;
				double Reachable = 0.0;
				FKnowledgeExploration::GetCoverage(View, Need, Progress, ForecastDay, Known, Reachable);
				Wanted = FMath::Max(Wanted, (Need.DesiredCoverage * Reachable - Known) / Sites->Weight);
			}
		}

		return Wanted;
	}

	/**
	 * How badly the faction wants to know more, over all its knowledge needs. Only for
	 * comparing subjects with each other. Whether the work is worth its price is decided
	 * by the planner, from the needs themselves. Curiosity counts as it will be on that day.
	 */
	static double GetPressure(
		const FExplorationView& View,
		const FProjectedKnowledge& Progress,
		const int32 ForecastDay
	)
	{
		double Pressure = 0.0;

		for (const FExplorationNeed& Need : View.Needs)
		{
			double Known = 0.0;
			double Reachable = 0.0;
			FKnowledgeExploration::GetCoverage(View, Need, Progress, ForecastDay, Known, Reachable);

			if (Reachable > 0.0)
			{
				Pressure += Need.GetScoreScale(ForecastDay) *
					FMath::Clamp(1.0 - Known / (Reachable * Need.DesiredCoverage), 0.0, 1.0);
			}
		}

		return Pressure;
	}

	static bool IsBooked(TConstArrayView<FActiveFactionAction> ActiveActions, const FKnowledgeJob& Job)
	{
		return ActiveActions.ContainsByPredicate([&Job](const FActiveFactionAction& Active)
		{
			return Active.KnowledgeJob.IsSet() && Active.KnowledgeJob.IsSameWork(Job);
		});
	}

	static bool CanLookAt(const FBelievedArea& Area, const FKnowledgeEffect& Effect)
	{
		return Effect.Access == EScoutAccess::Remote ||
			(Area.bHasRoute && FKnowledgeExploration::IsWithinRouteLimit(Area.RouteCost, Effect.MaxRouteCost));
	}

	/** Checks a way chosen earlier against what is believed now. */
	static bool IsRouteBelieved(const FExplorationView& View, const FKnowledgeJob& Job, const float MaxRouteCost)
	{
		double Cost = 0.0;

		if (!View.Presences.Contains(Job.Route[0]))
		{
			return false;
		}

		for (int32 Leg = 1; Leg < Job.Route.Num(); ++Leg)
		{
			const TArray<FKnownRoute>* Exits = View.KnownExits.Find(Job.Route[Leg - 1]);
			const FKnownRoute* Exit = Exits ? Exits->FindByPredicate(
				[&Job, Leg](const FKnownRoute& Route) { return Route.ToSiteId == Job.Route[Leg]; }) : nullptr;

			if (!Exit)
			{
				return false;
			}

			Cost += Exit->Cost;
		}

		return FKnowledgeExploration::IsWithinRouteLimit(Cost, MaxRouteCost);
	}

	/** Traces of others in one book: where each might be, and units nobody had a word for. */
	struct FTraces
	{
		TMap<FName, TSet<FName>> AreasByFaction;
		TSet<FName> UnidentifiedAt;

		FTraces(const FKnowledgeBook& Book, const FName SelfId)
		{
			TSet<FName> SomebodyAt;
			TSet<FName> ExplainedAt;

			for (const TPair<FFactKey, FKnowledgeReport>& Claim : Book.Claims)
			{
				const FFactKey& Key = Claim.Key;
				const FFactValue& Value = Claim.Value.Value;

				if (Key.FactId == FKnowledgeModel::SitePresenceFactId && Value.bValue)
				{
					SomebodyAt.Add(Key.Subject.Id);
					continue;
				}

				const bool bOwner = Key.FactId == FKnowledgeModel::SiteOwnerFactId;

				if ((!bOwner && Key.FactId != FKnowledgeModel::FactionSightingFactId) || Value.Entity.Id.IsNone())
				{
					continue;
				}

				const FName FactionId = bOwner ? Value.Entity.Id : Key.Subject.Id;
				const FName SiteId = bOwner ? Key.Subject.Id : Value.Entity.Id;

				if (FactionId != SelfId)
				{
					AreasByFaction.FindOrAdd(FactionId).Add(SiteId);
					ExplainedAt.Add(SiteId);
				}
			}

			// Units at a site somebody is known to hold or to have been at are taken
			// for theirs until a closer look says otherwise.
			UnidentifiedAt = SomebodyAt.Difference(ExplainedAt);
		}
	};

	static TArray<FBelievedArea> DescribeAreas(const TSet<FName>& SiteIds, const FRouteSearch& Search)
	{
		TArray<FBelievedArea> Areas;

		for (const FName& SiteId : SiteIds)
		{
			FBelievedArea& Area = Areas.AddDefaulted_GetRef();
			Area.SiteId = SiteId;

			if (const FRouteSearch::FReached* Reached = Search.Reached.Find(SiteId))
			{
				Area.bHasRoute = true;
				Area.RouteCost = Reached->Cost;

				for (FName Step = SiteId; !Step.IsNone(); Step = Search.Reached[Step].Previous)
				{
					Area.Route.Insert(Step, 0);
				}
			}
		}

		Areas.Sort([](const FBelievedArea& Left, const FBelievedArea& Right)
		{
			if (Left.bHasRoute != Right.bHasRoute)
			{
				return Left.bHasRoute;
			}

			return Left.RouteCost != Right.RouteCost
				? Left.RouteCost < Right.RouteCost
				: Left.SiteId.ToString() < Right.SiteId.ToString();
		});
		return Areas;
	}

	/** Fills in what the faction holds about the amount, and what a report would take. */
	static void ReadTarget(
		const FFactionInstanceState& Self,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		const int32 Day,
		FReadingTarget& Target
	)
	{
		FKnowledgeFactPolicy Policy;
		FKnowledgeModel::FindFactPolicy(Settings, Target.FactId, Policy);
		Target.HalfLifeDays = Policy.HalfLifeDays;

		if (Target.SubjectId.IsNone())
		{
			Target.Required = Target.RequiredAfterwards =
				FKnowledgeModel::GetRequiredEffort(Settings, Policy.InformationControl);
			return;
		}

		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = Target.SubjectId;
		Key.FactId = Target.FactId;

		if (Target.FactId == FKnowledgeModel::FactionIdentityFactId)
		{
			// Once known, a name neither ages nor gets lost.
			Target.bHasReading = !FKnowledgeIdentity::IsStandIn(Target.SubjectId);
			Target.Trust = Target.bHasReading ? 1.0 : 0.0;
		}
		else if (const FKnowledgeReport* Reading = Self.Knowledge.Claims.Find(Key))
		{
			Target.bHasReading = true;
			Target.Trust = static_cast<double>(Reading->SourceReliability) * Reading->PathReliability;
			Target.AgeDays = FMath::Max(0, Day - Reading->ObservedDay);
		}

		const FEffortEstimate Estimate = FKnowledgeExploration::EstimateEffort(Self, Effort, Settings, Key);
		Target.Spent = Estimate.Spent;
		Target.Required = Estimate.Required;
		Target.RequiredAfterwards = Estimate.RequiredFromStart;
	}

	/** Everybody the methods could measure something of, as far as the book tells. */
	static TArray<FReadingTarget> FindTargets(
		const FFactionInstanceState& Self,
		const FDiscoveryLedger* Effort,
		const FKnowledgeSettings& Settings,
		const int32 Day,
		TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
		TConstArrayView<const UActionDefinition*> Usable,
		const FRouteSearch& Search
	)
	{
		const FTraces Traces(Self.Knowledge, Self.FactionId);
		TSet<FName> FactIds;

		for (const UActionDefinition* Method : Usable)
		{
			FactIds.Add(FKnowledgeExploration::GetSoughtFact(Method->KnowledgeEffect));
		}

		TArray<FReadingTarget> Found;

		for (const TPair<FName, TSet<FName>>& Faction : Traces.AreasByFaction)
		{
			FReadingTarget& Target = Found.AddDefaulted_GetRef();
			Target.SubjectId = Faction.Key;
			Target.Areas = DescribeAreas(Faction.Value, Search);
		}

		for (const FName& SiteId : Traces.UnidentifiedAt)
		{
			FReadingTarget& Target = Found.AddDefaulted_GetRef();
			Target.SiteId = SiteId;
			Target.Areas = DescribeAreas({ SiteId }, Search);
		}

		TArray<FReadingTarget> Targets;

		for (const FReadingTarget& Somebody : Found)
		{
			for (const FName& FactId : FactIds)
			{
				// A contact needs a group to look for. Going there and looking comes first.
				if (Somebody.SubjectId.IsNone() && FactId == FKnowledgeModel::FactionIdentityFactId)
				{
					continue;
				}

				FReadingTarget Target = Somebody;
				Target.FactId = FactId;
				bool bCanStart = false;

				for (const UActionDefinition* Method : Usable)
				{
					const FKnowledgeEffect& Effect = Method->KnowledgeEffect;

					if (FKnowledgeExploration::GetSoughtFact(Effect) == FactId && Target.Areas.ContainsByPredicate(
						[&Effect](const FBelievedArea& Area) { return CanLookAt(Area, Effect); }))
					{
						bCanStart = true;
						Target.BestReliability = FMath::Max<double>(Target.BestReliability, Effect.Reliability);
					}
				}

				if (bCanStart)
				{
					Targets.Add(MoveTemp(Target));
				}
			}
		}

		// Still counted until it reports, or the need would swing while it is away.
		// Not when the units it went to look at have been recognised in the meantime.
		for (const FActiveFactionAction& Active : Self.ActiveActions)
		{
			const FKnowledgeJob& Job = Active.KnowledgeJob;
			const UActionDefinition* Method = Job.SeeksSomebody() ? FindAction(Actions, Active.ActionId) : nullptr;

			if (!Method || (Job.SubjectId.IsNone() && !Traces.UnidentifiedAt.Contains(Job.SiteId)))
			{
				continue;
			}

			FReadingTarget* Target = Targets.FindByPredicate([&Job](const FReadingTarget& Candidate)
			{
				return Candidate.FactId == Job.FactId && Candidate.SubjectId == Job.SubjectId &&
					(!Job.SubjectId.IsNone() || Candidate.SiteId == Job.SiteId);
			});

			if (!Target)
			{
				Target = &Targets.AddDefaulted_GetRef();
				Target->FactId = Job.FactId;
				Target->SubjectId = Job.SubjectId;
				Target->SiteId = Job.SubjectId.IsNone() ? Job.SiteId : NAME_None;
			}

			Target->BestReliability = FMath::Max<double>(
				Target->BestReliability, Method->KnowledgeEffect.Reliability);
		}

		for (FReadingTarget& Target : Targets)
		{
			ReadTarget(Self, Effort, Settings, Day, Target);
		}

		Targets.Sort([](const FReadingTarget& Left, const FReadingTarget& Right)
		{
			if (Left.SubjectId != Right.SubjectId)
			{
				return Left.SubjectId.ToString() < Right.SubjectId.ToString();
			}

			return Left.SiteId != Right.SiteId
				? Left.SiteId.ToString() < Right.SiteId.ToString()
				: Left.FactId.ToString() < Right.FactId.ToString();
		});
		return Targets;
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

	static bool IsActiveMetric(const FName FactId, const FScenarioStagingDefinitions& Definitions)
	{
		return Definitions.Resources.ContainsByPredicate([FactId](const UResourceDefinition* Resource)
		{
			return Resource && FKnowledgeModel::MakeMetricFactId(Resource->ResourceId) == FactId;
		});
	}

	static bool HasPrice(const UActionDefinition& Action)
	{
		auto HasAmount = [](const TArray<FResourceAmount>& Amounts)
		{
			return Amounts.ContainsByPredicate(
				[](const FResourceAmount& Entry) { return Entry.Resource && Entry.Amount > 0.f; });
		};

		return HasAmount(Action.ResourceCosts) || HasAmount(Action.ResourceReservations) ||
			Action.UnitStatRequirements.ContainsByPredicate([](const FUnitStatRequirement& Requirement)
			{
				return Requirement.RequiredStat && Requirement.RequiredAmount > 0.f;
			});
	}

	static bool ValidateKnowledgeAction(
		const UActionDefinition& Action,
		const FScenarioStagingDefinitions& Definitions,
		FString& OutError
	)
	{
		const FKnowledgeEffect& Effect = Action.KnowledgeEffect;
		const bool bInvestigation = Effect.Mode == EKnowledgeMode::Investigate;
		const bool bSurvey = Effect.Mode == EKnowledgeMode::Survey;
		const bool bRemote = Effect.Access == EScoutAccess::Remote;

		if (Effect.Mode > EKnowledgeMode::Contact || Effect.Access > EScoutAccess::Remote)
		{
			OutError = TEXT("has an unknown KnowledgeEffect.Mode or Access.");
		}
		else if (Action.TargetMode != EActionTargetMode::None)
		{
			OutError = TEXT("needs TargetMode None. The planner chooses what it looks at.");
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
		else if (bInvestigation ? !IsActiveMetric(Effect.FactId, Definitions) : !Effect.FactId.IsNone())
		{
			OutError = bInvestigation
				? TEXT("needs a KnowledgeEffect.FactId of the form Metric.<ResourceId>, for an active resource.")
				: TEXT("has a KnowledgeEffect.FactId, but only an investigation measures something.");
		}
		else if (bRemote && (bSurvey || Effect.MaxRouteCost > 0.f || !HasPrice(Action)))
		{
			OutError = TEXT("has KnowledgeEffect.Access Remote. That is for investigations and contacts, with a MaxRouteCost of 0 and units, a cost or a reservation as its price.");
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
		TSet<TPair<ECoverageMode, FName>> Seen;

		for (const FCoverageTerm& Term : Need.KnowledgeTerms)
		{
			const TPair<ECoverageMode, FName> Kind(Term.Mode, Term.FactId);
			const bool bSites = Term.Mode == ECoverageMode::Surveyed;
			const bool bNames = Term.Mode == ECoverageMode::Identified;

			if (Term.Mode > ECoverageMode::Identified || Seen.Contains(Kind))
			{
				OutError = TEXT("has an unknown or repeated KnowledgeTerms entry.");
				return false;
			}

			if (bSites || bNames ? !Term.FactId.IsNone() : !IsActiveMetric(Term.FactId, Definitions))
			{
				OutError = TEXT("needs a FactId of the form Metric.<ResourceId>, for an active resource, in every KnowledgeTerms entry except Surveyed and Identified, which need none.");
				return false;
			}

			if (!FMath::IsFinite(Term.Weight) || Term.Weight <= 0.f)
			{
				OutError = TEXT("needs KnowledgeTerms weights above 0.");
				return false;
			}

			Seen.Add(Kind);

			const EKnowledgeMode Method = bSites ? EKnowledgeMode::Survey
				: bNames ? EKnowledgeMode::Contact : EKnowledgeMode::Investigate;

			if (!Definitions.Actions.ContainsByPredicate([&](const UActionDefinition* Action)
			{
				return Action &&
					Action->KnowledgeEffect.Mode == Method &&
					Action->KnowledgeEffect.FactId == Term.FactId &&
					Serves(*Action, Need, Definitions.Goals);
			}))
			{
				OutError = bSites
					? FString(TEXT("counts surveyed sites, but no survey action serves an active goal with this need."))
					: bNames
					? FString(TEXT("counts groups it knows by name, but no contact action serves an active goal with this need."))
					: FString::Printf(TEXT("counts readings of '%s', but no investigation of it serves an active goal with this need."),
						*Term.FactId.ToString());
				return false;
			}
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

double FReadingTarget::GetConfidence(const int32 DaysAhead) const
{
	return bHasReading ? LivingWorldExploration::Decay(Trust, AgeDays + DaysAhead, HalfLifeDays) : 0.0;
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

bool FKnowledgeExploration::IsKnowledgeAction(const UActionDefinition* Action)
{
	return Action && Action->KnowledgeEffect.Mode != EKnowledgeMode::None;
}

bool FKnowledgeExploration::SeeksSomebody(const UActionDefinition* Action)
{
	return Action && !GetSoughtFact(Action->KnowledgeEffect).IsNone();
}

FName FKnowledgeExploration::GetSoughtFact(const FKnowledgeEffect& Effect)
{
	switch (Effect.Mode)
	{
	case EKnowledgeMode::Investigate: return Effect.FactId;
	case EKnowledgeMode::Contact: return FKnowledgeModel::FactionIdentityFactId;
	default: return NAME_None;
	}
}

bool FKnowledgeExploration::IsKnowledgeNeed(const UNeedDefinition* Need)
{
	return Need && !Need->KnowledgeTerms.IsEmpty();
}

FGameplayTag FKnowledgeExploration::GetCuriosityTarget()
{
	return LivingWorldExploration::CuriosityTarget;
}

float FKnowledgeExploration::GetScoreScaleMultiplier(const UNeedDefinition* Need, const float Curiosity)
{
	return IsKnowledgeNeed(Need)
		? 1.f + FMath::Max(0.f, Need->CuriosityWeight) * FMath::Clamp(Curiosity, MinCuriosity, MaxCuriosity)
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

FEffortEstimate FKnowledgeExploration::EstimateEffort(
	const FFactionInstanceState& Self,
	const FDiscoveryLedger* Effort,
	const FKnowledgeSettings& Settings,
	const FFactKey& Key
)
{
	EInformationControl Control = FKnowledgeModel::ResolveControl(Settings, Key.FactId, {});
	FDiscoveryEffortKey EffortKey;
	EffortKey.Fact = Key;

	if (Key.FactId == FKnowledgeModel::FactionIdentityFactId)
	{
		// The usual guard. How well this very group keeps its name shows only by trying.
		EffortKey.ControllerId = Key.Subject.Id;
	}
	else if (FKnowledgeModel::IsMetricFact(Key.FactId))
	{
		// Every faction guards its own amounts.
		EffortKey.ControllerId = Key.Subject.Id;

		if (const FKnowledgeReport* Reading = Self.Knowledge.Claims.Find(Key))
		{
			// The report says how guarded the amount was, which is all a faction can
			// know about it. One that hides guards its own reports at least as well
			// as itself, so up to that level the guard may be its own.
			const EInformationControl OwnGuard = FKnowledgeModel::ResolveControl(
				Settings, FKnowledgeModel::SitePresenceFactId, Self.InformationControls);

			if (OwnGuard == EInformationControl::Public || Reading->InformationControl > OwnGuard)
			{
				Control = Reading->InformationControl;
			}
		}
	}

	const FDiscoveryEffort* Entry = Effort ? Effort->Entries.Find(EffortKey) : nullptr;
	FEffortEstimate Estimate;
	Estimate.Spent = Entry ? Entry->Effort : 0;
	Estimate.RequiredFromStart = FKnowledgeModel::GetRequiredEffort(Settings, Control);
	Estimate.Required = FMath::Max(Estimate.RequiredFromStart, Estimate.Spent + 1);
	return Estimate;
}

FExplorationView FKnowledgeExploration::BuildView(
	const FFactionInstanceState& Self,
	const TConstArrayView<float> CuriosityByDay,
	const TSet<FName>& Presences,
	const FDiscoveryLedger* Effort,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	TConstArrayView<TObjectPtr<UNeedDefinition>> Needs,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	TConstArrayView<const UActionDefinition*> UsableActions
)
{
	using namespace LivingWorldExploration;

	FExplorationView View;
	View.Curiosity = CuriosityByDay.IsEmpty() ? 0.f : CuriosityByDay[0];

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
		Entry.DesiredCoverage = Need->DesiredCoverageRatio;
		Entry.BaseScoreScale = Need->NeedScoreScale;
		Entry.ScoreScaleMultipliers = { GetScoreScaleMultiplier(Need, View.Curiosity) };
		for (int32 Ahead = 1; Ahead < CuriosityByDay.Num(); ++Ahead)
		{
			Entry.ScoreScaleMultipliers.Add(GetScoreScaleMultiplier(Need, CuriosityByDay[Ahead]));
		}

		for (const FCoverageTerm& Term : Need->KnowledgeTerms)
		{
			Entry.Terms.Add({
				Term.Mode,
				Term.Mode == ECoverageMode::Identified ? FKnowledgeModel::FactionIdentityFactId : Term.FactId,
				Term.Weight });
		}
	}

	if (View.Needs.IsEmpty())
	{
		return View;
	}

	// A survey under way counts as a method too: the faction is doing something
	// about the need, even if it could not start another one today.
	TArray<const UActionDefinition*> Surveys;
	TArray<const UActionDefinition*> Visits;
	bool bVisiting = false;

	for (const UActionDefinition* Action : UsableActions)
	{
		(SeeksSomebody(Action) ? Visits : Surveys).Add(Action);
	}

	for (const FActiveFactionAction& Active : Self.ActiveActions)
	{
		const UActionDefinition* Action = Active.KnowledgeJob.IsSet() ? FindAction(Actions, Active.ActionId) : nullptr;

		if (Action && SeeksSomebody(Action))
		{
			// Counted for its own subject only, see FindTargets.
			bVisiting = true;
		}
		else if (Action)
		{
			Surveys.AddUnique(Action);
		}
	}

	bVisiting |= !Visits.IsEmpty();

	if (Surveys.IsEmpty() && !bVisiting)
	{
		return View;
	}

	// As far as the method with the longest reach. 0 is no limit.
	auto GetReach = [](TConstArrayView<const UActionDefinition*> Methods, TOptional<float> Reach)
	{
		for (const UActionDefinition* Method : Methods)
		{
			const FKnowledgeEffect& Effect = Method->KnowledgeEffect;

			if (Effect.Access == EScoutAccess::Route)
			{
				Reach = !Reach ? Effect.MaxRouteCost
					: *Reach <= 0.f || Effect.MaxRouteCost <= 0.f ? 0.f : FMath::Max(*Reach, Effect.MaxRouteCost);
			}
		}

		return Reach;
	};

	// One search serves both. A shorter reach finds the same ways, only fewer.
	const TOptional<float> SurveyReach = GetReach(Surveys, {});
	const TOptional<float> LongestReach = GetReach(Visits, SurveyReach);
	const FRouteSearch Search(
		Self.Knowledge, LongestReach ? Presences : TSet<FName>(), LongestReach.Get(0.f));
	View.Presences = Presences;

	for (const TPair<FName, FRouteSearch::FReached>& Reached : Search.Reached)
	{
		if (const FKnowledgeReport* Exits =
			Self.Knowledge.Claims.Find(MakeSiteKey(Reached.Key, FKnowledgeModel::SiteExitsFactId)))
		{
			View.KnownExits.Add(Reached.Key, Exits->Value.Routes);
		}

		if (SurveyReach && IsWithinRouteLimit(Reached.Value.Cost, *SurveyReach))
		{
			FFrontierSite& Site = View.Sites.AddDefaulted_GetRef();
			Site.SiteId = Reached.Key;
			Site.RouteCost = Reached.Value.Cost;
			Site.Hops = Reached.Value.Hops;
		}
	}

	if (bVisiting)
	{
		View.Targets = FindTargets(Self, Effort, Settings, Day, Actions, Visits, Search);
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
		if (Active.KnowledgeJob.IsSet() && !Active.KnowledgeJob.SeeksSomebody() &&
			View.FindSite(Active.KnowledgeJob.SiteId) == INDEX_NONE)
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
	}

	return View;
}

void FKnowledgeExploration::GetCoverage(
	const FExplorationView& View,
	const FExplorationNeed& Need,
	const FProjectedKnowledge& Progress,
	const int32 ForecastDay,
	double& OutKnown,
	double& OutReachable
)
{
	using namespace LivingWorldExploration;

	OutKnown = 0.0;
	OutReachable = 0.0;

	for (const FExplorationTerm& Term : Need.Terms)
	{
		if (Term.Mode == ECoverageMode::Surveyed)
		{
			OutKnown += Term.Weight * GetTotalCredit(View, Progress.Surveys);
			OutReachable += Term.Weight * View.Sites.Num();
			continue;
		}

		for (int32 Index = 0; Index < View.Targets.Num(); ++Index)
		{
			const FReadingTarget& Target = View.Targets[Index];

			if (Target.FactId != Term.FactId)
			{
				continue;
			}

			const FOutlook Outlook = GetOutlook(Target, FindExpected(Progress, Index), ForecastDay);

			if (Term.Mode != ECoverageMode::Freshness)
			{
				OutKnown += Term.Weight * (Outlook.bHasReading ? 1.0 : Outlook.PartDone);
				OutReachable += Term.Weight;
			}
			else if (Outlook.bHasReading)
			{
				// Work half done is worth half of what the report would add.
				OutKnown += Term.Weight * (Outlook.Confidence +
					Outlook.PartDone * FMath::Max(0.0, Target.BestReliability - Outlook.Confidence));
				OutReachable += Term.Weight;
			}
		}
	}
}

void FKnowledgeExploration::WriteCoverage(
	const FExplorationView& View,
	const FProjectedKnowledge& Progress,
	const int32 ForecastDay,
	TArray<FResourceState>& Resources
)
{
	for (const FExplorationNeed& Need : View.Needs)
	{
		double Known = 0.0;
		double Reachable = 0.0;
		GetCoverage(View, Need, Progress, ForecastDay, Known, Reachable);

		for (FResourceState& Resource : Resources)
		{
			if (Resource.ResourceId == Need.KnownResourceId)
			{
				Resource.CurrentAmount = static_cast<float>(Known);
			}
			else if (Resource.ResourceId == Need.ReachableResourceId)
			{
				Resource.CurrentAmount = static_cast<float>(Reachable);
			}
		}
	}
}

namespace LivingWorldExploration
{
	static bool ChooseSurvey(
		const FExplorationView& View,
		const FProjectedKnowledge& Completed,
		const int32 ForecastDay,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		const FKnowledgeEffect& Effect,
		FKnowledgeJob& OutJob
	)
	{
		if (View.OpenSites.IsEmpty())
		{
			return false;
		}

		const double Wanted = GetWantedSites(View, Completed, ForecastDay);
		int32 BestIndex = INDEX_NONE;
		double BestGain = SmallCredit;

		// Every need falls as more is known, so the site with the larger gain is the
		// better one for all of them. Beyond what is wanted, more gains nothing.
		for (const int32 SiteIndex : View.OpenSites)
		{
			const FFrontierSite& Site = View.Sites[SiteIndex];

			// Nearest first, so everything after this is out of reach as well.
			if (!FKnowledgeExploration::IsWithinRouteLimit(Site.RouteCost, Effect.MaxRouteCost))
			{
				break;
			}

			FKnowledgeJob Job;
			Job.SiteId = Site.SiteId;

			if (IsBooked(ActiveActions, Job))
			{
				continue;
			}

			const int32 Added = GetAddedEffort(Completed.Surveys, SiteIndex);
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

	/** What the job would relieve on the morning it reports, beyond all other work under way. */
	static double GetVisitGain(
		const FExplorationView& View,
		const FProjectedKnowledge& Completed,
		const int32 ForecastDay,
		const UActionDefinition& Action,
		const FKnowledgeJob& Job
	)
	{
		const int32 ReportDay = ForecastDay + FMath::Max(1, Action.DurationDays);
		FProjectedKnowledge After = Completed;
		FKnowledgeExploration::AddProgress(View, Action, Job, ReportDay, After);
		return GetPressure(View, Completed, ReportDay) - GetPressure(View, After, ReportDay);
	}

	static bool ChooseVisit(
		const FExplorationView& View,
		const FProjectedKnowledge& Completed,
		const int32 ForecastDay,
		TConstArrayView<FActiveFactionAction> ActiveActions,
		const UActionDefinition& Action,
		FKnowledgeJob& OutJob
	)
	{
		const FKnowledgeEffect& Effect = Action.KnowledgeEffect;
		double BestGain = SmallCredit;
		double BestCost = 0.0;
		bool bFound = false;

		for (const FReadingTarget& Target : View.Targets)
		{
			// Areas are sorted too, so the first one is the nearest.
			const FBelievedArea* Area = Target.FactId == FKnowledgeExploration::GetSoughtFact(Effect)
				? Target.Areas.FindByPredicate(
					[&Effect](const FBelievedArea& Candidate) { return CanLookAt(Candidate, Effect); })
				: nullptr;

			if (!Area)
			{
				continue;
			}

			FKnowledgeJob Job;
			Job.SiteId = Area->SiteId;
			Job.SubjectId = Target.SubjectId;
			Job.FactId = Target.FactId;

			if (IsBooked(ActiveActions, Job))
			{
				continue;
			}

			const double Gain = GetVisitGain(View, Completed, ForecastDay, Action, Job);
			const double Cost = Effect.Access == EScoutAccess::Remote ? 0.0 : Area->RouteCost;

			if (Gain > BestGain + (bFound ? SmallCredit : 0.0) ||
				(bFound && Gain >= BestGain - SmallCredit && Cost < BestCost))
			{
				bFound = true;
				BestGain = Gain;
				BestCost = Cost;
				OutJob = Job;
				OutJob.Route = Effect.Access == EScoutAccess::Remote ? TArray<FName>{ Area->SiteId } : Area->Route;
			}
		}

		return bFound;
	}
}

bool FKnowledgeExploration::ChooseJob(
	const FExplorationView& View,
	const FProjectedKnowledge& Progress,
	const int32 ForecastDay,
	TConstArrayView<FActiveFactionAction> ActiveActions,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	const UActionDefinition& Action,
	FKnowledgeJob& OutJob
)
{
	using namespace LivingWorldExploration;

	OutJob = FKnowledgeJob();

	if (SeeksSomebody(&Action) ? View.Targets.IsEmpty() : View.OpenSites.IsEmpty())
	{
		return false;
	}

	const FProjectedKnowledge Completed = CompleteActiveWork(View, Progress, ForecastDay, ActiveActions, Actions);
	return SeeksSomebody(&Action)
		? ChooseVisit(View, Completed, ForecastDay, ActiveActions, Action, OutJob)
		: ChooseSurvey(View, Completed, ForecastDay, ActiveActions, Action.KnowledgeEffect, OutJob);
}

bool FKnowledgeExploration::IsJobUseful(
	const FExplorationView& View,
	const FProjectedKnowledge& Progress,
	const int32 ForecastDay,
	TConstArrayView<FActiveFactionAction> ActiveActions,
	TConstArrayView<TObjectPtr<UActionDefinition>> Actions,
	const UActionDefinition& Action,
	const FKnowledgeJob& Job,
	FString& OutReason
)
{
	using namespace LivingWorldExploration;

	const FString SiteName = Job.SiteId.ToString();
	const FKnowledgeEffect& Effect = Action.KnowledgeEffect;

	if (!Job.IsSet() || Job.Route.IsEmpty() || Job.Route.Last() != Job.SiteId || Job.FactId != GetSoughtFact(Effect))
	{
		OutReason = TEXT("it has nothing to look at");
		return false;
	}

	const FString SubjectName = Job.SubjectId.IsNone()
		? FString::Printf(TEXT("whoever is at %s"), *SiteName) : Job.SubjectId.ToString();

	const bool bContact = Effect.Mode == EKnowledgeMode::Contact;

	if (IsBooked(ActiveActions, Job))
	{
		OutReason = Job.SeeksSomebody()
			? FString::Printf(TEXT("%s is already being %s"), *SubjectName, bContact ? TEXT("contacted") : TEXT("investigated"))
			: FString::Printf(TEXT("%s is already being surveyed"), *SiteName);
		return false;
	}

	if (Job.SeeksSomebody())
	{
		const int32 TargetIndex = FindTarget(View, Job);

		if (TargetIndex == INDEX_NONE || !View.Targets[TargetIndex].Areas.ContainsByPredicate(
			[&Job](const FBelievedArea& Area) { return Area.SiteId == Job.SiteId; }))
		{
			OutReason = FString::Printf(TEXT("%s is no longer believed to be at %s"), *SubjectName, *SiteName);
			return false;
		}
	}

	const int32 SiteIndex = View.FindSite(Job.SiteId);

	if ((!Job.SeeksSomebody() && SiteIndex == INDEX_NONE) ||
		(Effect.Access == EScoutAccess::Route && !IsRouteBelieved(View, Job, Effect.MaxRouteCost)))
	{
		OutReason = FString::Printf(TEXT("the planned way to %s is no longer open as far as is known"), *SiteName);
		return false;
	}

	const FProjectedKnowledge Completed = CompleteActiveWork(View, Progress, ForecastDay, ActiveActions, Actions);

	if (Job.SeeksSomebody())
	{
		if (GetVisitGain(View, Completed, ForecastDay, Action, Job) <= SmallCredit)
		{
			OutReason = FString::Printf(TEXT("there is nothing left to learn from %s %s"),
				bContact ? TEXT("contacting") : TEXT("investigating"), *SubjectName);
			return false;
		}
	}
	else if (
		View.Sites[SiteIndex].GetCredit(GetAddedEffort(Completed.Surveys, SiteIndex)) >= 1.0 ||
		GetWantedSites(View, Completed, ForecastDay) <= SmallCredit
	)
	{
		OutReason = FString::Printf(TEXT("there is nothing left to learn from surveying %s"), *SiteName);
		return false;
	}

	return true;
}

void FKnowledgeExploration::AddProgress(
	const FExplorationView& View,
	const UActionDefinition& Action,
	const FKnowledgeJob& Job,
	const int32 ReportDay,
	FProjectedKnowledge& InOutProgress
)
{
	using namespace LivingWorldExploration;

	const FKnowledgeEffect& Effect = Action.KnowledgeEffect;

	if (!Job.SeeksSomebody())
	{
		const int32 SiteIndex = View.FindSite(Job.SiteId);

		if (SiteIndex == INDEX_NONE)
		{
			return;
		}

		FProjectedSurvey* Entry = InOutProgress.Surveys.FindByPredicate(
			[SiteIndex](const FProjectedSurvey& Candidate) { return Candidate.FrontierIndex == SiteIndex; });

		if (!Entry)
		{
			Entry = &InOutProgress.Surveys.AddDefaulted_GetRef();
			Entry->FrontierIndex = SiteIndex;
		}

		Entry->AddedEffort += Effect.DiscoveryEffort;
		return;
	}

	const int32 TargetIndex = FindTarget(View, Job);

	if (TargetIndex == INDEX_NONE)
	{
		return;
	}

	const FReadingTarget& Target = View.Targets[TargetIndex];
	FProjectedReading* Entry = InOutProgress.Readings.FindByPredicate(
		[TargetIndex](const FProjectedReading& Candidate) { return Candidate.TargetIndex == TargetIndex; });

	if (!Entry)
	{
		Entry = &InOutProgress.Readings.AddDefaulted_GetRef();
		Entry->TargetIndex = TargetIndex;
	}

	const bool bReported = Entry->ReportDay != INDEX_NONE;
	const int32 Spent = (bReported ? 0 : Target.Spent) + Entry->AddedEffort + Effect.DiscoveryEffort;

	if (Spent < (bReported ? Target.RequiredAfterwards : Target.Required))
	{
		Entry->AddedEffort += Effect.DiscoveryEffort;
		return;
	}

	// The better of two expected reports counts, as it will in the book.
	Entry->AddedEffort = 0;

	if (!bReported || Effect.Reliability >=
		Decay(Entry->Reliability, ReportDay - Entry->ReportDay, Target.HalfLifeDays))
	{
		Entry->ReportDay = ReportDay;
		Entry->Reliability = Effect.Reliability;
	}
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
		if (IsKnowledgeAction(Action) && !ValidateKnowledgeAction(*Action, Definitions, Problem))
		{
			OutError = FString::Printf(TEXT("Knowledge action '%s' %s"), *Action->ActionId.ToString(), *Problem);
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
