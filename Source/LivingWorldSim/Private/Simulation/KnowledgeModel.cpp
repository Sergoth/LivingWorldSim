#include "Simulation/KnowledgeModel.h"

#include "Data/EvaluationRuleDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/StatDefinition.h"
#include "Simulation/KnowledgeIdentity.h"
#include "Simulation/UnitModel.h"

#include <cmath>

const FName FKnowledgeModel::FactionSubjectKind(TEXT("Faction"));
const FName FKnowledgeModel::FactionExistsFactId(TEXT("Faction.Exists"));
const FName FKnowledgeModel::FactionTagsFactId(TEXT("Faction.Tags"));
const FName FKnowledgeModel::FactionIdentityFactId(TEXT("Faction.Identity"));
const FName FKnowledgeModel::FactionSightingFactId(TEXT("Faction.Sighting"));
const FName FKnowledgeModel::SiteSubjectKind(TEXT("Site"));
const FName FKnowledgeModel::SiteExistsFactId(TEXT("Site.Exists"));
const FName FKnowledgeModel::SiteExitsFactId(TEXT("Site.Exits"));
const FName FKnowledgeModel::SiteOwnerFactId(TEXT("Site.Owner"));
const FName FKnowledgeModel::SitePresenceFactId(TEXT("Site.Presence"));

namespace LivingWorldKnowledge
{
	static const TCHAR* const MetricPrefix = TEXT("Metric.");
	constexpr float DefaultMetricHalfLifeDays = 4.f;
	constexpr float DefaultOwnerHalfLifeDays = 10.f;

	/** Units move, so where somebody was seen goes out of date quickly. */
	constexpr float DefaultSightingHalfLifeDays = 2.f;

	/** Prefixes the simulation owns. A designer fact may not start with one. */
	static const TCHAR* const ReservedPrefixes[] = {
		TEXT("Metric."), TEXT("Faction."), TEXT("Site.") };

	static bool FindBuiltInPolicy(const FName FactId, FKnowledgeFactPolicy& OutPolicy)
	{
		OutPolicy = FKnowledgeFactPolicy();
		OutPolicy.SubjectKind = FKnowledgeModel::FactionSubjectKind;

		if (FactId == FKnowledgeModel::FactionExistsFactId)
		{
			OutPolicy.ValueKind = EFactValue::Bool;
			OutPolicy.InformationControl = EInformationControl::Public;
			return true;
		}

		if (FactId == FKnowledgeModel::FactionTagsFactId)
		{
			OutPolicy.ValueKind = EFactValue::Tags;
			return true;
		}

		if (FactId == FKnowledgeModel::FactionSightingFactId)
		{
			OutPolicy.ValueKind = EFactValue::Entity;
			OutPolicy.HalfLifeDays = DefaultSightingHalfLifeDays;
			return true;
		}

		const bool bExits = FactId == FKnowledgeModel::SiteExitsFactId;
		const bool bOwner = FactId == FKnowledgeModel::SiteOwnerFactId;
		const bool bPresence = FactId == FKnowledgeModel::SitePresenceFactId;

		if (bExits || bOwner || bPresence || FactId == FKnowledgeModel::SiteExistsFactId)
		{
			OutPolicy.SubjectKind = FKnowledgeModel::SiteSubjectKind;
			OutPolicy.ValueKind = bExits
				? EFactValue::Routes
				: bOwner ? EFactValue::Entity : EFactValue::Bool;
			OutPolicy.HalfLifeDays = bOwner
				? DefaultOwnerHalfLifeDays
				: bPresence ? DefaultSightingHalfLifeDays : 0.f;
			OutPolicy.InformationControl = EInformationControl::Public;
			return true;
		}

		if (FactId.ToString().StartsWith(MetricPrefix))
		{
			OutPolicy.ValueKind = EFactValue::Number;
			OutPolicy.HalfLifeDays = DefaultMetricHalfLifeDays;
			return true;
		}

		return false;
	}

	/** Pure existence. Everything else a faction can know refers to these. */
	static bool IsIdentityFact(const FName FactId)
	{
		return FactId == FKnowledgeModel::FactionExistsFactId ||
			FactId == FKnowledgeModel::SiteExistsFactId;
	}

	/**
	 * Bool facts an author may only claim to be true. An investigation may report that
	 * nobody is at a site any more, but only to take back a report that somebody was.
	 */
	static bool IsPositiveOnlyFact(const FName FactId)
	{
		return IsIdentityFact(FactId) || FactId == FKnowledgeModel::SitePresenceFactId;
	}

	/** Canonical text of the active payload, for order-independent tie-breaks. */
	static FString DescribeValue(const FFactValue& Value)
	{
		switch (Value.Kind)
		{
		case EFactValue::Bool:
			return Value.bValue ? TEXT("true") : TEXT("false");

		case EFactValue::Tags:
		{
			TArray<FString> Names;

			for (const FGameplayTag& Tag : Value.Tags)
			{
				Names.Add(Tag.ToString());
			}

			Names.Sort();
			return FString::Join(Names, TEXT(","));
		}

		case EFactValue::Entity:
			return Value.Entity.Kind.ToString() + TEXT(":") + Value.Entity.Id.ToString();

		case EFactValue::Routes:
		{
			TArray<FString> Routes;

			for (const FKnownRoute& Route : Value.Routes)
			{
				Routes.Add(FString::Printf(TEXT("%s=%.9g"), *Route.ToSiteId.ToString(), Route.Cost));
			}

			Routes.Sort();
			return FString::Join(Routes, TEXT(","));
		}

		default:
			return FString::Printf(TEXT("%.9g"), Value.Number);
		}
	}

	static bool HasSameValue(const FFactValue& Left, const FFactValue& Right)
	{
		if (Left.Kind != Right.Kind)
		{
			return false;
		}

		switch (Left.Kind)
		{
		case EFactValue::Number:
			return Left.Number == Right.Number;

		case EFactValue::Bool:
			return Left.bValue == Right.bValue;

		case EFactValue::Entity:
			return Left.Entity == Right.Entity;

		case EFactValue::Tags:
			return Left.Tags == Right.Tags;

		default:
			// Route lists are stored sorted.
			return Left.Routes.Num() == Right.Routes.Num() && [&Left, &Right]()
			{
				for (int32 Index = 0; Index < Left.Routes.Num(); ++Index)
				{
					if (
						Left.Routes[Index].ToSiteId != Right.Routes[Index].ToSiteId ||
						Left.Routes[Index].Cost != Right.Routes[Index].Cost
					)
					{
						return false;
					}
				}

				return true;
			}();
		}
	}

	static double GetStrength(
		const FKnowledgeReport& Report,
		const float PathReliability,
		const float HalfLifeDays
	)
	{
		double Strength =
			std::log2(static_cast<double>(Report.SourceReliability)) +
			std::log2(static_cast<double>(PathReliability));

		if (HalfLifeDays > 0.f)
		{
			Strength += static_cast<double>(Report.ObservedDay) / HalfLifeDays;
		}

		return Strength;
	}

	/** Seen by the holder itself: relays and authored reports do not count. */
	static bool IsOwnObservation(const FKnowledgeReport& Report)
	{
		return Report.Hops == 0 && (
			Report.Method == EObservationMethod::Local ||
			Report.Method == EObservationMethod::Survey ||
			Report.Method == EObservationMethod::Investigation ||
			Report.Method == EObservationMethod::Contact);
	}

	/** Judged by the standing: a first-hand report is no longer one once relayed. */
	static bool IsOwnObservation(const FReportStanding& Standing)
	{
		return Standing.Hops == 0 && IsOwnObservation(*Standing.Report);
	}

	static bool IsPreferred(const FReportStanding& LeftStanding, const FReportStanding& RightStanding)
	{
		const FKnowledgeReport& Left = *LeftStanding.Report;
		const FKnowledgeReport& Right = *RightStanding.Report;

		// Compared exactly: an epsilon would make the order intransitive.
		if (LeftStanding.Strength != RightStanding.Strength)
		{
			return LeftStanding.Strength > RightStanding.Strength;
		}

		if (Left.ObservedDay != Right.ObservedDay)
		{
			return Left.ObservedDay > Right.ObservedDay;
		}

		if (LeftStanding.Hops != RightStanding.Hops)
		{
			return LeftStanding.Hops < RightStanding.Hops;
		}

		// A faction trusts its own eyes over an equally good report it was given.
		if (IsOwnObservation(LeftStanding) != IsOwnObservation(RightStanding))
		{
			return IsOwnObservation(LeftStanding);
		}

		if (Left.OriginId != Right.OriginId)
		{
			return Left.OriginId.ToString() < Right.OriginId.ToString();
		}

		if (Left.Method != Right.Method)
		{
			return static_cast<uint8>(Left.Method) < static_cast<uint8>(Right.Method);
		}

		if (LeftStanding.ViaId != RightStanding.ViaId)
		{
			return LeftStanding.ViaId.ToString() < RightStanding.ViaId.ToString();
		}

		if (!HasSameValue(Left.Value, Right.Value))
		{
			return DescribeValue(Left.Value) < DescribeValue(Right.Value);
		}

		if (Left.SourceReliability != Right.SourceReliability)
		{
			return Left.SourceReliability > Right.SourceReliability;
		}

		// The same thing seen both openly and under guard was there for all to see.
		if (Left.InformationControl != Right.InformationControl)
		{
			return Left.InformationControl < Right.InformationControl;
		}

		return LeftStanding.ReceivedDay < RightStanding.ReceivedDay;
	}

	static FKnowledgeReport SelectWinner(
		const TArray<FKnowledgeReport>& Candidates,
		const float HalfLifeDays
	)
	{
		FReportStanding Winner;

		for (const FKnowledgeReport& Candidate : Candidates)
		{
			const FReportStanding Standing(Candidate, HalfLifeDays);

			if (!Winner.Report || IsPreferred(Standing, Winner))
			{
				Winner = Standing;
			}
		}

		check(Winner.Report);
		return *Winner.Report;
	}

	static void MergeCollection(
		TMap<FFactKey, FKnowledgeReport>& Held,
		const bool bAnnouncements,
		const FKnowledgeSettings& Settings,
		TConstArrayView<FKnowledgeReport> Reports
	)
	{
		TMap<FFactKey, TArray<FKnowledgeReport>> CandidatesByKey;

		for (const FKnowledgeReport& Report : Reports)
		{
			// A report nobody trusts at all carries no information.
			if (
				(Report.Method == EObservationMethod::Broadcast) == bAnnouncements &&
				Report.SourceReliability > 0.f &&
				Report.PathReliability > 0.f
			)
			{
				CandidatesByKey.FindOrAdd(Report.Key).Add(Report);
			}
		}

		for (TPair<FFactKey, TArray<FKnowledgeReport>>& Entry : CandidatesByKey)
		{
			FKnowledgeFactPolicy Policy;

			if (!FKnowledgeModel::FindFactPolicy(Settings, Entry.Key.FactId, Policy))
			{
				continue;
			}

			if (const FKnowledgeReport* Incumbent = Held.Find(Entry.Key))
			{
				Entry.Value.Add(*Incumbent);
			}

			Held.Add(Entry.Key, SelectWinner(Entry.Value, Policy.HalfLifeDays));
		}
	}

	static FFactKey MakeFactionKey(const FName SubjectId, const FName FactId)
	{
		FFactKey Key;
		Key.Subject.Kind = FKnowledgeModel::FactionSubjectKind;
		Key.Subject.Id = SubjectId;
		Key.FactId = FactId;
		return Key;
	}

	static const FKnowledgeReport* FindFactionClaim(
		const FKnowledgeBook& Book,
		const FName SubjectId,
		const FName FactId
	)
	{
		return Book.Claims.Find(MakeFactionKey(SubjectId, FactId));
	}

	static bool PassesTagFilters(
		const UEvaluationRuleDefinition& Rule,
		const FKnowledgeBook& Book,
		const FName SubjectId
	)
	{
		if (Rule.RequiredEntityTags.IsEmpty() && Rule.ExcludedEntityTags.IsEmpty())
		{
			return true;
		}

		// An unknown classification proves neither presence nor absence.
		const FKnowledgeReport* Claim =
			FindFactionClaim(Book, SubjectId, FKnowledgeModel::FactionTagsFactId);

		return Claim &&
			Claim->Value.Tags.HasAll(Rule.RequiredEntityTags) &&
			!Claim->Value.Tags.HasAny(Rule.ExcludedEntityTags);
	}

	static bool ValidateFactRow(const FFactDefinition& Row, FString& OutError)
	{
		if (Row.FactId.IsNone() || Row.SubjectKind.IsNone())
		{
			OutError = TEXT("Knowledge.Facts contains a row without a FactId or SubjectKind.");
			return false;
		}

		const FString FactName = Row.FactId.ToString();

		if (Row.ValueKind > EFactValue::Routes)
		{
			OutError = FString::Printf(TEXT("Knowledge fact '%s' has an unknown ValueKind."), *FactName);
			return false;
		}

		if (!FMath::IsFinite(Row.HalfLifeDays) || Row.HalfLifeDays < 0.f)
		{
			OutError = FString::Printf(TEXT("Knowledge fact '%s' has an invalid HalfLifeDays."), *FactName);
			return false;
		}

		if (
			!FMath::IsFinite(Row.BroadcastReliability) ||
			Row.BroadcastReliability <= 0.f ||
			Row.BroadcastReliability > 1.f
		)
		{
			OutError = FString::Printf(
				TEXT("Knowledge fact '%s' needs a BroadcastReliability above 0 and at most 1."), *FactName);
			return false;
		}

		FKnowledgeFactPolicy BuiltIn;

		if (FindBuiltInPolicy(Row.FactId, BuiltIn))
		{
			if (Row.SubjectKind != BuiltIn.SubjectKind || Row.ValueKind != BuiltIn.ValueKind)
			{
				OutError = FString::Printf(
					TEXT("Knowledge fact '%s' is built in, so its SubjectKind and ValueKind cannot be changed."),
					*FactName);
				return false;
			}

			const bool bIdentity = IsIdentityFact(Row.FactId);

			if ((bIdentity || Row.FactId == FKnowledgeModel::SiteExitsFactId) && Row.HalfLifeDays > 0.f)
			{
				OutError = FString::Printf(TEXT("Knowledge fact '%s' cannot age."), *FactName);
				return false;
			}

			if (bIdentity && Row.bOverrideInformationControl)
			{
				OutError = FString::Printf(
					TEXT("Knowledge fact '%s' is always public, so its InformationControl cannot be changed."),
					*FactName);
				return false;
			}

			return true;
		}

		for (const TCHAR* Prefix : ReservedPrefixes)
		{
			if (FactName.StartsWith(Prefix))
			{
				OutError = FString::Printf(
					TEXT("Knowledge fact '%s' uses the reserved prefix '%s' but is not a built-in fact."),
					*FactName, Prefix);
				return false;
			}
		}

		return true;
	}

	static bool IsControlLevel(const EInformationControl Control)
	{
		return Control <= EInformationControl::TopSecret;
	}

	static bool ValidateControlRules(const FKnowledgeSettings& Settings, FString& OutError)
	{
		constexpr int32 LevelCount = static_cast<int32>(EInformationControl::TopSecret) + 1;
		int32 EffortByLevel[LevelCount] = {};
		ERelayPermission RelayByLevel[LevelCount] = {};

		for (const FControlRule& Rule : Settings.ControlRules)
		{
			if (!IsControlLevel(Rule.Class) || Rule.RequiredEffort < 1)
			{
				OutError = TEXT("Knowledge.ControlRules contains an unknown level or a RequiredEffort below 1.");
				return false;
			}

			if (Rule.Relay > ERelayPermission::Closed)
			{
				OutError = TEXT("Knowledge.ControlRules contains an unknown Relay permission.");
				return false;
			}

			int32& Effort = EffortByLevel[static_cast<int32>(Rule.Class)];

			if (Effort != 0)
			{
				OutError = TEXT("Knowledge.ControlRules contains the same level twice.");
				return false;
			}

			Effort = Rule.RequiredEffort;
			RelayByLevel[static_cast<int32>(Rule.Class)] = Rule.Relay;
		}

		for (int32 Level = 0; Level < LevelCount; ++Level)
		{
			if (EffortByLevel[Level] == 0)
			{
				OutError = TEXT("Knowledge.ControlRules needs one row for every level.");
				return false;
			}

			if (Level > 0 && EffortByLevel[Level] < EffortByLevel[Level - 1])
			{
				OutError = TEXT("Knowledge.ControlRules makes a higher level easier to discover than a lower one.");
				return false;
			}

			if (Level > 0 && RelayByLevel[Level] < RelayByLevel[Level - 1])
			{
				OutError = TEXT("Knowledge.ControlRules lets a higher level be passed on more freely than a lower one.");
				return false;
			}
		}

		return true;
	}

	static bool ValidateObservationSettings(
		const FKnowledgeSettings& Settings,
		TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
		FString& OutError
	)
	{
		if (!FMath::IsFinite(Settings.ContactCost) || Settings.ContactCost < 0.f)
		{
			OutError = TEXT("Knowledge.ContactCost must be a finite number of at least 0.");
			return false;
		}

		if (
			!FMath::IsFinite(Settings.RelayReliability) ||
			Settings.RelayReliability < 0.f ||
			Settings.RelayReliability > 1.f
		)
		{
			OutError = TEXT("Knowledge.RelayReliability must be between 0 and 1.");
			return false;
		}

		if (!IsControlLevel(Settings.IdentityControl))
		{
			OutError = TEXT("Knowledge.IdentityControl is an unknown level.");
			return false;
		}

		if (Settings.ReportsPerContact < 0 || Settings.MaxExternalKeysPerObserver < 0)
		{
			OutError = TEXT("Knowledge.ReportsPerContact and MaxExternalKeysPerObserver must be at least 0.");
			return false;
		}

		if (Settings.SightStat && (
			Settings.SightStat->StatId.IsNone() ||
			!FUnitModel::FindStatDefinition(Stats, Settings.SightStat->StatId)))
		{
			OutError = FString::Printf(
				TEXT("Knowledge.SightStat '%s' is not an active Stat."),
				*Settings.SightStat->StatId.ToString());
			return false;
		}

		return ValidateControlRules(Settings, OutError);
	}

	static bool ValidateControlOverrides(
		TConstArrayView<FInformationControlOverride> Overrides,
		const TSet<FName>& MetricFactIds,
		FString& OutError
	)
	{
		TSet<FName> Seen;

		for (const FInformationControlOverride& Override : Overrides)
		{
			const FString FactName = Override.FactId.ToString();

			if (
				Override.FactId != FKnowledgeModel::SitePresenceFactId &&
				Override.FactId != FKnowledgeModel::FactionIdentityFactId &&
				!MetricFactIds.Contains(Override.FactId)
			)
			{
				OutError = FString::Printf(
					TEXT("cannot guard '%s'. Use Site.Presence, Faction.Identity or the metric of an active Resource."), *FactName);
				return false;
			}

			if (!IsControlLevel(Override.InformationControl))
			{
				OutError = FString::Printf(TEXT("guards '%s' at an unknown level."), *FactName);
				return false;
			}

			if (Seen.Contains(Override.FactId))
			{
				OutError = FString::Printf(TEXT("guards '%s' twice."), *FactName);
				return false;
			}

			Seen.Add(Override.FactId);
		}

		return true;
	}

	static bool ValidateDisclosure(
		TConstArrayView<FMetricDisclosure> Disclosure,
		const TSet<FName>& FactionIds,
		const TSet<FName>& MetricFactIds,
		FString& OutError
	)
	{
		TSet<FName> Seen;

		for (const FMetricDisclosure& Row : Disclosure)
		{
			const FString FactName = Row.FactId.ToString();

			if (!MetricFactIds.Contains(Row.FactId))
			{
				OutError = FString::Printf(
					TEXT("names '%s', which is not the metric of an active Resource."), *FactName);
				return false;
			}

			if (Row.Mode > EDisclosure::Broadcast)
			{
				OutError = FString::Printf(TEXT("has an unknown Mode for '%s'."), *FactName);
				return false;
			}

			if (Seen.Contains(Row.FactId))
			{
				OutError = FString::Printf(TEXT("contains '%s' twice."), *FactName);
				return false;
			}

			Seen.Add(Row.FactId);
			TSet<FName> Recipients;

			for (const FName& RecipientId : Row.AuthorizedRecipients)
			{
				if (!FactionIds.Contains(RecipientId) || Recipients.Contains(RecipientId))
				{
					OutError = FString::Printf(
						TEXT("authorizes '%s' for '%s', but that faction is unknown or listed twice."),
						*RecipientId.ToString(), *FactName);
					return false;
				}

				Recipients.Add(RecipientId);
			}
		}

		return true;
	}

	/**
	 * Level of a report authored about somebody. An amount is guarded by its
	 * owner. A sighting gives away a group's place, so a group that hides guards
	 * it at least as well as its presence.
	 */
	static EInformationControl ResolveSeedControl(
		const UScenarioDefinition& Scenario,
		const FFactKey& Key
	)
	{
		TConstArrayView<FInformationControlOverride> Overrides;

		if (Key.Subject.Kind == FKnowledgeModel::FactionSubjectKind)
		{
			for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
			{
				if (Start.FactionId == Key.Subject.Id)
				{
					Overrides = Start.InformationControls;
				}
			}
		}

		const EInformationControl Control =
			FKnowledgeModel::ResolveControl(Scenario.Knowledge, Key.FactId, Overrides);

		return Key.FactId == FKnowledgeModel::FactionSightingFactId
			? FMath::Max(Control, FKnowledgeModel::ResolveControl(
				Scenario.Knowledge, FKnowledgeModel::SitePresenceFactId, Overrides))
			: Control;
	}

	/** Checks the shape of a claimed reference or route list, never its truth. */
	static bool ValidateSeedReferences(
		const FKnowledgeSeed& Seed,
		const TSet<FName>& FactionIds,
		const TSet<FName>& SiteIds,
		FString& OutError
	)
	{
		const FName FactId = Seed.Key.FactId;
		const FString FactName = FactId.ToString();

		if (Seed.Value.Kind == EFactValue::Entity)
		{
			const FSubjectRef& Entity = Seed.Value.Entity;
			const bool bOwner = FactId == FKnowledgeModel::SiteOwnerFactId;
			const bool bSighting = FactId == FKnowledgeModel::FactionSightingFactId;

			if (Entity.Id.IsNone())
			{
				// A site can be owned by nobody, but a sighting always has a place.
				if (bSighting)
				{
					OutError = FString::Printf(TEXT("about '%s' needs the site of the sighting."), *FactName);
					return false;
				}

				return true;
			}

			const bool bValid = bOwner
				? Entity.Kind == FKnowledgeModel::FactionSubjectKind && FactionIds.Contains(Entity.Id)
				: bSighting
					? Entity.Kind == FKnowledgeModel::SiteSubjectKind && SiteIds.Contains(Entity.Id)
					: !Entity.Kind.IsNone();

			if (!bValid)
			{
				OutError = FString::Printf(
					TEXT("about '%s' names '%s' of kind '%s', which it cannot refer to."),
					*FactName, *Entity.Id.ToString(), *Entity.Kind.ToString());
				return false;
			}
		}
		else if (Seed.Value.Kind == EFactValue::Routes)
		{
			TSet<FName> Destinations;

			for (const FKnownRoute& Route : Seed.Value.Routes)
			{
				if (
					Route.ToSiteId.IsNone() ||
					Route.ToSiteId == Seed.Key.Subject.Id ||
					Destinations.Contains(Route.ToSiteId) ||
					!FMath::IsFinite(Route.Cost) ||
					Route.Cost <= 0.f ||
					(FactId == FKnowledgeModel::SiteExitsFactId && !SiteIds.Contains(Route.ToSiteId))
				)
				{
					OutError = FString::Printf(
						TEXT("about '%s' has an invalid route to '%s'. Each needs a different existing site and a cost above 0."),
						*FactName, *Route.ToSiteId.ToString());
					return false;
				}

				Destinations.Add(Route.ToSiteId);
			}
		}

		return true;
	}

	/** One spelling per meaning, so equal claims always compare equal. */
	static FFactValue MakeCanonicalValue(const FFactValue& Source)
	{
		FFactValue Value = Source;

		if (Value.Entity.Id.IsNone())
		{
			Value.Entity = FSubjectRef();
		}

		Value.Routes.Sort([](const FKnownRoute& Left, const FKnownRoute& Right)
		{
			return Left.ToSiteId.ToString() < Right.ToSiteId.ToString();
		});
		return Value;
	}

	static bool ValidateSeed(
		const FKnowledgeSeed& Seed,
		const FKnowledgeSettings& Settings,
		const TSet<FName>& FactionIds,
		const TSet<FName>& SiteIds,
		const TSet<FName>& MetricFactIds,
		FString& OutError
	)
	{
		const FString FactName = Seed.Key.FactId.ToString();
		FKnowledgeFactPolicy Policy;

		if (!FKnowledgeModel::FindFactPolicy(Settings, Seed.Key.FactId, Policy))
		{
			OutError = FString::Printf(TEXT("uses unknown fact '%s'."), *FactName);
			return false;
		}

		if (FactName.StartsWith(MetricPrefix) && !MetricFactIds.Contains(Seed.Key.FactId))
		{
			OutError = FString::Printf(TEXT("uses fact '%s', but no active Resource has that ID."), *FactName);
			return false;
		}

		if (Seed.Key.Subject.Id.IsNone() || Seed.Key.Subject.Kind != Policy.SubjectKind)
		{
			OutError = FString::Printf(
				TEXT("about '%s' needs a subject of kind '%s'."),
				*FactName, *Policy.SubjectKind.ToString());
			return false;
		}

		if (
			Policy.SubjectKind == FKnowledgeModel::FactionSubjectKind &&
			!FactionIds.Contains(Seed.Key.Subject.Id)
		)
		{
			OutError = FString::Printf(
				TEXT("about '%s' names faction '%s', which the scenario does not start."),
				*FactName, *Seed.Key.Subject.Id.ToString());
			return false;
		}

		// Designer facts bring their own site vocabulary, so only built-in ones
		// have to name a site of this geography.
		FKnowledgeFactPolicy BuiltIn;

		if (
			FindBuiltInPolicy(Seed.Key.FactId, BuiltIn) &&
			BuiltIn.SubjectKind == FKnowledgeModel::SiteSubjectKind &&
			!SiteIds.Contains(Seed.Key.Subject.Id)
		)
		{
			OutError = FString::Printf(
				TEXT("about '%s' names site '%s', which the geography does not contain."),
				*FactName, *Seed.Key.Subject.Id.ToString());
			return false;
		}

		if (Seed.Value.Kind != Policy.ValueKind)
		{
			OutError = FString::Printf(TEXT("about '%s' has the wrong value kind."), *FactName);
			return false;
		}

		if (Seed.Value.Kind == EFactValue::Number && !FMath::IsFinite(Seed.Value.Number))
		{
			OutError = FString::Printf(TEXT("about '%s' has a value that is not finite."), *FactName);
			return false;
		}

		if (IsPositiveOnlyFact(Seed.Key.FactId) && !Seed.Value.bValue)
		{
			OutError = FString::Printf(
				TEXT("about '%s' must be true. Leave the report out if nothing is known."), *FactName);
			return false;
		}

		if (!ValidateSeedReferences(Seed, FactionIds, SiteIds, OutError))
		{
			return false;
		}

		if (Seed.AgeDays < 0)
		{
			OutError = FString::Printf(TEXT("about '%s' has a negative AgeDays."), *FactName);
			return false;
		}

		if (!FMath::IsFinite(Seed.Reliability) || Seed.Reliability <= 0.f || Seed.Reliability > 1.f)
		{
			OutError = FString::Printf(TEXT("about '%s' needs a Reliability above 0 and at most 1."), *FactName);
			return false;
		}

		return true;
	}

	static bool ValidateRules(
		TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
		FString& OutError
	)
	{
		TSet<FName> OutputIds;

		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (Rule && Rule->OutputResource)
			{
				OutputIds.Add(Rule->OutputResource->ResourceId);
			}
		}

		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (!Rule)
			{
				continue;
			}

			const FString RuleName = Rule->RuleId.ToString();

			if (!Rule->RequiredRelationshipTags.IsEmpty() || !Rule->ExcludedRelationshipTags.IsEmpty())
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' filters by relationship, which knowledge does not support yet."),
					*RuleName);
				return false;
			}

			if (!FMath::IsFinite(Rule->UnknownMetricPrior))
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' has an UnknownMetricPrior that is not finite."), *RuleName);
				return false;
			}

			// A belief about somebody else's belief would feed back on itself.
			if (Rule->MetricDefinition && OutputIds.Contains(Rule->MetricDefinition->ResourceId))
			{
				OutError = FString::Printf(
					TEXT("Evaluation rule '%s' reads '%s', which is itself the output of an evaluation rule."),
					*RuleName, *Rule->MetricDefinition->ResourceId.ToString());
				return false;
			}
		}

		return true;
	}
}

FReportStanding::FReportStanding(const FKnowledgeReport& InReport, const float HalfLifeDays)
	: Report(&InReport)
	, Strength(LivingWorldKnowledge::GetStrength(InReport, InReport.PathReliability, HalfLifeDays))
	, Hops(InReport.Hops)
	, ViaId(InReport.ViaId)
	, ReceivedDay(InReport.ReceivedDay)
{
	// Where nothing ages, a newer look has to settle the matter itself. Counting it
	// in full does that, with the usual rule that the newer of two equals wins. As a
	// separate exception it could throw out a report whose rival was gone already,
	// so that the winner depended on which of them arrived first.
	if (HalfLifeDays <= 0.f && LivingWorldKnowledge::IsOwnObservation(InReport))
	{
		Strength = 0.0;
	}
}

FReportStanding FReportStanding::Relayed(
	const FKnowledgeReport& Original,
	const float HalfLifeDays,
	const float RelayedPathReliability,
	const FName SenderId,
	const int32 Day
)
{
	FReportStanding Result;
	Result.Report = &Original;
	Result.Strength = LivingWorldKnowledge::GetStrength(Original, RelayedPathReliability, HalfLifeDays);
	Result.Hops = Original.Hops + 1;
	Result.ViaId = SenderId;
	Result.ReceivedDay = Day;
	return Result;
}

FName FKnowledgeModel::MakeMetricFactId(const FName ResourceId)
{
	return FName(*(FString(LivingWorldKnowledge::MetricPrefix) + ResourceId.ToString()));
}

bool FKnowledgeModel::IsMetricFact(const FName FactId)
{
	return FactId.ToString().StartsWith(LivingWorldKnowledge::MetricPrefix);
}

bool FKnowledgeModel::FindFactPolicy(
	const FKnowledgeSettings& Settings,
	const FName FactId,
	FKnowledgeFactPolicy& OutPolicy
)
{
	for (const FFactDefinition& Row : Settings.Facts)
	{
		if (Row.FactId == FactId)
		{
			OutPolicy.SubjectKind = Row.SubjectKind;
			OutPolicy.ValueKind = Row.ValueKind;
			OutPolicy.HalfLifeDays = Row.HalfLifeDays;

			FKnowledgeFactPolicy BuiltIn;
			OutPolicy.bBuiltIn = LivingWorldKnowledge::FindBuiltInPolicy(FactId, BuiltIn);
			OutPolicy.BroadcastReliability = Row.BroadcastReliability;
			OutPolicy.InformationControl = Row.bOverrideInformationControl
				? Row.InformationControl
				: BuiltIn.InformationControl;
			return true;
		}
	}

	const bool bFound = LivingWorldKnowledge::FindBuiltInPolicy(FactId, OutPolicy);
	OutPolicy.bBuiltIn = bFound;
	return bFound;
}

EInformationControl FKnowledgeModel::ResolveControl(
	const FKnowledgeSettings& Settings,
	const FName FactId,
	TConstArrayView<FInformationControlOverride> ControllerOverrides
)
{
	for (const FInformationControlOverride& Override : ControllerOverrides)
	{
		if (Override.FactId == FactId)
		{
			return Override.InformationControl;
		}
	}

	if (FactId == FactionIdentityFactId)
	{
		return Settings.IdentityControl;
	}

	FKnowledgeFactPolicy Policy;
	FindFactPolicy(Settings, FactId, Policy);
	return Policy.InformationControl;
}

int32 FKnowledgeModel::GetRequiredEffort(
	const FKnowledgeSettings& Settings,
	const EInformationControl Control
)
{
	const FControlRule* Rule = Settings.ControlRules.FindByPredicate(
		[Control](const FControlRule& Candidate) { return Candidate.Class == Control; });

	// Scenario start guarantees a row. Without one, never make a secret free.
	return Rule ? FMath::Max(1, Rule->RequiredEffort) : static_cast<int32>(Control) + 1;
}

ERelayPermission FKnowledgeModel::GetRelayPermission(
	const FKnowledgeSettings& Settings,
	const EInformationControl Control
)
{
	const FControlRule* Rule = Settings.ControlRules.FindByPredicate(
		[Control](const FControlRule& Candidate) { return Candidate.Class == Control; });

	// Scenario start guarantees a row. Without one, never give anything away.
	return Rule ? Rule->Relay : ERelayPermission::Closed;
}

void FKnowledgeModel::AppendImpliedIdentities(
	const FKnowledgeReport& Report,
	const FName HolderId,
	TArray<FKnowledgeReport>& InOutReports
)
{
	// Copied first: Report may be an element of the array that is about to grow.
	const FKnowledgeReport Parent = Report;

	auto AddExistence = [&Parent, HolderId, &InOutReports](const FName Kind, const FName Id)
	{
		const bool bFaction = Kind == FactionSubjectKind;

		// Nobody needs a report to know that they exist themselves.
		if (Id.IsNone() || (bFaction && Id == HolderId))
		{
			return;
		}

		FKnowledgeReport& Implied = InOutReports.Add_GetRef(Parent);
		Implied.Key.Subject.Kind = Kind;
		Implied.Key.Subject.Id = Id;
		Implied.Key.FactId = bFaction ? FactionExistsFactId : SiteExistsFactId;
		Implied.Value = FFactValue();
		Implied.Value.Kind = EFactValue::Bool;
		Implied.Value.bValue = true;
	};

	const FName FactId = Parent.Key.FactId;

	if (FactId == SiteExitsFactId || FactId == SiteOwnerFactId || FactId == SitePresenceFactId)
	{
		AddExistence(SiteSubjectKind, Parent.Key.Subject.Id);
	}

	if (FactId == SiteExitsFactId)
	{
		for (const FKnownRoute& Route : Parent.Value.Routes)
		{
			AddExistence(SiteSubjectKind, Route.ToSiteId);
		}
	}
	else if (FactId == SiteOwnerFactId)
	{
		AddExistence(FactionSubjectKind, Parent.Value.Entity.Id);
	}
	else if (FactId == FactionSightingFactId)
	{
		AddExistence(FactionSubjectKind, Parent.Key.Subject.Id);
		AddExistence(SiteSubjectKind, Parent.Value.Entity.Id);
	}
}

float FKnowledgeModel::CalculateConfidence(
	const FKnowledgeReport& Report,
	const float HalfLifeDays,
	const int32 Day
)
{
	const int32 Age = FMath::Max(0, Day - Report.ObservedDay);
	const double Retention = HalfLifeDays > 0.f
		? FMath::Pow(2.0, -static_cast<double>(Age) / HalfLifeDays)
		: 1.0;

	return static_cast<float>(FMath::Clamp(
		static_cast<double>(Report.SourceReliability) * Report.PathReliability * Retention,
		0.0,
		1.0
	));
}

void FKnowledgeModel::MergeReports(
	FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	TConstArrayView<FKnowledgeReport> Reports
)
{
	using namespace LivingWorldKnowledge;

	MergeCollection(Book.Claims, false, Settings, Reports);
	MergeCollection(Book.Announcements, true, Settings, Reports);
}

bool FKnowledgeModel::WouldReplace(
	const FReportStanding& Candidate,
	const FReportStanding& Incumbent
)
{
	using namespace LivingWorldKnowledge;

	return IsPreferred(Candidate, Incumbent);
}

const FKnowledgeReport* FKnowledgeModel::FindBestReport(
	const FKnowledgeBook& Book,
	const FFactKey& Key,
	const float HalfLifeDays
)
{
	const FKnowledgeReport* Independent = Book.Claims.Find(Key);
	const FKnowledgeReport* Announced = Book.Announcements.Find(Key);

	if (!Independent || !Announced)
	{
		return Independent ? Independent : Announced;
	}

	return FReportStanding(*Announced, HalfLifeDays).Strength >
		FReportStanding(*Independent, HalfLifeDays).Strength
		? Announced
		: Independent;
}

bool FKnowledgeModel::MakeSubmittedReport(
	const FLivingWorldSimulationState& State,
	const FName ObserverId,
	const FKnowledgeSeed& Seed,
	FKnowledgeReport& OutReport,
	FString& OutError
)
{
	using namespace LivingWorldKnowledge;

	OutReport = FKnowledgeReport();
	OutError.Reset();
	const FKnowledgeSettings& Settings = State.Knowledge.Settings;

	if (!State.Knowledge.bEnabled)
	{
		OutError = TEXT("The scenario runs without knowledge, so nobody can be given a report.");
		return false;
	}

	TSet<FName> FactionIds;

	for (const FFactionInstanceState& Faction : State.Factions)
	{
		FactionIds.Add(Faction.FactionId);
	}

	if (!FactionIds.Contains(ObserverId))
	{
		OutError = FString::Printf(TEXT("There is no faction '%s' to give a report to."), *ObserverId.ToString());
		return false;
	}

	FKnowledgeFactPolicy Policy;

	if (!FindFactPolicy(Settings, Seed.Key.FactId, Policy) || Policy.bBuiltIn)
	{
		OutError = FString::Printf(
			TEXT("Fact '%s' is not one that the scenario declares. Only those can be reported from outside."),
			*Seed.Key.FactId.ToString());
		return false;
	}

	// Only built-in facts have to name a real site or resource, and those are refused
	// above, so there is nothing to compare with here.
	FString SeedError;

	if (!ValidateSeed(Seed, Settings, FactionIds, {}, {}, SeedError))
	{
		OutError = FString::Printf(TEXT("The report %s"), *SeedError);
		return false;
	}

	OutReport.Key = Seed.Key;
	OutReport.Value = MakeCanonicalValue(Seed.Value);
	OutReport.OriginId = Seed.SourceId.IsNone() ? ObserverId : Seed.SourceId;
	OutReport.ObservedDay = State.SimulatedDayCount - Seed.AgeDays;
	OutReport.SourceReliability = Seed.Reliability;
	OutReport.Method = EObservationMethod::External;
	OutReport.InformationControl = Policy.InformationControl;
	return true;
}

int32 FKnowledgeModel::LimitExternalKeys(
	FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	const int32 Day
)
{
	struct FExternal
	{
		FFactKey Key;
		FString Name;
		float Confidence = 0.f;
		int32 ObservedDay = 0;
	};

	TMap<FName, float> HalfLifeByFact;

	for (const FFactDefinition& Row : Settings.Facts)
	{
		FKnowledgeFactPolicy Policy;

		if (FindFactPolicy(Settings, Row.FactId, Policy) && !Policy.bBuiltIn)
		{
			HalfLifeByFact.Add(Row.FactId, Policy.HalfLifeDays);
		}
	}

	if (HalfLifeByFact.IsEmpty())
	{
		return 0;
	}

	TArray<FExternal> Externals;

	for (const TPair<FFactKey, FKnowledgeReport>& Claim : Book.Claims)
	{
		if (const float* HalfLife = HalfLifeByFact.Find(Claim.Key.FactId))
		{
			FExternal& External = Externals.AddDefaulted_GetRef();
			External.Key = Claim.Key;
			External.Confidence = CalculateConfidence(Claim.Value, *HalfLife, Day);
			External.ObservedDay = Claim.Value.ObservedDay;
		}
	}

	const int32 Limit = FMath::Max(0, Settings.MaxExternalKeysPerObserver);

	if (Externals.Num() <= Limit)
	{
		return 0;
	}

	for (FExternal& External : Externals)
	{
		External.Name = DescribeKey(External.Key);
	}

	Externals.Sort([](const FExternal& Left, const FExternal& Right)
	{
		if (Left.Confidence != Right.Confidence)
		{
			return Left.Confidence > Right.Confidence;
		}

		return Left.ObservedDay != Right.ObservedDay
			? Left.ObservedDay > Right.ObservedDay
			: Left.Name < Right.Name;
	});

	for (int32 Index = Limit; Index < Externals.Num(); ++Index)
	{
		Book.Claims.Remove(Externals[Index].Key);
	}

	return Externals.Num() - Limit;
}

FString FKnowledgeModel::DescribeKey(const FFactKey& Key)
{
	// Separated by a line break, which no ID contains, so no two keys look alike.
	return Key.Subject.Kind.ToString() + TEXT("\n") +
		Key.Subject.Id.ToString() + TEXT("\n") +
		Key.FactId.ToString();
}

FEvaluationEvidence FKnowledgeModel::EvaluateRule(
	const UEvaluationRuleDefinition& Rule,
	const FName ObserverId,
	const FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	TArray<FEvaluationReading>* OutReadings
)
{
	using namespace LivingWorldKnowledge;

	if (OutReadings)
	{
		OutReadings->Reset();
	}

	FEvaluationEvidence Evidence;
	const FName MetricFactId = Rule.MetricDefinition
		? MakeMetricFactId(Rule.MetricDefinition->ResourceId)
		: NAME_None;
	FKnowledgeFactPolicy MetricPolicy;
	FindFactPolicy(Settings, MetricFactId, MetricPolicy);

	// Only subjects the observer has heard of are considered. A strict rule also needs to
	// be sure that there is such a group, so an amount reported about somebody the observer
	// has no other word of does not count. Who the group is makes no difference: an unknown
	// army is an army.
	TArray<FName> Subjects;

	if (!Rule.bOnlyKnownEntities)
	{
		for (const TPair<FFactKey, FKnowledgeReport>& Announcement : Book.Announcements)
		{
			if (Announcement.Key.FactId == MetricFactId && Announcement.Key.Subject.Id != ObserverId)
			{
				Subjects.AddUnique(Announcement.Key.Subject.Id);
			}
		}
	}

	for (const TPair<FFactKey, FKnowledgeReport>& Claim : Book.Claims)
	{
		const FFactKey& Key = Claim.Key;

		if (Key.Subject.Kind != FactionSubjectKind || Key.Subject.Id == ObserverId)
		{
			continue;
		}

		const bool bConfirmed = Key.FactId == FactionExistsFactId && Claim.Value.Value.bValue;
		const bool bReported = !Rule.bOnlyKnownEntities && Key.FactId == MetricFactId;

		if (bConfirmed || bReported)
		{
			Subjects.AddUnique(Key.Subject.Id);
		}
	}

	// Sums of floats depend on their order, so the order is a fixed one.
	Subjects.Sort([](const FName& Left, const FName& Right)
	{
		return Left.ToString() < Right.ToString();
	});

	// Relationships are rejected at scenario start. Matching nobody is the safe
	// answer if a rule with such a filter ever gets here anyway.
	const bool bSupportedFilters =
		Rule.RequiredRelationshipTags.IsEmpty() && Rule.ExcludedRelationshipTags.IsEmpty();
	float Aggregate = 0.f;

	for (const FName& SubjectId : Subjects)
	{
		if (!bSupportedFilters || !PassesTagFilters(Rule, Book, SubjectId))
		{
			continue;
		}

		++Evidence.EligibleCount;
		const FKnowledgeReport* Reading =
			FindBestReport(Book, MakeFactionKey(SubjectId, MetricFactId), MetricPolicy.HalfLifeDays);

		if (!Reading)
		{
			continue;
		}

		// The less a report is trusted, the closer the estimate moves to what
		// the rule assumes about somebody it knows nothing about.
		const float Confidence = CalculateConfidence(*Reading, MetricPolicy.HalfLifeDays, Day);
		const float Estimate =
			Confidence * Reading->Value.Number +
			(1.f - Confidence) * Rule.UnknownMetricPrior;
		const bool bFirst = Evidence.ReadingCount == 0;
		++Evidence.ReadingCount;

		if (OutReadings)
		{
			OutReadings->Add({ Reading, Confidence, Estimate });
		}

		switch (Rule.AggregationMode)
		{
		case EEvaluationAggregationMode::Max:
			Aggregate = bFirst ? Estimate : FMath::Max(Aggregate, Estimate);
			break;

		case EEvaluationAggregationMode::Min:
			Aggregate = bFirst ? Estimate : FMath::Min(Aggregate, Estimate);
			break;

		default:
			Aggregate += Estimate;
			break;
		}
	}

	if (Evidence.ReadingCount == 0)
	{
		Evidence.bUsedFallback = true;
		Evidence.Raw = Rule.bUsePriorWhenEmpty
			? Rule.UnknownMetricPrior
			: Rule.MinimumOutputValue;
	}
	else
	{
		Evidence.Raw = Rule.AggregationMode == EEvaluationAggregationMode::Average
			? Aggregate / static_cast<float>(Evidence.ReadingCount)
			: Aggregate;
	}

	Evidence.bFloorRaisedResult = Rule.MinimumOutputValue > Evidence.Raw;
	Evidence.Output =
		FMath::Max(Rule.MinimumOutputValue, Evidence.Raw) * Rule.EvaluationScalar;
	return Evidence;
}

TArray<FBeliefForecastDay> FKnowledgeModel::BuildForecast(
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
	const FName ObserverId,
	const FKnowledgeBook& Book,
	const FKnowledgeSettings& Settings,
	const int32 Day,
	const int32 DaysAhead
)
{
	TArray<FBeliefForecastDay> Forecast;
	Forecast.SetNum(FMath::Max(0, DaysAhead) + 1);

	for (int32 Offset = 0; Offset < Forecast.Num(); ++Offset)
	{
		for (const UEvaluationRuleDefinition* Rule : Rules)
		{
			if (Rule && Rule->OutputResource && Rule->MetricDefinition)
			{
				Forecast[Offset].AmountByResource.Add(
					Rule->OutputResource->ResourceId,
					EvaluateRule(*Rule, ObserverId, Book, Settings, Day + Offset).Output
				);
			}
		}
	}

	return Forecast;
}

bool FKnowledgeModel::InitializeWorld(
	const UScenarioDefinition& Scenario,
	TConstArrayView<TObjectPtr<UResourceDefinition>> Resources,
	TConstArrayView<TObjectPtr<UStatDefinition>> Stats,
	TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> EvaluationRules,
	FLivingWorldSimulationState& State,
	FString& OutError
)
{
	using namespace LivingWorldKnowledge;

	OutError.Reset();
	State.Knowledge = FKnowledgeWorldState();

	if (!Scenario.bEnableKnowledge)
	{
		return true;
	}

	if (!ValidateObservationSettings(Scenario.Knowledge, Stats, OutError))
	{
		return false;
	}

	TSet<FName> MetricFactIds;

	for (const UResourceDefinition* Resource : Resources)
	{
		if (Resource)
		{
			MetricFactIds.Add(MakeMetricFactId(Resource->ResourceId));
		}
	}

	TSet<FName> SeenFactIds;

	for (const FFactDefinition& Row : Scenario.Knowledge.Facts)
	{
		if (!ValidateFactRow(Row, OutError))
		{
			return false;
		}

		if (!IsControlLevel(Row.InformationControl))
		{
			OutError = FString::Printf(
				TEXT("Knowledge fact '%s' has an unknown InformationControl."), *Row.FactId.ToString());
			return false;
		}

		if (SeenFactIds.Contains(Row.FactId))
		{
			OutError = FString::Printf(
				TEXT("Knowledge.Facts contains '%s' twice."), *Row.FactId.ToString());
			return false;
		}

		if (Row.FactId.ToString().StartsWith(MetricPrefix) && !MetricFactIds.Contains(Row.FactId))
		{
			OutError = FString::Printf(
				TEXT("Knowledge fact '%s' does not match any active Resource."), *Row.FactId.ToString());
			return false;
		}

		SeenFactIds.Add(Row.FactId);
	}

	if (!ValidateRules(EvaluationRules, OutError))
	{
		return false;
	}

	TSet<FName> FactionIds;

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		FactionIds.Add(Start.FactionId);

		if (FKnowledgeIdentity::IsStandIn(Start.FactionId))
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' has an ID like the ones that stand for unknown groups. Knowledge needs another one."),
				*Start.FactionId.ToString());
			return false;
		}
	}

	TSet<FName> SiteIds;

	for (const FSiteState& Site : State.Sites)
	{
		SiteIds.Add(Site.SiteId);
	}

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		FFactionInstanceState* Faction = State.Factions.FindByPredicate(
			[&Start](const FFactionInstanceState& Candidate)
			{
				return Candidate.FactionId == Start.FactionId;
			}
		);

		if (!Faction)
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' has no faction to give starting reports to."),
				*Start.FactionId.ToString());
			return false;
		}

		FString ControlError;

		if (!ValidateControlOverrides(Start.InformationControls, MetricFactIds, ControlError))
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' InformationControls %s"),
				*Start.FactionId.ToString(), *ControlError);
			return false;
		}

		Faction->EntityTags = Start.EntityTags;
		Faction->InformationControls = Start.InformationControls;
		Faction->BannerKey = FKnowledgeIdentity::MakeBannerKey(Start);

		if (!ValidateDisclosure(Start.Disclosure, FactionIds, MetricFactIds, ControlError))
		{
			OutError = FString::Printf(
				TEXT("FactionStart '%s' Disclosure %s"),
				*Start.FactionId.ToString(), *ControlError);
			return false;
		}

		Faction->Disclosure = Start.Disclosure;
		TArray<FKnowledgeReport> Reports;

		for (int32 Index = 0; Index < Start.StartingReports.Num(); ++Index)
		{
			const FKnowledgeSeed& Seed = Start.StartingReports[Index];
			FString SeedError;

			if (!ValidateSeed(Seed, Scenario.Knowledge, FactionIds, SiteIds, MetricFactIds, SeedError))
			{
				OutError = FString::Printf(
					TEXT("FactionStart '%s' StartingReports[%d] %s"),
					*Start.FactionId.ToString(), Index, *SeedError);
				return false;
			}

			FKnowledgeReport Report;
			Report.Key = Seed.Key;
			Report.Value = MakeCanonicalValue(Seed.Value);
			Report.OriginId = Seed.SourceId.IsNone() ? Start.FactionId : Seed.SourceId;
			Report.ObservedDay = -Seed.AgeDays;
			Report.SourceReliability = Seed.Reliability;
			Report.Method = EObservationMethod::Seed;
			Report.InformationControl = ResolveSeedControl(Scenario, Seed.Key);
			AppendImpliedIdentities(Report, Start.FactionId, Reports);
			FKnowledgeFactPolicy Policy;
			FindFactPolicy(Scenario.Knowledge, Seed.Key.FactId, Policy);

			for (const FName& NamedId :
				FKnowledgeIdentity::FindIncidentalNames(Report, FactionIds, Policy.bBuiltIn))
			{
				if (NamedId != Start.FactionId)
				{
					FKnowledgeIdentity::AppendExistence(Report, NamedId, Reports);
				}
			}

			Reports.Add(MoveTemp(Report));
		}

		Faction->Knowledge = FKnowledgeBook();
		MergeReports(Faction->Knowledge, Scenario.Knowledge, Reports);
		LimitExternalKeys(Faction->Knowledge, Scenario.Knowledge, 0);
	}

	State.Knowledge.bEnabled = true;
	State.Knowledge.Settings = Scenario.Knowledge;
	return true;
}
