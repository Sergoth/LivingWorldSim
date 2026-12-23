#include "Subsystems/LivingWorldSimSubsystem.h"

#include "Data/BaseValueFormula.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Simulation/ActorTraits.h"

UWorld* UBaseValueFormula::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

float UBaseValueFormula::CalculateBaseValue_Implementation(
	const FTraitActor& Actor, const FGameplayTag Target, const float AuthoredValue) const
{
	return AuthoredValue;
}

namespace LivingWorldTraitFacade
{
	static bool Report(const bool bDone, const TCHAR* Function, const FString& Error)
	{
		if (!bDone)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s refused, nothing has changed: %s"), Function, *Error);
		}
		return bDone;
	}

	/** Everybody who can have traits, by name. */
	static TArray<FTraitActor> ListActors(const FLivingWorldSimulationState& State)
	{
		TArray<FTraitActor> Actors = FActorTraits::MakeContext(State, {}).ExternalActors;
		for (const FTraitActorRecord& Record : State.Traits.OtherActors)
		{
			Actors.Add(Record.Actor);
		}
		Actors.Sort();
		return Actors;
	}
}

bool ULivingWorldSimSubsystem::CanChangeTraits(FString& OutError) const
{
	OutError = bRunningBaseFormulas
		? TEXT("A formula is running, and formulas may only read.")
		: TEXT("");
	return !bRunningBaseFormulas;
}

bool ULivingWorldSimSubsystem::SetPersonalTrait(
	const FTraitActor& Actor, const FName TraitId, const FName SourceId, const float Strength, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) && FTraitModel::SetPersonalTrait(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, TraitId, SourceId, Strength, OutError),
		TEXT("SetPersonalTrait"), OutError);
}

bool ULivingWorldSimSubsystem::GrantTrait(
	const FTraitActor& Actor, const FName TraitId, const FName SourceId, const float Strength, const int32 Days, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) && FTraitModel::GrantTrait(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, TraitId, SourceId, Strength, Days, OutError),
		TEXT("GrantTrait"), OutError);
}

bool ULivingWorldSimSubsystem::RemovePersonalTrait(
	const FTraitActor& Actor, const FName TraitId, const FName SourceId, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) &&
			FTraitModel::RemovePersonalTrait(SimulationState.Traits, Actor, TraitId, SourceId, OutError),
		TEXT("RemovePersonalTrait"), OutError);
}

bool ULivingWorldSimSubsystem::PublishTraitPackage(
	const FTraitActor& Issuer, const UTraitPackageDefinition* Package, FString& OutError)
{
	bool bDone = CanChangeTraits(OutError);
	if (bDone && (!Package || !TraitPackageDefinitions.Contains(Package)))
	{
		OutError = FString::Printf(TEXT("Trait package '%s' is not in the active content."), *GetNameSafe(Package));
		bDone = false;
	}
	return LivingWorldTraitFacade::Report(
		bDone && FTraitModel::PublishPackage(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Issuer, Package->PackageId, Package->PackageId,
			FTraitModel::MakeGrants(*Package), OutError),
		TEXT("PublishTraitPackage"), OutError);
}

bool ULivingWorldSimSubsystem::PublishTraitPackageContents(
	const FTraitActor& Issuer, const FName PackageId, const TArray<FTraitGrant>& Traits, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) && FTraitModel::PublishPackage(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Issuer, PackageId, NAME_None, Traits, OutError),
		TEXT("PublishTraitPackageContents"), OutError);
}

bool ULivingWorldSimSubsystem::AttachTraitPackage(
	const FTraitActor& Actor, const FTraitActor& Issuer, const FName PackageId, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) && FTraitModel::AttachPackage(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, Issuer, PackageId, OutError),
		TEXT("AttachTraitPackage"), OutError);
}

bool ULivingWorldSimSubsystem::AttachTraitPackageForDays(
	const FTraitActor& Actor, const FTraitActor& Issuer, const FName PackageId, const int32 Days, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) && FTraitModel::AttachPackageForDays(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, Issuer, PackageId, Days, OutError),
		TEXT("AttachTraitPackageForDays"), OutError);
}

bool ULivingWorldSimSubsystem::DetachTraitPackage(
	const FTraitActor& Actor, const FTraitActor& Issuer, const FName PackageId, FString& OutError)
{
	return LivingWorldTraitFacade::Report(
		CanChangeTraits(OutError) &&
			FTraitModel::DetachPackage(SimulationState.Traits,
				FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, Issuer, PackageId, OutError),
		TEXT("DetachTraitPackage"), OutError);
}

bool ULivingWorldSimSubsystem::AddTraitActor(
	const FTraitActor& Actor, const TArray<FTraitBaseValue>& BaseValues, FString& OutError)
{
	const bool bDone = CanChangeTraits(OutError) &&
		FActorTraits::AddActor(SimulationState, TraitDefinitions, Actor, BaseValues, OutError);
	if (bDone)
	{
		RunBaseFormulas(Actor);
	}
	return LivingWorldTraitFacade::Report(bDone, TEXT("AddTraitActor"), OutError);
}

bool ULivingWorldSimSubsystem::RemoveTraitActor(const FTraitActor& Actor, FString& OutError)
{
	int32 LostAttachments = 0;
	const bool bDone = CanChangeTraits(OutError) &&
		FTraitModel::RemoveActor(SimulationState.Traits,
			FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor, LostAttachments, OutError);
	if (LostAttachments > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("RemoveTraitActor: the packages of %s are gone with it, and others received them %d times."),
			*Actor.ToString(), LostAttachments);
	}
	return LivingWorldTraitFacade::Report(bDone, TEXT("RemoveTraitActor"), OutError);
}

bool ULivingWorldSimSubsystem::RefreshBaseValues(const FTraitActor& Actor, FString& OutError)
{
	bool bDone = CanChangeTraits(OutError);
	if (bDone && !Actor.IsScenario())
	{
		bDone = CheckTraitActor(Actor, OutError);
	}
	if (bDone)
	{
		RunBaseFormulas(Actor);
	}
	return LivingWorldTraitFacade::Report(bDone, TEXT("RefreshBaseValues"), OutError);
}

bool ULivingWorldSimSubsystem::CheckTraitActor(const FTraitActor& Actor, FString& OutError) const
{
	const bool bExists = FTraitModel::Exists(
		SimulationState.Traits, FActorTraits::MakeContext(SimulationState, TraitDefinitions), Actor);
	OutError = bExists ? FString() : FString::Printf(TEXT("There is no actor '%s'."), *Actor.ToString());
	return bExists;
}

void ULivingWorldSimSubsystem::RunBaseFormulas(const FTraitActor& Only)
{
	TArray<FRecordedBaseValue>& Records = SimulationState.Traits.RecordedBases;
	const bool bAll = Only.IsScenario();

	if (bRunningBaseFormulas || (BaseValueFormulas.IsEmpty() && Records.IsEmpty()))
	{
		return;
	}

	TArray<FGameplayTag> Targets;
	for (const FBaseValueRule& Rule : BaseValueFormulas)
	{
		Targets.AddUnique(Rule.Target);
	}
	Targets.Sort([](const FGameplayTag& A, const FGameplayTag& B) { return A.GetTagName().LexicalLess(B.GetTagName()); });

	const TArray<FTraitActor> Actors = bAll
		? LivingWorldTraitFacade::ListActors(SimulationState)
		: TArray<FTraitActor>{ Only };

	// Fresh objects every time, so that no formula can carry something over that a save
	// would not know about.
	TMap<UClass*, TStrongObjectPtr<UBaseValueFormula>> Formulas;
	TArray<FRecordedBaseValue> Results;
	{
		const TGuardValue<bool> Running(bRunningBaseFormulas, true);

		for (const FTraitActor& Actor : Actors)
		{
			for (const FGameplayTag& Target : Targets)
			{
				const FBaseValueRule* Rule = FActorTraits::FindFormula(BaseValueFormulas, Actor, Target);
				if (!Rule || !Rule->Formula)
				{
					continue;
				}

				TStrongObjectPtr<UBaseValueFormula>& Formula = Formulas.FindOrAdd(Rule->Formula.Get());
				if (!Formula)
				{
					Formula.Reset(NewObject<UBaseValueFormula>(this, Rule->Formula, NAME_None, RF_Transient));
				}

				ETraitBaseSource Source;
				const float Authored = FActorTraits::GetAuthoredBase(SimulationState, Actor, Target, Source);
				FRecordedBaseValue Result;
				Result.Actor = Actor;
				Result.Target = Target;
				Result.Value = Formula->CalculateBaseValue(Actor, Target, Authored);

				if (!FMath::IsFinite(Result.Value))
				{
					const FRecordedBaseValue* Last =
						FTraitModel::FindRecordedBase(SimulationState.Traits, Actor, Target);
					UE_LOG(LogTemp, Warning,
						TEXT("Base value | %s | %s: formula %s returned no valid number. %s %.2f stays."),
						*Actor.ToString(), *Target.ToString(), *Rule->Formula->GetName(),
						Last ? TEXT("The last result") : TEXT("The authored value"), Last ? Last->Value : Authored);
					if (!Last)
					{
						continue;
					}
					Result.Value = Last->Value;
				}
				Results.Add(Result);
			}
		}
	}

	// All at once, and without the results of formulas that no longer apply.
	Records.RemoveAll([bAll, &Only](const FRecordedBaseValue& Entry) { return bAll || Entry.Actor == Only; });
	Records.Append(MoveTemp(Results));
	Records.Sort([](const FRecordedBaseValue& A, const FRecordedBaseValue& B)
	{
		return A.Actor == B.Actor ? A.Target.GetTagName().LexicalLess(B.Target.GetTagName()) : A.Actor < B.Actor;
	});
}

void ULivingWorldSimSubsystem::StartScenarioTraits(const UScenarioDefinition& Scenario)
{
	BaseValueFormulas = Scenario.BaseValueFormulas;
	TraitRules = Scenario.TraitRules;
	RunBaseFormulas(FTraitActor());

	for (const FTraitRuleRow& Row : TraitRules)
	{
		FString Error;
		if (!Row.ActorId.IsNone() && !CheckTraitActor(FTraitActor(Row.ActorKind, Row.ActorId), Error))
		{
			UE_LOG(LogTemp, Log, TEXT("Traits | Scenario '%s' has rule '%s' for somebody who does not exist yet. %s"),
				*Scenario.GetName(), *Row.Rule->RuleId.ToString(), *Error);
		}
	}

	TArray<FGameplayTag> Targets;
	for (const FTraitActor& Actor : LivingWorldTraitFacade::ListActors(SimulationState))
	{
		for (const FGameplayTag& Target : FTraitModel::FindTargets(SimulationState.Traits, TraitDefinitions, Actor))
		{
			Targets.AddUnique(Target);
		}
	}

	// Neither is wrong, but both look as if traits did not work.
	for (const FGameplayTag& Target : Targets)
	{
		if (!FActorTraits::IsReadBySimulation(Target))
		{
			UE_LOG(LogTemp, Log,
				TEXT("Traits | Scenario '%s' changes '%s', which nothing in the simulation reads. The game can read it with GetEffectiveValue."),
				*Scenario.GetName(), *Target.ToString());
		}
		else if (!SimulationState.Knowledge.bEnabled)
		{
			UE_LOG(LogTemp, Log,
				TEXT("Traits | Scenario '%s' changes '%s', but Knowledge is off, so it has no effect on decisions."),
				*Scenario.GetName(), *Target.ToString());
		}
	}
}

FTraitBreakdown ULivingWorldSimSubsystem::GetTraitBreakdown(const FTraitActor& Actor, const FGameplayTag Target) const
{
	FString Error;
	if (!CheckTraitActor(Actor, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("Traits | %s Its values are 0."), *Error);
	}
	FTraitBreakdown Breakdown = FActorTraits::Explain(SimulationState, TraitDefinitions, Actor, Target);
	Breakdown.Day = SimulationState.SimulatedDayCount;
	Breakdown.Rules = FActorTraits::GetRuleProgress(SimulationState.Traits, TraitRules, Actor, Target);
	return Breakdown;
}

TArray<float> ULivingWorldSimSubsystem::GetTraitForecast(
	const FTraitActor& Actor, const FGameplayTag Target, const int32 Days) const
{
	FString Error;
	if (!CheckTraitActor(Actor, Error) || Days < 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("GetTraitForecast: %s"), Error.IsEmpty() ? TEXT("At least 1 day is needed.") : *Error);
		return {};
	}
	constexpr int32 MostDays = 365;
	TArray<float> Values = FActorTraits::Forecast(
		SimulationState, TraitDefinitions, TraitRules, Actor, Target, FMath::Min(Days, MostDays));
	Values.RemoveAt(0);
	return Values;
}

void ULivingWorldSimSubsystem::LogTraitForecast(
	const FTraitActor& Actor, const FGameplayTag Target, const int32 Days) const
{
	const TArray<float> Values = GetTraitForecast(Actor, Target, Days);
	if (Values.IsEmpty())
	{
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("Traits | %s | %s | expected after day %d, with %.2f today"), *Actor.ToString(),
		*Target.ToString(), SimulationState.SimulatedDayCount, GetEffectiveValue(Actor, Target));
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		UE_LOG(LogTemp, Log, TEXT("  Day %d  %.2f"), SimulationState.SimulatedDayCount + 1 + Index, Values[Index]);
	}
}

TArray<FTraitRuleProgress> ULivingWorldSimSubsystem::GetTraitExposure(const FTraitActor& Actor) const
{
	FString Error;
	if (!CheckTraitActor(Actor, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("GetTraitExposure: %s"), *Error);
		return {};
	}
	return FActorTraits::GetRuleProgress(SimulationState.Traits, TraitRules, Actor);
}

float ULivingWorldSimSubsystem::GetEffectiveValue(const FTraitActor& Actor, const FGameplayTag Target) const
{
	return GetTraitBreakdown(Actor, Target).EffectiveValue;
}

float ULivingWorldSimSubsystem::GetModifiedValue(
	const FTraitActor& Actor, const FGameplayTag Target, const float BaseValue) const
{
	return FActorTraits::Explain(SimulationState, TraitDefinitions, Actor, Target, BaseValue).EffectiveValue;
}

void ULivingWorldSimSubsystem::LogTraits(const FTraitActor& Actor) const
{
	FString Error;
	if (!Actor.IsScenario() && !CheckTraitActor(Actor, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("LogTraits: %s"), *Error);
		return;
	}

	for (const FTraitActor& Each : Actor.IsScenario()
		? LivingWorldTraitFacade::ListActors(SimulationState)
		: TArray<FTraitActor>{ Actor })
	{
		// Also values without any trait, if the actor has a base for them.
		TArray<FGameplayTag> Targets = FTraitModel::FindTargets(SimulationState.Traits, TraitDefinitions, Each);
		for (const FRecordedBaseValue& Entry : SimulationState.Traits.RecordedBases)
		{
			if (Entry.Actor == Each)
			{
				Targets.AddUnique(Entry.Target);
			}
		}
		if (const FTraitActorRecord* Record = FTraitModel::FindActor(SimulationState.Traits, Each))
		{
			for (const FTraitBaseValue& Entry : Record->BaseValues)
			{
				Targets.AddUnique(Entry.Target);
			}
		}

		if (Targets.IsEmpty())
		{
			UE_LOG(LogTemp, Log, TEXT("Traits | %s | no value is changed"), *Each.ToString());
		}
		for (const FGameplayTag& Target : Targets)
		{
			for (const FString& Line : FTraitModel::Describe(GetTraitBreakdown(Each, Target)))
			{
				UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
			}
		}
	}
}
