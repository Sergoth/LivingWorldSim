#if WITH_DEV_AUTOMATION_TESTS

#include "Definitions/LivingWorldContentSetGraph.h"

#include "Data/LivingWorldContentSetDefinition.h"
#include "Data/ResourceDefinition.h"
#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// Pure Content Set graph tests. Every node is fabricated from IDs, so these run
// without Asset Manager, loading, or project content.

namespace LivingWorldContentSetGraphTests
{
	using ECategory = ELivingWorldDefinitionCategory;

	constexpr EAutomationTestFlags ContentSetGraphTestFlags =
		EAutomationTestFlags::EditorContext
		| EAutomationTestFlags::ClientContext
		| EAutomationTestFlags::EngineFilter;

	FPrimaryAssetId SetId(const TCHAR* Name)
	{
		return FPrimaryAssetId(FPrimaryAssetType(TEXT("LivingWorldContentSetDefinition")), FName(Name));
	}

	FPrimaryAssetId DefId(const TCHAR* Type, const TCHAR* Name)
	{
		return FPrimaryAssetId(FPrimaryAssetType(Type), FName(Name));
	}

	FSoftObjectPath FakePath(const FPrimaryAssetId& Id)
	{
		const FString Name = Id.PrimaryAssetName.ToString();
		return FSoftObjectPath(FString::Printf(TEXT("/Game/GraphTest/%s.%s"), *Name, *Name));
	}

	struct FMemberSpec
	{
		ECategory Category;
		FPrimaryAssetId Id;
	};

	FPrimaryAssetId Resource(const TCHAR* Name) { return DefId(TEXT("ResourceDefinition"), Name); }
	FPrimaryAssetId Action(const TCHAR* Name) { return DefId(TEXT("ActionDefinition"), Name); }

	FLivingWorldContentSetNode MakeSet(
		const TCHAR* Name,
		TArray<FPrimaryAssetId> Includes,
		TArray<FMemberSpec> Members
	)
	{
		FLivingWorldContentSetNode Node;
		Node.Id = SetId(Name);
		Node.Path = FakePath(Node.Id);
		for (int32 Index = 0; Index < Includes.Num(); ++Index)
		{
			FLivingWorldContentSetReference& Reference = Node.IncludedSets.AddDefaulted_GetRef();
			Reference.TargetId = Includes[Index];
			Reference.TargetPath = Includes[Index].IsValid() ? FakePath(Includes[Index]) : FSoftObjectPath();
			Reference.ElementIndex = Index;
		}
		for (int32 Index = 0; Index < Members.Num(); ++Index)
		{
			FLivingWorldContentSetMemberReference& Member = Node.Members.AddDefaulted_GetRef();
			Member.ExpectedCategory = Members[Index].Category;
			Member.DefinitionId = Members[Index].Id;
			Member.DefinitionPath = Members[Index].Id.IsValid() ? FakePath(Members[Index].Id) : FSoftObjectPath();
			Member.Property = TEXT("Members");
			Member.ElementIndex = Index;
		}
		return Node;
	}

	FLivingWorldContentSetRoot MakeRoot(
		const FPrimaryAssetId& Id,
		ELivingWorldContentSetRootSource Source = ELivingWorldContentSetRootSource::Scenario,
		int32 Index = 0
	)
	{
		FLivingWorldContentSetRoot Root;
		Root.Id = Id;
		Root.Path = Id.IsValid() ? FakePath(Id) : FSoftObjectPath();
		Root.Source = Source;
		Root.ReferringId = DefId(TEXT("ScenarioDefinition"), TEXT("DA_Scenario_GraphTest"));
		Root.ElementIndex = Index;
		return Root;
	}

	void AddNode(FLivingWorldContentSetGraphInput& Input, FLivingWorldContentSetNode Node)
	{
		const FPrimaryAssetId Id = Node.Id;
		Input.Nodes.Add(Id, MoveTemp(Node));
	}

	int32 CountCode(
		const FLivingWorldContentSetGraphResult& Result,
		ELivingWorldDefinitionDiagnosticCode Code
	)
	{
		return Result.Diagnostics.FilterByPredicate(
			[Code](const FLivingWorldDefinitionDiagnostic& Diagnostic) { return Diagnostic.Code == Code; }).Num();
	}

	FString Fingerprint(const FLivingWorldContentSetGraphResult& Result)
	{
		TArray<FString> Lines;
		Lines.Add(Result.bSucceeded ? TEXT("ok") : TEXT("fail"));
		for (const FPrimaryAssetId& Id : Result.ActiveContentSetIds)
		{
			Lines.Add(TEXT("set ") + Id.ToString());
		}
		for (const FLivingWorldActiveDefinitionMember& Member : Result.Members)
		{
			TArray<FString> Sources;
			for (const FPrimaryAssetId& Source : Member.ContributingContentSetIds)
			{
				Sources.Add(Source.ToString());
			}
			Lines.Add(FString::Printf(TEXT("member %d %s <- %s"), static_cast<int32>(Member.Category), *Member.DefinitionId.ToString(), *FString::Join(Sources, TEXT(","))));
		}
		for (const FLivingWorldDefinitionDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Lines.Add(FString::Printf(TEXT("diag %d %s"), static_cast<int32>(Diagnostic.Code), *Diagnostic.Message));
		}
		return FString::Join(Lines, TEXT("\n"));
	}
}

// Test bodies live inside the helper namespace (rather than a file-scope
// using-directive) so unity builds cannot mix up same-named helpers from
// other test files.
namespace LivingWorldContentSetGraphTests
{

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphUnionTest,
	"LivingWorldSim.Definitions.ContentSetGraph.ProjectDefaultsAndScenarioRootsUnion", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphUnionTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("Defaults"), {}, { { ECategory::Resource, Resource(TEXT("Food")) } }));
	AddNode(Input, MakeSet(TEXT("ScenarioSet"), {}, { { ECategory::Resource, Resource(TEXT("Water")) } }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("ScenarioSet"))));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Defaults")), ELivingWorldContentSetRootSource::ProjectDefault));

	FLivingWorldContentSetGraphResult Result;
	TestTrue(TEXT("Graph resolves"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("Both roots active"), Result.ActiveContentSetIds.Num(), 2);
	TestEqual(TEXT("Scenario roots extend defaults"), Result.Members.Num(), 2);
	TestEqual(TEXT("No diagnostics"), Result.Diagnostics.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphNestedTest,
	"LivingWorldSim.Definitions.ContentSetGraph.NestedSetsResolveTransitively", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphNestedTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("A"), { SetId(TEXT("B")) }, {}));
	AddNode(Input, MakeSet(TEXT("B"), { SetId(TEXT("C")) }, {}));
	AddNode(Input, MakeSet(TEXT("C"), {}, { { ECategory::Action, Action(TEXT("Gather")) } }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("A"))));

	FLivingWorldContentSetGraphResult Result;
	TestTrue(TEXT("Graph resolves"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("Three sets active"), Result.ActiveContentSetIds.Num(), 3);
	if (TestEqual(TEXT("One member"), Result.Members.Num(), 1))
	{
		TestTrue(TEXT("Member came from C"), Result.Members[0].ContributingContentSetIds == TArray<FPrimaryAssetId>{ SetId(TEXT("C")) });
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphDiamondTest,
	"LivingWorldSim.Definitions.ContentSetGraph.DiamondInclusionDeduplicates", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphDiamondTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	const FMemberSpec Food{ ECategory::Resource, Resource(TEXT("Food")) };
	AddNode(Input, MakeSet(TEXT("Top"), { SetId(TEXT("Left")), SetId(TEXT("Right")) }, {}));
	AddNode(Input, MakeSet(TEXT("Left"), { SetId(TEXT("Bottom")) }, { Food }));
	AddNode(Input, MakeSet(TEXT("Right"), { SetId(TEXT("Bottom")) }, { Food, Food }));
	AddNode(Input, MakeSet(TEXT("Bottom"), {}, { Food }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Top"))));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Top")), ELivingWorldContentSetRootSource::Scenario, 1));

	FLivingWorldContentSetGraphResult Result;
	TestTrue(TEXT("Graph resolves"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("Bottom counted once"), Result.ActiveContentSetIds.Num(), 4);
	if (TestEqual(TEXT("Food activated once"), Result.Members.Num(), 1))
	{
		const TArray<FPrimaryAssetId> Expected = { SetId(TEXT("Bottom")), SetId(TEXT("Left")), SetId(TEXT("Right")) };
		TestTrue(TEXT("Every contributing set is recorded, sorted"), Result.Members[0].ContributingContentSetIds == Expected);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphSelfCycleTest,
	"LivingWorldSim.Definitions.ContentSetGraph.SelfCycleFails", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphSelfCycleTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("Loop"), { SetId(TEXT("Loop")) }, { { ECategory::Resource, Resource(TEXT("Food")) } }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Loop"))));

	FLivingWorldContentSetGraphResult Result;
	TestFalse(TEXT("Self inclusion fails"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("One cycle diagnostic"), CountCode(Result, ELivingWorldDefinitionDiagnosticCode::ContentSetInclusionCycle), 1);
	if (Result.Diagnostics.Num() > 0)
	{
		TestTrue(TEXT("Cycle path is reported"), Result.Diagnostics[0].Message.Contains(
			TEXT("LivingWorldContentSetDefinition:Loop -> LivingWorldContentSetDefinition:Loop")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphMultiCycleTest,
	"LivingWorldSim.Definitions.ContentSetGraph.MultiNodeCycleReportsStablePath", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphMultiCycleTest::RunTest(const FString& Parameters)
{
	auto Build = [](bool bReverse)
	{
		FLivingWorldContentSetGraphInput Input;
		AddNode(Input, MakeSet(TEXT("A"), { SetId(TEXT("B")) }, {}));
		AddNode(Input, MakeSet(TEXT("B"), { SetId(TEXT("C")) }, {}));
		AddNode(Input, MakeSet(TEXT("C"), { SetId(TEXT("A")) }, { { ECategory::Resource, Resource(TEXT("Food")) } }));
		TArray<FLivingWorldContentSetRoot> Roots = { MakeRoot(SetId(TEXT("A"))), MakeRoot(SetId(TEXT("C")), ELivingWorldContentSetRootSource::Scenario, 1) };
		if (bReverse)
		{
			Algo::Reverse(Roots);
		}
		Input.Roots = Roots;
		return Input;
	};

	FLivingWorldContentSetGraphResult Forward;
	FLivingWorldContentSetGraphResult Reverse;
	TestFalse(TEXT("Cycle fails"), FLivingWorldContentSetGraph::Resolve(Build(false), Forward));
	FLivingWorldContentSetGraph::Resolve(Build(true), Reverse);
	TestEqual(TEXT("Cycle reported once though reachable from two roots"),
		CountCode(Forward, ELivingWorldDefinitionDiagnosticCode::ContentSetInclusionCycle), 1);
	if (Forward.Diagnostics.Num() > 0)
	{
		TestTrue(TEXT("Full cycle path"), Forward.Diagnostics[0].Message.Contains(
			TEXT("LivingWorldContentSetDefinition:A -> LivingWorldContentSetDefinition:B -> LivingWorldContentSetDefinition:C -> LivingWorldContentSetDefinition:A")));
		TestEqual(TEXT("Cycle members recorded"), Forward.Diagnostics[0].ContributingContentSetIds.Num(), 3);
	}
	TestEqual(TEXT("Root order does not change the result"), Fingerprint(Forward), Fingerprint(Reverse));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphBrokenReferenceTest,
	"LivingWorldSim.Definitions.ContentSetGraph.BrokenReferencesFail", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphBrokenReferenceTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	FLivingWorldContentSetNode Root = MakeSet(TEXT("Root"), { SetId(TEXT("NeverLoaded")) }, { { ECategory::Resource, FPrimaryAssetId() } });
	FLivingWorldContentSetReference& Undiscovered = Root.IncludedSets.AddDefaulted_GetRef();
	Undiscovered.TargetPath = FSoftObjectPath(TEXT("/Game/GraphTest/Missing.Missing"));
	Undiscovered.ElementIndex = 1;
	AddNode(Input, MoveTemp(Root));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Root"))));
	Input.Roots.Add(MakeRoot(FPrimaryAssetId(), ELivingWorldContentSetRootSource::ProjectDefault));

	FLivingWorldContentSetGraphResult Result;
	TestFalse(TEXT("Broken references fail"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("Empty root, unloaded child, undiscovered child, empty member slot"),
		CountCode(Result, ELivingWorldDefinitionDiagnosticCode::BrokenContentSetReference), 4);
	TestTrue(TEXT("Nested reference names its property"), Result.Diagnostics.ContainsByPredicate(
		[](const FLivingWorldDefinitionDiagnostic& Diagnostic)
		{
			return Diagnostic.ReferringProperty == TEXT("IncludedContentSets") && Diagnostic.ElementIndex == 1;
		}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphWrongTypeTest,
	"LivingWorldSim.Definitions.ContentSetGraph.WrongTypesFail", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphWrongTypeTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("Root"), {}, { { ECategory::Resource, Action(TEXT("NotAResource")) } }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Root"))));
	Input.Roots.Add(MakeRoot(DefId(TEXT("ScenarioDefinition"), TEXT("NotASet")), ELivingWorldContentSetRootSource::Scenario, 1));

	FLivingWorldContentSetGraphResult Result;
	TestFalse(TEXT("Wrong types fail"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestEqual(TEXT("Member type mismatch"), CountCode(Result, ELivingWorldDefinitionDiagnosticCode::UnexpectedContentSetMemberType), 1);
	TestEqual(TEXT("Root type mismatch"), CountCode(Result, ELivingWorldDefinitionDiagnosticCode::UnexpectedPrimaryAssetType), 1);
	TestEqual(TEXT("Wrong-typed member is not activated"), Result.Members.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphUnlistedTest,
	"LivingWorldSim.Definitions.ContentSetGraph.UnreachableSetsStayInactive", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphUnlistedTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("Active"), {}, { { ECategory::Resource, Resource(TEXT("Food")) } }));
	AddNode(Input, MakeSet(TEXT("Discovered"), {}, { { ECategory::Resource, Resource(TEXT("Secret")) } }));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Active"))));

	FLivingWorldContentSetGraphResult Result;
	TestTrue(TEXT("Graph resolves"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	TestTrue(TEXT("Only the reachable set is active"), Result.ActiveContentSetIds == TArray<FPrimaryAssetId>{ SetId(TEXT("Active")) });
	TestFalse(TEXT("Unlisted definition is not activated"), Result.Members.ContainsByPredicate(
		[](const FLivingWorldActiveDefinitionMember& Member) { return Member.DefinitionId == Resource(TEXT("Secret")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphShuffleTest,
	"LivingWorldSim.Definitions.ContentSetGraph.AuthoredOrderHasNoEffect", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphShuffleTest::RunTest(const FString& Parameters)
{
	auto Build = [](bool bReverse)
	{
		TArray<FPrimaryAssetId> Includes = { SetId(TEXT("Units")), SetId(TEXT("Economy")), SetId(TEXT("Rules")) };
		TArray<FMemberSpec> Members = {
			{ ECategory::Resource, Resource(TEXT("Wood")) },
			{ ECategory::Action, Action(TEXT("Chop")) },
			{ ECategory::Resource, Resource(TEXT("Stone")) },
			{ ECategory::Resource, Resource(TEXT("Wood")) }
		};
		TArray<FLivingWorldContentSetRoot> Roots = {
			MakeRoot(SetId(TEXT("Root"))),
			MakeRoot(SetId(TEXT("Economy")), ELivingWorldContentSetRootSource::ProjectDefault),
			MakeRoot(SetId(TEXT("Rules")), ELivingWorldContentSetRootSource::Scenario, 1)
		};
		if (bReverse)
		{
			Algo::Reverse(Includes);
			Algo::Reverse(Members);
			Algo::Reverse(Roots);
		}
		FLivingWorldContentSetGraphInput Input;
		AddNode(Input, MakeSet(TEXT("Root"), Includes, Members));
		AddNode(Input, MakeSet(TEXT("Units"), {}, { { ECategory::Resource, Resource(TEXT("Wood")) } }));
		AddNode(Input, MakeSet(TEXT("Economy"), { SetId(TEXT("Units")) }, { { ECategory::Resource, Resource(TEXT("Gold")) } }));
		AddNode(Input, MakeSet(TEXT("Rules"), {}, {}));
		Input.Roots = Roots;
		return Input;
	};

	FLivingWorldContentSetGraphResult Forward;
	FLivingWorldContentSetGraphResult Reverse;
	FLivingWorldContentSetGraph::Resolve(Build(false), Forward);
	FLivingWorldContentSetGraph::Resolve(Build(true), Reverse);
	TestEqual(TEXT("Reversed roots, includes, and members give identical output"), Fingerprint(Forward), Fingerprint(Reverse));
	TestEqual(TEXT("Four distinct members"), Forward.Members.Num(), 4);
	TestEqual(TEXT("Empty Rules set is a warning"), CountCode(Forward, ELivingWorldDefinitionDiagnosticCode::EmptyContentSet), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphEmptySetTest,
	"LivingWorldSim.Definitions.ContentSetGraph.EmptySetIsWarningOnly", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphEmptySetTest::RunTest(const FString& Parameters)
{
	FLivingWorldContentSetGraphInput Input;
	AddNode(Input, MakeSet(TEXT("Empty"), {}, {}));
	Input.Roots.Add(MakeRoot(SetId(TEXT("Empty"))));

	FLivingWorldContentSetGraphResult Result;
	TestTrue(TEXT("An empty set does not block activation"), FLivingWorldContentSetGraph::Resolve(Input, Result));
	if (TestEqual(TEXT("One diagnostic"), Result.Diagnostics.Num(), 1))
	{
		TestTrue(TEXT("Warning severity"), Result.Diagnostics[0].Severity == ELivingWorldDefinitionDiagnosticSeverity::Warning);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLivingWorldContentSetGraphMakeNodeTest,
	"LivingWorldSim.Definitions.ContentSetGraph.MakeNodeReadsTypedSoftReferences", ContentSetGraphTestFlags)

bool FLivingWorldContentSetGraphMakeNodeTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<ULivingWorldContentSetDefinition> Root(NewObject<ULivingWorldContentSetDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
	TStrongObjectPtr<ULivingWorldContentSetDefinition> Child(NewObject<ULivingWorldContentSetDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
	TStrongObjectPtr<UResourceDefinition> Food(NewObject<UResourceDefinition>(GetTransientPackage(), NAME_None, RF_Transient));

	Root->IncludedContentSets.Add(Child.Get());
	Root->Resources.Add(Food.Get());
	Root->Resources.Add(nullptr);

	TMap<FSoftObjectPath, FPrimaryAssetId> Ids;
	Ids.Add(FSoftObjectPath(Child.Get()), SetId(TEXT("Child")));
	Ids.Add(FSoftObjectPath(Food.Get()), Resource(TEXT("Food")));

	const FLivingWorldContentSetNode Node = FLivingWorldContentSetGraph::MakeNode(
		*Root, SetId(TEXT("Root")),
		[&Ids](const FSoftObjectPath& Path) { return Ids.FindRef(Path); });

	TestTrue(TEXT("Node ID"), Node.Id == SetId(TEXT("Root")));
	if (TestEqual(TEXT("One include"), Node.IncludedSets.Num(), 1))
	{
		TestTrue(TEXT("Include resolved"), Node.IncludedSets[0].TargetId == SetId(TEXT("Child")));
	}
	if (TestEqual(TEXT("Two Resource slots"), Node.Members.Num(), 2))
	{
		TestTrue(TEXT("Category"), Node.Members[0].ExpectedCategory == ECategory::Resource);
		TestEqual(TEXT("Property"), Node.Members[0].Property, FName(TEXT("Resources")));
		TestTrue(TEXT("Member resolved"), Node.Members[0].DefinitionId == Resource(TEXT("Food")));
		TestTrue(TEXT("Null slot is preserved for diagnostics"), Node.Members[1].DefinitionPath.IsNull());
		TestEqual(TEXT("Null slot index"), Node.Members[1].ElementIndex, 1);
	}
	return true;
}

} // namespace LivingWorldContentSetGraphTests

#endif
