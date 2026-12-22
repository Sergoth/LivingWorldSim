#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/EvaluationRuleDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"
#include "Simulation/KnowledgeIdentity.h"
#include "Simulation/KnowledgeModel.h"
#include "Simulation/KnowledgeObservation.h"
#include "Simulation/ScenarioModel.h"
#include "Tests/LivingWorldTestFixtures.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// A small transient world for knowledge tests, because the starts of
// FiveRegionTest are too far apart to meet.

namespace LivingWorldKnowledgeTestWorld
{
	template <typename TDefinition>
	TDefinition* NewDefinition()
	{
		return NewObject<TDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	}

	inline FFactKey SiteKey(FName SiteId, FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::SiteSubjectKind;
		Key.Subject.Id = SiteId;
		Key.FactId = FactId;
		return Key;
	}

	inline FFactKey FactionKey(FName FactionId, FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = FactionId;
		Key.FactId = FactId;
		return Key;
	}

	/** A small authored world staged through the real scenario code. */
	struct FWorld
	{
		TStrongObjectPtr<UStatDefinition> Sight{ NewDefinition<UStatDefinition>() };
		TStrongObjectPtr<UResourceDefinition> Strength{ NewDefinition<UResourceDefinition>() };
		TStrongObjectPtr<UUnitDefinition> Crew{ NewDefinition<UUnitDefinition>() };
		TStrongObjectPtr<UUnitDefinition> Scout{ NewDefinition<UUnitDefinition>() };
		TStrongObjectPtr<UWorldGeographyDefinition> Geography{ NewDefinition<UWorldGeographyDefinition>() };
		TStrongObjectPtr<UScenarioDefinition> Scenario{ NewDefinition<UScenarioDefinition>() };
		TArray<TObjectPtr<UResourceDefinition>> Resources;
		TArray<TObjectPtr<UUnitDefinition>> Units;
		TArray<TObjectPtr<UStatDefinition>> Stats;
		TArray<TObjectPtr<UEvaluationRuleDefinition>> Rules;
		TArray<FLivingWorldDefinitionDiagnostic> Diagnostics;
		FLivingWorldSimulationState State;

		/** Everybody starts out knowing everybody by name. Off: they are strangers until a contact. */
		bool bAcquainted = false;

		explicit FWorld(const TArray<FName>& SiteIds)
		{
			Sight->StatId = TEXT("Sight");
			Strength->ResourceId = TEXT("Strength");
			Crew->UnitTypeId = TEXT("Crew");
			Scout->UnitTypeId = TEXT("Scout");
			SetScoutSight(1.f);
			Resources = { Strength.Get() };
			Units = { Crew.Get(), Scout.Get() };
			Stats = { Sight.Get() };

			FDistrictDefinition District;
			District.DistrictId = TEXT("District.Observation");
			District.DisplayName = FText::FromString(TEXT("Observation District"));
			for (const FName& SiteId : SiteIds)
			{
				FSiteDefinition Site;
				Site.SiteId = SiteId;
				Site.DisplayName = FText::FromName(SiteId);
				District.Sites.Add(Site);
			}
			FRegionDefinition Region;
			Region.RegionId = TEXT("Region.Observation");
			Region.DisplayName = FText::FromString(TEXT("Observation Region"));
			Region.Districts.Add(District);
			Geography->Geography.WorldId = TEXT("World.Observation");
			Geography->Geography.DisplayName = FText::FromString(TEXT("Observation World"));
			Geography->Geography.Regions.Add(Region);

			Scenario->AuthoredGeography = Geography.Get();
			Scenario->bEnableKnowledge = true;
			Scenario->Knowledge.SightStat = Sight.Get();
			// Meeting is tested on its own. Elsewhere only a shared site is a contact.
			Scenario->Knowledge.ContactCost = 0.f;
		}

		void SetScoutSight(float Value) const
		{
			FStatValue Stat;
			Stat.Stat = Sight.Get();
			Stat.Value = Value;
			Scout->UnitStats = { Stat };
		}

		void Connect(FName From, FName To, float Cost = 1.f, bool bBidirectional = true) const
		{
			FSiteConnectionDefinition Connection;
			Connection.FromSiteId = From;
			Connection.ToSiteId = To;
			Connection.TravelCost = Cost;
			Connection.bBidirectional = bBidirectional;
			Geography->Geography.SiteConnections.Add(Connection);
		}

		FScenarioFactionStart& AddFaction(FName FactionId, FName SiteId, bool bClaims, UUnitDefinition* Unit = nullptr) const
		{
			FScenarioFactionStart& Start = Scenario->FactionStarts.AddDefaulted_GetRef();
			Start.FactionId = FactionId;
			Start.FactionType = TEXT("Test");
			Start.FactionName = FactionId.ToString();
			Start.StartingSiteId = SiteId;
			Start.bClaimsStartingSite = bClaims;
			if (Unit)
			{
				FScenarioUnitStart UnitStart;
				UnitStart.UnitDefinition = Unit;
				UnitStart.StartingCount = 3.f;
				Start.StartingUnits.Add(UnitStart);
			}
			return Start;
		}

		static void Guard(FScenarioFactionStart& Start, FName FactId, EInformationControl Control)
		{
			FInformationControlOverride Override;
			Override.FactId = FactId;
			Override.InformationControl = Control;
			Start.InformationControls.Add(Override);
		}

		static void Hide(FScenarioFactionStart& Start, EInformationControl Control)
		{
			Guard(Start, FKnowledgeModel::SitePresenceFactId, Control);
		}

		/** Lets a faction know others by name from the start, the way an author does it. */
		static void Introduce(FScenarioFactionStart& Start, const TArray<FName>& Others)
		{
			for (const FName& OtherId : Others)
			{
				if (OtherId != Start.FactionId)
				{
					FKnowledgeSeed Seed;
					Seed.Key = FactionKey(OtherId, FKnowledgeModel::FactionExistsFactId);
					Seed.Value.Kind = EFactValue::Bool;
					Seed.Value.bValue = true;
					Start.StartingReports.Add(Seed);
				}
			}
		}

		void IntroduceEverybody() const
		{
			TArray<FName> Ids;
			for (const FScenarioFactionStart& Start : Scenario->FactionStarts)
			{
				Ids.Add(Start.FactionId);
			}
			for (FScenarioFactionStart& Start : Scenario->FactionStarts)
			{
				Introduce(Start, Ids);
			}
		}

		/** Stages day zero. */
		bool Start()
		{
			const TGuardValue<TArray<FScenarioFactionStart>> Unchanged(Scenario->FactionStarts, Scenario->FactionStarts);
			if (bAcquainted)
			{
				IntroduceEverybody();
			}
			FScenarioStagingDefinitions Definitions;
			Definitions.Resources = Resources;
			Definitions.Units = Units;
			Definitions.Stats = Stats;
			Definitions.EvaluationRules = Rules;
			State = FLivingWorldSimulationState();
			Diagnostics.Reset();
			int32 Claims = 0;
			return FScenarioModel::StageScenarioState(*Scenario, Definitions, State, Claims, Diagnostics);
		}

		void NextDay()
		{
			++State.SimulatedDayCount;
			FKnowledgeObservation::ObserveDay(Units, Stats, State);
		}

		FFactionInstanceState& Faction(FName FactionId)
		{
			return *State.Factions.FindByPredicate(
				[FactionId](const FFactionInstanceState& Candidate) { return Candidate.FactionId == FactionId; });
		}

		/** What the observer calls a faction: its name, a stand-in, or None if it never saw it. */
		FName NameOf(FName ObserverId, FName FactionId)
		{
			if (KnowsFaction(ObserverId, FactionId))
			{
				return FactionId;
			}
			const FUnknownGroups* Groups = State.Knowledge.UnknownGroupsByObserver.Find(ObserverId);
			return Groups ? Groups->StandInByFaction.FindRef(FactionId) : NAME_None;
		}

		const FKnowledgeReport* Find(FName ObserverId, const FFactKey& Key)
		{
			return Faction(ObserverId).Knowledge.Claims.Find(Key);
		}

		bool KnowsSite(FName ObserverId, FName SiteId, FName FactId)
		{
			return Find(ObserverId, SiteKey(SiteId, FactId)) != nullptr;
		}

		bool KnowsFaction(FName ObserverId, FName SubjectId, FName FactId = FKnowledgeModel::FactionExistsFactId)
		{
			return Find(ObserverId, FactionKey(SubjectId, FactId)) != nullptr;
		}

		/** Comma-separated destinations, or "?" when the exits are unknown. */
		FString Exits(FName ObserverId, FName SiteId)
		{
			const FKnowledgeReport* Report = Find(ObserverId, SiteKey(SiteId, FKnowledgeModel::SiteExitsFactId));
			if (!Report)
			{
				return TEXT("?");
			}
			TArray<FString> Names;
			for (const FKnownRoute& Route : Report->Value.Routes)
			{
				Names.Add(Route.ToSiteId.ToString());
			}
			return FString::Join(Names, TEXT(","));
		}

		/** Site at which the subject was recognised, or None. */
		FName SightedAt(FName ObserverId, FName SubjectId)
		{
			const FKnowledgeReport* Report = Find(ObserverId, FactionKey(SubjectId, FKnowledgeModel::FactionSightingFactId));
			return Report ? Report->Value.Entity.Id : NAME_None;
		}

		/** Everything a faction can read about others, in a fixed order. */
		FString ReadBook(FName ObserverId)
		{
			FFactionInstanceState BookOnly;
			BookOnly.Knowledge = Faction(ObserverId).Knowledge;
			return FLivingWorldPlannerTestFixture::FingerprintFaction(BookOnly);
		}
	};
}

#endif
