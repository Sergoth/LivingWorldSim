#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Types/ResourceTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLivingWorldResourcePressureTest,
	"LivingWorldSim.Core.ResourcePressure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FLivingWorldResourcePressureTest::RunTest(const FString& Parameters)
{
	FResourceState Resource;
	Resource.CurrentAmount = 25.0f;
	Resource.DesiredAmount = 100.0f;

	TestEqual(
		TEXT("Resource pressure reflects the unmet portion of the desired amount"),
		Resource.GetPressure(),
		0.75f
	);

	Resource.DesiredAmount = 0.0f;

	TestEqual(
		TEXT("A resource with no desired amount has no pressure"),
		Resource.GetPressure(),
		0.0f
	);

	return true;
}

#endif
