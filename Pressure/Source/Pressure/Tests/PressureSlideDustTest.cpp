// The slide dust's pure rules: small, short-lived grains that never pop in or out at full size.

#include "Misc/AutomationTest.h"
#include "PressureSlideDust.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlideDustGrainScaleTest, "Pressure.SlideDust.GrainsGrowInAndShrinkAway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlideDustGrainScaleTest::RunTest(const FString&)
{
	using R = FPressureSlideDustRules;
	TestEqual(TEXT("nothing at the kick"), R::GrainScale(0.f), 0.f);
	TestEqual(TEXT("full size early on"), R::GrainScale(0.25f), 1.f);
	TestEqual(TEXT("gone at the end"), R::GrainScale(1.f), 0.f);
	TestTrue(TEXT("light: a grain is under 5 cm"), R::GrainSize * 100.f < 5.f);
	TestTrue(TEXT("quick: a grain lasts under half a second"), R::Life < 0.5f);
	TestTrue(TEXT("few: the most at once stays small"), R::MaxGrains <= 24);
	return true;
}

#endif
