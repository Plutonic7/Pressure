// Movement feel pass (2026-12-09): tuning values and wall-run entry momentum.
// Run: UnrealEditor-Cmd Pressure.uproject -ExecCmds="Automation RunTests Pressure.Movement;Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"
#include "PressureMovementComponent.h"
#include "Weapons/PressureHarpoon.h"
#include "Weapons/PressureSawedOff.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TuningFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMovementTuningDefaults, "Pressure.Movement.Tuning.Defaults", TuningFlags)
bool FMovementTuningDefaults::RunTest(const FString&)
{
	const UPressureMovementComponent* CMC = GetDefault<UPressureMovementComponent>();
	TestEqual(TEXT("grapple reach (15 -> 22 m, 2026-12-21)"), CMC->GrappleRange, 2200.f, 0.01f);
	TestEqual(TEXT("walk speed"), CMC->MaxWalkSpeed, 520.f, 0.01f);
	TestEqual(TEXT("ground friction (3 -> 5 -> 5.5 -> 5, 2026-12-21)"), CMC->GroundFriction, 5.f, 0.0001f);
	TestEqual(TEXT("ground braking deceleration (832 x 1.6 speed scale, 2026-12-19)"), CMC->BrakingDecelerationWalking, 1331.2f, 0.01f);
	TestEqual(TEXT("acceleration from the movement keys (1800 x 1.6, 2026-12-21)"), CMC->MaxAcceleration, 2880.f, 0.01f);
	TestEqual(TEXT("wall runs keep the old acceleration (1024 x 1.6)"), CMC->WallRunAcceleration, 1638.4f, 0.01f);
	TestEqual(TEXT("gravity scale (1.25 -> 1.5 -> 1.65, 2026-12-27)"), CMC->GravityScale, 1.65f, 0.0001f);
	TestEqual(TEXT("jump speed (690 -> 760 -> 840, 2026-12-27)"), CMC->JumpZVelocity, 840.f, 0.01f);
	const float Gravity = 980.f * CMC->GravityScale;
	TestEqual(TEXT("~218 cm jumps, up from ~195"), FMath::Square(CMC->JumpZVelocity) / (2.f * Gravity), 218.f, 3.f);
	TestEqual(TEXT("and still 119 cm wall bounces"), FMath::Square(CMC->WallJumpUpSpeed) / (2.f * Gravity), 119.f, 2.f);
	// The heavier gravity (1.25 -> 1.65) must not shorten these; each keeps the height it had.
	auto Rise = [Gravity](float Up) { return FMath::Square(Up) / (2.f * Gravity); };
	TestEqual(TEXT("grapple bounce rise"), Rise(CMC->GrappleBounceUp), 744.f, 5.f);
	TestEqual(TEXT("monkey bar launch rise"), Rise(CMC->MonkeyBarLaunchUpSpeed), 494.f, 5.f);
	TestEqual(TEXT("sawed-off jump rise"), Rise(FPressureSawedOffRules::LiftSpeed), 331.f, 3.f);
	TestEqual(TEXT("harpoon kick rise"), Rise(FPressureHarpoonRules::SelfLaunchUp), 200.f, 2.f);
	TestEqual(TEXT("wall bounce up (450 -> 400 -> 440 -> 540 on 2026-12-21 -> 620 on 2026-12-27)"), CMC->WallJumpUpSpeed, 620.f, 0.01f);
	TestEqual(TEXT("wall-run gravity rising (1.0 x 0.85/1.65)"), CMC->WallRunGravityScaleRising, 0.515f, 0.0001f);
	TestEqual(TEXT("wall-run gravity holding (0.10 x 1.25/1.65)"), CMC->WallRunGravityScaleHolding, 0.076f, 0.0001f);
	TestEqual(TEXT("wall-run gravity idle (0.6 x 0.85/1.65)"), CMC->WallRunGravityScaleIdle, 0.309f, 0.0001f);
	TestEqual(TEXT("fast fall"), CMC->FastFallGravityMultiplier, 1.25f, 0.0001f);
	TestEqual(TEXT("coyote time"), CMC->CoyoteTime, 0.1f, 0.0001f);
	TestEqual(TEXT("jump buffer"), CMC->JumpBufferTime, 0.1f, 0.0001f);
	TestEqual(TEXT("wall bounce push-off (650 -> 500 -> 400 -> 360 -> 330 on 2026-12-21, x 1.6 speed scale)"), CMC->WallJumpOffSpeed, 528.f, 0.01f);
	TestEqual(TEXT("slide glide time"), CMC->SlideGlideTime, 3.f, 0.0001f);
	TestEqual(TEXT("slide friction"), CMC->SlideFriction, 0.06f, 0.0001f);
	TestEqual(TEXT("slide decay ramp"), CMC->SlideDecayRampTime, 1.f, 0.0001f);
	TestEqual(TEXT("max slide speed (1000 x 1.6 speed scale)"), CMC->MaxSlideSpeed, 1600.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallRunEntryKeepsSpeed, "Pressure.Movement.WallRun.EntryKeepsSpeedAt45Degrees", TuningFlags)
bool FWallRunEntryKeepsSpeed::RunTest(const FString&)
{
	// Wall faces -X (normal (-1,0,0)); running in at 45 degrees at 1000 cm/s.
	const FVector In = FVector(1, 1, 0).GetSafeNormal() * 1000.0;
	const FVector Out = UPressureMovementComponent::RedirectAlongWall(In, FVector(-1, 0, 0));
	TestEqual(TEXT("speed kept"), Out.Size2D(), 1000.0, 0.01);
	TestEqual(TEXT("nothing into the wall"), Out.X, 0.0, 0.01);
	TestTrue(TEXT("runs the way you were going"), Out.Y > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallRunEntryKeepsZ, "Pressure.Movement.WallRun.EntryKeepsVertical", TuningFlags)
bool FWallRunEntryKeepsZ::RunTest(const FString&)
{
	const FVector Out = UPressureMovementComponent::RedirectAlongWall(FVector(500, 500, 120), FVector(-1, 0, 0));
	TestEqual(TEXT("Z untouched (caller clamps it)"), Out.Z, 120.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallRunEntryHeadOn, "Pressure.Movement.WallRun.HeadOnGivesNoSpeed", TuningFlags)
bool FWallRunEntryHeadOn::RunTest(const FString&)
{
	// Straight into the wall: no along-wall direction, so no made-up speed in a random direction.
	const FVector Out = UPressureMovementComponent::RedirectAlongWall(FVector(1000, 0, 0), FVector(-1, 0, 0));
	TestTrue(TEXT("no horizontal speed"), Out.Size2D() < 1.0);
	return true;
}

// ---- 2026-12-11: heavier gravity, wall bounce, no air crouch, coyote time, jump buffer.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallBounceVelocity, "Pressure.Movement.WallBounce.Velocity", TuningFlags)
bool FWallBounceVelocity::RunTest(const FString&)
{
	// Wall faces -X. Running along it (+Y) and a little into it (+X), falling.
	const FVector Out = UPressureMovementComponent::WallBounceVelocity(FVector(200, 800, -300), FVector(-1, 0, 0), 1040.f, 450.f);
	TestEqual(TEXT("pushed straight off the wall"), Out.X, -1040.0, 0.01);
	TestEqual(TEXT("speed along the wall kept"), Out.Y, 800.0, 0.01);
	TestEqual(TEXT("up speed set, the fall is cancelled"), Out.Z, 450.0, 0.01);
	const FVector Away = UPressureMovementComponent::WallBounceVelocity(FVector(-300, 0, 0), FVector(-1, 0, 0), 1040.f, 450.f);
	TestEqual(TEXT("already moving away: that speed adds to the push"), Away.X, -1340.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFastFall, "Pressure.Movement.FastFall", TuningFlags)
bool FFastFall::RunTest(const FString&)
{
	TestEqual(TEXT("rising: normal gravity"), UPressureMovementComponent::FallingGravityScale(300.f, 1.25f), 1.f, 0.0001f);
	TestEqual(TEXT("falling: heavier"), UPressureMovementComponent::FallingGravityScale(-10.f, 1.25f), 1.25f, 0.0001f);
	TestEqual(TEXT("apex: normal"), UPressureMovementComponent::FallingGravityScale(0.f, 1.25f), 1.f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNoAirCrouch, "Pressure.Movement.NoAirCrouch", TuningFlags)
bool FNoAirCrouch::RunTest(const FString&)
{
	TestTrue(TEXT("crouch held on the ground: crouch"), UPressureMovementComponent::ShouldCrouch(true, false));
	TestFalse(TEXT("crouch held in the air: no crouch"), UPressureMovementComponent::ShouldCrouch(true, true));
	TestFalse(TEXT("not held"), UPressureMovementComponent::ShouldCrouch(false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJumpAssists, "Pressure.Movement.JumpAssists", TuningFlags)
bool FJumpAssists::RunTest(const FString&)
{
	TestTrue(TEXT("coyote: just left the ledge"), UPressureMovementComponent::InJumpWindow(0.05f, 0.1f));
	TestTrue(TEXT("coyote: at the edge of the window"), UPressureMovementComponent::InJumpWindow(0.1f, 0.1f));
	TestFalse(TEXT("coyote: too late"), UPressureMovementComponent::InJumpWindow(0.15f, 0.1f));
	TestFalse(TEXT("never pressed / never grounded"), UPressureMovementComponent::InJumpWindow(-1.f, 0.1f));
	return true;
}

// 2026-12-11 bug: running off the open end of a wall killed your speed. Looking a little into the
// wall angles the side trace backward, so just past the end it hit the wall's END face (normal along
// your travel); the wall run took that as the new wall and projected your forward speed away.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallRunPastEnd, "Pressure.Movement.WallRun.PastEndIsNotAWall", TuningFlags)
bool FWallRunPastEnd::RunTest(const FString&)
{
	// Running +X along a wall on our right (its face points -Y).
	const FVector Run(1000, 0, 0);
	TestTrue(TEXT("end face (points the way we run) is the end of the wall"),
		UPressureMovementComponent::IsPastWallEnd(Run, FVector(1, 0, 0)));
	TestFalse(TEXT("the wall we're on"),
		UPressureMovementComponent::IsPastWallEnd(Run, FVector(0, -1, 0)));
	TestFalse(TEXT("the wall we're on, pulled into it by attraction"),
		UPressureMovementComponent::IsPastWallEnd(FVector(1000, 200, -50), FVector(0, -1, 0)));
	TestFalse(TEXT("the wall we're on, drifting off it a little"),
		UPressureMovementComponent::IsPastWallEnd(FVector(1000, -60, 0), FVector(0, -1, 0)));
	TestFalse(TEXT("an inside-corner chamfer ahead (faces back at us) carries the run"),
		UPressureMovementComponent::IsPastWallEnd(Run, FVector(-1, -1, 0).GetSafeNormal()));
	TestFalse(TEXT("no horizontal speed: nothing to judge"),
		UPressureMovementComponent::IsPastWallEnd(FVector(0, 0, -300), FVector(1, 0, 0)));
	return true;
}

// 2026-12-11 bug: wall jumping while still holding toward the wall re-grabbed it the same frame
// (TryWallRun only refused when moving away AND not pushing in), flattening the kick along the wall.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallRunNoRegrabAfterKick, "Pressure.Movement.WallRun.NoRegrabAfterKick", TuningFlags)
bool FWallRunNoRegrabAfterKick::RunTest(const FString&)
{
	const FVector WallNormal(0, -1, 0); // wall on our right, running +X
	const float Kick = 560.f;
	TestTrue(TEXT("just kicked off it"),
		UPressureMovementComponent::IsKickingOffWall(FVector(1000, -Kick, 896), WallNormal, Kick));
	TestTrue(TEXT("just kicked off it, even at slingshot speed along it"),
		UPressureMovementComponent::IsKickingOffWall(FVector(3000, -Kick, 896), WallNormal, Kick));
	TestFalse(TEXT("running alongside it"),
		UPressureMovementComponent::IsKickingOffWall(FVector(1000, 0, 0), WallNormal, Kick));
	TestFalse(TEXT("drifting slightly off it while pushing in"),
		UPressureMovementComponent::IsKickingOffWall(FVector(1000, -60, 0), WallNormal, Kick));
	TestFalse(TEXT("jumping in at it"),
		UPressureMovementComponent::IsKickingOffWall(FVector(1000, 400, 300), WallNormal, Kick));
	TestFalse(TEXT("the opposite corridor wall after kicking across"),
		UPressureMovementComponent::IsKickingOffWall(FVector(1000, -Kick, 896), FVector(0, 1, 0), Kick));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBunnyHopOnSlope, "Pressure.Movement.Hop.SlopeDoesNotTrap", TuningFlags)
bool FBunnyHopOnSlope::RunTest(const FString&)
{
	// Flat ground: horizontal speed is carried over exactly, Z is the jump.
	const FVector Flat = UPressureMovementComponent::HopVelocity(FVector(800.f, 100.f, -300.f), FVector::UpVector, 600.f);
	TestEqual(TEXT("flat: X kept"), static_cast<double>(Flat.X), 800.0);
	TestEqual(TEXT("flat: Y kept"), static_cast<double>(Flat.Y), 100.0);
	TestEqual(TEXT("flat: Z is the jump"), static_cast<double>(Flat.Z), 600.0);

	// A 40 degree slope rising in +X, hit at speed. The old hop (just Z = JumpZ) still pointed into the slope, which re-landed every sweep.
	const float Angle = FMath::DegreesToRadians(40.f);
	const FVector Normal(-FMath::Sin(Angle), 0.f, FMath::Cos(Angle));
	const FVector Old(800.f, 0.f, 600.f);
	TestTrue(TEXT("the old hop points into the slope"), FVector::DotProduct(Old, Normal) < 0.f);
	const FVector Hop = UPressureMovementComponent::HopVelocity(FVector(800.f, 0.f, -300.f), Normal, 600.f);
	TestTrue(TEXT("the new hop never points into the slope"), FVector::DotProduct(Hop, Normal) >= -0.01f);
	TestTrue(TEXT("and it keeps going up the slope, not stalled"), Hop.X > 0.f && Hop.Z > 0.f);
	TestTrue(TEXT("no speed is added"), Hop.Size() <= Old.Size() + 0.01f);
	return true;
}

#endif
