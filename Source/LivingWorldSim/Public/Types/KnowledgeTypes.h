#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "KnowledgeTypes.generated.h"

class UStatDefinition;

/**
 * Which payload of an FFactValue is meaningful. Append new kinds, never reorder. Scripts
 * need another name for it, or it would collide with FFactValue.
 */
UENUM(BlueprintType, meta = (ScriptName = "FactValueKind"))
enum class EFactValue : uint8
{
	Number = 0,
	Bool = 1,
	Tags = 2,
	/** A reference to another subject. No ID means "known to be nobody". */
	Entity = 3,
	/** The complete list of ways out of a site. Empty means a known dead end. */
	Routes = 4
};

/**
 * How closely a fact is guarded. A higher level takes more discovery effort and
 * is never impossible to learn. Append new levels, never reorder.
 */
UENUM(BlueprintType)
enum class EInformationControl : uint8
{
	Public = 0,
	Restricted = 1,
	Confidential = 2,
	Secret = 3,
	TopSecret = 4
};

/**
 * Whether factions may pass a report on in ordinary conversation. Ordered from
 * least to most restrictive. Append new values, never reorder.
 */
UENUM(BlueprintType)
enum class ERelayPermission : uint8
{
	/** To anybody they meet. */
	Open = 0,
	/** Only to factions the subject has authorized for that metric. */
	AuthorizedOnly = 1,
	/** To nobody, not even an authorized faction. */
	Closed = 2
};

/** What a faction says in public about one of its own amounts. Append, never reorder. */
UENUM(BlueprintType)
enum class EDisclosure : uint8
{
	/** Says nothing. Others can still find out for themselves. */
	Private = 0,
	/** Announces the current amount to everybody it meets, every day. */
	Broadcast = 1
};

/** How the original observer learned a fact. Append new methods, never reorder. */
UENUM(BlueprintType)
enum class EObservationMethod : uint8
{
	/** Authored in the scenario start. */
	Seed = 0,
	/** Seen by the faction's own presence. */
	Local = 1,
	/** Reported by the faction's own survey of a site. */
	Survey = 2,
	/** Measured by the faction's own investigation. */
	Investigation = 3,
	/** Announced by the faction it is about. Never independent evidence. */
	Broadcast = 4,
	/** Reported by the game itself while the simulation runs. Designer facts only. */
	External = 5,
	/** Found out by getting in contact, which is how a faction learns who somebody is. */
	Contact = 6
};

/** What an action finds out when it completes. Append new modes, never reorder. */
UENUM(BlueprintType)
enum class EKnowledgeMode : uint8
{
	/** An ordinary action. */
	None = 0,
	/** Maps one site: its ways out, its owner, and whether somebody is there in the open. */
	Survey = 1,
	/**
	 * Looks closely at one site and measures one amount of the group it was sent to find.
	 * It never says who a group is that the faction does not know. Of one it does know it
	 * also finds out what kind of faction that is.
	 */
	Investigate = 2,
	/**
	 * Gets in contact with one unknown group and finds out who it is. How is up to the
	 * action: talking, fighting, questioning a prisoner and searching a camp differ only
	 * in their costs, crew, duration, effort, tags and in whether the others notice.
	 */
	Contact = 3
};

/** How an investigation or a contact gets to a site. Append new values, never reorder. */
UENUM(BlueprintType)
enum class EScoutAccess : uint8
{
	/** Along ways the faction knows, from one of its own sites. */
	Route = 0,
	/**
	 * From afar, at any site the faction already connects with its subject. Never
	 * finds out by itself where somebody is. The action's own costs pay for it.
	 */
	Remote = 1
};

/** What a knowledge need counts. Append new modes, never reorder. */
UENUM(BlueprintType)
enum class ECoverageMode : uint8
{
	/** Sites the faction knows a way to, and how many of them are surveyed. */
	Surveyed = 0,
	/** Groups it knows where to look for, and whether it ever got a report of one amount. */
	FirstReading = 1,
	/** Groups it has such a report of, and how far that can still be trusted. */
	Freshness = 2,
	/** Groups it knows where to look for, and whether it knows who they are. */
	Identified = 3
};

/**
 * What a fact is about. Holds semantic IDs only, never a pointer to the live
 * object, so remembering something gives no access to its current state.
 *
 * In a faction's book, a group whose name it does not know has the kind Faction and an ID
 * like Unknown.1. That is this faction's own word for the group: it always means the same
 * one, but another faction's Unknown.1 may be somebody else.
 */
USTRUCT(BlueprintType)
struct FSubjectRef
{
	GENERATED_BODY()

	/** Subject vocabulary. Built-in facts use Faction and Site. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FName Kind = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FName Id = NAME_None;

	bool operator==(const FSubjectRef& Other) const
	{
		return Kind == Other.Kind && Id == Other.Id;
	}

	friend uint32 GetTypeHash(const FSubjectRef& Subject)
	{
		return HashCombine(GetTypeHash(Subject.Kind), GetTypeHash(Subject.Id));
	}
};

/** One thing that can be known: a fact about a subject. */
USTRUCT(BlueprintType)
struct FFactKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FSubjectRef Subject;

	/**
	 * Built-in IDs are Site.Exists, Site.Exits, Site.Owner, Site.Presence,
	 * Faction.Exists, Faction.Tags, Faction.Sighting and Metric.<ResourceId>.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FName FactId = NAME_None;

	bool operator==(const FFactKey& Other) const
	{
		return Subject == Other.Subject && FactId == Other.FactId;
	}

	friend uint32 GetTypeHash(const FFactKey& Key)
	{
		return HashCombine(GetTypeHash(Key.Subject), GetTypeHash(Key.FactId));
	}
};

/** One way out of a site. The site it leaves from is the subject of the report. */
USTRUCT(BlueprintType)
struct FKnownRoute
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FName ToSiteId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge", meta = (ClampMin = "0.01", UIMin = "0.01"))
	float Cost = 1.f;
};

/** A claimed value. Only the payload selected by Kind is ever read. */
USTRUCT(BlueprintType)
struct FFactValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	EFactValue Kind = EFactValue::Number;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Number", EditConditionHides))
	float Number = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Bool", EditConditionHides))
	bool bValue = false;

	/** A complete classification. An empty set means "known to have no tags". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Tags", EditConditionHides))
	FGameplayTagContainer Tags;

	/** Leave the ID empty to claim that there is nobody, for example an unowned site. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Entity", EditConditionHides))
	FSubjectRef Entity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge",
		meta = (EditCondition = "Kind == EFactValue::Routes", EditConditionHides))
	TArray<FKnownRoute> Routes;
};

/**
 * A dated claim as one faction holds it. It records what was observed and how
 * far to trust it, and is never refreshed from the real value.
 */
USTRUCT(BlueprintType)
struct FKnowledgeReport
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactKey Key;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FFactValue Value;

	/** Who made the original observation. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName OriginId = NAME_None;

	/** Simulated day of the observation. Negative for reports older than the scenario. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ObservedDay = 0;

	/** Trust in the original observation, in (0, 1]. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float SourceReliability = 1.f;

	/** Trust left after being passed on, in [0, 1]. 1 for a first-hand report. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float PathReliability = 1.f;

	/** Times the report was passed on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 Hops = 0;

	/** Who passed it on last, or None. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName ViaId = NAME_None;

	/** Simulated day this faction received it. Never used for aging. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ReceivedDay = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EObservationMethod Method = EObservationMethod::Seed;

	/**
	 * How guarded the information was when it was learned. Travels with every copy
	 * and decides who may be told. Age does not lower it.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EInformationControl InformationControl = EInformationControl::Restricted;
};

/** Everything one faction believes: at most one winning report per fact and collection. */
USTRUCT(BlueprintType)
struct FKnowledgeBook
{
	GENERATED_BODY()

	/**
	 * Independent evidence. A missing key means "no evidence", which is different
	 * from a zero or false value.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Knowledge")
	TMap<FFactKey, FKnowledgeReport> Claims;

	/**
	 * What factions say about themselves. Kept apart, so that a statement can
	 * neither overwrite a measurement nor pass for one.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Knowledge")
	TMap<FFactKey, FKnowledgeReport> Announcements;
};

/** Declares a designer fact, or overrides the policy of a built-in one. */
USTRUCT(BlueprintType)
struct FFactDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	/** Must match the built-in kind when overriding a built-in fact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName SubjectKind = NAME_None;

	/** Must match the built-in kind when overriding a built-in fact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EFactValue ValueKind = EFactValue::Number;

	/** Days until a report counts half as much. 0 means it never ages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0"))
	float HalfLifeDays = 0.f;

	/**
	 * Off keeps the built-in level, or Restricted for a designer fact. A separate
	 * switch, so that a row written only to change a half-life changes nothing else.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (InlineEditConditionToggle))
	bool bOverrideInformationControl = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "bOverrideInformationControl"))
	EInformationControl InformationControl = EInformationControl::Restricted;

	/** Metrics only. How far a faction's own announcement of the amount is trusted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0.01", ClampMax = "1"))
	float BroadcastReliability = 0.75f;
};

/** What one control level means in this scenario. */
USTRUCT(BlueprintType)
struct FControlRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EInformationControl Class = EInformationControl::Public;

	/**
	 * Discovery effort needed for one reading. Passive observation supplies 1 per
	 * day, so this is also the number of days it takes just by being there.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "1", UIMin = "1"))
	int32 RequiredEffort = 1;

	/** Who may be told by a faction that knows. May not loosen as the level rises. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	ERelayPermission Relay = ERelayPermission::AuthorizedOnly;

	FControlRule() = default;
	FControlRule(
		const EInformationControl InClass,
		const int32 InRequiredEffort,
		const ERelayPermission InRelay
	)
		: Class(InClass)
		, RequiredEffort(InRequiredEffort)
		, Relay(InRelay)
	{
	}
};

/**
 * How closely one faction guards one fact about itself, when that differs from
 * the scenario's default.
 */
USTRUCT(BlueprintType)
struct FInformationControlOverride
{
	GENERATED_BODY()

	/**
	 * Metric.<ResourceId> for one of the faction's amounts, Site.Presence for how well its
	 * units hide wherever they are, or Faction.Identity for how hard it is to find out who
	 * it is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EInformationControl InformationControl = EInformationControl::Restricted;
};

/** What a faction does with the truth about one of its own amounts. */
USTRUCT(BlueprintType)
struct FMetricDisclosure
{
	GENERATED_BODY()

	/** Metric.<ResourceId> of one of the faction's amounts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EDisclosure Mode = EDisclosure::Private;

	/**
	 * Factions that others may tell about the real amount while it is guarded. An
	 * authorized faction still may not tell anybody who is not listed here.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FName> AuthorizedRecipients;
};

/** Scenario-wide knowledge configuration. */
USTRUCT(BlueprintType)
struct FKnowledgeSettings
{
	GENERATED_BODY()

	/**
	 * Extra facts and policy overrides. Every built-in fact, including one
	 * metric per resource (half-life 4 days), exists without a row here.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FFactDefinition> Facts;

	/** Exactly one row per level. Neither effort nor secrecy may fall as the level rises. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FControlRule> ControlRules = {
		FControlRule(EInformationControl::Public, 1, ERelayPermission::Open),
		FControlRule(EInformationControl::Restricted, 2, ERelayPermission::AuthorizedOnly),
		FControlRule(EInformationControl::Confidential, 3, ERelayPermission::AuthorizedOnly),
		FControlRule(EInformationControl::Secret, 4, ERelayPermission::AuthorizedOnly),
		FControlRule(EInformationControl::TopSecret, 5, ERelayPermission::AuthorizedOnly) };

	/**
	 * Unit stat that says how many connections away a unit can see. Fractions are
	 * dropped and the best unit at a site counts. None means units see only the
	 * site they are at.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TObjectPtr<UStatDefinition> SightStat = nullptr;

	/**
	 * Highest travel cost at which two factions that know each other exchange reports.
	 * 0 means only at the same site. Being this near says nothing about who somebody is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", UIMin = "0"))
	float ContactCost = 1.f;

	/**
	 * How guarded it is who a faction is, for all that do not guard it differently
	 * themselves (InformationControls, Faction.Identity). Decides how much effort a contact
	 * takes, and whether others may pass the name on.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EInformationControl IdentityControl = EInformationControl::Public;

	/** Trust left each time a report is passed on. 0 turns sharing off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", ClampMax = "1"))
	float RelayReliability = 0.8f;

	/** Most reports one faction passes to another in a day. 0 turns sharing off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", UIMin = "0"))
	int32 ReportsPerContact = 8;

	/**
	 * Most designer facts one faction remembers, because sharing can gather
	 * everybody's in one place. The least trusted are forgotten first. Built-in
	 * facts are never forgotten and do not count.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", UIMin = "0"))
	int32 MaxExternalKeysPerObserver = 1024;
};

/**
 * A report a faction starts the scenario with. It states a claim and is never
 * checked against the real value, so it may be stale or wrong on purpose.
 */
USTRUCT(BlueprintType)
struct FKnowledgeSeed
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FFactKey Key;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FFactValue Value;

	/** Age of the report when the scenario starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge", meta = (ClampMin = "0"))
	int32 AgeDays = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge", meta = (ClampMin = "0", ClampMax = "1"))
	float Reliability = 1.f;

	/** Who observed it. None means the faction that holds it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knowledge")
	FName SourceId = NAME_None;
};

/**
 * What a piece of discovery effort is spent on. Units of two factions at one
 * site share a fact but hide separately, so the controller is part of the key.
 */
USTRUCT()
struct FDiscoveryEffortKey
{
	GENERATED_BODY()

	UPROPERTY()
	FFactKey Fact;

	/** The faction that decides how guarded the fact is. None when the scenario does. */
	UPROPERTY()
	FName ControllerId = NAME_None;

	/**
	 * Units at a site only: what a visit has to go on, next to what watching has. Seeing
	 * that somebody is there uses up the watch's effort, but a visit can find out more,
	 * so its own is used up only by a visit that finds them.
	 */
	UPROPERTY()
	bool bVisit = false;

	bool operator==(const FDiscoveryEffortKey& Other) const
	{
		return Fact == Other.Fact && ControllerId == Other.ControllerId && bVisit == Other.bVisit;
	}

	friend uint32 GetTypeHash(const FDiscoveryEffortKey& Key)
	{
		return HashCombine(
			HashCombine(GetTypeHash(Key.Fact), GetTypeHash(Key.ControllerId)), GetTypeHash(Key.bVisit));
	}
};

/** Effort spent on a reading that is not finished yet. */
USTRUCT()
struct FDiscoveryEffort
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Effort = 0;

	/** Simulated day the unfinished work began. */
	UPROPERTY()
	int32 StartDay = 0;
};

/** One observer's unfinished discoveries. */
USTRUCT()
struct FDiscoveryLedger
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<FDiscoveryEffortKey, FDiscoveryEffort> Entries;
};

/** What completing an action finds out. The action's own costs and units pay for it. */
USTRUCT(BlueprintType)
struct FKnowledgeEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	EKnowledgeMode Mode = EKnowledgeMode::None;

	/** Metric.<ResourceId> of the amount an investigation measures. Empty for the others. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Mode == EKnowledgeMode::Investigate"))
	FName FactId = NAME_None;

	/** Not for surveys. Remote needs a price: units, a cost or a reservation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Mode == EKnowledgeMode::Investigate || Mode == EKnowledgeMode::Contact"))
	EScoutAccess Access = EScoutAccess::Route;

	/**
	 * Contacts only. A contact the others notice tells both sides who the other is. One
	 * they do not notice tells only the faction that made it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Mode == EKnowledgeMode::Contact"))
	bool bNoticed = true;

	/**
	 * How far the result is trusted. The result itself is always what was there. The
	 * faction's own map does not fade and trusts it in full: there this counts only
	 * for others who are told, and the same goes for who somebody is after a contact. For
	 * an investigation it applies to what is measured. That somebody is at the site is
	 * plain to see and always trusted in full.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0.01", ClampMax = "1"))
	float Reliability = 1.f;

	/** Highest travel cost of the known way to the site. 0 means any distance. 0 for Remote. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0", UIMin = "0"))
	float MaxRouteCost = 0.f;

	/**
	 * Discovery effort one completion supplies to each fact it can reveal. Public facts
	 * need 1 by default, amounts 2. Guarded ones need more, so they take several
	 * investigations or contacts. A survey never reveals units that hide, the other two do
	 * once the effort spent on them is enough.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "1", UIMin = "1"))
	int32 DiscoveryEffort = 1;
};

/** One kind of thing a need wants to know. */
USTRUCT(BlueprintType)
struct FCoverageTerm
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge")
	ECoverageMode Mode = ECoverageMode::Surveyed;

	/** Metric.<ResourceId> of the amount FirstReading and Freshness are about. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge",
		meta = (EditCondition = "Mode == ECoverageMode::FirstReading || Mode == ECoverageMode::Freshness"))
	FName FactId = NAME_None;

	/** What one item counts for against the items of the need's other terms. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knowledge", meta = (ClampMin = "0.01"))
	float Weight = 1.f;
};

/** What one running action is finding out. Empty for ordinary actions. */
USTRUCT(BlueprintType)
struct FKnowledgeJob
{
	GENERATED_BODY()

	/** The site being surveyed, or where the subject is looked for. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName SiteId = NAME_None;

	/**
	 * Investigations and contacts: the group looked for, by the name the faction has for it.
	 * None for whoever is at the site, which only an investigation can look for.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName SubjectId = NAME_None;

	/** The amount an investigation measures, Faction.Identity for a contact, None for a survey. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FName FactId = NAME_None;

	/**
	 * The way there as the faction believes it, from one of its own sites to SiteId.
	 * Only the site itself when it is looked at from afar.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	TArray<FName> Route;

	bool IsSet() const
	{
		return !SiteId.IsNone();
	}

	/** Looks for a group, not at the site itself: an investigation or a contact. */
	bool SeeksSomebody() const
	{
		return !FactId.IsNone();
	}

	/**
	 * Whether both would find out the same, so that one of them is enough. Where a
	 * known faction is looked for makes no difference. A survey and an investigation
	 * of one site have nothing to do with each other.
	 */
	bool IsSameWork(const FKnowledgeJob& Other) const
	{
		return FactId == Other.FactId && SubjectId == Other.SubjectId &&
			(!SubjectId.IsNone() || SiteId == Other.SiteId);
	}
};

/**
 * Completed work whose result has not been seen yet. It says what to look at, never
 * what is there: that is read together with everything else on the morning of DueDay.
 */
USTRUCT()
struct FPendingObservation
{
	GENERATED_BODY()

	UPROPERTY()
	FName ObserverId = NAME_None;

	UPROPERTY()
	FName ActionId = NAME_None;

	UPROPERTY()
	int32 DueDay = 0;

	UPROPERTY()
	FKnowledgeEffect Effect;

	UPROPERTY()
	FKnowledgeJob Job;
};

/** A report from the game that a faction gets to read on the morning of DueDay. */
USTRUCT()
struct FSubmittedReport
{
	GENERATED_BODY()

	UPROPERTY()
	FName ObserverId = NAME_None;

	UPROPERTY()
	int32 DueDay = 0;

	UPROPERTY()
	FKnowledgeReport Report;
};

/**
 * The groups one faction has seen without knowing who they are, and what it calls them.
 * This is the only place that connects such a name with the real faction, and nothing that
 * decides, answers or logs for the faction may read it.
 */
USTRUCT()
struct FUnknownGroups
{
	GENERATED_BODY()

	/** Stand-in by real faction. An entry goes away when the faction learns who it is. */
	UPROPERTY()
	TMap<FName, FName> StandInByFaction;

	/** The last number given out. Numbers are never used again. */
	UPROPERTY()
	int32 LastNumber = 0;
};

/** A contact the game says was made. Both factions find out what follows on DueDay. */
USTRUCT()
struct FReportedContact
{
	GENERATED_BODY()

	UPROPERTY()
	FName ObserverId = NAME_None;

	/** The real faction, whatever the observer calls it. */
	UPROPERTY()
	FName TargetId = NAME_None;

	UPROPERTY()
	bool bNoticed = true;

	UPROPERTY()
	float Reliability = 1.f;

	UPROPERTY()
	int32 ObservedDay = 0;

	UPROPERTY()
	int32 DueDay = 0;
};

/** Knowledge configuration and hidden bookkeeping of the running world. */
USTRUCT(BlueprintType)
struct FKnowledgeWorldState
{
	GENERATED_BODY()

	/** False keeps the original evaluation and skips observation completely. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bEnabled = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	FKnowledgeSettings Settings;

	/**
	 * Unfinished discoveries by observer. Kept out of the faction's own book and
	 * out of Blueprint because an entry for a hidden group would give it away.
	 */
	UPROPERTY()
	TMap<FName, FDiscoveryLedger> EffortByObserver;

	/** By observer. Kept from Blueprint, because it says who the unknown groups really are. */
	UPROPERTY()
	TMap<FName, FUnknownGroups> UnknownGroupsByObserver;

	/** Contacts the game reported since this morning. */
	UPROPERTY()
	TArray<FReportedContact> ReportedContacts;

	/** Surveys, investigations and contacts that finished yesterday. Empty again after every morning. */
	UPROPERTY()
	TArray<FPendingObservation> PendingObservations;

	/** Reports the game handed in since this morning. */
	UPROPERTY()
	TArray<FSubmittedReport> SubmittedReports;
};

/** Why an evaluation rule produced its value for one observer. Rebuilt on demand. */
USTRUCT(BlueprintType)
struct FEvaluationEvidence
{
	GENERATED_BODY()

	/** Subjects that contributed a reading, including readings of zero. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 ReadingCount = 0;

	/** Subjects that passed the rule's filters, with or without a reading. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	int32 EligibleCount = 0;

	/** No reading contributed, so the value is the rule's fallback. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bUsedFallback = false;

	/** The rule's minimum output was higher than the evidence. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	bool bFloorRaisedResult = false;

	/** Aggregate before the minimum and the scalar. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float Raw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Knowledge")
	float Output = 0.f;
};
