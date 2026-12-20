// PRESSURE - tests for when a planar mirror is drawn.

#include "Misc/AutomationTest.h"
#include "PressureMirrorSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPressureMirrorDrawTest, "Pressure.Mirror.DrawsOnlyWhenSeen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPressureMirrorDrawTest::RunTest(const FString& Parameters)
{
	using R = FPressureMirrorRules;
	constexpr float Aspect16x9 = 16.f / 9.f;
	constexpr float Aspect21x9 = 21.f / 9.f;
	// The arena mirror: the glass stands at the origin facing +Y, its width along X and its height along Z.
	const FQuat GlassRot = FRotationMatrix::MakeFromZX(FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f)).ToQuat();
	const FTransform Glass(GlassRot);
	const FRotator At(0.f, -90.f, 0.f), Away(0.f, 90.f, 0.f), Side(0.f, 0.f, 0.f);
	const FVector Near(0.f, 650.f, 0.f);

	TestTrue(TEXT("near and facing it"), R::ShouldDraw(Near, At, 90.f, Aspect16x9, Glass, false));
	TestFalse(TEXT("near and facing away"), R::ShouldDraw(Near, Away, 90.f, Aspect16x9, Glass, true));
	TestFalse(TEXT("behind the wall it hangs on"), R::ShouldDraw(-Near, Away, 90.f, Aspect16x9, Glass, true));
	TestFalse(TEXT("too far away"), R::ShouldDraw(FVector(0.f, R::Range + 1.f, 0.f), At, 90.f, Aspect16x9, Glass, false));
	TestTrue(TEXT("stays on just past the range"), R::ShouldDraw(FVector(0.f, R::Range + 1.f, 0.f), At, 90.f, Aspect16x9, Glass, true));
	TestFalse(TEXT("off past the slack"), R::ShouldDraw(FVector(0.f, R::Range + R::RangeSlack + 1.f, 0.f), At, 90.f, Aspect16x9, Glass, true));

	// The spawn point: 6.5 m away with the mirror straight to one side, at the widest field of view setting.
	TestFalse(TEXT("off the side of the screen at 120 degrees"), R::ShouldDraw(Near, Side, 120.f, Aspect16x9, Glass, true));
	// Turned so only the near edge is in the corner of a 90 degree view.
	TestTrue(TEXT("only its edge on screen"), R::ShouldDraw(Near, FRotator(0.f, -90.f + 50.f, 0.f), 90.f, Aspect16x9, Glass, false));
	TestTrue(TEXT("nose to the glass"), R::ShouldDraw(FVector(0.f, 50.f, 0.f), Side, 90.f, Aspect16x9, Glass, false));

	// Measured spawn point where the old cone drew an off-screen mirror (nearest glass edge at 71.7 deg vs 60 deg screen edge).
	const FTransform ArenaGlass(GlassRot, FVector(-3500.f, -794.f, 140.f));
	const FVector SpawnEye(-3613.f, -150.f, 165.f);
	TestFalse(TEXT("off screen at the failing spawn point"), R::ShouldDraw(SpawnEye, FRotator::ZeroRotator, 120.f, Aspect16x9, ArenaGlass, true));
	TestTrue(TEXT("same spawn point turned to face the mirror"), R::ShouldDraw(SpawnEye, (ArenaGlass.GetLocation() - SpawnEye).Rotation(), 120.f, Aspect16x9, ArenaGlass, false));

	// Vertical frustum edges (at 90 deg horizontal FOV and 16:9, vertical half is 29.36 deg, plus 8 deg slack = 37.36 deg).
	TestTrue(TEXT("seen only through the bottom of the view"), R::ShouldDraw(FVector(0.f, 300.f, 0.f), FRotator(45.f, -90.f, 0.f), 90.f, Aspect16x9, Glass, false));
	TestTrue(TEXT("seen only through the top of the view"), R::ShouldDraw(FVector(0.f, 300.f, 0.f), FRotator(-45.f, -90.f, 0.f), 90.f, Aspect16x9, Glass, false));

	// Roll brings a mirror from outside the narrow vertical axis into the wider horizontal axis.
	TestFalse(TEXT("above the vertical view edge when level"), R::ShouldDraw(Near, FRotator(55.f, -90.f, 0.f), 90.f, Aspect16x9, Glass, true));
	TestTrue(TEXT("fits inside the wider axis when rolled 90 degrees"), R::ShouldDraw(Near, FRotator(55.f, -90.f, 90.f), 90.f, Aspect16x9, Glass, false));

	// Wider aspect ratio shrinks vertical FOV for the same horizontal FOV (top edge is 33.54 deg below view: 16:9 limit 37.36, 21:9 limit 31.20).
	TestTrue(TEXT("top edge still inside 16:9 vertical view"), R::ShouldDraw(Near, FRotator(44.f, -90.f, 0.f), 90.f, Aspect16x9, Glass, false));
	TestFalse(TEXT("same angle cropped out on 21:9"), R::ShouldDraw(Near, FRotator(44.f, -90.f, 0.f), 90.f, Aspect21x9, Glass, true));

	// Just outside CloseUp looking at the middle, and a narrow view ray hitting between the 3x3 sample points.
	TestTrue(TEXT("looking at the middle just outside CloseUp"), R::ShouldDraw(FVector(0.f, R::CloseUp + 1.f, 0.f), At, 90.f, Aspect16x9, Glass, false));
	TestTrue(TEXT("view ray hits glass between sampled points"), R::ShouldDraw(FVector(50.f, R::CloseUp + 1.f, 60.f), At, 10.f, Aspect16x9, Glass, false));

	// Zoomed in near an edge: no sample point on screen and the centre ray just misses, yet the glass edge is visible.
	TestTrue(TEXT("zoomed in just past the glass edge"), R::ShouldDraw(FVector(R::HalfX + 30.f, R::CloseUp + 10.f, 60.f), At, 30.f, Aspect16x9, Glass, false));
	TestFalse(TEXT("zoomed in far past the glass edge"), R::ShouldDraw(FVector(R::HalfX + 250.f, R::CloseUp + 10.f, 60.f), At, 30.f, Aspect16x9, Glass, true));
	return true;
}

#endif
