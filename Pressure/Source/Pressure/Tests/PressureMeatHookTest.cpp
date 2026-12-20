// The super shotgun and its meat hook (Weapons/PressureMeatHook.h): pellet pattern, latching, letting go and the pull.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureMeatHook.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags HookFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSuperShotgunPatternTest, "Pressure.SuperShotgun.Pattern", HookFlags)
bool FSuperShotgunPatternTest::RunTest(const FString&)
{
	using S = FPressureSuperShotgunRules;
	TestEqual(TEXT("the weapon table fires every pellet of the pattern"), FPressureArsenalRules::Spec(EPressureWeapon::SuperShotgun).Pellets, S::Pellets);
	float MaxX = 0.f, MaxY = 0.f, SumX = 0.f, SumY = 0.f;
	int32 Left = 0, Right = 0;
	for (int32 I = 0; I < S::Pellets; ++I)
	{
		const FVector2D Off = S::PelletOffset(I);
		MaxX = FMath::Max(MaxX, FMath::Abs(Off.X));
		MaxY = FMath::Max(MaxY, FMath::Abs(Off.Y));
		SumX += Off.X;
		SumY += Off.Y;
		(Off.X < 0.f ? Left : Right) += 1;
		for (int32 J = 0; J < I; ++J)
		{
			TestTrue(FString::Printf(TEXT("pellets %d and %d go different ways"), I, J), (S::PelletOffset(J) - Off).Size() > 0.5f);
		}
	}
	TestTrue(TEXT("a flat oval: wider than tall"), MaxX > 1.5f * MaxY);
	TestTrue(TEXT("centred on the crosshair"), FMath::Abs(SumX) < 0.01f && FMath::Abs(SumY) < 0.01f);
	TestEqual(TEXT("as many pellets left of the aim as right"), Left, Right);

	const FVector Aim = FVector(1.f, 1.f, 0.4f).GetSafeNormal();
	for (int32 I = 0; I < S::Pellets; ++I)
	{
		const FVector Dir = S::PelletDir(Aim, I);
		const float Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, Aim), -1.f, 1.f)));
		TestTrue(TEXT("a unit direction"), Dir.IsNormalized());
		TestEqual(TEXT("as far off the aim as the pattern says"), Degrees, static_cast<float>(S::PelletOffset(I).Size()), 0.2f);
	}
	TestTrue(TEXT("straight up still works"), S::PelletDir(FVector::UpVector, 3).IsNormalized());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSuperShotgunPaceTest, "Pressure.SuperShotgun.Pace", HookFlags)
bool FSuperShotgunPaceTest::RunTest(const FString&)
{
	using A = FPressureArsenalRules;
	const FPressureWeaponSpec& Spec = A::Spec(EPressureWeapon::SuperShotgun);
	TestTrue(TEXT("about a second a shot, reload included (Doom pace)"), Spec.Interval >= 0.9f && Spec.Interval <= 1.2f);
	TestTrue(TEXT("hold the trigger to keep firing"), !Spec.bPerPress);
	TestTrue(TEXT("the reload is over before the next shot"), A::FireSwingTime(EPressureWeapon::SuperShotgun) <= Spec.Interval);
	TestTrue(TEXT("and long enough to read as a break-open reload"), A::FireSwingTime(EPressureWeapon::SuperShotgun) >= 0.6f);
	TestTrue(TEXT("the barrels tip down mid-reload"), A::FireSwingPose(EPressureWeapon::SuperShotgun, 0.4f).Rotation.Pitch < -10.f);
	TestTrue(TEXT("and are back at rest at the end"), A::FireSwingPose(EPressureWeapon::SuperShotgun, 1.f).Offset.IsNearlyZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeatHookLatchTest, "Pressure.MeatHook.Latch", HookFlags)
bool FMeatHookLatchTest::RunTest(const FString&)
{
	using H = FPressureMeatHookRules;
	TestTrue(TEXT("an enemy on the crosshair in range"), H::CanLatch(1500.f, 2.f, 0.f, true));
	TestFalse(TEXT("not without the chain hook in hand"), H::CanLatch(1500.f, 2.f, 0.f, false));
	TestFalse(TEXT("not while recharging"), H::CanLatch(1500.f, 2.f, 0.5f, true));
	TestFalse(TEXT("not past its range"), H::CanLatch(H::Range + 1.f, 2.f, 0.f, true));
	TestFalse(TEXT("not far off the crosshair"), H::CanLatch(1500.f, H::LockDegrees + 1.f, 0.f, true));
	TestTrue(TEXT("outreaches the Q grapple's 15 m"), H::Range > 1500.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeatHookReleaseTest, "Pressure.MeatHook.Release", HookFlags)
bool FMeatHookReleaseTest::RunTest(const FString&)
{
	using H = FPressureMeatHookRules;
	using E = EMeatHookEnd;
	const float Far = 1000.f;
	TestTrue(TEXT("holds while nothing has changed"), H::Release(true, true, false, Far, true, 0.3f) == E::None);
	TestTrue(TEXT("shooting is not a reason to let go"), H::Release(true, true, false, Far, true, 0.3f) == E::None);
	TestTrue(TEXT("jump snaps the chain"), H::Release(true, true, true, Far, true, 0.3f) == E::Jumped);
	TestTrue(TEXT("you arrived"), H::Release(true, true, false, H::ArriveDistance - 1.f, true, 0.3f) == E::Arrived);
	TestTrue(TEXT("a wall between you"), H::Release(true, true, false, Far, false, 0.3f) == E::Blocked);
	TestTrue(TEXT("they died"), H::Release(false, true, true, Far, true, 0.3f) == E::TargetLost);
	TestTrue(TEXT("you put the chain hook away"), H::Release(true, false, false, Far, true, 0.3f) == E::Switched);
	TestTrue(TEXT("held too long"), H::Release(true, true, false, Far, true, H::MaxHeld) == E::TimedOut);
	TestTrue(TEXT("20 m is covered well inside the time limit"), H::Range / H::PullSpeed < H::MaxHeld * 0.7f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeatHookPullTest, "Pressure.MeatHook.Pull", HookFlags)
bool FMeatHookPullTest::RunTest(const FString&)
{
	using H = FPressureMeatHookRules;
	const FVector To(1000.f, 0.f, 0.f);
	FVector V = FVector::ZeroVector;
	float T = 0.f;
	while (V.X < H::PullSpeed - 1.f && T < 1.f)
	{
		V = H::PullVelocity(V, To, 1.f / 120.f);
		T += 1.f / 120.f;
	}
	TestTrue(TEXT("from a stand to full pull speed in under a quarter second"), T < 0.25f);
	TestEqual(TEXT("and no faster"), H::PullVelocity(V, To, 1.f / 120.f).X, static_cast<double>(H::PullSpeed), 1.0);
	TestEqual(TEXT("already faster: kept, not braked"), H::PullVelocity(FVector(3000.f, 0.f, 0.f), To, 1.f / 120.f).X, 3000.0, 1.0);
	const FVector Swing = H::PullVelocity(FVector(0.f, 800.f, 0.f), To, 1.f / 120.f);
	TestTrue(TEXT("a strafe swings you round: sideways speed is kept"), Swing.Y > 780.f && Swing.Y < 800.f);
	TestTrue(TEXT("moving away is turned round"), H::PullVelocity(FVector(-500.f, 0.f, 0.f), To, 0.1f).X > 0.f);
	TestEqual(TEXT("on top of them: no change"), H::PullVelocity(FVector(1.f, 2.f, 3.f), FVector::ZeroVector, 0.1f), FVector(1.f, 2.f, 3.f));
	return true;
}

#endif
