#include "Simulation/TraitModel.h"

#include "Data/TraitChangePreset.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Data/TraitRuleDefinition.h"

namespace LivingWorldTraits
{
	static bool Refuse(FString& OutError, const FString& Why)
	{
		OutError = Why;
		return false;
	}

	static const UTraitDefinition* FindTrait(TConstArrayView<TObjectPtr<UTraitDefinition>> Traits, const FName TraitId)
	{
		const TObjectPtr<UTraitDefinition>* Found = Traits.FindByPredicate(
			[TraitId](const UTraitDefinition* Candidate) { return Candidate && Candidate->TraitId == TraitId; });
		return Found ? Found->Get() : nullptr;
	}

	static bool CheckGrant(const FTraitContext& Context, const FName TraitId, const float Strength, FString& OutError)
	{
		if (!FindTrait(Context.Traits, TraitId))
		{
			return Refuse(OutError, FString::Printf(TEXT("Trait '%s' is not in the active content."), *TraitId.ToString()));
		}
		if (!FMath::IsFinite(Strength) || Strength <= 0.f)
		{
			return Refuse(OutError, FString::Printf(
				TEXT("The strength of trait '%s' must be above 0. A trait lowers a value through a negative amount."),
				*TraitId.ToString()));
		}
		return true;
	}

	static bool CheckDays(const int32 Days, FString& OutError)
	{
		return Days >= 0 || Refuse(OutError, FString::Printf(TEXT("%d days is not possible. Use 0 for no end."), Days));
	}

	/** The last of so many days that begin with First. 0 days is no end. */
	static int32 GetLastDay(const int32 First, const int32 Days)
	{
		return Days == 0 ? 0 : static_cast<int32>(FMath::Min<int64>(static_cast<int64>(First) + Days - 1, MAX_int32));
	}

	static bool HasEnded(const int32 LastDay, const int32 Today)
	{
		return LastDay != 0 && LastDay < Today;
	}

	/** A strength below this is gone, so that fading by halves comes to an end. */
	static constexpr float LeastStrength = 0.01f;

	/** The strength a day later. 0 is gone. */
	static float Step(const float Strength, const FTraitChange& Change)
	{
		float Next = Strength;
		if (Change.Mode == ETraitChangeMode::Steady)
		{
			Next = Strength + FMath::Clamp(Change.Goal - Strength, -Change.PerDay, Change.PerDay);
		}
		else if (Change.Mode == ETraitChangeMode::Halves)
		{
			Next = Change.Goal + (Strength - Change.Goal) * FMath::Pow(0.5f, 1.f / Change.HalvingDays);
		}
		return Next < Strength && Next < LeastStrength ? 0.f : Next;
	}

	static bool CheckGrants(const FTraitContext& Context, TConstArrayView<FTraitGrant> Grants, FString& OutError)
	{
		TSet<FName> Seen;
		for (const FTraitGrant& Grant : Grants)
		{
			if (!CheckGrant(Context, Grant.TraitId, Grant.Strength, OutError))
			{
				return false;
			}
			if (Seen.Contains(Grant.TraitId))
			{
				return Refuse(OutError, FString::Printf(TEXT("Trait '%s' is in the package twice."), *Grant.TraitId.ToString()));
			}
			if (Grant.OnLeaving > ETraitOnLeaving::Fades ||
				(Grant.OnLeaving == ETraitOnLeaving::Fades && !Grant.ChangeOnLeaving.IsSet()))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("Trait '%s' fades when somebody leaves the package, but nothing says how."), *Grant.TraitId.ToString()));
			}
			if (const FString Problem = FTraitModel::FindProblem(Grant.ChangeOnLeaving); !Problem.IsEmpty())
			{
				return Refuse(OutError, FString::Printf(TEXT("The change of trait '%s' on leaving %s."),
					*Grant.TraitId.ToString(), *Problem));
			}
			Seen.Add(Grant.TraitId);
		}
		return true;
	}

	static bool CheckBaseValues(const FTraitActor& Actor, TConstArrayView<FTraitBaseValue> BaseValues, FString& OutError)
	{
		TSet<FGameplayTag> Seen;
		for (const FTraitBaseValue& Entry : BaseValues)
		{
			if (!Entry.Target.IsValid() || !FMath::IsFinite(Entry.Value) || Seen.Contains(Entry.Target))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("%s has a base value for '%s' that has no target, is not a number or is given twice."),
					*Actor.ToString(), *Entry.Target.ToString()));
			}
			Seen.Add(Entry.Target);
		}
		return true;
	}

	static bool CheckNewActor(const FTraitActor& Actor, FString& OutError)
	{
		return Actor.IsSet() || Refuse(OutError, TEXT("An actor needs both a kind and an ID."));
	}

	static bool CheckActor(
		const FTraitWorldState& State, const FTraitContext& Context, const FTraitActor& Actor, FString& OutError)
	{
		return FTraitModel::Exists(State, Context, Actor) || Refuse(OutError, FString::Printf(
			TEXT("There is no actor '%s'. Everybody but factions has to be added first."), *Actor.ToString()));
	}

	static bool CheckIssuer(
		const FTraitWorldState& State, const FTraitContext& Context, const FTraitActor& Issuer, FString& OutError)
	{
		return Issuer.IsScenario() || CheckActor(State, Context, Issuer, OutError);
	}

	static bool IsSame(const FTraitAttachment& Entry, const FTraitActor& Actor, const FTraitActor& Issuer, const FName PackageId)
	{
		return Entry.Actor == Actor && Entry.Issuer == Issuer && Entry.PackageId == PackageId;
	}

	static bool IsSame(const FPersonalTrait& Entry, const FTraitActor& Actor, const FName TraitId, const FName SourceId)
	{
		return Entry.Actor == Actor && Entry.TraitId == TraitId && Entry.SourceId == SourceId;
	}

	static bool IsSame(const FPersonalTrait& A, const FPersonalTrait& B)
	{
		return IsSame(A, B.Actor, B.TraitId, B.SourceId) &&
			A.Origin == B.Origin && A.Issuer == B.Issuer && A.Instance == B.Instance;
	}

	/** A new trait that begins on Context.Day. 0 days is as long as the trait itself says. */
	static FPersonalTrait MakeTrait(const FTraitContext& Context, const FTraitActor& Actor, const FName TraitId,
		const FName SourceId, const float Strength, const int32 Days)
	{
		FPersonalTrait Entry;
		Entry.Actor = Actor;
		Entry.TraitId = TraitId;
		Entry.SourceId = SourceId;
		Entry.Strength = Strength;
		Entry.FirstDay = Context.Day;
		Entry.LastDay = GetLastDay(Context.Day, Days > 0 ? Days : FindTrait(Context.Traits, TraitId)->DurationDays);
		return Entry;
	}

	/** Whether A ends before B. If neither says when, the weaker one and then the older one goes first. */
	static bool EndsSooner(const FPersonalTrait& A, const FPersonalTrait& B)
	{
		if (A.LastDay != B.LastDay)
		{
			return A.LastDay != 0 && (B.LastDay == 0 || A.LastDay < B.LastDay);
		}
		return A.Strength == B.Strength ? A.Instance < B.Instance : A.Strength < B.Strength;
	}

	/** What a source's new trait makes of those it gave before. Entries are of one actor, trait and source. */
	static void Combine(TArray<FPersonalTrait>& Entries, FPersonalTrait New, const UTraitDefinition& Trait)
	{
		const ETraitGivenAgain Policy = Entries.IsEmpty() ? ETraitGivenAgain::StartAfresh : Trait.WhenGivenAgain;

		if (Policy == ETraitGivenAgain::Separate)
		{
			for (const FPersonalTrait& Entry : Entries)
			{
				New.Instance = FMath::Max(New.Instance, Entry.Instance + 1);
			}
			Entries.Sort(EndsSooner);
			Entries.RemoveAt(0, FMath::Max(0, Entries.Num() + 1 - FMath::Max(1, Trait.MaxInstances)));
			Entries.Add(New);
			return;
		}

		// Several can be there only if the asset kept them separate before.
		for (const FPersonalTrait& Entry : Entries)
		{
			if (Policy == ETraitGivenAgain::Refresh)
			{
				New.Strength = FMath::Max(New.Strength, Entry.Strength);
			}
			else if (Policy == ETraitGivenAgain::Strengthen)
			{
				const float Limit = Trait.MaxStrength > 0.f ? FMath::Max(Trait.MaxStrength, Entry.Strength) : MAX_flt;
				New.Strength = FMath::Min(New.Strength + Entry.Strength, Limit);
			}
			else if (Policy == ETraitGivenAgain::Extend)
			{
				const int64 Added = static_cast<int64>(New.LastDay) - New.FirstDay + 1;
				const int64 Left = static_cast<int64>(Entry.LastDay) - New.FirstDay + 1;
				const int64 Limit = Trait.MaxDays > 0 ? FMath::Max<int64>(Trait.MaxDays, Left) : MAX_int32;
				const bool bNoEnd = New.LastDay == 0 || Entry.LastDay == 0;
				const int32 First = New.FirstDay;
				New = Entry;
				New.LastDay = bNoEnd ? 0 : GetLastDay(First, static_cast<int32>(FMath::Min(Left + Added, Limit)));
			}
		}
		New.Instance = 0;
		Entries = { New };
	}

	/**
	 * Gives traits that have been checked, each at most once per actor and source. In one pass,
	 * because a morning can bring thousands of them.
	 */
	static void GiveAll(
		FTraitWorldState& State, const FTraitContext& Context, TConstArrayView<FPersonalTrait> Given, const bool bAfresh)
	{
		using FKey = TTuple<FTraitActor, FName, FName, ETraitOrigin>;
		auto KeyOf = [](const FPersonalTrait& Entry)
		{
			return FKey(Entry.Actor, Entry.TraitId, Entry.SourceId, Entry.Origin);
		};

		TMap<FKey, int32> Slots;
		TArray<TArray<FPersonalTrait>> Before;
		Before.SetNum(Given.Num());
		for (int32 Index = 0; Index < Given.Num(); ++Index)
		{
			Slots.Add(KeyOf(Given[Index]), Index);
		}
		State.PersonalTraits.RemoveAll([&](const FPersonalTrait& Entry)
		{
			const int32* Slot = Slots.Find(KeyOf(Entry));
			if (Slot && !bAfresh)
			{
				Before[*Slot].Add(Entry);
			}
			return Slot != nullptr;
		});
		for (int32 Index = 0; Index < Given.Num(); ++Index)
		{
			Combine(Before[Index], Given[Index], *FindTrait(Context.Traits, Given[Index].TraitId));
			State.PersonalTraits.Append(Before[Index]);
		}
	}

	/** What an actor keeps of a package it no longer receives. The attachment is removed by the caller. */
	static void Leave(FTraitWorldState& State, const FTraitContext& Context, const FTraitAttachment& Left)
	{
		const FLiveTraitPackage* Package = FTraitModel::FindPackage(State, Left.Issuer, Left.PackageId);
		for (const FTraitGrant& Grant : Package ? Package->Traits : TArray<FTraitGrant>())
		{
			if (Grant.OnLeaving != ETraitOnLeaving::Gone && FindTrait(Context.Traits, Grant.TraitId))
			{
				FPersonalTrait Kept = MakeTrait(Context, Left.Actor, Grant.TraitId, Left.PackageId, Grant.Strength, 0);
				Kept.Origin = ETraitOrigin::KeptFromPackage;
				Kept.Issuer = Left.Issuer;
				Kept.Change = Grant.OnLeaving == ETraitOnLeaving::Fades ? Grant.ChangeOnLeaving : FTraitChange();
				State.PersonalTraits.Add(Kept);
			}
		}
	}

	/** Removes the attachments that match, and gives their actors what they keep. */
	template <typename TMatch>
	static int32 LeaveAll(FTraitWorldState& State, const FTraitContext& Context, TMatch Match)
	{
		const TArray<FTraitAttachment> Left = State.Attachments.FilterByPredicate(Match);
		if (!Left.IsEmpty())
		{
			State.Attachments.RemoveAll(Match);
		}
		for (const FTraitAttachment& Attachment : Left)
		{
			Leave(State, Context, Attachment);
		}
		return Left.Num();
	}

	static FString DescribePackage(const FTraitActor& Issuer, const FName PackageId)
	{
		return FString::Printf(TEXT("package '%s' of %s"), *PackageId.ToString(), *Issuer.ToString());
	}

	/** Calls Visit(trait ID, strength, contribution with its origin filled in) for everything the actor has. */
	template <typename TVisit>
	static void ForEachGrant(const FTraitWorldState& State, const FTraitActor& Actor, TVisit Visit)
	{
		for (const FPersonalTrait& Entry : State.PersonalTraits)
		{
			if (Entry.Actor == Actor)
			{
				FTraitContribution Origin;
				Origin.TraitId = Entry.TraitId;
				Origin.Origin = Entry.Origin;
				Origin.SourceId = Entry.SourceId;
				Origin.Issuer = Entry.Issuer;
				Origin.LastDay = Entry.LastDay;
				Visit(Entry.TraitId, Entry.Strength, Origin);
			}
		}

		for (const FTraitAttachment& Attachment : State.Attachments)
		{
			const FLiveTraitPackage* Package = Attachment.Actor == Actor
				? FTraitModel::FindPackage(State, Attachment.Issuer, Attachment.PackageId)
				: nullptr;

			if (!Package)
			{
				continue;
			}

			for (const FTraitGrant& Grant : Package->Traits)
			{
				FTraitContribution Origin;
				Origin.TraitId = Grant.TraitId;
				Origin.bFromPackage = true;
				Origin.Issuer = Package->Issuer;
				Origin.PackageId = Package->PackageId;
				Origin.Revision = Package->Revision;
				Origin.LastDay = Attachment.LastDay;
				Visit(Grant.TraitId, Grant.Strength, Origin);
			}
		}
	}

	/** Own traits by source, then packages by issuer. By name throughout, amounts last. */
	static bool ComesBefore(const FTraitContribution& A, const FTraitContribution& B)
	{
		if (A.bFromPackage != B.bFromPackage)
		{
			return !A.bFromPackage;
		}
		if (A.Origin != B.Origin)
		{
			return A.Origin < B.Origin;
		}
		if (A.SourceId != B.SourceId)
		{
			return A.SourceId.LexicalLess(B.SourceId);
		}
		if (A.Issuer != B.Issuer)
		{
			return A.Issuer < B.Issuer;
		}
		if (A.PackageId != B.PackageId)
		{
			return A.PackageId.LexicalLess(B.PackageId);
		}
		if (A.TraitId != B.TraitId)
		{
			return A.TraitId.LexicalLess(B.TraitId);
		}
		if (A.bActive != B.bActive)
		{
			return A.bActive;
		}
		return A.Amount == B.Amount ? A.LastDay < B.LastDay : A.Amount < B.Amount;
	}
}

bool FTraitModel::AddActor(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	TConstArrayView<FTraitBaseValue> BaseValues,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	if (!CheckNewActor(Actor, OutError) || !CheckBaseValues(Actor, BaseValues, OutError))
	{
		return false;
	}
	if (Exists(State, Context, Actor))
	{
		return Refuse(OutError, FString::Printf(TEXT("There is already an actor '%s'."), *Actor.ToString()));
	}

	FTraitActorRecord& Record = State.OtherActors.AddDefaulted_GetRef();
	Record.Actor = Actor;
	Record.BaseValues = TArray<FTraitBaseValue>(BaseValues);
	return true;
}

bool FTraitModel::RemoveActor(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	int32& OutLostAttachments,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();
	OutLostAttachments = 0;

	if (!FindActor(State, Actor))
	{
		return Refuse(OutError, FString::Printf(
			TEXT("There is no added actor '%s'. Factions cannot be removed here."), *Actor.ToString()));
	}

	State.OtherActors.RemoveAll([&Actor](const FTraitActorRecord& Entry) { return Entry.Actor == Actor; });
	State.PersonalTraits.RemoveAll([&Actor](const FPersonalTrait& Entry) { return Entry.Actor == Actor; });
	State.RecordedBases.RemoveAll([&Actor](const FRecordedBaseValue& Entry) { return Entry.Actor == Actor; });
	State.Circumstances.RemoveAll([&Actor](const FRecordedCircumstance& Entry) { return Entry.Actor == Actor; });
	State.Exposure.RemoveAll([&Actor](const FTraitExposure& Entry) { return Entry.Actor == Actor; });
	State.Attachments.RemoveAll([&Actor](const FTraitAttachment& Entry) { return Entry.Actor == Actor; });
	OutLostAttachments = LeaveAll(State, Context,
		[&Actor](const FTraitAttachment& Entry) { return Entry.Issuer == Actor; });
	State.Packages.RemoveAll([&Actor](const FLiveTraitPackage& Entry) { return Entry.Issuer == Actor; });
	return true;
}

void FTraitModel::AdvanceDay(FTraitWorldState& State, const FTraitContext& Context)
{
	using namespace LivingWorldTraits;

	State.PersonalTraits.RemoveAll(
		[&Context](const FPersonalTrait& Entry) { return HasEnded(Entry.LastDay, Context.Day); });
	LeaveAll(State, Context,
		[&Context](const FTraitAttachment& Entry) { return HasEnded(Entry.LastDay, Context.Day); });

	TMap<FName, const FTraitChange*> Changes;
	for (const UTraitDefinition* Trait : Context.Traits)
	{
		if (Trait && Trait->GetChange().IsSet())
		{
			Changes.Add(Trait->TraitId, &Trait->GetChange());
		}
	}

	for (FPersonalTrait& Entry : State.PersonalTraits)
	{
		// Its first day has the strength it was given with.
		if (Entry.FirstDay < Context.Day)
		{
			const FTraitChange* Change = Entry.Change.IsSet() ? &Entry.Change : Changes.FindRef(Entry.TraitId);
			Entry.Strength = Change ? Step(Entry.Strength, *Change) : Entry.Strength;
		}
	}
	State.PersonalTraits.RemoveAll([](const FPersonalTrait& Entry) { return Entry.Strength <= 0.f; });
}

void FTraitModel::RunRules(FTraitWorldState& State, const FTraitContext& Context)
{
	using namespace LivingWorldTraits;

	TMap<TTuple<FTraitActor, FTraitCircumstanceKey>, float> Measured;
	TMap<TTuple<FTraitActor, FName>, const FTraitExposure*> Counted;
	TArray<FTraitActor> Actors;
	TSet<const UTraitRuleDefinition*> Rules;
	for (const FTraitRuleRow& Row : Context.Rules)
	{
		if (Row.Rule && FindTrait(Context.Traits, Row.Rule->Trait ? Row.Rule->Trait->TraitId : NAME_None))
		{
			Rules.Add(Row.Rule);
		}
	}
	if (!Rules.IsEmpty())
	{
		for (const FRecordedCircumstance& Entry : State.Circumstances)
		{
			Measured.Add({ Entry.Actor, Entry.Key }, Entry.Value);
		}
		for (const FTraitExposure& Entry : State.Exposure)
		{
			Counted.Add({ Entry.Actor, Entry.RuleId }, &Entry);
		}
		Actors = Context.ExternalActors;
		for (const FTraitActorRecord& Record : State.OtherActors)
		{
			Actors.Add(Record.Actor);
		}
	}

	TArray<FTraitExposure> Exposure;
	TArray<FPersonalTrait> Given;
	for (const UTraitRuleDefinition* Rule : Rules)
	{
		const FTraitCircumstanceKey Key = Rule->When.GetKey();
		const int32 Needed = FMath::Max(1, Rule->DaysNeeded);

		for (const FTraitActor& Actor : Actors)
		{
			const bool bHolds = Rule->When.Holds(Measured.Find({ Actor, Key }));
			const FTraitExposure* Before = Counted.FindRef({ Actor, Rule->RuleId });
			if ((!bHolds && !Before) || !Context.Rules.ContainsByPredicate(
				[Rule, &Actor](const FTraitRuleRow& Row) { return Row.Rule == Rule && Row.AppliesTo(Actor); }))
			{
				continue;
			}

			FTraitExposure Entry;
			Entry.Actor = Actor;
			Entry.RuleId = Rule->RuleId;
			Entry.bHasGiven = Before && Before->bHasGiven;
			const int32 Days = FMath::Min(Before ? Before->Days : 0, Needed);
			Entry.Days = bHolds ? FMath::Min(Days + 1, Needed) : Days - FMath::Clamp(Rule->RecoveryPerGoodDay, 0, Days);
			if (Entry.Days == 0)
			{
				continue;
			}
			if (bHolds && Entry.Days == Needed && !(Rule->bOncePerEpisode && Entry.bHasGiven))
			{
				FPersonalTrait& Trait = Given.Add_GetRef(MakeTrait(
					Context, Actor, Rule->Trait->TraitId, Rule->RuleId, Rule->Strength, Rule->Days));
				Trait.Origin = ETraitOrigin::Rule;
				Entry.bHasGiven = true;
			}
			Exposure.Add(Entry);
		}
	}

	// By name, so that the order of rules and actors leaves no trace.
	Exposure.Sort([](const FTraitExposure& A, const FTraitExposure& B)
	{
		return A.Actor == B.Actor ? A.RuleId.LexicalLess(B.RuleId) : A.Actor < B.Actor;
	});
	Given.Sort([](const FPersonalTrait& A, const FPersonalTrait& B)
	{
		return A.Actor == B.Actor ? A.SourceId.LexicalLess(B.SourceId) : A.Actor < B.Actor;
	});
	State.Exposure = MoveTemp(Exposure);
	if (!Given.IsEmpty())
	{
		GiveAll(State, Context, Given, false);
	}
}

TArray<FTraitCircumstanceKey> FTraitModel::FindWatched(
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits, TConstArrayView<FTraitRuleRow> Rules)
{
	TSet<FTraitCircumstanceKey> Keys;
	for (const FTraitRuleRow& Row : Rules)
	{
		if (Row.Rule)
		{
			Keys.Add(Row.Rule->When.GetKey());
		}
	}
	for (const UTraitDefinition* Trait : Traits)
	{
		for (const FTraitEffect& Effect : Trait ? Trait->Effects : TArray<FTraitEffect>())
		{
			for (const FTraitCondition& Condition : Effect.Conditions)
			{
				if (Condition.Needs == ETraitConditionKind::Circumstance)
				{
					Keys.Add(Condition.Circumstance.GetKey());
				}
			}
		}
	}
	TArray<FTraitCircumstanceKey> Watched = Keys.Array();
	Watched.Sort();
	return Watched;
}

FTraitWorldState FTraitModel::CopyActor(const FTraitWorldState& State, const FTraitActor& Actor)
{
	FTraitWorldState Copy;
	auto IsTheirs = [&Actor](const auto& Entry) { return Entry.Actor == Actor; };
	Copy.OtherActors = State.OtherActors.FilterByPredicate(IsTheirs);
	Copy.PersonalTraits = State.PersonalTraits.FilterByPredicate(IsTheirs);
	Copy.Attachments = State.Attachments.FilterByPredicate(IsTheirs);
	Copy.RecordedBases = State.RecordedBases.FilterByPredicate(IsTheirs);
	Copy.Circumstances = State.Circumstances.FilterByPredicate(IsTheirs);
	Copy.Exposure = State.Exposure.FilterByPredicate(IsTheirs);
	Copy.Packages = State.Packages.FilterByPredicate([&Copy](const FLiveTraitPackage& Package)
	{
		return Copy.Attachments.ContainsByPredicate([&Package](const FTraitAttachment& Entry)
		{
			return Entry.Issuer == Package.Issuer && Entry.PackageId == Package.PackageId;
		});
	});
	return Copy;
}

TArray<float> FTraitModel::PreviewStrengths(
	const UTraitDefinition& Trait, const float Strength, const int32 Days, FString& OutError)
{
	const FTraitActor Somebody(TEXT("Person"), TEXT("Preview"));
	const TArray<TObjectPtr<UTraitDefinition>> Traits = { const_cast<UTraitDefinition*>(&Trait) };
	FTraitContext Context;
	Context.Traits = Traits;
	Context.ExternalActors = { Somebody };
	FTraitWorldState State;
	TArray<float> Strengths;

	OutError = FindProblem(Trait.GetChange());
	if (!OutError.IsEmpty() ||
		!SetPersonalTrait(State, Context, Somebody, Trait.TraitId, TEXT("Preview"), Strength, OutError))
	{
		return Strengths;
	}
	for (; Strengths.Num() < Days && !State.PersonalTraits.IsEmpty(); ++Context.Day)
	{
		AdvanceDay(State, Context);
		if (!State.PersonalTraits.IsEmpty())
		{
			Strengths.Add(State.PersonalTraits[0].Strength);
		}
	}
	return Strengths;
}

FString FTraitModel::FindProblem(const FTraitChange& Change)
{
	if (!Change.IsSet())
	{
		return FString();
	}
	if (!FMath::IsFinite(Change.Goal) || Change.Goal < 0.f)
	{
		return TEXT("needs a goal of at least 0");
	}
	if (Change.Mode == ETraitChangeMode::Steady && (!FMath::IsFinite(Change.PerDay) || Change.PerDay <= 0.f))
	{
		return TEXT("needs a change per day above 0. The goal decides the direction");
	}
	if (Change.Mode == ETraitChangeMode::Halves && (!FMath::IsFinite(Change.HalvingDays) || Change.HalvingDays <= 0.f))
	{
		return TEXT("needs a number of days above 0 to get halfway");
	}
	return Change.Mode > ETraitChangeMode::Halves ? TEXT("has an unknown mode") : FString();
}

bool FTraitModel::SetPersonalTrait(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	const FName TraitId,
	const FName SourceId,
	const float Strength,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	if (!CheckActor(State, Context, Actor, OutError) || !CheckGrant(Context, TraitId, Strength, OutError))
	{
		return false;
	}
	GiveAll(State, Context, { MakeTrait(Context, Actor, TraitId, SourceId, Strength, 0) }, true);
	return true;
}

bool FTraitModel::GrantTrait(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	const FName TraitId,
	const FName SourceId,
	const float Strength,
	const int32 Days,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	if (!CheckActor(State, Context, Actor, OutError) || !CheckGrant(Context, TraitId, Strength, OutError) ||
		!CheckDays(Days, OutError))
	{
		return false;
	}
	GiveAll(State, Context, { MakeTrait(Context, Actor, TraitId, SourceId, Strength, Days) }, false);
	return true;
}

bool FTraitModel::RemovePersonalTrait(
	FTraitWorldState& State,
	const FTraitActor& Actor,
	const FName TraitId,
	const FName SourceId,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();
	const int32 Removed = State.PersonalTraits.RemoveAll(
		[&](const FPersonalTrait& Candidate) { return IsSame(Candidate, Actor, TraitId, SourceId); });
	return Removed > 0 || Refuse(OutError, FString::Printf(TEXT("%s has no trait '%s' of its own from source '%s'."),
		*Actor.ToString(), *TraitId.ToString(), *SourceId.ToString()));
}

TArray<FTraitGrant> FTraitModel::MakeGrants(const UTraitPackageDefinition& Package)
{
	TArray<FTraitGrant> Grants;
	for (const FTraitPackageEntry& Entry : Package.Traits)
	{
		FTraitGrant& Grant = Grants.AddDefaulted_GetRef();
		Grant.TraitId = Entry.Trait ? Entry.Trait->TraitId : NAME_None;
		Grant.Strength = Entry.Strength;
		Grant.OnLeaving = Entry.OnLeaving;
		if (Entry.OnLeaving == ETraitOnLeaving::Fades && Entry.FadesBy)
		{
			Grant.ChangeOnLeaving = Entry.FadesBy->Change;
		}
	}
	return Grants;
}

bool FTraitModel::PublishPackage(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Issuer,
	const FName PackageId,
	const FName DefinitionId,
	TConstArrayView<FTraitGrant> Traits,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	if (PackageId.IsNone())
	{
		return Refuse(OutError, TEXT("A package needs an ID."));
	}
	if (!CheckIssuer(State, Context, Issuer, OutError) || !CheckGrants(Context, Traits, OutError))
	{
		return false;
	}

	TArray<FTraitGrant> Contents(Traits);
	Contents.Sort([](const FTraitGrant& A, const FTraitGrant& B) { return A.TraitId.LexicalLess(B.TraitId); });

	FLiveTraitPackage* Package = State.Packages.FindByPredicate([&](const FLiveTraitPackage& Candidate)
	{
		return Candidate.Issuer == Issuer && Candidate.PackageId == PackageId;
	});

	if (!Package)
	{
		Package = &State.Packages.AddDefaulted_GetRef();
		Package->Issuer = Issuer;
		Package->PackageId = PackageId;
	}
	else
	{
		bool bSame = Package->Traits.Num() == Contents.Num();
		for (int32 Index = 0; bSame && Index < Contents.Num(); ++Index)
		{
			bSame = Package->Traits[Index] == Contents[Index];
		}
		Package->Revision += bSame ? 0 : 1;
	}

	Package->DefinitionId = DefinitionId.IsNone() ? Package->DefinitionId : DefinitionId;
	Package->Traits = MoveTemp(Contents);
	return true;
}

bool FTraitModel::AttachPackage(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	const FTraitActor& Issuer,
	const FName PackageId,
	FString& OutError
)
{
	return AttachPackageForDays(State, Context, Actor, Issuer, PackageId, 0, OutError);
}

bool FTraitModel::AttachPackageForDays(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	const FTraitActor& Issuer,
	const FName PackageId,
	const int32 Days,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	if (!CheckActor(State, Context, Actor, OutError) || !CheckIssuer(State, Context, Issuer, OutError) ||
		!CheckDays(Days, OutError))
	{
		return false;
	}
	if (!FindPackage(State, Issuer, PackageId))
	{
		return Refuse(OutError, FString::Printf(TEXT("There is no %s. Publish it first."), *DescribePackage(Issuer, PackageId)));
	}

	FTraitAttachment* Attachment = State.Attachments.FindByPredicate(
		[&](const FTraitAttachment& Entry) { return IsSame(Entry, Actor, Issuer, PackageId); });
	if (!Attachment)
	{
		Attachment = &State.Attachments.AddDefaulted_GetRef();
		Attachment->Actor = Actor;
		Attachment->Issuer = Issuer;
		Attachment->PackageId = PackageId;
		State.PersonalTraits.RemoveAll([&](const FPersonalTrait& Entry)
		{
			return Entry.Actor == Actor && Entry.Origin == ETraitOrigin::KeptFromPackage &&
				Entry.Issuer == Issuer && Entry.SourceId == PackageId;
		});
	}
	Attachment->LastDay = GetLastDay(Context.Day, Days);
	return true;
}

bool FTraitModel::DetachPackage(
	FTraitWorldState& State,
	const FTraitContext& Context,
	const FTraitActor& Actor,
	const FTraitActor& Issuer,
	const FName PackageId,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();
	const int32 Removed = LeaveAll(State, Context,
		[&](const FTraitAttachment& Entry) { return IsSame(Entry, Actor, Issuer, PackageId); });
	return Removed > 0 || Refuse(OutError, FString::Printf(TEXT("%s does not receive %s."),
		*Actor.ToString(), *DescribePackage(Issuer, PackageId)));
}

bool FTraitModel::Validate(
	const FTraitWorldState& State,
	const FTraitContext& Context,
	TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
	TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
	FString& OutError
)
{
	using namespace LivingWorldTraits;
	OutError.Reset();

	auto CheckRule = [&Rules, &OutError](const FName RuleId)
	{
		return Rules.ContainsByPredicate([RuleId](const UTraitRuleDefinition* Rule) { return Rule && Rule->RuleId == RuleId; }) ||
			Refuse(OutError, FString::Printf(TEXT("Trait rule '%s' is not in the active content."), *RuleId.ToString()));
	};

	TArray<FTraitActor> Actors = Context.ExternalActors;
	for (const FTraitActorRecord& Record : State.OtherActors)
	{
		if (!CheckNewActor(Record.Actor, OutError) || !CheckBaseValues(Record.Actor, Record.BaseValues, OutError))
		{
			return false;
		}
		if (Actors.Contains(Record.Actor))
		{
			return Refuse(OutError, FString::Printf(TEXT("Actor '%s' exists twice."), *Record.Actor.ToString()));
		}
		Actors.Add(Record.Actor);
	}

	for (int32 Index = 0; Index < State.PersonalTraits.Num(); ++Index)
	{
		const FPersonalTrait& Entry = State.PersonalTraits[Index];
		if (!CheckActor(State, Context, Entry.Actor, OutError) || !CheckGrant(Context, Entry.TraitId, Entry.Strength, OutError))
		{
			return false;
		}
		if (const FString Problem = FindProblem(Entry.Change);
			!Problem.IsEmpty() || Entry.Origin > ETraitOrigin::Rule)
		{
			return Refuse(OutError, FString::Printf(TEXT("Trait '%s' of %s comes from nowhere known, or its change %s."),
				*Entry.TraitId.ToString(), *Entry.Actor.ToString(), *Problem));
		}
		if (Entry.Origin == ETraitOrigin::Rule && !CheckRule(Entry.SourceId))
		{
			return false;
		}
		if (Entry.Instance < 0 || Entry.FirstDay < 0 || Entry.LastDay < 0 || (Entry.LastDay != 0 && Entry.LastDay < Entry.FirstDay))
		{
			return Refuse(OutError, FString::Printf(TEXT("Trait '%s' of %s cannot last from day %d to day %d."),
				*Entry.TraitId.ToString(), *Entry.Actor.ToString(), Entry.FirstDay, Entry.LastDay));
		}
		if (State.PersonalTraits.IndexOfByPredicate([&Entry](const FPersonalTrait& Other)
			{
				return IsSame(Other, Entry);
			}) != Index)
		{
			return Refuse(OutError, FString::Printf(TEXT("%s has trait '%s' twice from source '%s'."),
				*Entry.Actor.ToString(), *Entry.TraitId.ToString(), *Entry.SourceId.ToString()));
		}
	}

	for (const FLiveTraitPackage& Package : State.Packages)
	{
		if (Package.PackageId.IsNone())
		{
			return Refuse(OutError, TEXT("A package has no ID."));
		}
		if (!CheckIssuer(State, Context, Package.Issuer, OutError) || !CheckGrants(Context, Package.Traits, OutError))
		{
			return false;
		}
		if (FindPackage(State, Package.Issuer, Package.PackageId) != &Package)
		{
			return Refuse(OutError, FString::Printf(TEXT("There are two of %s."), *DescribePackage(Package.Issuer, Package.PackageId)));
		}
		if (!Package.DefinitionId.IsNone() && !Packages.ContainsByPredicate([&Package](const UTraitPackageDefinition* Candidate)
			{
				return Candidate && Candidate->PackageId == Package.DefinitionId;
			}))
		{
			return Refuse(OutError, FString::Printf(
				TEXT("Trait package '%s' is not in the active content."), *Package.DefinitionId.ToString()));
		}
	}

	for (int32 Index = 0; Index < State.Attachments.Num(); ++Index)
	{
		const FTraitAttachment& Entry = State.Attachments[Index];
		if (!CheckActor(State, Context, Entry.Actor, OutError))
		{
			return false;
		}
		if (!FindPackage(State, Entry.Issuer, Entry.PackageId))
		{
			return Refuse(OutError, FString::Printf(TEXT("%s receives %s, which does not exist."),
				*Entry.Actor.ToString(), *DescribePackage(Entry.Issuer, Entry.PackageId)));
		}
		if (Entry.LastDay < 0)
		{
			return Refuse(OutError, FString::Printf(TEXT("%s cannot receive %s until day %d."),
				*Entry.Actor.ToString(), *DescribePackage(Entry.Issuer, Entry.PackageId), Entry.LastDay));
		}
		if (State.Attachments.IndexOfByPredicate([&Entry](const FTraitAttachment& Other)
			{
				return IsSame(Other, Entry.Actor, Entry.Issuer, Entry.PackageId);
			}) != Index)
		{
			return Refuse(OutError, FString::Printf(TEXT("%s receives %s twice."),
				*Entry.Actor.ToString(), *DescribePackage(Entry.Issuer, Entry.PackageId)));
		}
	}

	for (const FRecordedBaseValue& Entry : State.RecordedBases)
	{
		if (!CheckActor(State, Context, Entry.Actor, OutError))
		{
			return false;
		}
		if (!Entry.Target.IsValid() || !FMath::IsFinite(Entry.Value) ||
			FindRecordedBase(State, Entry.Actor, Entry.Target) != &Entry)
		{
			return Refuse(OutError, FString::Printf(TEXT("The recorded base value '%s' of %s is invalid or there are two."),
				*Entry.Target.ToString(), *Entry.Actor.ToString()));
		}
	}

	TSet<TTuple<FTraitActor, FTraitCircumstanceKey>> Measured;
	for (const FRecordedCircumstance& Entry : State.Circumstances)
	{
		if (!CheckActor(State, Context, Entry.Actor, OutError))
		{
			return false;
		}
		bool bTwice = false;
		Measured.Add({ Entry.Actor, Entry.Key }, &bTwice);
		if (bTwice || Entry.Key.Id.IsNone() || Entry.Key.Kind > ETraitCircumstance::BaseValue || !FMath::IsFinite(Entry.Value))
		{
			return Refuse(OutError, FString::Printf(TEXT("The recorded circumstance '%s' of %s is invalid or there are two."),
				*Entry.Key.Id.ToString(), *Entry.Actor.ToString()));
		}
	}

	TSet<TTuple<FTraitActor, FName>> Counted;
	for (const FTraitExposure& Entry : State.Exposure)
	{
		if (!CheckActor(State, Context, Entry.Actor, OutError) || !CheckRule(Entry.RuleId))
		{
			return false;
		}
		bool bTwice = false;
		Counted.Add({ Entry.Actor, Entry.RuleId }, &bTwice);
		if (bTwice || Entry.Days < 1)
		{
			return Refuse(OutError, FString::Printf(TEXT("Rule '%s' cannot have counted %d days for %s, or is there twice."),
				*Entry.RuleId.ToString(), Entry.Days, *Entry.Actor.ToString()));
		}
	}
	return true;
}

bool FTraitModel::Exists(const FTraitWorldState& State, const FTraitContext& Context, const FTraitActor& Actor)
{
	return Actor.IsSet() && (Context.ExternalActors.Contains(Actor) || FindActor(State, Actor));
}

const FTraitActorRecord* FTraitModel::FindActor(const FTraitWorldState& State, const FTraitActor& Actor)
{
	return State.OtherActors.FindByPredicate([&Actor](const FTraitActorRecord& Entry) { return Entry.Actor == Actor; });
}

const FLiveTraitPackage* FTraitModel::FindPackage(
	const FTraitWorldState& State, const FTraitActor& Issuer, const FName PackageId)
{
	return State.Packages.FindByPredicate([&Issuer, PackageId](const FLiveTraitPackage& Entry)
	{
		return Entry.Issuer == Issuer && Entry.PackageId == PackageId;
	});
}

const FTraitBaseValue* FTraitModel::FindAuthoredBase(
	const FTraitWorldState& State, const FTraitActor& Actor, const FGameplayTag& Target)
{
	const FTraitActorRecord* Record = FindActor(State, Actor);
	return Record
		? Record->BaseValues.FindByPredicate([&Target](const FTraitBaseValue& Entry) { return Entry.Target == Target; })
		: nullptr;
}

const FRecordedBaseValue* FTraitModel::FindRecordedBase(
	const FTraitWorldState& State, const FTraitActor& Actor, const FGameplayTag& Target)
{
	return State.RecordedBases.FindByPredicate([&Actor, &Target](const FRecordedBaseValue& Entry)
	{
		return Entry.Actor == Actor && Entry.Target == Target;
	});
}

FTraitBreakdown FTraitModel::Explain(
	const FTraitWorldState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	const FTraitActor& Actor,
	const FGameplayTag& Target,
	const float Base
)
{
	using namespace LivingWorldTraits;

	FTraitBreakdown Result;
	Result.Actor = Actor;
	Result.Target = Target;
	Result.BaseValue = Base;
	Result.BaseSource = ETraitBaseSource::Caller;

	// Who has what comes first. A trait counts as present even when its own effects do not
	// apply, so conditions can never depend on each other in a circle.
	TSet<FName> Present;

	// The strongest grant of each trait of which only one counts, by its place in the sequence.
	struct FStrongest
	{
		int32 Index = INDEX_NONE;
		float Strength = 0.f;
		FTraitContribution Origin;
	};
	TMap<FName, FStrongest> Strongest;
	int32 Index = 0;

	ForEachGrant(State, Actor, [&](const FName TraitId, const float Strength, const FTraitContribution& Origin)
	{
		Present.Add(TraitId);
		const UTraitDefinition* Trait = FindTrait(Traits, TraitId);
		if (Trait && Trait->WithSeveralSources == ETraitSources::StrongestCounts)
		{
			FStrongest& Best = Strongest.FindOrAdd(TraitId);
			if (Best.Index == INDEX_NONE || Strength > Best.Strength ||
				(Strength == Best.Strength && ComesBefore(Origin, Best.Origin)))
			{
				Best = { Index, Strength, Origin };
			}
		}
		++Index;
	});

	Index = 0;
	ForEachGrant(State, Actor, [&](const FName TraitId, const float Strength, const FTraitContribution& Origin)
	{
		const FStrongest* Best = Strongest.Find(TraitId);
		const bool bWaiting = Best && Best->Index != Index;
		++Index;

		const UTraitDefinition* Trait = FindTrait(Traits, TraitId);
		if (!Trait)
		{
			return;
		}

		for (const FTraitEffect& Effect : Trait->Effects)
		{
			if (Effect.Target != Target)
			{
				continue;
			}

			FTraitContribution& Entry = Result.Contributions.Add_GetRef(Origin);
			Entry.Amount = static_cast<double>(Effect.Amount) * Strength;
			Entry.bWaiting = bWaiting;
			Entry.bActive = !bWaiting;

			for (const FTraitCondition& Condition : Effect.Conditions)
			{
				if (Condition.Needs == ETraitConditionKind::Circumstance)
				{
					const FTraitCircumstanceKey Key = Condition.Circumstance.GetKey();
					const FRecordedCircumstance* Recorded = State.Circumstances.FindByPredicate(
						[&](const FRecordedCircumstance& Candidate) { return Candidate.Actor == Actor && Candidate.Key == Key; });
					if (!Condition.Circumstance.Holds(Recorded ? &Recorded->Value : nullptr))
					{
						Entry.MissingCircumstances.AddUnique(
							Condition.Circumstance.DescribeWatched() + TEXT(" ") + Condition.Circumstance.DescribeNeeded());
						Entry.bActive = false;
					}
					continue;
				}

				const FName Needed = Condition.Trait ? Condition.Trait->TraitId : NAME_None;
				if (!Present.Contains(Needed))
				{
					Entry.MissingTraits.AddUnique(Needed);
					Entry.bActive = false;
				}
			}
		}
	});

	Result.Contributions.Sort(ComesBefore);
	Result.Sum = Base;

	for (const FTraitContribution& Entry : Result.Contributions)
	{
		Result.Sum += Entry.bActive ? Entry.Amount : 0.0;
	}

	Result.EffectiveValue = static_cast<float>(Result.Sum);
	return Result;
}

TArray<FGameplayTag> FTraitModel::FindTargets(
	const FTraitWorldState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	const FTraitActor& Actor
)
{
	using namespace LivingWorldTraits;

	TArray<FGameplayTag> Targets;
	ForEachGrant(State, Actor, [&](const FName TraitId, float, const FTraitContribution&)
	{
		if (const UTraitDefinition* Trait = FindTrait(Traits, TraitId))
		{
			for (const FTraitEffect& Effect : Trait->Effects)
			{
				Targets.AddUnique(Effect.Target);
			}
		}
	});
	Targets.Sort([](const FGameplayTag& A, const FGameplayTag& B) { return A.GetTagName().LexicalLess(B.GetTagName()); });
	return Targets;
}

TArray<FString> FTraitModel::Describe(const FTraitBreakdown& Breakdown)
{
	const TCHAR* Sources[] = { TEXT("not set"), TEXT("authored"), TEXT("formula"), TEXT("given by the caller") };

	struct FRow
	{
		FString Text;
		FString Amount;
	};
	TArray<FRow> Rows;
	// Without anything that comes and goes, the day says nothing.
	bool bHasDays = !Breakdown.Rules.IsEmpty();
	Rows.Add({ FString::Printf(TEXT("Base (%s)"), Sources[static_cast<int32>(Breakdown.BaseSource)]),
		FString::Printf(TEXT(" %.2f"), Breakdown.BaseValue) });

	for (const FTraitContribution& Entry : Breakdown.Contributions)
	{
		FString Text = Entry.bFromPackage
			? FString::Printf(TEXT("Package   %s  %s  issuer %s  revision %d"), *Entry.PackageId.ToString(),
				*Entry.TraitId.ToString(), *Entry.Issuer.ToString(), Entry.Revision)
			: Entry.Origin == ETraitOrigin::KeptFromPackage
			? FString::Printf(TEXT("Personal  %s  kept from package %s of %s"),
				*Entry.TraitId.ToString(), *Entry.SourceId.ToString(), *Entry.Issuer.ToString())
			: Entry.Origin == ETraitOrigin::Rule
			? FString::Printf(TEXT("Personal  %s  rule %s"), *Entry.TraitId.ToString(), *Entry.SourceId.ToString())
			: FString::Printf(TEXT("Personal  %s  source %s"), *Entry.TraitId.ToString(), *Entry.SourceId.ToString());

		if (Entry.LastDay > 0)
		{
			Text += FString::Printf(TEXT("  last day %d"), Entry.LastDay);
			bHasDays = true;
		}
		else if (Entry.Origin == ETraitOrigin::Rule)
		{
			Text += TEXT("  no end");
			bHasDays = true;
		}

		if (Entry.bWaiting)
		{
			Text = FString::Printf(TEXT("Waiting   %s  a stronger one counts"), *Text);
		}
		else if (!Entry.bActive)
		{
			TArray<FString> Missing;
			for (const FName& TraitId : Entry.MissingTraits)
			{
				Missing.Add(TraitId.ToString());
			}
			TArray<FString> Needs = Entry.MissingCircumstances;
			if (!Missing.IsEmpty())
			{
				Needs.Insert(TEXT("trait ") + FString::Join(Missing, TEXT(", ")), 0);
			}
			Text = FString::Printf(TEXT("Inactive  %s  needs %s"), *Text, *FString::Join(Needs, TEXT(", ")));
		}

		const FString Amount = FString::Printf(TEXT("%+.2f"), Entry.Amount);
		Rows.Add({ Text, Entry.bActive ? Amount : TEXT("(") + Amount + TEXT(")") });
	}

	int32 Width = 0;
	for (const FRow& Row : Rows)
	{
		Width = FMath::Max(Width, Row.Text.Len());
	}

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("Traits | %s | %s%s"), *Breakdown.Actor.ToString(), *Breakdown.Target.ToString(),
		bHasDays ? *FString::Printf(TEXT(" | day %d"), Breakdown.Day) : TEXT("")));
	for (const FRow& Row : Rows)
	{
		Lines.Add(FString::Printf(TEXT("  %s  %s"), *Row.Text.RightPad(Width), *Row.Amount));
	}

	const FString Limit = Breakdown.bLimited
		? FString::Printf(TEXT(" | allowed %g to %g"), Breakdown.Minimum, Breakdown.Maximum)
		: FString();
	Lines.Add(FString::Printf(TEXT("  Sum %.2f%s | effective %.2f"), Breakdown.Sum, *Limit, Breakdown.EffectiveValue));
	for (const FTraitRuleProgress& Rule : Breakdown.Rules)
	{
		Lines.Add(FString::Printf(TEXT("  Rule %s: %d of %d days, %s %s, needs %s"), *Rule.RuleId.ToString(),
			Rule.DaysCounted, Rule.DaysNeeded, *Rule.Watches,
			Rule.bMeasured ? *FString::Printf(TEXT("%.2f"), Rule.Measured) : TEXT("not known"), *Rule.Needs));
	}
	return Lines;
}
