#include "Definitions/LivingWorldContentSetGraph.h"

#include "Data/LivingWorldContentSetDefinition.h"

namespace LivingWorldContentSetGraph
{
	using namespace LivingWorldDefinitionIdentity;

	bool IdLess(const FPrimaryAssetId& Left, const FPrimaryAssetId& Right)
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

	FLivingWorldDefinitionDiagnostic MakeDiagnostic(
		ELivingWorldDefinitionDiagnosticCode Code,
		ELivingWorldDefinitionCategory Category,
		const FString& Message,
		const FPrimaryAssetId& SubjectId,
		const FSoftObjectPath& SubjectPath,
		const FPrimaryAssetId& ReferringId,
		const FSoftObjectPath& ReferringPath,
		FName ReferringProperty,
		int32 ElementIndex,
		ELivingWorldDefinitionDiagnosticSeverity Severity =
			ELivingWorldDefinitionDiagnosticSeverity::Error
	)
	{
		FLivingWorldDefinitionDiagnostic Diagnostic;
		Diagnostic.Severity = Severity;
		Diagnostic.Code = Code;
		Diagnostic.Message = Message;
		Diagnostic.DefinitionCategory = Category;
		Diagnostic.ExpectedPrimaryAssetType = GetExpectedPrimaryAssetType(Category);
		Diagnostic.SubjectPrimaryAssetId = SubjectId;
		Diagnostic.SubjectPath = SubjectPath;
		Diagnostic.ReferringPrimaryAssetId = ReferringId;
		Diagnostic.ReferringPath = ReferringPath;
		Diagnostic.ReferringProperty = ReferringProperty;
		Diagnostic.ReferringPropertyPath = ReferringProperty.ToString();
		Diagnostic.ElementIndex = ElementIndex;
		return Diagnostic;
	}

	/**
	 * Validates one Content Set reference. Returns true only when the target is
	 * a correctly typed ID present in the loaded node map.
	 */
	bool ValidateSetReference(
		const FPrimaryAssetId& TargetId,
		const FSoftObjectPath& TargetPath,
		const FPrimaryAssetId& ReferringId,
		const FSoftObjectPath& ReferringPath,
		FName ReferringProperty,
		int32 ElementIndex,
		const TMap<FPrimaryAssetId, FLivingWorldContentSetNode>& Nodes,
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics
	)
	{
		const ELivingWorldDefinitionCategory Category =
			ELivingWorldDefinitionCategory::ContentSet;
		if (!TargetId.IsValid())
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::BrokenContentSetReference,
				Category,
				TargetPath.IsNull()
					? FString::Printf(TEXT("%s[%d] on %s is empty."), *ReferringProperty.ToString(), ElementIndex, *ReferringPath.ToString())
					: FString::Printf(TEXT("%s[%d] on %s references %s, which is not a discovered Primary Asset."), *ReferringProperty.ToString(), ElementIndex, *ReferringPath.ToString(), *TargetPath.ToString()),
				TargetId, TargetPath, ReferringId, ReferringPath,
				ReferringProperty, ElementIndex
			));
			return false;
		}

		if (!HasExpectedPrimaryAssetType(TargetId, Category))
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType,
				Category,
				FString::Printf(TEXT("%s[%d] on %s references %s, which is not a Content Set."), *ReferringProperty.ToString(), ElementIndex, *ReferringPath.ToString(), *TargetId.ToString()),
				TargetId, TargetPath, ReferringId, ReferringPath,
				ReferringProperty, ElementIndex
			));
			return false;
		}

		if (!Nodes.Contains(TargetId))
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::BrokenContentSetReference,
				Category,
				FString::Printf(TEXT("%s[%d] on %s references Content Set %s, which did not load."), *ReferringProperty.ToString(), ElementIndex, *ReferringPath.ToString(), *TargetId.ToString()),
				TargetId, TargetPath, ReferringId, ReferringPath,
				ReferringProperty, ElementIndex
			));
			return false;
		}

		return true;
	}

	enum class EVisitState : uint8
	{
		Unvisited,
		InProgress,
		Done
	};

	struct FTraversal
	{
		const TMap<FPrimaryAssetId, FLivingWorldContentSetNode>& Nodes;
		TMap<FPrimaryAssetId, EVisitState> States;
		TArray<FPrimaryAssetId> Stack;
		TSet<FString> ReportedCycles;
		TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics;

		void Visit(const FPrimaryAssetId& Id)
		{
			States.Add(Id, EVisitState::InProgress);
			Stack.Add(Id);

			const FLivingWorldContentSetNode& Node = Nodes.FindChecked(Id);
			TArray<const FLivingWorldContentSetReference*> Children;
			for (const FLivingWorldContentSetReference& Child : Node.IncludedSets)
			{
				Children.Add(&Child);
			}
			Children.Sort(
				[](const FLivingWorldContentSetReference& Left, const FLivingWorldContentSetReference& Right)
				{
					if (Left.TargetId != Right.TargetId)
					{
						return IdLess(Left.TargetId, Right.TargetId);
					}
					if (Left.TargetPath != Right.TargetPath)
					{
						return Left.TargetPath.ToString() < Right.TargetPath.ToString();
					}
					return Left.ElementIndex < Right.ElementIndex;
				}
			);

			for (const FLivingWorldContentSetReference* Child : Children)
			{
				if (!ValidateSetReference(
					Child->TargetId, Child->TargetPath, Node.Id, Node.Path,
					TEXT("IncludedContentSets"), Child->ElementIndex,
					Nodes, Diagnostics))
				{
					continue;
				}

				const EVisitState State = States.FindRef(Child->TargetId);
				if (State == EVisitState::InProgress)
				{
					ReportCycle(Child->TargetId, Node);
				}
				else if (State == EVisitState::Unvisited)
				{
					Visit(Child->TargetId);
				}
			}

			Stack.Pop();
			States.Add(Id, EVisitState::Done);
		}

		void ReportCycle(
			const FPrimaryAssetId& ReentryId,
			const FLivingWorldContentSetNode& ClosingNode
		)
		{
			const int32 Start = Stack.IndexOfByKey(ReentryId);
			TArray<FPrimaryAssetId> Cycle;
			for (int32 Index = Start; Index < Stack.Num(); ++Index)
			{
				Cycle.Add(Stack[Index]);
			}

			// The same cycle can be reached from different roots; report it
			// once, keyed by its member set rather than its entry point.
			TArray<FString> Key;
			for (const FPrimaryAssetId& Member : Cycle)
			{
				Key.Add(Member.ToString());
			}
			Key.Sort();
			if (ReportedCycles.Contains(FString::Join(Key, TEXT("|"))))
			{
				return;
			}
			ReportedCycles.Add(FString::Join(Key, TEXT("|")));

			TArray<FString> PathText;
			for (const FPrimaryAssetId& Member : Cycle)
			{
				PathText.Add(Member.ToString());
			}
			PathText.Add(ReentryId.ToString());

			const FLivingWorldContentSetNode& ReentryNode = Nodes.FindChecked(ReentryId);
			FLivingWorldDefinitionDiagnostic Diagnostic = MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::ContentSetInclusionCycle,
				ELivingWorldDefinitionCategory::ContentSet,
				FString::Printf(TEXT("Content Set inclusion cycle: %s."), *FString::Join(PathText, TEXT(" -> "))),
				ReentryId, ReentryNode.Path, ClosingNode.Id, ClosingNode.Path,
				TEXT("IncludedContentSets"), INDEX_NONE
			);
			Diagnostic.ContributingContentSetIds = Cycle;
			Diagnostics.Add(MoveTemp(Diagnostic));
		}
	};

	template <typename TDefinition>
	void AddMembers(
		const TArray<TSoftObjectPtr<TDefinition>>& Authored,
		ELivingWorldDefinitionCategory Category,
		FName Property,
		TFunctionRef<FPrimaryAssetId(const FSoftObjectPath&)> ResolveId,
		TArray<FLivingWorldContentSetMemberReference>& OutMembers
	)
	{
		for (int32 Index = 0; Index < Authored.Num(); ++Index)
		{
			FLivingWorldContentSetMemberReference& Member = OutMembers.AddDefaulted_GetRef();
			Member.ExpectedCategory = Category;
			Member.DefinitionPath = Authored[Index].ToSoftObjectPath();
			Member.DefinitionId = Member.DefinitionPath.IsNull()
				? FPrimaryAssetId()
				: ResolveId(Member.DefinitionPath);
			Member.Property = Property;
			Member.ElementIndex = Index;
		}
	}
}

FLivingWorldContentSetNode FLivingWorldContentSetGraph::MakeNode(
	const ULivingWorldContentSetDefinition& ContentSet,
	const FPrimaryAssetId& ContentSetId,
	TFunctionRef<FPrimaryAssetId(const FSoftObjectPath&)> ResolveId
)
{
	using namespace LivingWorldContentSetGraph;
	using ECategory = ELivingWorldDefinitionCategory;

	FLivingWorldContentSetNode Node;
	Node.Id = ContentSetId;
	Node.Path = FSoftObjectPath(&ContentSet);

	for (int32 Index = 0; Index < ContentSet.IncludedContentSets.Num(); ++Index)
	{
		FLivingWorldContentSetReference& Reference = Node.IncludedSets.AddDefaulted_GetRef();
		Reference.TargetPath = ContentSet.IncludedContentSets[Index].ToSoftObjectPath();
		Reference.TargetId = Reference.TargetPath.IsNull()
			? FPrimaryAssetId()
			: ResolveId(Reference.TargetPath);
		Reference.ElementIndex = Index;
	}

	AddMembers(ContentSet.Resources, ECategory::Resource, TEXT("Resources"), ResolveId, Node.Members);
	AddMembers(ContentSet.Needs, ECategory::Need, TEXT("Needs"), ResolveId, Node.Members);
	AddMembers(ContentSet.Goals, ECategory::Goal, TEXT("Goals"), ResolveId, Node.Members);
	AddMembers(ContentSet.Actions, ECategory::Action, TEXT("Actions"), ResolveId, Node.Members);
	AddMembers(ContentSet.Units, ECategory::Unit, TEXT("Units"), ResolveId, Node.Members);
	AddMembers(ContentSet.Stats, ECategory::Stat, TEXT("Stats"), ResolveId, Node.Members);
	AddMembers(ContentSet.SimulationRules, ECategory::SimulationRule, TEXT("SimulationRules"), ResolveId, Node.Members);
	AddMembers(ContentSet.EvaluationRules, ECategory::EvaluationRule, TEXT("EvaluationRules"), ResolveId, Node.Members);
	AddMembers(ContentSet.TerritoryRules, ECategory::TerritoryRules, TEXT("TerritoryRules"), ResolveId, Node.Members);
	AddMembers(ContentSet.Traits, ECategory::Trait, TEXT("Traits"), ResolveId, Node.Members);
	AddMembers(ContentSet.TraitPackages, ECategory::TraitPackage, TEXT("TraitPackages"), ResolveId, Node.Members);
	AddMembers(ContentSet.TraitRules, ECategory::TraitRule, TEXT("TraitRules"), ResolveId, Node.Members);
	return Node;
}

bool FLivingWorldContentSetGraph::Resolve(
	const FLivingWorldContentSetGraphInput& Input,
	FLivingWorldContentSetGraphResult& OutResult
)
{
	using namespace LivingWorldContentSetGraph;

	OutResult = FLivingWorldContentSetGraphResult();
	TArray<FLivingWorldDefinitionDiagnostic>& Diagnostics = OutResult.Diagnostics;

	// 1. Canonical root order: project defaults first, then Scenario roots,
	// each by Primary Asset ID. Authored array order carries no precedence.
	TArray<const FLivingWorldContentSetRoot*> Roots;
	for (const FLivingWorldContentSetRoot& Root : Input.Roots)
	{
		Roots.Add(&Root);
	}
	Roots.Sort(
		[](const FLivingWorldContentSetRoot& Left, const FLivingWorldContentSetRoot& Right)
		{
			if (Left.Source != Right.Source)
			{
				return Left.Source < Right.Source;
			}
			if (Left.Id != Right.Id)
			{
				return IdLess(Left.Id, Right.Id);
			}
			if (Left.Path != Right.Path)
			{
				return Left.Path.ToString() < Right.Path.ToString();
			}
			return Left.ElementIndex < Right.ElementIndex;
		}
	);

	// 2. Depth-first traversal with cycle detection.
	FTraversal Traversal{ Input.Nodes, {}, {}, {}, Diagnostics };
	for (const FLivingWorldContentSetRoot* Root : Roots)
	{
		const FName Property = Root->Source == ELivingWorldContentSetRootSource::ProjectDefault
			? FName(TEXT("ProjectDefaultContentSets"))
			: FName(TEXT("ContentSets"));
		if (!ValidateSetReference(
			Root->Id, Root->Path, Root->ReferringId, Root->ReferringPath,
			Property, Root->ElementIndex, Input.Nodes, Diagnostics))
		{
			continue;
		}

		if (Traversal.States.FindRef(Root->Id) == EVisitState::Unvisited)
		{
			Traversal.Visit(Root->Id);
		}
	}

	for (const TPair<FPrimaryAssetId, EVisitState>& Pair : Traversal.States)
	{
		OutResult.ActiveContentSetIds.Add(Pair.Key);
	}
	OutResult.ActiveContentSetIds.Sort(IdLess);

	// 3. Union typed members of every reachable set, in canonical set order.
	struct FAccumulated
	{
		FLivingWorldActiveDefinitionMember Member;
	};
	TMap<FPrimaryAssetId, FAccumulated> ById;

	for (const FPrimaryAssetId& SetId : OutResult.ActiveContentSetIds)
	{
		const FLivingWorldContentSetNode& Node = Input.Nodes.FindChecked(SetId);
		if (Node.Members.IsEmpty() && Node.IncludedSets.IsEmpty())
		{
			Diagnostics.Add(MakeDiagnostic(
				ELivingWorldDefinitionDiagnosticCode::EmptyContentSet,
				ELivingWorldDefinitionCategory::ContentSet,
				FString::Printf(TEXT("Content Set %s has no members and includes no other sets."), *SetId.ToString()),
				SetId, Node.Path, FPrimaryAssetId(), FSoftObjectPath(),
				NAME_None, INDEX_NONE,
				ELivingWorldDefinitionDiagnosticSeverity::Warning
			));
		}

		for (const FLivingWorldContentSetMemberReference& Reference : Node.Members)
		{
			const ELivingWorldDefinitionCategory Category = Reference.ExpectedCategory;
			if (Reference.DefinitionPath.IsNull() || !Reference.DefinitionId.IsValid())
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::BrokenContentSetReference,
					Category,
					Reference.DefinitionPath.IsNull()
						? FString::Printf(TEXT("%s[%d] on %s is empty."), *Reference.Property.ToString(), Reference.ElementIndex, *SetId.ToString())
						: FString::Printf(TEXT("%s[%d] on %s references %s, which is not a discovered Primary Asset."), *Reference.Property.ToString(), Reference.ElementIndex, *SetId.ToString(), *Reference.DefinitionPath.ToString()),
					Reference.DefinitionId, Reference.DefinitionPath,
					SetId, Node.Path, Reference.Property, Reference.ElementIndex
				));
				continue;
			}

			if (!HasExpectedPrimaryAssetType(Reference.DefinitionId, Category))
			{
				Diagnostics.Add(MakeDiagnostic(
					ELivingWorldDefinitionDiagnosticCode::UnexpectedContentSetMemberType,
					Category,
					FString::Printf(TEXT("%s[%d] on %s references %s; expected type %s."), *Reference.Property.ToString(), Reference.ElementIndex, *SetId.ToString(), *Reference.DefinitionId.ToString(), *GetExpectedPrimaryAssetType(Category).ToString()),
					Reference.DefinitionId, Reference.DefinitionPath,
					SetId, Node.Path, Reference.Property, Reference.ElementIndex
				));
				continue;
			}

			if (FAccumulated* Existing = ById.Find(Reference.DefinitionId))
			{
				if (Existing->Member.DefinitionPath != Reference.DefinitionPath)
				{
					FLivingWorldDefinitionDiagnostic Diagnostic = MakeDiagnostic(
						ELivingWorldDefinitionDiagnosticCode::DuplicatePrimaryAssetId,
						Category,
						FString::Printf(TEXT("Primary Asset ID %s resolves to both %s and %s."), *Reference.DefinitionId.ToString(), *Existing->Member.DefinitionPath.ToString(), *Reference.DefinitionPath.ToString()),
						Reference.DefinitionId, Reference.DefinitionPath,
						SetId, Node.Path, Reference.Property, Reference.ElementIndex
					);
					Diagnostic.ConflictedPrimaryAssetId = Reference.DefinitionId;
					Diagnostics.Add(MoveTemp(Diagnostic));
					continue;
				}
				Existing->Member.ContributingContentSetIds.AddUnique(SetId);
				continue;
			}

			FAccumulated& Added = ById.Add(Reference.DefinitionId);
			Added.Member.Category = Category;
			Added.Member.DefinitionId = Reference.DefinitionId;
			Added.Member.DefinitionPath = Reference.DefinitionPath;
			Added.Member.ContributingContentSetIds.Add(SetId);
		}
	}

	for (TPair<FPrimaryAssetId, FAccumulated>& Pair : ById)
	{
		Pair.Value.Member.ContributingContentSetIds.Sort(IdLess);
		OutResult.Members.Add(MoveTemp(Pair.Value.Member));
	}
	OutResult.Members.Sort(
		[](const FLivingWorldActiveDefinitionMember& Left, const FLivingWorldActiveDefinitionMember& Right)
		{
			if (Left.Category != Right.Category)
			{
				return Left.Category < Right.Category;
			}
			return IdLess(Left.DefinitionId, Right.DefinitionId);
		}
	);

	Diagnostics.Sort(FLivingWorldDefinitionDiagnostic::Less);
	OutResult.bSucceeded = !Diagnostics.ContainsByPredicate(
		[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity == ELivingWorldDefinitionDiagnosticSeverity::Error;
		}
	);
	return OutResult.bSucceeded;
}
