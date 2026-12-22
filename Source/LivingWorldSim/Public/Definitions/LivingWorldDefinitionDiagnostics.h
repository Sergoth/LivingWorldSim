#pragma once

#include "CoreMinimal.h"
#include "Definitions/LivingWorldDefinitionIdentity.h"
#include "UObject/PrimaryAssetId.h"
#include "UObject/SoftObjectPath.h"
#include "LivingWorldDefinitionDiagnostics.generated.h"

/** Severity assigned to a structured definition-pipeline diagnostic. */
UENUM(BlueprintType)
enum class ELivingWorldDefinitionDiagnosticSeverity : uint8
{
	Info = 0,
	Warning = 1,
	Error = 2
};

/**
 * Stable diagnostic codes emitted while constructing resolved definition data.
 *
 * These numeric values are part of the automation-facing contract. Append new
 * codes rather than reordering existing entries.
 */
UENUM(BlueprintType)
enum class ELivingWorldDefinitionDiagnosticCode : uint8
{
	None = 0,
	InvalidRegistryInput = 1,
	NullDefinition = 2,
	MissingSemanticId = 3,
	DuplicateSemanticId = 4,
	ConflictingDefinition = 5,
	MissingDependency = 6,
	InvalidScenarioReference = 7,
	InvalidTerritoryRulesSelection = 8,
	DerivedStatDependencyCycle = 9,
	MultipleEvaluationRuleWriters = 10,
	InvalidAuthoredValue = 11,
	RegistryConstructionFailure = 12,
	InvalidPrimaryAssetId = 13,
	ConflictedDependency = 14,
	UnexpectedPrimaryAssetType = 15,
	MissingActivationRoot = 16,
	InvalidProvenance = 17,
	MissingPrimaryAssetTypeConfiguration = 18,
	InvalidPrimaryAssetScanRoot = 19,
	PrimaryAssetNotDiscovered = 20,
	DuplicatePrimaryAssetId = 21,
	UnexpectedDiscoveredClass = 22,
	AssetBundleMismatch = 23,
	ContentSetInclusionCycle = 24,
	BrokenContentSetReference = 25,
	UnexpectedContentSetMemberType = 26,
	EmptyContentSet = 27,
	DefinitionLoadFailed = 28,
	DefinitionLoadCancelled = 29,
	ShadowParityMismatch = 30,
	// Stage 4 transactional Scenario activation.
	InvalidScenarioFactionStart = 31,
	MissingStartingSite = 32,
	DuplicateStartingSiteClaim = 33,
	GeographyValidationFailed = 34,
	ScenarioStagingFailed = 35,
	/** Retired in Stage 5 (the Stage 4 legacy gate was removed). Never reuse 36. */
	LegacyDefinitionsNotRegistered = 36,
	/** A knowledge setting, starting report, or evaluation rule the scenario cannot use. */
	InvalidKnowledgeConfiguration = 37,
	/** A starting trait, package, other actor or base value formula the scenario cannot use. */
	InvalidTraitConfiguration = 38
};

/**
 * One deterministic, structured definition-pipeline diagnostic.
 *
 * Validation code returns these values to its caller and does not log
 * directly. Asset IDs and paths are optional so the same type supports future
 * loaded assets and today's transient resolved-object tests.
 */
USTRUCT(BlueprintType)
struct LIVINGWORLDSIM_API FLivingWorldDefinitionDiagnostic
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	ELivingWorldDefinitionDiagnosticSeverity Severity =
		ELivingWorldDefinitionDiagnosticSeverity::Error;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	ELivingWorldDefinitionDiagnosticCode Code =
		ELivingWorldDefinitionDiagnosticCode::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FString Message;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FPrimaryAssetId SubjectPrimaryAssetId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FSoftObjectPath SubjectPath;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FPrimaryAssetId ReferringPrimaryAssetId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FSoftObjectPath ReferringPath;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FName ReferringProperty = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FName SemanticId = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	ELivingWorldDefinitionCategory DefinitionCategory =
		ELivingWorldDefinitionCategory::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FPrimaryAssetType ExpectedPrimaryAssetType;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FString ReferringPropertyPath;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	int32 ElementIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	FPrimaryAssetId ConflictedPrimaryAssetId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Definition Diagnostic")
	TArray<FPrimaryAssetId> ContributingContentSetIds;

	/** Stable ordering used by registry tests and future loader presentation. */
	static bool Less(
		const FLivingWorldDefinitionDiagnostic& Left,
		const FLivingWorldDefinitionDiagnostic& Right
	)
	{
		auto SeverityRank = [](
			ELivingWorldDefinitionDiagnosticSeverity InSeverity
		)
		{
			switch (InSeverity)
			{
			case ELivingWorldDefinitionDiagnosticSeverity::Error:
				return 0;
			case ELivingWorldDefinitionDiagnosticSeverity::Warning:
				return 1;
			default:
				return 2;
			}
		};

		const int32 LeftSeverity = SeverityRank(Left.Severity);
		const int32 RightSeverity = SeverityRank(Right.Severity);
		if (LeftSeverity != RightSeverity)
		{
			return LeftSeverity < RightSeverity;
		}

		if (Left.Code != Right.Code)
		{
			return static_cast<uint8>(Left.Code)
				< static_cast<uint8>(Right.Code);
		}

		if (Left.DefinitionCategory != Right.DefinitionCategory)
		{
			return static_cast<uint8>(Left.DefinitionCategory)
				< static_cast<uint8>(Right.DefinitionCategory);
		}

		const FString LeftExpectedType =
			Left.ExpectedPrimaryAssetType.ToString();
		const FString RightExpectedType =
			Right.ExpectedPrimaryAssetType.ToString();
		if (LeftExpectedType != RightExpectedType)
		{
			return LeftExpectedType < RightExpectedType;
		}

		const FString LeftSubjectId = Left.SubjectPrimaryAssetId.ToString();
		const FString RightSubjectId = Right.SubjectPrimaryAssetId.ToString();
		if (LeftSubjectId != RightSubjectId)
		{
			return LeftSubjectId < RightSubjectId;
		}

		const FString LeftSubjectPath = Left.SubjectPath.ToString();
		const FString RightSubjectPath = Right.SubjectPath.ToString();
		if (LeftSubjectPath != RightSubjectPath)
		{
			return LeftSubjectPath < RightSubjectPath;
		}

		const FString LeftSemanticId = Left.SemanticId.ToString();
		const FString RightSemanticId = Right.SemanticId.ToString();
		if (LeftSemanticId != RightSemanticId)
		{
			return LeftSemanticId < RightSemanticId;
		}

		const FString LeftReferringId = Left.ReferringPrimaryAssetId.ToString();
		const FString RightReferringId = Right.ReferringPrimaryAssetId.ToString();
		if (LeftReferringId != RightReferringId)
		{
			return LeftReferringId < RightReferringId;
		}

		const FString LeftReferringPath = Left.ReferringPath.ToString();
		const FString RightReferringPath = Right.ReferringPath.ToString();
		if (LeftReferringPath != RightReferringPath)
		{
			return LeftReferringPath < RightReferringPath;
		}

		const FString LeftProperty = Left.ReferringProperty.ToString();
		const FString RightProperty = Right.ReferringProperty.ToString();
		if (LeftProperty != RightProperty)
		{
			return LeftProperty < RightProperty;
		}

		if (Left.ReferringPropertyPath != Right.ReferringPropertyPath)
		{
			return Left.ReferringPropertyPath < Right.ReferringPropertyPath;
		}

		if (Left.ElementIndex != Right.ElementIndex)
		{
			return Left.ElementIndex < Right.ElementIndex;
		}

		const FString LeftConflictId = Left.ConflictedPrimaryAssetId.ToString();
		const FString RightConflictId = Right.ConflictedPrimaryAssetId.ToString();
		if (LeftConflictId != RightConflictId)
		{
			return LeftConflictId < RightConflictId;
		}

		const int32 SharedSourceCount = FMath::Min(
			Left.ContributingContentSetIds.Num(),
			Right.ContributingContentSetIds.Num()
		);
		for (int32 Index = 0; Index < SharedSourceCount; ++Index)
		{
			const FString LeftSource =
				Left.ContributingContentSetIds[Index].ToString();
			const FString RightSource =
				Right.ContributingContentSetIds[Index].ToString();
			if (LeftSource != RightSource)
			{
				return LeftSource < RightSource;
			}
		}
		if (Left.ContributingContentSetIds.Num()
			!= Right.ContributingContentSetIds.Num())
		{
			return Left.ContributingContentSetIds.Num()
				< Right.ContributingContentSetIds.Num();
		}

		return Left.Message < Right.Message;
	}
};
