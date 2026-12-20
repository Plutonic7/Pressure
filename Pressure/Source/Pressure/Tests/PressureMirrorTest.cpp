// PRESSURE - tests for when a planar mirror is drawn.

#include "Misc/AutomationTest.h"
#include "PressureMirrorSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPressureMirrorDrawTest, "Pressure.Mirror.DrawsOnlyWhenSeen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPressureMirrorDrawTest::RunTest(const FString& Parameters)
{
	using R = FPressureMirrorRules;
	// The arena mirror: the glass stands at the origin facing +Y, its width along X and its height along Z.
	const FTransform Glass(FRotationMatrix::MakeFromZX(FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f)).ToQuat());
	const FVector At(0.f, -1.f, 0.f), Away(0.f, 1.f, 0.f), Side(1.f, 0.f, 0.f);
	const FVector Near(0.f, 650.f, 0.f);

	TestTrue(TEXT("near and facing it"), R::ShouldDraw(Near, At, 90.f, Glass, false));
	TestFalse(TEXT("near and facing away"), R::ShouldDraw(Near, Away, 90.f, Glass, true));
	TestFalse(TEXT("behind the wall it hangs on"), R::ShouldDraw(-Near, Away, 90.f, Glass, true));
	TestFalse(TEXT("too far away"), R::ShouldDraw(FVector(0.f, R::Range + 1.f, 0.f), At, 90.f, Glass, false));
	TestTrue(TEXT("stays on just past the range"), R::ShouldDraw(FVector(0.f, R::Range + 1.f, 0.f), At, 90.f, Glass, true));
	TestFalse(TEXT("off past the slack"), R::ShouldDraw(FVector(0.f, R::Range + R::RangeSlack + 1.f, 0.f), At, 90.f, Glass, true));

	// The spawn point: 6.5 m away with the mirror straight to one side, at the widest field of view setting.
	TestFalse(TEXT("off the side of the screen at 120 degrees"), R::ShouldDraw(Near, Side, 120.f, Glass, true));
	// Turned so only the near edge is in the corner of a 90 degree view.
	TestTrue(TEXT("only its edge on screen"), R::ShouldDraw(Near, FRotator(0.f, -90.f + 50.f, 0.f).Vector(), 90.f, Glass, false));
	TestTrue(TEXT("nose to the glass"), R::ShouldDraw(FVector(0.f, 50.f, 0.f), Side, 90.f, Glass, false));
	return true;
}

#endif
