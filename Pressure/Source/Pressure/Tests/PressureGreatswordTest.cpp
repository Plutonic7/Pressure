// The greatsword (Weapons/PressureGreatsword.h): the string (slash, slash, stab) and the whirlwind's pure rules.

#include "Misc/AutomationTest.h"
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
	// Slash, slash, stab, then round again, as long as each attack comes inside the window.
	int32 Step = G::NextStep(0, 100.f);
	TestEqual(TEXT("a fresh string opens with a slash"), Step, 0);
	TestFalse(TEXT("the first attack is not the stab"), G::IsStab(Step));
	Step = G::NextStep(Step, G::SlashInterval);
	TestEqual(TEXT("second attack: the backslash"), Step, 1);
	TestFalse(TEXT("the second attack is not the stab"), G::IsStab(Step));
	Step = G::NextStep(Step, G::SlashInterval);
	TestEqual(TEXT("third attack: the stab"), Step, 2);
	TestTrue(TEXT("the third attack stabs"), G::IsStab(Step));
	TestEqual(TEXT("after the stab the string starts over"), G::NextStep(Step, G::StabCooldown), 0);
	TestEqual(TEXT("waiting too long starts over"), G::NextStep(1, G::StringWindow + 0.01f), 0);
	TestTrue(TEXT("the slashes come faster than the window closes"), G::SlashInterval < G::StringWindow);
	TestEqual(TEXT("the moves match the steps"), static_cast<int32>(G::StabMove), G::StringLength - 1);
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
	// A miss: the dash, then the drain, which travels Speed * Drain / 3.
	const float Speed = G::StabRange / G::StabTime;
	const float Drain = FMath::Min(G::DrainTime, 3.f * G::DrainMaxDistance / Speed);
	TestEqual(TEXT("a miss carries half as far as it did (about 17.3 m)"), G::StabRange + Speed * Drain / 3.f, 864.3f, 1.f);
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

#endif
