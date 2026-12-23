#include "Simulation/ActorTraits.h"

#include "Data/ScenarioDefinition.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Simulation/KnowledgeExploration.h"

const FName FActorTraits::FactionKind(TEXT("Faction"));

namespace LivingWorldActorTraits
{
	/** The source of the traits a scenario gives. */
	static const TCHAR* const ScenarioSource = TEXT("Scenario");

	static bool Refuse(FString& OutError, const FString& Why)
	{
		OutError = Why;
		return false;
	}

	/** Gives one actor what its row in the scenario says. */
	static bool StageActor(
		const FTraitActor& Actor,
		TConstArrayView<FScenarioTraitStart> StartingTraits,
		TConstArrayView<FScenarioTraitPackageStart> StartingPackages,
		const FTraitContext& Context,
		TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
		FTraitWorldState& State,
		FString& OutError
	)
	{
		TSet<const UObject*> Seen;

		for (const FScenarioTraitStart& Start : StartingTraits)
		{
			if (!Start.Trait || !Context.Traits.Contains(Start.Trait))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("%s starts with trait '%s', which no active Content Set contains."),
					*Actor.ToString(), *GetNameSafe(Start.Trait)));
			}
			if (Seen.Contains(Start.Trait))
			{
				return Refuse(OutError, FString::Printf(TEXT("%s starts with trait '%s' twice. Use one row and its strength."),
					*Actor.ToString(), *Start.Trait->TraitId.ToString()));
			}
			Seen.Add(Start.Trait);

			if (!FTraitModel::GrantTrait(
				State, Context, Actor, Start.Trait->TraitId, ScenarioSource, Start.Strength, Start.Days, OutError))
			{
				return false;
			}
		}

		const int32 FirstAttachment = State.Attachments.Num();

		for (const FScenarioTraitPackageStart& Start : StartingPackages)
		{
			if (!Start.Package || !Packages.Contains(Start.Package))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("%s starts with trait package '%s', which no active Content Set contains."),
					*Actor.ToString(), *GetNameSafe(Start.Package)));
			}

			const FName PackageId = Start.Package->PackageId;
			const int32 Before = State.Attachments.Num();

			// The first recipient publishes it. For the others the contents are the same, so
			// there is still one package at revision 1.
			if (!FTraitModel::PublishPackage(State, Context, Start.Issuer, PackageId, PackageId,
					FTraitModel::MakeGrants(*Start.Package), OutError) ||
				!FTraitModel::AttachPackageForDays(State, Context, Actor, Start.Issuer, PackageId, Start.Days, OutError))
			{
				return false;
			}
			if (State.Attachments.Num() == Before)
			{
				return Refuse(OutError, FString::Printf(TEXT("%s starts with package '%s' of %s twice."),
					*Actor.ToString(), *PackageId.ToString(), *Start.Issuer.ToString()));
			}
		}
		return true;
	}

	/** The limits of whoever in this simulation reads the value. */
	static void Limit(FTraitBreakdown& Breakdown)
	{
		if (Breakdown.Target == FKnowledgeExploration::GetCuriosityTarget())
		{
			Breakdown.bLimited = true;
			Breakdown.Minimum = FKnowledgeExploration::MinCuriosity;
			Breakdown.Maximum = FKnowledgeExploration::MaxCuriosity;
			Breakdown.EffectiveValue = FMath::Clamp(Breakdown.EffectiveValue, Breakdown.Minimum, Breakdown.Maximum);
		}
	}

	static bool CheckRules(
		TConstArrayView<FTraitRuleRow> Rows,
		TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
		const FLivingWorldSimulationState& State,
		FString& OutError
	)
	{
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const FTraitRuleRow& Row = Rows[Index];
			if (!Row.Rule || !Rules.Contains(Row.Rule))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("TraitRules[%d] uses rule '%s', which no active Content Set contains."), Index, *GetNameSafe(Row.Rule)));
			}
			if (Row.ActorKind.IsNone() && !Row.ActorId.IsNone())
			{
				return Refuse(OutError, FString::Printf(
					TEXT("TraitRules[%d] names actor '%s' without its kind."), Index, *Row.ActorId.ToString()));
			}
			if (Row.ActorKind == FActorTraits::FactionKind && !Row.ActorId.IsNone() && !State.Factions.ContainsByPredicate(
				[&Row](const FFactionInstanceState& Faction) { return Faction.FactionId == Row.ActorId; }))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("TraitRules[%d] is for faction '%s', which does not exist."), Index, *Row.ActorId.ToString()));
			}
			if (Row.Rule->When.Watches == ETraitCircumstance::NeedShortfall &&
				!Row.ActorKind.IsNone() && Row.ActorKind != FActorTraits::FactionKind)
			{
				return Refuse(OutError, FString::Printf(
					TEXT("TraitRules[%d]: rule '%s' watches a need, and only factions have needs. Kind '%s' could never meet it."),
					Index, *Row.Rule->RuleId.ToString(), *Row.ActorKind.ToString()));
			}
			for (int32 Other = 0; Other < Index; ++Other)
			{
				if (Rows[Other].Rule == Row.Rule && Rows[Other].ActorKind == Row.ActorKind && Rows[Other].ActorId == Row.ActorId)
				{
					return Refuse(OutError, FString::Printf(TEXT("TraitRules has rule '%s' twice for the same actors."),
						*Row.Rule->RuleId.ToString()));
				}
			}
		}
		return true;
	}

	/** What is known this morning of everything that is watched, by actor and name. */
	static TArray<FRecordedCircumstance> Measure(
		const FLivingWorldSimulationState& State, TConstArrayView<FTraitCircumstanceKey> Watched)
	{
		TArray<FRecordedCircumstance> Results;
		if (Watched.IsEmpty())
		{
			return Results;
		}

		TMap<TTuple<FTraitActor, FName>, float> Formulas;
		for (const FRecordedBaseValue& Entry : State.Traits.RecordedBases)
		{
			Formulas.Add({ Entry.Actor, Entry.Target.GetTagName() }, Entry.Value);
		}
		auto Add = [&](const FTraitActor& Actor, const FFactionInstanceState* Faction, TConstArrayView<FTraitBaseValue> Authored)
		{
			for (const FTraitCircumstanceKey& Key : Watched)
			{
				TOptional<float> Value;
				if (Key.Kind == ETraitCircumstance::BaseValue)
				{
					if (const float* Formula = Formulas.Find({ Actor, Key.Id }))
					{
						Value = *Formula;
					}
					else if (Faction && Key.Id == FKnowledgeExploration::GetCuriosityTarget().GetTagName())
					{
						Value = Faction->Curiosity;
					}
					else if (const FTraitBaseValue* Base = Authored.FindByPredicate(
						[&Key](const FTraitBaseValue& Entry) { return Entry.Target.GetTagName() == Key.Id; }))
					{
						Value = Base->Value;
					}
				}
				else if (const FFactionNeedState* Need = Faction ? Faction->Needs.FindByPredicate(
					[&Key](const FFactionNeedState& Entry) { return Entry.NeedId == Key.Id; }) : nullptr;
					Need && Need->Shortfall >= 0.f)
				{
					Value = Need->Shortfall;
				}
				if (Value.IsSet() && !Key.Id.IsNone())
				{
					FRecordedCircumstance& Result = Results.AddDefaulted_GetRef();
					Result.Actor = Actor;
					Result.Key = Key;
					Result.Value = Value.GetValue();
				}
			}
		};
		for (const FFactionInstanceState& Faction : State.Factions)
		{
			Add(FActorTraits::MakeFaction(Faction.FactionId), &Faction, {});
		}
		for (const FTraitActorRecord& Record : State.Traits.OtherActors)
		{
			Add(Record.Actor, nullptr, Record.BaseValues);
		}
		Results.Sort([](const FRecordedCircumstance& A, const FRecordedCircumstance& B)
		{
			return A.Actor == B.Actor ? A.Key < B.Key : A.Actor < B.Actor;
		});
		return Results;
	}

	static bool CheckFormulas(TConstArrayView<FBaseValueRule> Rules, FString& OutError)
	{
		for (int32 Index = 0; Index < Rules.Num(); ++Index)
		{
			const FBaseValueRule& Rule = Rules[Index];
			if (!Rule.Target.IsValid() || !Rule.Formula || Rule.Formula->HasAnyClassFlags(CLASS_Abstract))
			{
				return Refuse(OutError, FString::Printf(
					TEXT("BaseValueFormulas[%d] needs a target and a formula that is not abstract."), Index));
			}
			for (int32 Other = 0; Other < Index; ++Other)
			{
				if (Rules[Other].Target == Rule.Target && Rules[Other].ActorKind == Rule.ActorKind)
				{
					return Refuse(OutError, FString::Printf(
						TEXT("BaseValueFormulas has two rows for '%s' and kind '%s', so neither could win."),
						*Rule.Target.ToString(), *Rule.ActorKind.ToString()));
				}
			}
		}
		return true;
	}
}

FTraitActor FActorTraits::MakeFaction(const FName FactionId)
{
	return FTraitActor(FactionKind, FactionId);
}

FTraitContext FActorTraits::MakeContext(
	const FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits
)
{
	FTraitContext Context;
	Context.Traits = Traits;
	Context.Day = State.SimulatedDayCount + 1;
	Context.ExternalActors.Reserve(State.Factions.Num());
	for (const FFactionInstanceState& Faction : State.Factions)
	{
		Context.ExternalActors.Add(MakeFaction(Faction.FactionId));
	}
	return Context;
}

bool FActorTraits::AddActor(
	FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	const FTraitActor& Actor,
	TConstArrayView<FTraitBaseValue> BaseValues,
	FString& OutError
)
{
	if (Actor.Kind == FactionKind)
	{
		return LivingWorldActorTraits::Refuse(OutError, FString::Printf(
			TEXT("'%s' cannot be added: the kind Faction is for the factions of the scenario."), *Actor.ToString()));
	}
	return FTraitModel::AddActor(State.Traits, MakeContext(State, Traits), Actor, BaseValues, OutError);
}

bool FActorTraits::StageStart(
	const UScenarioDefinition& Scenario,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
	TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
	FLivingWorldSimulationState& State,
	FString& OutError
)
{
	using namespace LivingWorldActorTraits;

	OutError.Reset();
	State.Traits = FTraitWorldState();

	if (!CheckFormulas(Scenario.BaseValueFormulas, OutError) || !CheckRules(Scenario.TraitRules, Rules, State, OutError))
	{
		return false;
	}

	// Everybody first, so that any of them can be an issuer.
	for (const FScenarioTraitActorStart& Start : Scenario.OtherActors)
	{
		if (!AddActor(State, Traits, Start.Actor, Start.BaseValues, OutError))
		{
			return false;
		}
	}

	const FTraitContext Context = MakeContext(State, Traits);

	for (const FScenarioTraitActorStart& Start : Scenario.OtherActors)
	{
		if (!StageActor(Start.Actor, Start.StartingTraits, Start.StartingPackages,
			Context, Packages, State.Traits, OutError))
		{
			return false;
		}
	}

	for (const FScenarioFactionStart& Start : Scenario.FactionStarts)
	{
		if (!StageActor(MakeFaction(Start.FactionId), Start.StartingTraits, Start.StartingPackages,
			Context, Packages, State.Traits, OutError))
		{
			return false;
		}
	}
	return true;
}

void FActorTraits::BeginDay(FLivingWorldSimulationState& State, TConstArrayView<TObjectPtr<UTraitDefinition>> Traits)
{
	FTraitContext Context = MakeContext(State, Traits);
	Context.Day = State.SimulatedDayCount;
	FTraitModel::AdvanceDay(State.Traits, Context);
}

void FActorTraits::RunRules(
	FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	TConstArrayView<FTraitRuleRow> Rules
)
{
	State.Traits.Circumstances = LivingWorldActorTraits::Measure(State, FTraitModel::FindWatched(Traits, Rules));

	FTraitContext Context = MakeContext(State, Traits);
	Context.Rules = Rules;
	Context.Day = State.SimulatedDayCount;
	FTraitModel::RunRules(State.Traits, Context);
}

int32 FActorTraits::DropUnusedExposure(FTraitWorldState& Traits, TConstArrayView<FTraitRuleRow> Rules)
{
	return Traits.Exposure.RemoveAll([&Rules](const FTraitExposure& Entry)
	{
		return !Rules.ContainsByPredicate([&Entry](const FTraitRuleRow& Row)
		{
			return Row.Rule && Row.Rule->RuleId == Entry.RuleId && Row.AppliesTo(Entry.Actor);
		});
	});
}

bool FActorTraits::Validate(
	const FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	TConstArrayView<TObjectPtr<UTraitPackageDefinition>> Packages,
	TConstArrayView<TObjectPtr<UTraitRuleDefinition>> Rules,
	FString& OutError
)
{
	for (const FTraitActorRecord& Record : State.Traits.OtherActors)
	{
		if (Record.Actor.Kind == FactionKind)
		{
			return LivingWorldActorTraits::Refuse(OutError, FString::Printf(
				TEXT("There is no faction '%s'."), *Record.Actor.Id.ToString()));
		}
	}
	return FTraitModel::Validate(State.Traits, MakeContext(State, Traits), Packages, Rules, OutError);
}

float FActorTraits::GetAuthoredBase(
	const FLivingWorldSimulationState& State,
	const FTraitActor& Actor,
	const FGameplayTag& Target,
	ETraitBaseSource& OutSource
)
{
	OutSource = ETraitBaseSource::None;

	if (Actor.Kind == FactionKind)
	{
		const FFactionInstanceState* Faction = Target == FKnowledgeExploration::GetCuriosityTarget()
			? State.Factions.FindByPredicate(
				[&Actor](const FFactionInstanceState& Candidate) { return Candidate.FactionId == Actor.Id; })
			: nullptr;
		OutSource = Faction ? ETraitBaseSource::Authored : ETraitBaseSource::None;
		return Faction ? Faction->Curiosity : 0.f;
	}

	const FTraitBaseValue* Authored = FTraitModel::FindAuthoredBase(State.Traits, Actor, Target);
	OutSource = Authored ? ETraitBaseSource::Authored : ETraitBaseSource::None;
	return Authored ? Authored->Value : 0.f;
}

float FActorTraits::GetBase(
	const FLivingWorldSimulationState& State,
	const FTraitActor& Actor,
	const FGameplayTag& Target,
	ETraitBaseSource& OutSource
)
{
	if (const FRecordedBaseValue* Recorded = FTraitModel::FindRecordedBase(State.Traits, Actor, Target))
	{
		OutSource = ETraitBaseSource::Formula;
		return Recorded->Value;
	}
	return GetAuthoredBase(State, Actor, Target, OutSource);
}

FTraitBreakdown FActorTraits::Explain(
	const FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	const FTraitActor& Actor,
	const FGameplayTag& Target,
	const TOptional<float> Base
)
{
	ETraitBaseSource Source = ETraitBaseSource::Caller;
	const float BaseValue = Base.IsSet() ? Base.GetValue() : GetBase(State, Actor, Target, Source);

	FTraitBreakdown Result = FTraitModel::Explain(State.Traits, Traits, Actor, Target, BaseValue);
	Result.BaseSource = Source;

	LivingWorldActorTraits::Limit(Result);
	return Result;
}

TArray<float> FActorTraits::Forecast(
	const FLivingWorldSimulationState& State,
	TConstArrayView<TObjectPtr<UTraitDefinition>> Traits,
	TConstArrayView<FTraitRuleRow> Rules,
	const FTraitActor& Actor,
	const FGameplayTag& Target,
	const int32 DaysAhead
)
{
	ETraitBaseSource Source;
	const float Base = GetBase(State, Actor, Target, Source);
	FTraitWorldState Imagined = FTraitModel::CopyActor(State.Traits, Actor);
	FTraitContext Context;
	Context.Traits = Traits;
	Context.Rules = Rules;
	if (Actor.Kind == FactionKind)
	{
		Context.ExternalActors = { Actor };
	}
	Context.Day = State.SimulatedDayCount;

	TArray<float> Values;
	Values.Reserve(DaysAhead + 1);
	for (int32 Day = 0; Day <= DaysAhead; ++Day, ++Context.Day)
	{
		if (Day > 0)
		{
			FTraitModel::AdvanceDay(Imagined, Context);
			FTraitModel::RunRules(Imagined, Context);
		}
		FTraitBreakdown Breakdown = FTraitModel::Explain(Imagined, Traits, Actor, Target, Base);
		LivingWorldActorTraits::Limit(Breakdown);
		Values.Add(Breakdown.EffectiveValue);
	}
	return Values;
}

TArray<FTraitRuleProgress> FActorTraits::GetRuleProgress(
	const FTraitWorldState& Traits,
	TConstArrayView<FTraitRuleRow> Rules,
	const FTraitActor& Actor,
	const FGameplayTag& Target
)
{
	TArray<FTraitRuleProgress> Results;
	for (const FTraitRuleRow& Row : Rules)
	{
		const UTraitRuleDefinition* Rule = Row.Rule;
		if (!Rule || !Row.AppliesTo(Actor) ||
			Results.ContainsByPredicate([Rule](const FTraitRuleProgress& Entry) { return Entry.RuleId == Rule->RuleId; }) ||
			(Target.IsValid() && !(Rule->Trait && Rule->Trait->Effects.ContainsByPredicate(
				[&Target](const FTraitEffect& Effect) { return Effect.Target == Target; }))))
		{
			continue;
		}

		FTraitRuleProgress& Result = Results.AddDefaulted_GetRef();
		Result.RuleId = Rule->RuleId;
		Result.DaysNeeded = Rule->DaysNeeded;
		Result.Watches = Rule->When.DescribeWatched();
		Result.Needs = Rule->When.DescribeNeeded();
		if (const FTraitExposure* Counted = Traits.Exposure.FindByPredicate([&](const FTraitExposure& Entry)
			{
				return Entry.Actor == Actor && Entry.RuleId == Rule->RuleId;
			}))
		{
			Result.DaysCounted = Counted->Days;
			Result.bHasGiven = Counted->bHasGiven;
		}
		const FTraitCircumstanceKey Key = Rule->When.GetKey();
		if (const FRecordedCircumstance* Recorded = Traits.Circumstances.FindByPredicate(
			[&](const FRecordedCircumstance& Entry) { return Entry.Actor == Actor && Entry.Key == Key; }))
		{
			Result.bMeasured = true;
			Result.Measured = Recorded->Value;
		}
	}
	Results.Sort([](const FTraitRuleProgress& A, const FTraitRuleProgress& B) { return A.RuleId.LexicalLess(B.RuleId); });
	return Results;
}

const FBaseValueRule* FActorTraits::FindFormula(
	TConstArrayView<FBaseValueRule> Rules,
	const FTraitActor& Actor,
	const FGameplayTag& Target
)
{
	const FBaseValueRule* ForAll = nullptr;
	for (const FBaseValueRule& Rule : Rules)
	{
		if (Rule.Target == Target && Rule.ActorKind == Actor.Kind)
		{
			return &Rule;
		}
		if (Rule.Target == Target && Rule.ActorKind.IsNone())
		{
			ForAll = &Rule;
		}
	}
	return ForAll;
}

bool FActorTraits::IsReadBySimulation(const FGameplayTag& Target)
{
	return Target == FKnowledgeExploration::GetCuriosityTarget();
}
