// The greatsword (Weapons/PressureGreatsword.h): the string (swing, swing, stab) and the whirlwind.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureGreatsword.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags GreatswordFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordStringTest, "Pressure.Greatsword.String", GreatswordFlags)
bool FGreatswordStringTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	// Swing, swing, stab, then round again, as long as each attack starts inside the window.
	int32 Step = G::NextStep(0, 100.f);
	TestEqual(TEXT("a fresh string opens with a swing"), Step, 0);
	Step = G::NextStep(Step, 0.f);
	TestEqual(TEXT("then the swing back"), Step, 1);
	TestFalse(TEXT("the first two are not stabs"), G::IsStab(0) || G::IsStab(1));
	Step = G::NextStep(Step, G::StringWindow - 0.01f);
	TestTrue(TEXT("the third is the stab"), G::IsStab(Step));
	TestEqual(TEXT("after it the string starts over"), G::NextStep(Step, 0.f), 0);
	TestEqual(TEXT("waiting too long starts over"), G::NextStep(1, G::StringWindow + 0.01f), 0);
	// Her numbers.
	TestTrue(TEXT("first swing: 0.5 s"), FMath::IsNearlyEqual(G::Attack(0).Cycle(), 0.5f, 1e-4f));
	TestTrue(TEXT("second swing: 0.4 s"), FMath::IsNearlyEqual(G::Attack(1).Cycle(), 0.4f, 1e-4f));
	TestTrue(TEXT("the stab hits 120 / 45 as hard"), FMath::IsNearlyEqual(G::Attack(2).DamageScale, 120.f / 45.f, 1e-4f));
	TestTrue(TEXT("and carries you further than a swing reaches"), G::StabRange > G::Attack(0).Reach);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordSwingPoseTest, "Pressure.Greatsword.SwingPose", GreatswordFlags)
bool FGreatswordSwingPoseTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	// Where the blade points in your view (X ahead, Y right, Z up). The blade runs along the model's X axis.
	auto Blade = [](int32 Move, float Alpha)
	{
		constexpr float Big = 1.3f; // the greatsword's swing scale in PressureArsenalTick.cpp
		return (R::HeldPose(EPressureWeapon::Greatsword).Rotation + R::FireSwingPose(EPressureWeapon::Greatsword, Alpha, Move).Rotation * Big).Vector();
	};
	TestTrue(TEXT("held upright"), Blade(0, 0.f).Z > 0.9f);
	const FVector SlashFrom = Blade(0, 0.2f), SlashTo = Blade(0, 0.6f);
	TestTrue(TEXT("the slash cuts right to left"), SlashFrom.Y > 0.4f && SlashTo.Y < -0.4f);
	TestTrue(TEXT("and ends laid over, not upright"), SlashTo.Z < 0.5f && SlashTo.Z < SlashFrom.Z);
	const FVector BackFrom = Blade(FPressureGreatswordRules::BackslashMove, 0.1f), BackTo = Blade(FPressureGreatswordRules::BackslashMove, 0.42f);
	TestTrue(TEXT("the backslash cuts left to right"), BackFrom.Y < -0.4f && BackTo.Y > 0.4f);
	TestTrue(TEXT("and ends laid over, not upright"), BackTo.Z < 0.5f && BackTo.Z < BackFrom.Z);
	// At both ends of a swing the hands and the blade are off the side of the screen (Quinn, 2026-12-27), at the default 120 degree view.
	auto OffScreen = [&Blade](int32 Move, float Alpha)
	{
		constexpr float Big = 1.3f;
		const FVector Fist = FVector(55.f, 12.f, -21.f) + R::HeldPose(EPressureWeapon::Greatsword).Offset // the two-handed rest in PressureArsenalTick.cpp
			+ R::FireSwingPose(EPressureWeapon::Greatsword, Alpha, Move).Offset * Big;
		const FVector Tip = Fist + Blade(Move, Alpha) * 100.f;
		const float Edge = FMath::Tan(FMath::DegreesToRadians(60.f));
		return FMath::Abs(Fist.Y) > Fist.X * Edge && FMath::Abs(Tip.Y) > Tip.X * Edge && Fist.Y * Tip.Y > 0.f;
	};
	TestTrue(TEXT("the slash starts and ends off screen"), OffScreen(0, 0.2f) && OffScreen(0, 0.6f));
	TestTrue(TEXT("so does the backslash"), OffScreen(FPressureGreatswordRules::BackslashMove, 0.1f) && OffScreen(FPressureGreatswordRules::BackslashMove, 0.42f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordArcTest, "Pressure.Greatsword.Arc", GreatswordFlags)
bool FGreatswordArcTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestTrue(TEXT("straight ahead is cut"), G::InArc(FVector(300.f, 0.f, -30.f)));
	TestFalse(TEXT("behind is not"), G::InArc(FVector(-200.f, 0.f, 0.f)));
	TestTrue(TEXT("it is wide, both ways"), G::InArc(FVector(250.f, 250.f, 0.f)) && G::InArc(FVector(250.f, -250.f, 0.f)));
	TestFalse(TEXT("and flat"), G::InArc(FVector(250.f, 0.f, -350.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindHoldTest, "Pressure.Greatsword.WhirlwindHold", GreatswordFlags)
bool FGreatswordWhirlwindHoldTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestFalse(TEXT("held: still spinning"), G::IsWhirlwindOver(1.f, true));
	TestTrue(TEXT("letting go ends it at once"), G::IsWhirlwindOver(0.1f, false));
	TestTrue(TEXT("it ends by itself at 3 s"), G::IsWhirlwindOver(3.f, true));
	TestEqual(TEXT("the longest spin"), G::WhirlwindMaxTime, 3.f);
	TestEqual(TEXT("the wind-up plays once"), G::WhirlwindPoseAlpha(0.05f), 0.05f);
	TestEqual(TEXT("then the pose goes round"), G::WhirlwindPoseAlpha(0.8f), 0.3f, 1e-4f);
	for (float A = 0.1f; A < 5.f; A += 0.13f)
	{
		const float P = G::WhirlwindPoseAlpha(A);
		TestTrue(TEXT("stays inside the full turn"), P >= 0.1f - 1e-4f && P <= 0.6f + 1e-4f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordStabReachTest, "Pressure.Greatsword.StabReach", GreatswordFlags)
bool FGreatswordStabReachTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestEqual(TEXT("stab dash (1100 -> 550, 2026-12-21)"), G::StabRange, 550.f);
	TestEqual(TEXT("as fast as before"), G::StabRange / G::StabTime, 1100.f / 0.35f, 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindDirTest, "Pressure.Greatsword.WhirlwindDir", GreatswordFlags)
bool FGreatswordWhirlwindDirTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	const FVector Forward(0.f, 1.f, 0.f);
	const FVector Flat = G::WhirlwindDir(FVector(1.f, 0.f, 2.f).GetSafeNormal(), Forward);
	TestTrue(TEXT("pitch is removed"), Flat.Equals(FVector::ForwardVector, 1e-3));
	TestEqual(TEXT("always flat"), Flat.Z, 0.0);

	const FVector FromUp = G::WhirlwindDir(FVector::UpVector, Forward);
	TestTrue(TEXT("looking straight up falls back to Forward"), FromUp.Equals(Forward, 1e-3));

	const FVector FromDown = G::WhirlwindDir(-FVector::UpVector, FVector(0.f, 1.f, 0.5f));
	TestTrue(TEXT("looking straight down falls back to flat Forward"), FromDown.Equals(Forward, 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindDamageTest, "Pressure.Greatsword.WhirlwindDamageScale", GreatswordFlags)
bool FGreatswordWhirlwindDamageTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestEqual(TEXT("full damage on the path"), G::WhirlwindDamageScale(0.f), 1.f);
	TestEqual(TEXT("full damage inside the inner band"), G::WhirlwindDamageScale(G::WhirlwindFullDamageTo * 0.5f), 1.f);
	TestEqual(TEXT("full damage at the inner edge"), G::WhirlwindDamageScale(G::WhirlwindFullDamageTo), 1.f);
	const float Mid = (G::WhirlwindFullDamageTo + G::WhirlwindRadius) * 0.5f;
	TestTrue(TEXT("halfway to the edge is halfway to Min"), FMath::IsNearlyEqual(G::WhirlwindDamageScale(Mid), FMath::Lerp(1.f, G::WhirlwindMinDamage, 0.5f), 1e-3f));
	TestTrue(TEXT("Min damage at the radius"), FMath::IsNearlyEqual(G::WhirlwindDamageScale(G::WhirlwindRadius), G::WhirlwindMinDamage, 1e-3f));
	TestEqual(TEXT("zero beyond the radius"), G::WhirlwindDamageScale(G::WhirlwindRadius + 1.f), 0.f);
	TestEqual(TEXT("zero far beyond"), G::WhirlwindDamageScale(5000.f), 0.f);

	float Prev = G::WhirlwindDamageScale(0.f);
	for (float D = 25.f; D <= G::WhirlwindRadius + 100.f; D += 25.f)
	{
		const float Now = G::WhirlwindDamageScale(D);
		TestTrue(TEXT("never rises as distance grows"), Now <= Prev);
		Prev = Now;
	}
	TestTrue(TEXT("falls across the outer band"), G::WhirlwindDamageScale(G::WhirlwindFullDamageTo) > G::WhirlwindDamageScale(Mid)
		&& G::WhirlwindDamageScale(Mid) > G::WhirlwindDamageScale(G::WhirlwindRadius));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindKnockTest, "Pressure.Greatsword.WhirlwindKnockVelocity", GreatswordFlags)
bool FGreatswordWhirlwindKnockTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	const FVector Start = FVector::ZeroVector;
	const FVector End(G::WhirlwindDistance, 0.f, 0.f);

	const FVector Right = G::WhirlwindKnockVelocity(FVector(450.f, 200.f, 0.f), Start, End);
	TestTrue(TEXT("victim to the right is thrown right and up"), Right.Equals(FVector(0.f, G::WhirlwindKnock, G::WhirlwindKnockUp), 1e-3));

	const FVector LeftHigh = G::WhirlwindKnockVelocity(FVector(450.f, -200.f, 120.f), Start, End);
	TestTrue(TEXT("victim to the left is thrown left and up regardless of height"), LeftHigh.Equals(FVector(0.f, -G::WhirlwindKnock, G::WhirlwindKnockUp), 1e-3));

	const FVector PastEnd = G::WhirlwindKnockVelocity(FVector(G::WhirlwindDistance + 100.f, 100.f, 0.f), Start, End);
	const FVector ExpectedPast = FVector(1.f, 1.f, 0.f).GetSafeNormal() * G::WhirlwindKnock + FVector::UpVector * G::WhirlwindKnockUp;
	TestTrue(TEXT("victim past the end is thrown outward from PathEnd"), PastEnd.Equals(ExpectedPast, 1e-3));

	const FVector OnPath = G::WhirlwindKnockVelocity(FVector(450.f, 0.f, 0.f), Start, End);
	TestTrue(TEXT("victim on the path is thrown straight ahead and up"), OnPath.Equals(FVector(G::WhirlwindKnock, 0.f, G::WhirlwindKnockUp), 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindSpinTest, "Pressure.Greatsword.WhirlwindSpin", GreatswordFlags)
bool FGreatswordWhirlwindSpinTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestEqual(TEXT("starts facing forward"), G::WhirlwindSpin(0.f, 10.f), 0.f);
	TestTrue(TEXT("winds back first"), FMath::IsNearlyEqual(G::WhirlwindSpin(G::SpinWindUp, 10.f), -G::SpinWindBack, 0.01f));
	// Whenever you let go, it goes on from there without a jump, the same way round, and ends facing forward.
	for (float Stop = 0.f; Stop <= G::SpinWindUp + G::WhirlwindMaxTime; Stop += 0.03f)
	{
		const float Before = G::WhirlwindSpin(Stop, Stop), End = G::WhirlwindSpin(Stop + G::SpinFinishTime, Stop);
		TestTrue(TEXT("no jump"), FMath::IsNearlyEqual(G::WhirlwindSpin(Stop + 1e-4f, Stop), Before, 1.f));
		TestTrue(TEXT("at least half a turn more"), End - Before >= 179.9f);
		TestTrue(TEXT("ends facing forward"), FMath::IsNearlyZero(FRotator::NormalizeAxis(End), 0.1f));
	}
	return true;
}

#endif
