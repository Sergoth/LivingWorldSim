#include "Data/TraitDefinition.h"
#include "Data/NeedDefinition.h"

#include "Data/TraitChangePreset.h"
#include "Simulation/TraitModel.h"

namespace LivingWorldTraitPreview
{
	static void Log(const UTraitDefinition& Trait, const FString& Name, const float Strength)
	{
		constexpr int32 Days = 30;
		FString Error;
		const TArray<float> Strengths = FTraitModel::PreviewStrengths(Trait, Strength, Days, Error);

		if (!Error.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("Traits | Preview of %s: %s"), *Name, *Error);
			return;
		}
		UE_LOG(LogTemp, Log, TEXT("Traits | Preview of %s, given with strength %.2f"), *Name, Strength);
		for (int32 Index = 0; Index < Strengths.Num(); ++Index)
		{
			UE_LOG(LogTemp, Log, TEXT("  Day %2d  %.3f"), Index + 1, Strengths[Index]);
		}
		UE_LOG(LogTemp, Log, TEXT("  %s"), Strengths.Num() < Days
			? *FString::Printf(TEXT("Day %2d  gone"), Strengths.Num() + 1)
			: TEXT("...and so on"));
	}
}

const FTraitChange& UTraitDefinition::GetChange() const
{
	return ChangePreset ? ChangePreset->Change : OwnChange;
}

void UTraitDefinition::PreviewChange() const
{
	LivingWorldTraitPreview::Log(*this, GetName(), PreviewStrength);
}

void UTraitChangePreset::PreviewChange() const
{
	// Through a trait that uses it, so that the preview is what will happen.
	UTraitDefinition* Trait = NewObject<UTraitDefinition>();
	Trait->TraitId = TEXT("Preview");
	Trait->OwnChange = Change;
	LivingWorldTraitPreview::Log(*Trait, GetName(), PreviewStrength);
}

FTraitCircumstanceKey FTraitCircumstanceTest::GetKey() const
{
	FTraitCircumstanceKey Key;
	Key.Kind = Watches;
	Key.Id = Watches == ETraitCircumstance::BaseValue ? BaseValue.GetTagName() : Need ? Need->NeedId : NAME_None;
	return Key;
}

bool FTraitCircumstanceTest::Holds(const float* Measured) const
{
	return Measured && (Comparison == ETraitComparison::AtMost ? *Measured <= Threshold : *Measured >= Threshold);
}

FString FTraitCircumstanceTest::DescribeWatched() const
{
	return GetKey().Id.ToString() + (Watches == ETraitCircumstance::BaseValue ? TEXT(" base value") : TEXT(" shortfall"));
}

FString FTraitCircumstanceTest::DescribeNeeded() const
{
	return FString::Printf(TEXT("%s %.2f"),
		Comparison == ETraitComparison::AtMost ? TEXT("at most") : TEXT("at least"), Threshold);
}
