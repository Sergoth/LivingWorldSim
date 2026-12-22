#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"
#include "Types/KnowledgeTypes.h"

class UEvaluationRuleDefinition;

/**
 * Describes one faction's book as readable text, for whoever wants to know why it
 * believes something.
 *
 * It receives the book and never the world, so it cannot print hidden units,
 * unfinished discoveries or real amounts. It changes nothing and prints nothing:
 * the caller decides where the lines go.
 */
class LIVINGWORLDSIM_API FKnowledgeBookLog
{
public:
	/**
	 * A header, then one line per report in lexical order of subject and fact, with
	 * independent evidence before an announcement of the same fact. Then one line
	 * per evaluation rule, by rule ID: what it concludes from this book on Day and
	 * which reports decide that. Max and Min name the deciding report, or all of
	 * them if several tie. Sum and Average name every report that counted.
	 */
	static TArray<FString> Describe(
		FName ObserverId,
		const FKnowledgeBook& Book,
		const FKnowledgeSettings& Settings,
		TConstArrayView<TObjectPtr<UEvaluationRuleDefinition>> Rules,
		int32 Day
	);
};
