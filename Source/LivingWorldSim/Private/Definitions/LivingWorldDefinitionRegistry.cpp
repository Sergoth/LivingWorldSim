#include "Definitions/LivingWorldDefinitionRegistry.h"

#include "Data/ActionDefinition.h"
#include "Data/EvaluationRuleDefinition.h"
#include "Data/GoalDefinition.h"
#include "Data/NeedDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Data/ScenarioDefinition.h"
#include "Data/SimulationRuleDefinition.h"
#include "Data/StatDefinition.h"
#include "Data/TerritoryControlRulesDefinition.h"
#include "Data/TraitChangePreset.h"
#include "Data/TraitDefinition.h"
#include "Data/TraitPackageDefinition.h"
#include "Data/TraitRuleDefinition.h"
#include "Simulation/TraitModel.h"
#include "Data/UnitDefinition.h"
#include "Data/WorldGeographyDefinition.h"

namespace LivingWorldDefinitionRegistry
{
	using namespace LivingWorldDefinitionIdentity;

	bool LexicalNameLess(const FName& Left, const FName& Right)
	{
		return Left.ToString() < Right.ToString();
	}

	bool PrimaryAssetIdLess(
		const FPrimaryAssetId& Left,
		const FPrimaryAssetId& Right
	)
	{
		const FString LeftType = Left.PrimaryAssetType.ToString();
		const FString RightType = Right.PrimaryAssetType.ToString();
		if (LeftType != RightType)
		{
			return LeftType < RightType;
		}

		return Left.PrimaryAssetName.ToString()
			< Right.PrimaryAssetName.ToString();
	}

	FPrimaryAssetId GetPrimaryAssetId(const UObject* Object)
	{
		return Object ? Object->GetPrimaryAssetId() : FPrimaryAssetId();
	}

	FSoftObjectPath GetObjectPath(const UObject* Object)
	{
		return Object ? FSoftObjectPath(Object) : FSoftObjectPath();
	}

	bool HasUsablePrimaryAssetIdentity(const UObject* Object)
	{
		return Object
			&& Object->IsAsset()
			&& !Object->HasAnyFlags(RF_Transient)
			&& Object->GetPrimaryAssetId().IsValid();
	}

	FString MakeStableObjectKey(
		const UObject* Object,
		ELivingWorldDefinitionCategory Category
	)
	{
		return FString::Printf(
			TEXT("%03u|%s|%s"),
			static_cast<uint8>(Category),
			*GetPrimaryAssetId(Object).ToString(),
			*GetObjectPath(Object).ToString()
		);
	}

	FLivingWorldDefinitionDiagnostic MakeDiagnostic(
		ELivingWorldDefinitionDiagnosticCode Code,
		const FString& Message,
		const UObject* Subject = nullptr,
		const UObject* ReferringObject = nullptr,
		FName ReferringProperty = NAME_None,
		FName SemanticId = NAME_None,
		ELivingWorldDefinitionCategory Category =
			ELivingWorldDefinitionCategory::None,
		int32 ElementIndex = INDEX_NONE,
		const FString& ReferringPropertyPath = FString(),
		FPrimaryAssetId ConflictedPrimaryAssetId = FPrimaryAssetId()
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = ELivingWorldDefinitionDiagnosticSeverity::Error;
		Diagnostic.Code = Code;
		Diagnostic.Message = Message;
		Diagnostic.SubjectPrimaryAssetId = GetPrimaryAssetId(Subject);
		Diagnostic.SubjectPath = GetObjectPath(Subject);
		Diagnostic.ReferringPrimaryAssetId = GetPrimaryAssetId(ReferringObject);
		Diagnostic.ReferringPath = GetObjectPath(ReferringObject);
		Diagnostic.ReferringProperty = ReferringProperty;
		Diagnostic.SemanticId = SemanticId;
		Diagnostic.DefinitionCategory = Category;
		Diagnostic.ExpectedPrimaryAssetType =
			GetExpectedPrimaryAssetType(Category);
		Diagnostic.ReferringPropertyPath = ReferringPropertyPath.IsEmpty()
			? ReferringProperty.ToString()
			: ReferringPropertyPath;
		Diagnostic.ElementIndex = ElementIndex;
		Diagnostic.ConflictedPrimaryAssetId = ConflictedPrimaryAssetId;
		return Diagnostic;
	}

	struct FIdentityCandidate
	{
		TObjectPtr<UObject> Object = nullptr;
		ELivingWorldDefinitionCategory Category =
			ELivingWorldDefinitionCategory::None;
		FPrimaryAssetId PrimaryAssetId;
		FSoftObjectPath ObjectPath;
		FString StableObjectKey;
	};

	template <typename TDefinition>
	void GatherIdentityCandidates(
		const TArray<TObjectPtr<TDefinition>>& Definitions,
		ELivingWorldDefinitionCategory Category,
		TSet<const UObject*>& SeenObjects,
		TArray<FIdentityCandidate>& OutCandidates
	)
	{
		for (TDefinition* Definition : Definitions)
		{
			if (!Definition || SeenObjects.Contains(Definition))
			{
				continue;
			}

			SeenObjects.Add(Definition);
			FIdentityCandidate& Candidate = OutCandidates.AddDefaulted_GetRef();
			Candidate.Object = Definition;
			Candidate.Category = Category;
			Candidate.PrimaryAssetId = Definition->GetPrimaryAssetId();
			Candidate.ObjectPath = FSoftObjectPath(Definition);
			Candidate.StableObjectKey = MakeStableObjectKey(Definition, Category);
		}
	}

	void GatherIdentityRoot(
		UObject* Object,
		ELivingWorldDefinitionCategory Category,
		TSet<const UObject*>& SeenObjects,
		TArray<FIdentityCandidate>& OutCandidates
	)
	{
		if (!Object || SeenObjects.Contains(Object))
		{
			return;
		}

		SeenObjects.Add(Object);
		FIdentityCandidate& Candidate = OutCandidates.AddDefaulted_GetRef();
		Candidate.Object = Object;
		Candidate.Category = Category;
		Candidate.PrimaryAssetId = Object->GetPrimaryAssetId();
		Candidate.ObjectPath = FSoftObjectPath(Object);
		Candidate.StableObjectKey = MakeStableObjectKey(Object, Category);
	}

	void ValidateIdentityCandidates(
		TArray<FIdentityCandidate>& Candidates,
		ELivingWorldDefinitionRegistryBuildMode BuildMode,
		TSet<const UObject*>& OutUnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		Candidates.Sort(
			[](const FIdentityCandidate& Left, const FIdentityCandidate& Right)
			{
				return Left.StableObjectKey < Right.StableObjectKey;
			}
		);

		const bool bStrict = BuildMode
			== ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation;
		TArray<const FIdentityCandidate*> UsableCandidates;

		for (const FIdentityCandidate& Candidate : Candidates)
		{
			const bool bUsable = HasUsablePrimaryAssetIdentity(Candidate.Object);
			const bool bExpectedType = bUsable
				&& HasExpectedPrimaryAssetType(
					Candidate.PrimaryAssetId,
					Candidate.Category
				);

			if (bStrict && !bUsable)
			{
				OutUnavailableObjects.Add(Candidate.Object);
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::InvalidPrimaryAssetId,
					FString::Printf(
						TEXT("%s '%s' does not have usable persisted Primary Asset identity."),
						*GetCategoryName(Candidate.Category).ToString(),
						*Candidate.Object->GetName()
					),
					Candidate.Object,
					nullptr,
					NAME_None,
					NAME_None,
					Candidate.Category
				));
			}
			else if (bStrict && !bExpectedType)
			{
				OutUnavailableObjects.Add(Candidate.Object);
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType,
					FString::Printf(
						TEXT("%s '%s' has Primary Asset type '%s'; expected '%s'."),
						*GetCategoryName(Candidate.Category).ToString(),
						*Candidate.Object->GetName(),
						*Candidate.PrimaryAssetId.PrimaryAssetType.ToString(),
						*GetExpectedPrimaryAssetType(Candidate.Category).ToString()
					),
					Candidate.Object,
					nullptr,
					NAME_None,
					NAME_None,
					Candidate.Category
				));
			}

			// Relaxed transient construction deliberately omits synthesized IDs.
			// Persisted IDs participate only when they also match the typed contract.
			if (bUsable && bExpectedType)
			{
				UsableCandidates.Add(&Candidate);
			}
		}

		UsableCandidates.Sort(
			[](const FIdentityCandidate& Left, const FIdentityCandidate& Right)
			{
				if (Left.PrimaryAssetId != Right.PrimaryAssetId)
				{
					return PrimaryAssetIdLess(
						Left.PrimaryAssetId,
						Right.PrimaryAssetId
					);
				}
				return Left.StableObjectKey < Right.StableObjectKey;
			}
		);

		for (int32 GroupStart = 0; GroupStart < UsableCandidates.Num();)
		{
			int32 GroupEnd = GroupStart + 1;
			while (GroupEnd < UsableCandidates.Num()
				&& UsableCandidates[GroupEnd]->PrimaryAssetId
					== UsableCandidates[GroupStart]->PrimaryAssetId)
			{
				++GroupEnd;
			}

			if (GroupEnd - GroupStart > 1)
			{
				const FIdentityCandidate* Anchor = UsableCandidates[GroupStart];
				for (int32 Index = GroupStart; Index < GroupEnd; ++Index)
				{
					OutUnavailableObjects.Add(UsableCandidates[Index]->Object);
				}

				for (int32 Index = GroupStart + 1; Index < GroupEnd; ++Index)
				{
					const FIdentityCandidate* Conflict = UsableCandidates[Index];
					Diagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::ConflictingDefinition,
						FString::Printf(
							TEXT("Primary Asset ID '%s' resolves to both '%s' and '%s'."),
							*Anchor->PrimaryAssetId.ToString(),
							*Anchor->ObjectPath.ToString(),
							*Conflict->ObjectPath.ToString()
						),
						Conflict->Object,
						Anchor->Object,
						NAME_None,
						NAME_None,
						Conflict->Category,
						INDEX_NONE,
						FString(),
						Anchor->PrimaryAssetId
					));
				}
			}

			GroupStart = GroupEnd;
		}
	}

	template <typename TDefinition, typename TSemanticIdGetter>
	void BuildCategory(
		const TArray<TObjectPtr<TDefinition>>& InputDefinitions,
		ELivingWorldDefinitionCategory Category,
		TSemanticIdGetter GetSemanticId,
		TSet<const UObject*>& InOutUnavailableObjects,
		TArray<TObjectPtr<TDefinition>>& OutDefinitions,
		TMap<FName, TObjectPtr<TDefinition>>& OutById,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics,
		FName SemanticProperty = NAME_None
	)
	{
		struct FCategoryCandidate
		{
			TObjectPtr<TDefinition> Definition = nullptr;
			FName SemanticId = NAME_None;
			FString StableObjectKey;
		};

		TSet<const TDefinition*> SeenObjects;
		TArray<FCategoryCandidate> Candidates;

		for (TDefinition* Definition : InputDefinitions)
		{
			if (!Definition)
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::NullDefinition,
					FString::Printf(
						TEXT("%s collection contains a null definition."),
						*GetCategoryName(Category).ToString()
					),
					nullptr,
					nullptr,
					NAME_None,
					NAME_None,
					Category
				));
				continue;
			}

			if (SeenObjects.Contains(Definition))
			{
				continue;
			}
			SeenObjects.Add(Definition);

			FCategoryCandidate& Candidate = Candidates.AddDefaulted_GetRef();
			Candidate.Definition = Definition;
			Candidate.SemanticId = GetSemanticId(Definition);
			Candidate.StableObjectKey = MakeStableObjectKey(Definition, Category);
		}

		Candidates.Sort(
			[](const FCategoryCandidate& Left, const FCategoryCandidate& Right)
			{
				const FString LeftId = Left.SemanticId.ToString();
				const FString RightId = Right.SemanticId.ToString();
				return LeftId != RightId
					? LeftId < RightId
					: Left.StableObjectKey < Right.StableObjectKey;
			}
		);

		for (int32 GroupStart = 0; GroupStart < Candidates.Num();)
		{
			int32 GroupEnd = GroupStart + 1;
			while (GroupEnd < Candidates.Num()
				&& Candidates[GroupEnd].SemanticId
					== Candidates[GroupStart].SemanticId)
			{
				++GroupEnd;
			}

			const FName SemanticId = Candidates[GroupStart].SemanticId;
			if (SemanticId.IsNone())
			{
				for (int32 Index = GroupStart; Index < GroupEnd; ++Index)
				{
					Diagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::MissingSemanticId,
						FString::Printf(
							TEXT("%s '%s' has no semantic ID."),
							*GetCategoryName(Category).ToString(),
							*Candidates[Index].Definition->GetName()
						),
						Candidates[Index].Definition,
						Candidates[Index].Definition,
						SemanticProperty,
						NAME_None,
						Category
					));
				}
			}
			else if (GroupEnd - GroupStart > 1)
			{
				const FCategoryCandidate& Anchor = Candidates[GroupStart];
				for (int32 Index = GroupStart; Index < GroupEnd; ++Index)
				{
					InOutUnavailableObjects.Add(Candidates[Index].Definition);
				}

				for (int32 Index = GroupStart + 1; Index < GroupEnd; ++Index)
				{
					const FCategoryCandidate& Conflict = Candidates[Index];
					Diagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::DuplicateSemanticId,
						FString::Printf(
							TEXT("%s semantic ID '%s' is used by both '%s' and '%s'."),
							*GetCategoryName(Category).ToString(),
							*SemanticId.ToString(),
							*GetObjectPath(Anchor.Definition).ToString(),
							*GetObjectPath(Conflict.Definition).ToString()
						),
						Conflict.Definition,
						Anchor.Definition,
						SemanticProperty,
						SemanticId,
						Category
					));
				}
			}
			else if (!InOutUnavailableObjects.Contains(
				Candidates[GroupStart].Definition))
			{
				OutDefinitions.Add(Candidates[GroupStart].Definition);
				OutById.Add(SemanticId, Candidates[GroupStart].Definition);
			}

			GroupStart = GroupEnd;
		}
	}

	template <typename TRuleDefinition>
	void SortRuleDefinitions(
		TArray<TObjectPtr<TRuleDefinition>>& Definitions,
		ELivingWorldDefinitionCategory Category
	)
	{
		Definitions.Sort(
			[Category](
				const TRuleDefinition& Left,
				const TRuleDefinition& Right
			)
			{
				if (Left.ExecutionPriority != Right.ExecutionPriority)
				{
					return Left.ExecutionPriority < Right.ExecutionPriority;
				}

				const FString LeftRuleId = Left.RuleId.ToString();
				const FString RightRuleId = Right.RuleId.ToString();
				if (LeftRuleId != RightRuleId)
				{
					return LeftRuleId < RightRuleId;
				}

				return MakeStableObjectKey(&Left, Category)
					< MakeStableObjectKey(&Right, Category);
			}
		);
	}

	template <typename TDefinition>
	TSet<const TDefinition*> MakeActiveSet(
		TLivingWorldConstDefinitionView<TDefinition> Definitions
	)
	{
		TSet<const TDefinition*> Result;
		for (const TDefinition* Definition : Definitions)
		{
			Result.Add(Definition);
		}
		return Result;
	}

	void AddDependencyDiagnostic(
		const UObject* Owner,
		FName OwnerSemanticId,
		const FString& PropertyPath,
		int32 ElementIndex,
		const UObject* Dependency,
		ELivingWorldDefinitionCategory DependencyCategory,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics,
		ELivingWorldDefinitionDiagnosticCode InactiveCode =
			ELivingWorldDefinitionDiagnosticCode::MissingDependency
	)
	{
		const bool bConflicted = Dependency
			&& UnavailableObjects.Contains(Dependency);
		const ELivingWorldDefinitionDiagnosticCode Code = bConflicted
			? ELivingWorldDefinitionDiagnosticCode::ConflictedDependency
			: InactiveCode;
		const FString Message = bConflicted
			? FString::Printf(
				TEXT("'%s' property '%s' references %s '%s', which is unavailable because its identity is invalid or conflicted."),
				Owner ? *Owner->GetPathName() : TEXT("None"),
				*PropertyPath,
				*GetCategoryName(DependencyCategory).ToString(),
				Dependency ? *Dependency->GetPathName() : TEXT("None")
			)
			: FString::Printf(
				TEXT("'%s' property '%s' references %s '%s', which is not active."),
				Owner ? *Owner->GetPathName() : TEXT("None"),
				*PropertyPath,
				*GetCategoryName(DependencyCategory).ToString(),
				Dependency ? *Dependency->GetPathName() : TEXT("None")
			);
		Diagnostics.Add(MakeDiagnostic(
			Code,
			Message,
			Dependency,
			Owner,
			FName(*PropertyPath),
			OwnerSemanticId,
			DependencyCategory,
			ElementIndex,
			PropertyPath
		));
	}

	void ValidateTraits(
		const FLivingWorldDefinitionRegistry& Registry,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		using ECategory = ELivingWorldDefinitionCategory;

		const TSet<const UTraitDefinition*> Traits = MakeActiveSet(Registry.GetTraitDefinitions());
		auto Invalid = [&Diagnostics](
			const UObject* Owner, const FName OwnerId, const ECategory Category,
			const FString& PropertyPath, const int32 Index, const FString& Problem)
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::InvalidAuthoredValue,
				FString::Printf(TEXT("%s '%s': %s %s."), *GetCategoryName(Category).ToString(),
					*OwnerId.ToString(), *PropertyPath, *Problem),
				Owner, Owner, FName(*PropertyPath), OwnerId, Category, Index, PropertyPath));
		};

		const TSet<const UNeedDefinition*> Needs = MakeActiveSet(Registry.GetNeedDefinitions());
		auto CheckCircumstance = [&](const UObject* Owner, const FName OwnerId, const ECategory Category,
			const FString& Path, const int32 Index, const FTraitCircumstanceTest& Test)
		{
			if (Test.Watches == ETraitCircumstance::NeedShortfall && !Needs.Contains(Test.Need))
			{
				AddDependencyDiagnostic(Owner, OwnerId, Path + TEXT(".Need"),
					Index, Test.Need, ECategory::Need, UnavailableObjects, Diagnostics);
			}
			if (Test.Watches == ETraitCircumstance::BaseValue && !Test.BaseValue.IsValid())
			{
				Invalid(Owner, OwnerId, Category, Path + TEXT(".BaseValue"), Index, TEXT("is not set"));
			}
			if (!FMath::IsFinite(Test.Threshold))
			{
				Invalid(Owner, OwnerId, Category, Path + TEXT(".Threshold"), Index, TEXT("is not a number"));
			}
		};

		for (const UTraitDefinition* Trait : Registry.GetTraitDefinitions())
		{
			if (Trait->DurationDays < 0)
			{
				Invalid(Trait, Trait->TraitId, ECategory::Trait, TEXT("DurationDays"), INDEX_NONE,
					TEXT("must be at least 0, which is without end"));
			}
			if (Trait->MaxDays < 0 || Trait->MaxInstances < 1 || !FMath::IsFinite(Trait->MaxStrength) || Trait->MaxStrength < 0.f)
			{
				Invalid(Trait, Trait->TraitId, ECategory::Trait, TEXT("WhenGivenAgain"), INDEX_NONE,
					TEXT("has a limit that is negative or no number, or keeps fewer than 1"));
			}
			if (const FString Problem = FTraitModel::FindProblem(Trait->GetChange()); !Problem.IsEmpty())
			{
				Invalid(Trait, Trait->TraitId, ECategory::Trait,
					Trait->ChangePreset ? TEXT("ChangePreset") : TEXT("OwnChange"), INDEX_NONE, Problem);
			}

			for (int32 Index = 0; Index < Trait->Effects.Num(); ++Index)
			{
				const FTraitEffect& Effect = Trait->Effects[Index];
				const FString Path = FString::Printf(TEXT("Effects[%d]"), Index);

				if (!Effect.Target.IsValid())
				{
					Invalid(Trait, Trait->TraitId, ECategory::Trait, Path + TEXT(".Target"), Index, TEXT("is not set"));
				}
				if (!FMath::IsFinite(Effect.Amount))
				{
					Invalid(Trait, Trait->TraitId, ECategory::Trait, Path + TEXT(".Amount"), Index, TEXT("is not a number"));
				}

				for (int32 ConditionIndex = 0; ConditionIndex < Effect.Conditions.Num(); ++ConditionIndex)
				{
					const FTraitCondition& Condition = Effect.Conditions[ConditionIndex];
					if (Condition.Needs == ETraitConditionKind::Circumstance)
					{
						CheckCircumstance(Trait, Trait->TraitId, ECategory::Trait,
							FString::Printf(TEXT("%s.Conditions[%d].Circumstance"), *Path, ConditionIndex),
							ConditionIndex, Condition.Circumstance);
						continue;
					}

					const UTraitDefinition* Needed = Condition.Trait;
					if (!Traits.Contains(Needed))
					{
						AddDependencyDiagnostic(Trait, Trait->TraitId,
							FString::Printf(TEXT("%s.Conditions[%d].Trait"), *Path, ConditionIndex),
							ConditionIndex, Needed, ECategory::Trait, UnavailableObjects, Diagnostics);
					}
				}
			}
		}

		for (const UTraitRuleDefinition* Rule : Registry.GetTraitRuleDefinitions())
		{
			CheckCircumstance(Rule, Rule->RuleId, ECategory::TraitRule, TEXT("When"), INDEX_NONE, Rule->When);
			if (!Traits.Contains(Rule->Trait))
			{
				AddDependencyDiagnostic(Rule, Rule->RuleId, TEXT("Trait"),
					INDEX_NONE, Rule->Trait, ECategory::Trait, UnavailableObjects, Diagnostics);
			}
			if (!FMath::IsFinite(Rule->Strength) || Rule->Strength <= 0.f)
			{
				Invalid(Rule, Rule->RuleId, ECategory::TraitRule, TEXT("Strength"), INDEX_NONE, TEXT("must be above 0"));
			}
			if (Rule->DaysNeeded < 1 || Rule->RecoveryPerGoodDay < 0 || Rule->Days < 0)
			{
				Invalid(Rule, Rule->RuleId, ECategory::TraitRule, TEXT("DaysNeeded"), INDEX_NONE,
					TEXT("must be at least 1, and RecoveryPerGoodDay and Days at least 0"));
			}
		}

		for (const UTraitPackageDefinition* Package : Registry.GetTraitPackageDefinitions())
		{
			TSet<const UTraitDefinition*> Seen;
			for (int32 Index = 0; Index < Package->Traits.Num(); ++Index)
			{
				const FTraitPackageEntry& Entry = Package->Traits[Index];
				const FString Path = FString::Printf(TEXT("Traits[%d]"), Index);

				if (!Traits.Contains(Entry.Trait))
				{
					AddDependencyDiagnostic(Package, Package->PackageId, Path + TEXT(".Trait"),
						Index, Entry.Trait, ECategory::Trait, UnavailableObjects, Diagnostics);
				}
				else if (Seen.Contains(Entry.Trait))
				{
					Invalid(Package, Package->PackageId, ECategory::TraitPackage, Path + TEXT(".Trait"), Index,
						FString::Printf(TEXT("repeats trait '%s'"), *Entry.Trait->TraitId.ToString()));
				}
				Seen.Add(Entry.Trait);

				if (Entry.OnLeaving == ETraitOnLeaving::Fades && (!Entry.FadesBy || !Entry.FadesBy->Change.IsSet() ||
					!FTraitModel::FindProblem(Entry.FadesBy->Change).IsEmpty()))
				{
					Invalid(Package, Package->PackageId, ECategory::TraitPackage, Path + TEXT(".FadesBy"), Index,
						TEXT("needs a preset with a change that works"));
				}
				if (!FMath::IsFinite(Entry.Strength) || Entry.Strength <= 0.f)
				{
					Invalid(Package, Package->PackageId, ECategory::TraitPackage, Path + TEXT(".Strength"), Index,
						TEXT("must be above 0"));
				}
			}
		}
	}

	void ValidateDefinitionDependencies(
		const FLivingWorldDefinitionRegistry& Registry,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		const TSet<const UResourceDefinition*> Resources =
			MakeActiveSet(Registry.GetResourceDefinitions());
		const TSet<const UNeedDefinition*> Needs =
			MakeActiveSet(Registry.GetNeedDefinitions());
		const TSet<const UGoalDefinition*> Goals =
			MakeActiveSet(Registry.GetGoalDefinitions());
		const TSet<const UUnitDefinition*> Units =
			MakeActiveSet(Registry.GetUnitDefinitions());
		const TSet<const UStatDefinition*> Stats =
			MakeActiveSet(Registry.GetStatDefinitions());

		for (const UNeedDefinition* Need : Registry.GetNeedDefinitions())
		{
			if (!Resources.Contains(Need->TrackedResource))
			{
				AddDependencyDiagnostic(
					Need, Need->NeedId, TEXT("TrackedResource"), INDEX_NONE,
					Need->TrackedResource, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
			if (!Resources.Contains(Need->BaselineResource))
			{
				AddDependencyDiagnostic(
					Need, Need->NeedId, TEXT("BaselineResource"), INDEX_NONE,
					Need->BaselineResource, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
		}

		for (const UGoalDefinition* Goal : Registry.GetGoalDefinitions())
		{
			for (int32 Index = 0; Index < Goal->RelevantNeeds.Num(); ++Index)
			{
				const UNeedDefinition* Need = Goal->RelevantNeeds[Index];
				if (!Needs.Contains(Need))
				{
					AddDependencyDiagnostic(
						Goal, Goal->GoalId,
						FString::Printf(TEXT("RelevantNeeds[%d]"), Index), Index,
						Need, ELivingWorldDefinitionCategory::Need,
						UnavailableObjects, Diagnostics
					);
				}
			}
		}

		for (const UActionDefinition* Action : Registry.GetActionDefinitions())
		{
			if (Action->GoalInfluences.IsEmpty())
			{
				if (Action->LinkedGoal && !Goals.Contains(Action->LinkedGoal))
				{
					AddDependencyDiagnostic(
						Action, Action->ActionId, TEXT("LinkedGoal"), INDEX_NONE,
						Action->LinkedGoal, ELivingWorldDefinitionCategory::Goal,
						UnavailableObjects, Diagnostics
					);
				}
			}
			else
			{
				for (int32 Index = 0; Index < Action->GoalInfluences.Num(); ++Index)
				{
					const UGoalDefinition* Goal = Action->GoalInfluences[Index].Goal;
					if (!Goals.Contains(Goal))
					{
						AddDependencyDiagnostic(
							Action, Action->ActionId,
							FString::Printf(TEXT("GoalInfluences[%d].Goal"), Index),
							Index, Goal, ELivingWorldDefinitionCategory::Goal,
							UnavailableObjects, Diagnostics
						);
					}
				}
			}

			auto ValidateResourceAmounts = [
				&Resources, &UnavailableObjects, &Diagnostics, Action
			](const TArray<FResourceAmount>& Amounts, const TCHAR* PropertyName)
			{
				for (int32 Index = 0; Index < Amounts.Num(); ++Index)
				{
					if (!Resources.Contains(Amounts[Index].Resource))
					{
						AddDependencyDiagnostic(
							Action, Action->ActionId,
							FString::Printf(TEXT("%s[%d].Resource"), PropertyName, Index),
							Index, Amounts[Index].Resource,
							ELivingWorldDefinitionCategory::Resource,
							UnavailableObjects, Diagnostics
						);
					}
				}
			};

			ValidateResourceAmounts(Action->ResourceCosts, TEXT("ResourceCosts"));
			ValidateResourceAmounts(
				Action->ResourceReservations,
				TEXT("ResourceReservations")
			);
			ValidateResourceAmounts(Action->ResourceOutputs, TEXT("ResourceOutputs"));

			for (int32 Index = 0; Index < Action->UnitConversions.Num(); ++Index)
			{
				const FUnitConversionAmount& Conversion = Action->UnitConversions[Index];
				if (!Units.Contains(Conversion.FromUnit))
				{
					AddDependencyDiagnostic(
						Action, Action->ActionId,
						FString::Printf(TEXT("UnitConversions[%d].FromUnit"), Index),
						Index, Conversion.FromUnit,
						ELivingWorldDefinitionCategory::Unit,
						UnavailableObjects, Diagnostics
					);
				}
				if (!Units.Contains(Conversion.ToUnit))
				{
					AddDependencyDiagnostic(
						Action, Action->ActionId,
						FString::Printf(TEXT("UnitConversions[%d].ToUnit"), Index),
						Index, Conversion.ToUnit,
						ELivingWorldDefinitionCategory::Unit,
						UnavailableObjects, Diagnostics
					);
				}
			}

			for (int32 Index = 0; Index < Action->UnitOutputs.Num(); ++Index)
			{
				const FUnitOutputAmount& Output = Action->UnitOutputs[Index];
				if (!Units.Contains(Output.Unit))
				{
					AddDependencyDiagnostic(
						Action, Action->ActionId,
						FString::Printf(TEXT("UnitOutputs[%d].Unit"), Index),
						Index, Output.Unit,
						ELivingWorldDefinitionCategory::Unit,
						UnavailableObjects, Diagnostics
					);
				}
			}

			for (int32 Index = 0; Index < Action->UnitStatRequirements.Num(); ++Index)
			{
				const UStatDefinition* Stat =
					Action->UnitStatRequirements[Index].RequiredStat;
				if (!Stats.Contains(Stat))
				{
					AddDependencyDiagnostic(
						Action, Action->ActionId,
						FString::Printf(
							TEXT("UnitStatRequirements[%d].RequiredStat"),
							Index
						),
						Index, Stat, ELivingWorldDefinitionCategory::Stat,
						UnavailableObjects, Diagnostics
					);
				}
			}
		}

		for (const UUnitDefinition* Unit : Registry.GetUnitDefinitions())
		{
			TSet<const UStatDefinition*> SeenUnitStats;
			for (int32 Index = 0; Index < Unit->UnitStats.Num(); ++Index)
			{
				const UStatDefinition* Stat = Unit->UnitStats[Index].Stat;
				if (!Stats.Contains(Stat))
				{
					AddDependencyDiagnostic(
						Unit, Unit->UnitTypeId,
						FString::Printf(TEXT("UnitStats[%d].Stat"), Index),
						Index, Stat, ELivingWorldDefinitionCategory::Stat,
						UnavailableObjects, Diagnostics
					);
					continue;
				}

				if (SeenUnitStats.Contains(Stat))
				{
					Diagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::InvalidAuthoredValue,
						FString::Printf(
							TEXT("Unit '%s' contains duplicate stat '%s'."),
							*Unit->UnitTypeId.ToString(),
							*Stat->StatId.ToString()
						),
						Stat, Unit, TEXT("UnitStats"), Unit->UnitTypeId,
						ELivingWorldDefinitionCategory::Stat, Index,
						FString::Printf(TEXT("UnitStats[%d].Stat"), Index)
					));
				}
				else
				{
					SeenUnitStats.Add(Stat);
				}
			}
		}

		for (const UStatDefinition* Stat : Registry.GetStatDefinitions())
		{
			for (int32 Index = 0; Index < Stat->DerivedRules.Num(); ++Index)
			{
				const UStatDefinition* SourceStat = Stat->DerivedRules[Index].SourceStat;
				if (!Stats.Contains(SourceStat))
				{
					AddDependencyDiagnostic(
						Stat, Stat->StatId,
						FString::Printf(TEXT("DerivedRules[%d].SourceStat"), Index),
						Index, SourceStat, ELivingWorldDefinitionCategory::Stat,
						UnavailableObjects, Diagnostics
					);
				}
			}
		}

		for (const USimulationRuleDefinition* Rule :
			Registry.GetSimulationRuleDefinitions())
		{
			if (!Resources.Contains(Rule->DriverResource))
			{
				AddDependencyDiagnostic(
					Rule, Rule->RuleId, TEXT("DriverResource"), INDEX_NONE,
					Rule->DriverResource, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
			if (!Resources.Contains(Rule->AffectedResource))
			{
				AddDependencyDiagnostic(
					Rule, Rule->RuleId, TEXT("AffectedResource"), INDEX_NONE,
					Rule->AffectedResource, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
		}

		TMap<const UResourceDefinition*, const UEvaluationRuleDefinition*>
			EvaluationWriters;
		for (const UEvaluationRuleDefinition* Rule :
			Registry.GetEvaluationRuleDefinitions())
		{
			if (!Resources.Contains(Rule->OutputResource))
			{
				AddDependencyDiagnostic(
					Rule, Rule->RuleId, TEXT("OutputResource"), INDEX_NONE,
					Rule->OutputResource, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
			else if (const UEvaluationRuleDefinition* const* ExistingWriter =
				EvaluationWriters.Find(Rule->OutputResource))
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::MultipleEvaluationRuleWriters,
					FString::Printf(
						TEXT("Evaluation rules '%s' and '%s' both write Resource '%s'."),
						*(*ExistingWriter)->RuleId.ToString(),
						*Rule->RuleId.ToString(),
						*Rule->OutputResource->ResourceId.ToString()
					),
					Rule->OutputResource, Rule, TEXT("OutputResource"), Rule->RuleId,
					ELivingWorldDefinitionCategory::EvaluationRule
				));
			}
			else
			{
				EvaluationWriters.Add(Rule->OutputResource, Rule);
			}

			if (!Resources.Contains(Rule->MetricDefinition))
			{
				AddDependencyDiagnostic(
					Rule, Rule->RuleId, TEXT("MetricDefinition"), INDEX_NONE,
					Rule->MetricDefinition, ELivingWorldDefinitionCategory::Resource,
					UnavailableObjects, Diagnostics
				);
			}
		}

		ValidateTraits(Registry, UnavailableObjects, Diagnostics);
	}

	void ValidateDerivedStatCycles(
		const FLivingWorldDefinitionRegistry& Registry,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		const TSet<const UStatDefinition*> ActiveStats =
			MakeActiveSet(Registry.GetStatDefinitions());
		TMap<const UStatDefinition*, uint8> VisitState;
		TArray<const UStatDefinition*> Stack;
		TSet<FString> ReportedCycles;

		TFunction<void(const UStatDefinition*)> Visit =
			[&](const UStatDefinition* Stat)
			{
				VisitState.Add(Stat, 1);
				Stack.Add(Stat);

				TArray<const UStatDefinition*> Dependencies;
				for (const FDerivedStatRule& Rule : Stat->DerivedRules)
				{
					if (ActiveStats.Contains(Rule.SourceStat))
					{
						Dependencies.Add(Rule.SourceStat);
					}
				}
				Dependencies.Sort(
					[](const UStatDefinition& Left, const UStatDefinition& Right)
					{
						return LexicalNameLess(Left.StatId, Right.StatId);
					}
				);

				for (const UStatDefinition* Dependency : Dependencies)
				{
					const uint8 DependencyState = VisitState.FindRef(Dependency);
					if (DependencyState == 0)
					{
						Visit(Dependency);
					}
					else if (DependencyState == 1)
					{
						const int32 CycleStart = Stack.Find(Dependency);
						TArray<FString> CycleIds;
						for (int32 Index = FMath::Max(0, CycleStart);
							Index < Stack.Num(); ++Index)
						{
							CycleIds.Add(Stack[Index]->StatId.ToString());
						}
						CycleIds.Add(Dependency->StatId.ToString());

						const FString Cycle = FString::Join(CycleIds, TEXT(" -> "));
						if (!ReportedCycles.Contains(Cycle))
						{
							ReportedCycles.Add(Cycle);
							Diagnostics.Add(MakeDiagnostic(
								ELivingWorldDefinitionDiagnosticCode::DerivedStatDependencyCycle,
								FString::Printf(
									TEXT("Derived Stat dependency cycle: %s."), *Cycle
								),
								Dependency, Stat, TEXT("DerivedRules.SourceStat"),
								Dependency->StatId, ELivingWorldDefinitionCategory::Stat
							));
						}
					}
				}

				Stack.Pop();
				VisitState.Add(Stat, 2);
			};

		for (const UStatDefinition* Stat : Registry.GetStatDefinitions())
		{
			if (VisitState.FindRef(Stat) == 0)
			{
				Visit(Stat);
			}
		}
	}

	void ValidateTerritorySelection(
		const FLivingWorldDefinitionRegistry& Registry,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		const UTerritoryControlRulesDefinition* Selected =
			Registry.GetSelectedTerritoryRules();
		if (!Selected)
		{
			return;
		}

		const TSet<const UTerritoryControlRulesDefinition*> ActiveRules =
			MakeActiveSet(Registry.GetTerritoryRuleDefinitions());
		if (!ActiveRules.Contains(Selected))
		{
			const bool bConflicted = UnavailableObjects.Contains(Selected);
			Diagnostics.Add(MakeDiagnostic(
				bConflicted
					? ELivingWorldDefinitionDiagnosticCode::ConflictedDependency
					: ELivingWorldDefinitionDiagnosticCode::InvalidTerritoryRulesSelection,
				FString::Printf(
					TEXT("Selected Territory Rules '%s' are not active."),
					*Selected->GetPathName()
				),
				Selected,
				Registry.GetActiveScenario(),
				Registry.GetActiveScenario()
					? TEXT("TerritoryControlRules")
					: TEXT("SelectedTerritoryRules"),
				Selected->TerritoryRulesId,
				ELivingWorldDefinitionCategory::TerritoryRules
			));
		}
	}

	void ValidateScenarioClosure(
		const FLivingWorldDefinitionRegistry& Registry,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		const UScenarioDefinition* Scenario = Registry.GetActiveScenario();
		if (!Scenario)
		{
			return;
		}

		const UWorldGeographyDefinition* Geography = Registry.GetActiveGeography();
		if (!Geography || Scenario->AuthoredGeography != Geography)
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::InvalidScenarioReference,
				FString::Printf(
					TEXT("Scenario '%s' does not match the supplied active Geography."),
					*Scenario->GetPathName()
				),
				Geography, Scenario, TEXT("AuthoredGeography"), NAME_None,
				ELivingWorldDefinitionCategory::Geography
			));
		}

		const TSet<const UResourceDefinition*> Resources =
			MakeActiveSet(Registry.GetResourceDefinitions());
		const TSet<const UUnitDefinition*> Units =
			MakeActiveSet(Registry.GetUnitDefinitions());

		for (int32 FactionIndex = 0;
			FactionIndex < Scenario->FactionStarts.Num(); ++FactionIndex)
		{
			const FScenarioFactionStart& Start = Scenario->FactionStarts[FactionIndex];
			for (int32 Index = 0; Index < Start.StartingResources.Num(); ++Index)
			{
				const UResourceDefinition* Resource =
					Start.StartingResources[Index].ResourceDefinition;
				if (!Resources.Contains(Resource))
				{
					AddDependencyDiagnostic(
						Scenario, Start.FactionId,
						FString::Printf(
							TEXT("FactionStarts[%d].StartingResources[%d].ResourceDefinition"),
							FactionIndex, Index
						),
						Index, Resource, ELivingWorldDefinitionCategory::Resource,
						UnavailableObjects, Diagnostics,
						ELivingWorldDefinitionDiagnosticCode::InvalidScenarioReference
					);
				}
			}

			for (int32 Index = 0; Index < Start.StartingUnits.Num(); ++Index)
			{
				const UUnitDefinition* Unit = Start.StartingUnits[Index].UnitDefinition;
				if (!Units.Contains(Unit))
				{
					AddDependencyDiagnostic(
						Scenario, Start.FactionId,
						FString::Printf(
							TEXT("FactionStarts[%d].StartingUnits[%d].UnitDefinition"),
							FactionIndex, Index
						),
						Index, Unit, ELivingWorldDefinitionCategory::Unit,
						UnavailableObjects, Diagnostics,
						ELivingWorldDefinitionDiagnosticCode::InvalidScenarioReference
					);
				}
			}
		}
	}

	void CollectProvenanceSources(
		const FLivingWorldDefinitionRegistryInput& Input,
		TMap<const UObject*, TArray<FPrimaryAssetId>>& OutSourcesByObject,
		TMap<FSoftObjectPath, TArray<FPrimaryAssetId>>& OutSourcesByPath,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		TArray<const FLivingWorldDefinitionProvenanceInput*> Inputs;
		for (const FLivingWorldDefinitionProvenanceInput& Provenance :
			Input.DefinitionProvenance)
		{
			Inputs.Add(&Provenance);
		}
		Inputs.Sort(
			[](const FLivingWorldDefinitionProvenanceInput& Left,
				const FLivingWorldDefinitionProvenanceInput& Right)
			{
				return GetObjectPath(Left.Definition).ToString()
					< GetObjectPath(Right.Definition).ToString();
			}
		);

		for (const FLivingWorldDefinitionProvenanceInput* Provenance : Inputs)
		{
			if (!Provenance->Definition)
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::InvalidProvenance,
					TEXT("Definition provenance contains a null Definition.")
				));
				continue;
			}

			TArray<FPrimaryAssetId>& Sources =
				OutSourcesByObject.FindOrAdd(Provenance->Definition);
			for (const FPrimaryAssetId& SourceId :
				Provenance->ContributingContentSetIds)
			{
				if (!HasExpectedPrimaryAssetType(
					SourceId,
					ELivingWorldDefinitionCategory::ContentSet))
				{
					Diagnostics.Add(MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::InvalidProvenance,
						FString::Printf(
							TEXT("Definition '%s' has invalid contributing Content Set ID '%s'."),
							*Provenance->Definition->GetPathName(),
							*SourceId.ToString()
						),
						Provenance->Definition,
						nullptr,
						TEXT("ContributingContentSetIds"),
						NAME_None,
						ELivingWorldDefinitionCategory::ContentSet,
						INDEX_NONE,
						TEXT("DefinitionProvenance.ContributingContentSetIds")
					));
					continue;
				}

				if (!Sources.Contains(SourceId))
				{
					Sources.Add(SourceId);
				}
			}
		}

		for (const FLivingWorldDefinitionProvenanceInput* Provenance : Inputs)
		{
			if (!Provenance->Definition)
			{
				continue;
			}
			TArray<FPrimaryAssetId>& Sources =
				OutSourcesByObject.FindChecked(Provenance->Definition);
			Sources.Sort(PrimaryAssetIdLess);
			OutSourcesByPath.Add(GetObjectPath(Provenance->Definition), Sources);
		}
	}

	struct FActiveProvenanceObject
	{
		TObjectPtr<UObject> Object = nullptr;
		ELivingWorldDefinitionCategory Category =
			ELivingWorldDefinitionCategory::None;
	};

	template <typename TDefinition>
	void AddActiveProvenanceObjects(
		TLivingWorldConstDefinitionView<TDefinition> Definitions,
		ELivingWorldDefinitionCategory Category,
		TArray<FActiveProvenanceObject>& OutObjects
	)
	{
		for (const TDefinition* Definition : Definitions)
		{
			FActiveProvenanceObject& Entry = OutObjects.AddDefaulted_GetRef();
			Entry.Object = const_cast<TDefinition*>(Definition);
			Entry.Category = Category;
		}
	}

	void BuildProvenance(
		const FLivingWorldDefinitionRegistry& Registry,
		const TMap<const UObject*, TArray<FPrimaryAssetId>>& SourcesByObject,
		const TSet<const UObject*>& UnavailableObjects,
		TArray<FLivingWorldDefinitionProvenance>& OutProvenance,
		TMap<FSoftObjectPath, int32>& OutIndexByPath,
		TMap<FPrimaryAssetId, int32>& OutIndexByAssetId,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		TArray<FActiveProvenanceObject> ActiveObjects;
		AddActiveProvenanceObjects(
			Registry.GetResourceDefinitions(),
			ELivingWorldDefinitionCategory::Resource,
			ActiveObjects
		);
		AddActiveProvenanceObjects(Registry.GetNeedDefinitions(), ELivingWorldDefinitionCategory::Need, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetGoalDefinitions(), ELivingWorldDefinitionCategory::Goal, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetActionDefinitions(), ELivingWorldDefinitionCategory::Action, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetUnitDefinitions(), ELivingWorldDefinitionCategory::Unit, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetStatDefinitions(), ELivingWorldDefinitionCategory::Stat, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetSimulationRuleDefinitions(), ELivingWorldDefinitionCategory::SimulationRule, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetEvaluationRuleDefinitions(), ELivingWorldDefinitionCategory::EvaluationRule, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetTerritoryRuleDefinitions(), ELivingWorldDefinitionCategory::TerritoryRules, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetTraitDefinitions(), ELivingWorldDefinitionCategory::Trait, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetTraitPackageDefinitions(), ELivingWorldDefinitionCategory::TraitPackage, ActiveObjects);
		AddActiveProvenanceObjects(Registry.GetTraitRuleDefinitions(), ELivingWorldDefinitionCategory::TraitRule, ActiveObjects);

		if (Registry.GetActiveScenario())
		{
			FActiveProvenanceObject& Entry = ActiveObjects.AddDefaulted_GetRef();
			Entry.Object = const_cast<UScenarioDefinition*>(Registry.GetActiveScenario());
			Entry.Category = ELivingWorldDefinitionCategory::Scenario;
		}
		if (Registry.GetActiveGeography())
		{
			FActiveProvenanceObject& Entry = ActiveObjects.AddDefaulted_GetRef();
			Entry.Object = const_cast<UWorldGeographyDefinition*>(Registry.GetActiveGeography());
			Entry.Category = ELivingWorldDefinitionCategory::Geography;
		}

		TSet<const UObject*> ActiveSet;
		for (const FActiveProvenanceObject& Active : ActiveObjects)
		{
			ActiveSet.Add(Active.Object);
			FLivingWorldDefinitionProvenance& Provenance =
				OutProvenance.AddDefaulted_GetRef();
			Provenance.DefinitionCategory = Active.Category;
			Provenance.DefinitionPath = GetObjectPath(Active.Object);
			if (HasUsablePrimaryAssetIdentity(Active.Object)
				&& HasExpectedPrimaryAssetType(
					Active.Object->GetPrimaryAssetId(),
					Active.Category))
			{
				Provenance.DefinitionAssetId = Active.Object->GetPrimaryAssetId();
			}
			if (const TArray<FPrimaryAssetId>* Sources =
				SourcesByObject.Find(Active.Object))
			{
				Provenance.ContributingContentSetIds = *Sources;
			}
		}

		TArray<const UObject*> SourcedObjects;
		SourcesByObject.GetKeys(SourcedObjects);
		SourcedObjects.Sort([](const UObject& Left, const UObject& Right)
		{
			return Left.GetPathName() < Right.GetPathName();
		});

		for (const UObject* SourcedObject : SourcedObjects)
		{
			if (!ActiveSet.Contains(SourcedObject)
				&& !UnavailableObjects.Contains(SourcedObject))
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::InvalidProvenance,
					FString::Printf(
						TEXT("Provenance refers to inactive definition '%s'."),
						*SourcedObject->GetPathName()
					),
					SourcedObject
				));
			}
		}

		OutProvenance.Sort(
			[](const FLivingWorldDefinitionProvenance& Left,
				const FLivingWorldDefinitionProvenance& Right)
			{
				if (Left.DefinitionCategory != Right.DefinitionCategory)
				{
					return static_cast<uint8>(Left.DefinitionCategory)
						< static_cast<uint8>(Right.DefinitionCategory);
				}
				if (Left.DefinitionAssetId != Right.DefinitionAssetId)
				{
					return PrimaryAssetIdLess(
						Left.DefinitionAssetId,
						Right.DefinitionAssetId
					);
				}
				return Left.DefinitionPath.ToString()
					< Right.DefinitionPath.ToString();
			}
		);

		for (int32 Index = 0; Index < OutProvenance.Num(); ++Index)
		{
			OutIndexByPath.Add(OutProvenance[Index].DefinitionPath, Index);
			if (OutProvenance[Index].DefinitionAssetId.IsValid())
			{
				OutIndexByAssetId.Add(
					OutProvenance[Index].DefinitionAssetId,
					Index
				);
			}
		}
	}

	void AttachProvenanceToDiagnostics(
		const TMap<FSoftObjectPath, TArray<FPrimaryAssetId>>& SourcesByPath,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		for (FLivingWorldDefinitionDiagnostic& Diagnostic : Diagnostics)
		{
			if (const TArray<FPrimaryAssetId>* Sources =
				SourcesByPath.Find(Diagnostic.SubjectPath))
			{
				Diagnostic.ContributingContentSetIds = *Sources;
			}
		}
	}

	bool HasError(const TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics)
	{
		return Diagnostics.ContainsByPredicate(
			[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
			{
				return Diagnostic.Severity
					== ELivingWorldDefinitionDiagnosticSeverity::Error;
			}
		);
	}
}

bool FLivingWorldDefinitionRegistry::IsValid() const
{
	return bIsValid;
}

bool FLivingWorldDefinitionRegistry::IsEmpty() const
{
	return ResourceDefinitions.IsEmpty()
		&& NeedDefinitions.IsEmpty()
		&& GoalDefinitions.IsEmpty()
		&& ActionDefinitions.IsEmpty()
		&& UnitDefinitions.IsEmpty()
		&& StatDefinitions.IsEmpty()
		&& SimulationRuleDefinitions.IsEmpty()
		&& EvaluationRuleDefinitions.IsEmpty()
		&& TerritoryRuleDefinitions.IsEmpty()
		&& TraitDefinitions.IsEmpty()
		&& TraitPackageDefinitions.IsEmpty()
		&& TraitRuleDefinitions.IsEmpty()
		&& !ActiveScenario
		&& !ActiveGeography
		&& !SelectedTerritoryRules
		&& ActiveContentSetIds.IsEmpty();
}

TLivingWorldConstDefinitionView<UResourceDefinition>
FLivingWorldDefinitionRegistry::GetResourceDefinitions() const
{
	return TLivingWorldConstDefinitionView<UResourceDefinition>(ResourceDefinitions);
}

TLivingWorldConstDefinitionView<UNeedDefinition>
FLivingWorldDefinitionRegistry::GetNeedDefinitions() const
{
	return TLivingWorldConstDefinitionView<UNeedDefinition>(NeedDefinitions);
}

TLivingWorldConstDefinitionView<UGoalDefinition>
FLivingWorldDefinitionRegistry::GetGoalDefinitions() const
{
	return TLivingWorldConstDefinitionView<UGoalDefinition>(GoalDefinitions);
}

TLivingWorldConstDefinitionView<UActionDefinition>
FLivingWorldDefinitionRegistry::GetActionDefinitions() const
{
	return TLivingWorldConstDefinitionView<UActionDefinition>(ActionDefinitions);
}

TLivingWorldConstDefinitionView<UUnitDefinition>
FLivingWorldDefinitionRegistry::GetUnitDefinitions() const
{
	return TLivingWorldConstDefinitionView<UUnitDefinition>(UnitDefinitions);
}

TLivingWorldConstDefinitionView<UStatDefinition>
FLivingWorldDefinitionRegistry::GetStatDefinitions() const
{
	return TLivingWorldConstDefinitionView<UStatDefinition>(StatDefinitions);
}

TLivingWorldConstDefinitionView<USimulationRuleDefinition>
FLivingWorldDefinitionRegistry::GetSimulationRuleDefinitions() const
{
	return TLivingWorldConstDefinitionView<USimulationRuleDefinition>(
		SimulationRuleDefinitions
	);
}

TLivingWorldConstDefinitionView<UEvaluationRuleDefinition>
FLivingWorldDefinitionRegistry::GetEvaluationRuleDefinitions() const
{
	return TLivingWorldConstDefinitionView<UEvaluationRuleDefinition>(
		EvaluationRuleDefinitions
	);
}

TLivingWorldConstDefinitionView<UTerritoryControlRulesDefinition>
FLivingWorldDefinitionRegistry::GetTerritoryRuleDefinitions() const
{
	return TLivingWorldConstDefinitionView<UTerritoryControlRulesDefinition>(
		TerritoryRuleDefinitions
	);
}

TLivingWorldConstDefinitionView<UTraitDefinition>
FLivingWorldDefinitionRegistry::GetTraitDefinitions() const
{
	return TLivingWorldConstDefinitionView<UTraitDefinition>(TraitDefinitions);
}

TLivingWorldConstDefinitionView<UTraitPackageDefinition>
FLivingWorldDefinitionRegistry::GetTraitPackageDefinitions() const
{
	return TLivingWorldConstDefinitionView<UTraitPackageDefinition>(TraitPackageDefinitions);
}

TLivingWorldConstDefinitionView<UTraitRuleDefinition>
FLivingWorldDefinitionRegistry::GetTraitRuleDefinitions() const
{
	return TLivingWorldConstDefinitionView<UTraitRuleDefinition>(TraitRuleDefinitions);
}

const UResourceDefinition* FLivingWorldDefinitionRegistry::FindResourceById(
	FName ResourceId
) const
{
	const TObjectPtr<UResourceDefinition>* Found = ResourcesById.Find(ResourceId);
	return Found ? Found->Get() : nullptr;
}

const UNeedDefinition* FLivingWorldDefinitionRegistry::FindNeedById(FName NeedId) const
{
	const TObjectPtr<UNeedDefinition>* Found = NeedsById.Find(NeedId);
	return Found ? Found->Get() : nullptr;
}

const UGoalDefinition* FLivingWorldDefinitionRegistry::FindGoalById(FName GoalId) const
{
	const TObjectPtr<UGoalDefinition>* Found = GoalsById.Find(GoalId);
	return Found ? Found->Get() : nullptr;
}

const UActionDefinition* FLivingWorldDefinitionRegistry::FindActionById(
	FName ActionId
) const
{
	const TObjectPtr<UActionDefinition>* Found = ActionsById.Find(ActionId);
	return Found ? Found->Get() : nullptr;
}

const UUnitDefinition* FLivingWorldDefinitionRegistry::FindUnitById(
	FName UnitTypeId
) const
{
	const TObjectPtr<UUnitDefinition>* Found = UnitsById.Find(UnitTypeId);
	return Found ? Found->Get() : nullptr;
}

const UStatDefinition* FLivingWorldDefinitionRegistry::FindStatById(FName StatId) const
{
	const TObjectPtr<UStatDefinition>* Found = StatsById.Find(StatId);
	return Found ? Found->Get() : nullptr;
}

const USimulationRuleDefinition*
FLivingWorldDefinitionRegistry::FindSimulationRuleById(FName RuleId) const
{
	const TObjectPtr<USimulationRuleDefinition>* Found =
		SimulationRulesById.Find(RuleId);
	return Found ? Found->Get() : nullptr;
}

const UEvaluationRuleDefinition*
FLivingWorldDefinitionRegistry::FindEvaluationRuleById(FName RuleId) const
{
	const TObjectPtr<UEvaluationRuleDefinition>* Found =
		EvaluationRulesById.Find(RuleId);
	return Found ? Found->Get() : nullptr;
}

const UTerritoryControlRulesDefinition*
FLivingWorldDefinitionRegistry::FindTerritoryRulesById(FName TerritoryRulesId) const
{
	const TObjectPtr<UTerritoryControlRulesDefinition>* Found =
		TerritoryRulesById.Find(TerritoryRulesId);
	return Found ? Found->Get() : nullptr;
}

const UTraitDefinition* FLivingWorldDefinitionRegistry::FindTraitById(FName TraitId) const
{
	const TObjectPtr<UTraitDefinition>* Found = TraitsById.Find(TraitId);
	return Found ? Found->Get() : nullptr;
}

const UTraitPackageDefinition*
FLivingWorldDefinitionRegistry::FindTraitPackageById(FName PackageId) const
{
	const TObjectPtr<UTraitPackageDefinition>* Found = TraitPackagesById.Find(PackageId);
	return Found ? Found->Get() : nullptr;
}

const UTraitRuleDefinition*
FLivingWorldDefinitionRegistry::FindTraitRuleById(FName RuleId) const
{
	const TObjectPtr<UTraitRuleDefinition>* Found = TraitRulesById.Find(RuleId);
	return Found ? Found->Get() : nullptr;
}

const UScenarioDefinition* FLivingWorldDefinitionRegistry::GetActiveScenario() const
{
	return ActiveScenario;
}

const UWorldGeographyDefinition*
FLivingWorldDefinitionRegistry::GetActiveGeography() const
{
	return ActiveGeography;
}

const UTerritoryControlRulesDefinition*
FLivingWorldDefinitionRegistry::GetSelectedTerritoryRules() const
{
	return SelectedTerritoryRules;
}

TConstArrayView<FPrimaryAssetId>
FLivingWorldDefinitionRegistry::GetActiveContentSetIds() const
{
	return ActiveContentSetIds;
}

TConstArrayView<FLivingWorldDefinitionProvenance>
FLivingWorldDefinitionRegistry::GetDefinitionProvenance() const
{
	return DefinitionProvenance;
}

const FLivingWorldDefinitionProvenance*
FLivingWorldDefinitionRegistry::FindDefinitionProvenance(
	const UObject* Definition
) const
{
	return Definition
		? FindDefinitionProvenanceByPath(FSoftObjectPath(Definition))
		: nullptr;
}

const FLivingWorldDefinitionProvenance*
FLivingWorldDefinitionRegistry::FindDefinitionProvenanceByPath(
	const FSoftObjectPath& DefinitionPath
) const
{
	const int32* Index = ProvenanceIndexByPath.Find(DefinitionPath);
	return Index && DefinitionProvenance.IsValidIndex(*Index)
		? &DefinitionProvenance[*Index]
		: nullptr;
}

const FLivingWorldDefinitionProvenance*
FLivingWorldDefinitionRegistry::FindDefinitionProvenanceByAssetId(
	const FPrimaryAssetId& DefinitionAssetId
) const
{
	const int32* Index = ProvenanceIndexByAssetId.Find(DefinitionAssetId);
	return Index && DefinitionProvenance.IsValidIndex(*Index)
		? &DefinitionProvenance[*Index]
		: nullptr;
}

bool FLivingWorldDefinitionRegistry::Build(
	const FLivingWorldDefinitionRegistryInput& Input,
	FLivingWorldDefinitionRegistry& OutRegistry,
	TArray<FLivingWorldDefinitionDiagnostic>& OutDiagnostics
)
{
	using namespace LivingWorldDefinitionRegistry;

	OutDiagnostics.Reset();
	FLivingWorldDefinitionRegistry Candidate;

	if (Input.BuildMode
		!= ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation
		&& Input.BuildMode
		!= ELivingWorldDefinitionRegistryBuildMode::ExplicitResolvedObjects)
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::InvalidRegistryInput,
			TEXT("Registry input has an unsupported build mode.")
		));
	}

	const bool bStrict = Input.BuildMode
		== ELivingWorldDefinitionRegistryBuildMode::AssetManagerActivation;
	if (bStrict && !Input.ActiveScenario)
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot,
			TEXT("Asset Manager Scenario activation requires an active Scenario."),
			nullptr, nullptr, TEXT("ActiveScenario"), NAME_None,
			ELivingWorldDefinitionCategory::Scenario
		));
	}
	if (bStrict && !Input.ActiveGeography)
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingActivationRoot,
			TEXT("Asset Manager Scenario activation requires active Geography."),
			nullptr, Input.ActiveScenario, TEXT("ActiveGeography"), NAME_None,
			ELivingWorldDefinitionCategory::Geography
		));
	}

	const int32 DefinitionCount = Input.Resources.Num()
		+ Input.Needs.Num()
		+ Input.Goals.Num()
		+ Input.Actions.Num()
		+ Input.Units.Num()
		+ Input.Stats.Num()
		+ Input.SimulationRules.Num()
		+ Input.EvaluationRules.Num()
		+ Input.TerritoryRules.Num()
		+ Input.Traits.Num()
		+ Input.TraitPackages.Num()
		+ Input.TraitRules.Num();
	if (DefinitionCount == 0 && !Input.ActiveScenario && !Input.ActiveGeography)
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::InvalidRegistryInput,
			TEXT("Registry input contains no definitions or active Scenario data.")
		));
	}

	TMap<const UObject*, TArray<FPrimaryAssetId>> SourcesByObject;
	TMap<FSoftObjectPath, TArray<FPrimaryAssetId>> SourcesByPath;
	CollectProvenanceSources(
		Input,
		SourcesByObject,
		SourcesByPath,
		OutDiagnostics
	);

	TSet<const UObject*> SeenIdentityObjects;
	TArray<FIdentityCandidate> IdentityCandidates;
	GatherIdentityCandidates(Input.Resources, ELivingWorldDefinitionCategory::Resource, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Needs, ELivingWorldDefinitionCategory::Need, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Goals, ELivingWorldDefinitionCategory::Goal, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Actions, ELivingWorldDefinitionCategory::Action, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Units, ELivingWorldDefinitionCategory::Unit, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Stats, ELivingWorldDefinitionCategory::Stat, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.SimulationRules, ELivingWorldDefinitionCategory::SimulationRule, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.EvaluationRules, ELivingWorldDefinitionCategory::EvaluationRule, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.TerritoryRules, ELivingWorldDefinitionCategory::TerritoryRules, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.Traits, ELivingWorldDefinitionCategory::Trait, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.TraitPackages, ELivingWorldDefinitionCategory::TraitPackage, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityCandidates(Input.TraitRules, ELivingWorldDefinitionCategory::TraitRule, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityRoot(Input.ActiveScenario, ELivingWorldDefinitionCategory::Scenario, SeenIdentityObjects, IdentityCandidates);
	GatherIdentityRoot(Input.ActiveGeography, ELivingWorldDefinitionCategory::Geography, SeenIdentityObjects, IdentityCandidates);

	TSet<const UObject*> UnavailableObjects;
	ValidateIdentityCandidates(
		IdentityCandidates,
		Input.BuildMode,
		UnavailableObjects,
		OutDiagnostics
	);

	BuildCategory(Input.Resources, ELivingWorldDefinitionCategory::Resource,
		[](const UResourceDefinition* Definition) { return Definition->ResourceId; },
		UnavailableObjects, Candidate.ResourceDefinitions, Candidate.ResourcesById,
		OutDiagnostics, TEXT("ResourceId"));
	BuildCategory(Input.Needs, ELivingWorldDefinitionCategory::Need,
		[](const UNeedDefinition* Definition) { return Definition->NeedId; },
		UnavailableObjects, Candidate.NeedDefinitions, Candidate.NeedsById,
		OutDiagnostics, TEXT("NeedId"));
	BuildCategory(Input.Goals, ELivingWorldDefinitionCategory::Goal,
		[](const UGoalDefinition* Definition) { return Definition->GoalId; },
		UnavailableObjects, Candidate.GoalDefinitions, Candidate.GoalsById,
		OutDiagnostics, TEXT("GoalId"));
	BuildCategory(Input.Actions, ELivingWorldDefinitionCategory::Action,
		[](const UActionDefinition* Definition) { return Definition->ActionId; },
		UnavailableObjects, Candidate.ActionDefinitions, Candidate.ActionsById,
		OutDiagnostics, TEXT("ActionId"));
	BuildCategory(Input.Units, ELivingWorldDefinitionCategory::Unit,
		[](const UUnitDefinition* Definition) { return Definition->UnitTypeId; },
		UnavailableObjects, Candidate.UnitDefinitions, Candidate.UnitsById,
		OutDiagnostics, TEXT("UnitTypeId"));
	BuildCategory(Input.Stats, ELivingWorldDefinitionCategory::Stat,
		[](const UStatDefinition* Definition) { return Definition->StatId; },
		UnavailableObjects, Candidate.StatDefinitions, Candidate.StatsById,
		OutDiagnostics, TEXT("StatId"));
	BuildCategory(Input.SimulationRules, ELivingWorldDefinitionCategory::SimulationRule,
		[](const USimulationRuleDefinition* Definition) { return Definition->RuleId; },
		UnavailableObjects, Candidate.SimulationRuleDefinitions,
		Candidate.SimulationRulesById, OutDiagnostics, TEXT("RuleId"));
	BuildCategory(Input.EvaluationRules, ELivingWorldDefinitionCategory::EvaluationRule,
		[](const UEvaluationRuleDefinition* Definition) { return Definition->RuleId; },
		UnavailableObjects, Candidate.EvaluationRuleDefinitions,
		Candidate.EvaluationRulesById, OutDiagnostics, TEXT("RuleId"));
	BuildCategory(Input.TerritoryRules, ELivingWorldDefinitionCategory::TerritoryRules,
		[](const UTerritoryControlRulesDefinition* Definition)
		{
			return Definition->TerritoryRulesId;
		},
		UnavailableObjects, Candidate.TerritoryRuleDefinitions,
		Candidate.TerritoryRulesById, OutDiagnostics, TEXT("TerritoryRulesId"));
	BuildCategory(Input.Traits, ELivingWorldDefinitionCategory::Trait,
		[](const UTraitDefinition* Definition) { return Definition->TraitId; },
		UnavailableObjects, Candidate.TraitDefinitions, Candidate.TraitsById,
		OutDiagnostics, TEXT("TraitId"));
	BuildCategory(Input.TraitPackages, ELivingWorldDefinitionCategory::TraitPackage,
		[](const UTraitPackageDefinition* Definition) { return Definition->PackageId; },
		UnavailableObjects, Candidate.TraitPackageDefinitions, Candidate.TraitPackagesById,
		OutDiagnostics, TEXT("PackageId"));
	BuildCategory(Input.TraitRules, ELivingWorldDefinitionCategory::TraitRule,
		[](const UTraitRuleDefinition* Definition) { return Definition->RuleId; },
		UnavailableObjects, Candidate.TraitRuleDefinitions, Candidate.TraitRulesById,
		OutDiagnostics, TEXT("RuleId"));

	SortRuleDefinitions(
		Candidate.SimulationRuleDefinitions,
		ELivingWorldDefinitionCategory::SimulationRule
	);
	SortRuleDefinitions(
		Candidate.EvaluationRuleDefinitions,
		ELivingWorldDefinitionCategory::EvaluationRule
	);

	Candidate.ActiveScenario = Input.ActiveScenario;
	Candidate.ActiveGeography = Input.ActiveGeography;
	const UTerritoryControlRulesDefinition* ScenarioTerritoryRules =
		Candidate.ActiveScenario
			? Candidate.ActiveScenario->TerritoryControlRules.Get()
			: nullptr;
	if (ScenarioTerritoryRules
		&& Input.SelectedTerritoryRules
		&& ScenarioTerritoryRules != Input.SelectedTerritoryRules)
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::InvalidRegistryInput,
			TEXT("Scenario TerritoryControlRules conflicts with the resolved compatibility selection."),
			Input.SelectedTerritoryRules,
			Candidate.ActiveScenario,
			TEXT("TerritoryControlRules"),
			ScenarioTerritoryRules->TerritoryRulesId,
			ELivingWorldDefinitionCategory::TerritoryRules
		));
	}
	Candidate.SelectedTerritoryRules = ScenarioTerritoryRules
		? const_cast<UTerritoryControlRulesDefinition*>(ScenarioTerritoryRules)
		: Input.SelectedTerritoryRules.Get();

	if (Candidate.ActiveScenario && Candidate.ActiveScenario->ScenarioId.IsNone())
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingSemanticId,
			FString::Printf(
				TEXT("Scenario '%s' has no ScenarioId."),
				*Candidate.ActiveScenario->GetPathName()
			),
			Candidate.ActiveScenario,
			Candidate.ActiveScenario,
			TEXT("ScenarioId"),
			NAME_None,
			ELivingWorldDefinitionCategory::Scenario
		));
	}

	if (Candidate.ActiveGeography
		&& Candidate.ActiveGeography->Geography.WorldId.IsNone())
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::MissingSemanticId,
			FString::Printf(
				TEXT("Geography '%s' has no WorldId."),
				*Candidate.ActiveGeography->GetPathName()
			),
			Candidate.ActiveGeography, nullptr, NAME_None, NAME_None,
			ELivingWorldDefinitionCategory::Geography
		));
	}

	TSet<FPrimaryAssetId> SeenContentSetIds;
	for (const FPrimaryAssetId& ContentSetId : Input.ActiveContentSetIds)
	{
		if (!HasExpectedPrimaryAssetType(
			ContentSetId,
			ELivingWorldDefinitionCategory::ContentSet))
		{
			OutDiagnostics.Add(MakeDiagnostic(
				ContentSetId.IsValid()
					? ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType
					: ELivingWorldDefinitionDiagnosticCode::InvalidRegistryInput,
				FString::Printf(
					TEXT("Active Content Set ID '%s' is invalid or has the wrong type."),
					*ContentSetId.ToString()
				),
			nullptr, nullptr, TEXT("ActiveContentSetIds"), NAME_None,
			ELivingWorldDefinitionCategory::ContentSet
			));
			continue;
		}

		if (!SeenContentSetIds.Contains(ContentSetId))
		{
			SeenContentSetIds.Add(ContentSetId);
			Candidate.ActiveContentSetIds.Add(ContentSetId);
		}
	}
	Candidate.ActiveContentSetIds.Sort(PrimaryAssetIdLess);

	ValidateDefinitionDependencies(Candidate, UnavailableObjects, OutDiagnostics);
	ValidateDerivedStatCycles(Candidate, OutDiagnostics);
	ValidateTerritorySelection(Candidate, UnavailableObjects, OutDiagnostics);
	ValidateScenarioClosure(Candidate, UnavailableObjects, OutDiagnostics);
	BuildProvenance(
		Candidate,
		SourcesByObject,
		UnavailableObjects,
		Candidate.DefinitionProvenance,
		Candidate.ProvenanceIndexByPath,
		Candidate.ProvenanceIndexByAssetId,
		OutDiagnostics
	);
	AttachProvenanceToDiagnostics(SourcesByPath, OutDiagnostics);

	if (HasError(OutDiagnostics))
	{
		OutDiagnostics.Add(MakeDiagnostic(
			ELivingWorldDefinitionDiagnosticCode::RegistryConstructionFailure,
			TEXT("Definition registry construction failed validation.")
		));
		OutDiagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
		return false;
	}

	Candidate.bIsValid = true;
	OutRegistry = MoveTemp(Candidate);
	OutDiagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
	return true;
}
