// The greatsword (Weapons/PressureGreatsword.h): Vendetta's string, Onslaught and whirlwind.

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordOnslaughtTest, "Pressure.Greatsword.Onslaught", GreatswordFlags)
bool FGreatswordOnslaughtTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestTrue(TEXT("no stacks, no bonus"), G::AttackSpeed(0) == 1.f && G::MoveSpeed(0) == 1.f);
	TestTrue(TEXT("five stacks: 25% faster attacks"), FMath::IsNearlyEqual(G::AttackSpeed(5), 1.25f, 1e-4f));
	TestTrue(TEXT("five stacks: 15% faster walking"), FMath::IsNearlyEqual(G::MoveSpeed(5), 1.15f, 1e-4f));
	TestTrue(TEXT("never more than five"), G::AttackSpeed(9) == G::AttackSpeed(5) && G::MoveSpeed(9) == G::MoveSpeed(5));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindDamageTest, "Pressure.Greatsword.WhirlwindDamage", GreatswordFlags)
bool FGreatswordWhirlwindDamageTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	auto At = [](float X, float Z = 0.f) { return G::WhirlwindFalloff(FVector(X, 0.f, Z)); };
	TestEqual(TEXT("full damage in the middle"), At(0.f), 1.f);
	TestEqual(TEXT("full damage at the inner edge"), At(G::WhirlwindFullDamageTo), 1.f);
	const float Mid = (G::WhirlwindFullDamageTo + G::WhirlwindRadius) * 0.5f;
	TestTrue(TEXT("halfway out is halfway to Min"), FMath::IsNearlyEqual(At(Mid), FMath::Lerp(1.f, G::WhirlwindMinDamage, 0.5f), 1e-3f));
	TestTrue(TEXT("Min at the radius"), FMath::IsNearlyEqual(At(G::WhirlwindRadius), G::WhirlwindMinDamage, 1e-3f));
	TestEqual(TEXT("nothing past it"), At(G::WhirlwindRadius + 1.f), 0.f);
	TestTrue(TEXT("the slash is a flat cylinder"), At(100.f, G::WhirlwindHalfHeight) == 1.f && At(100.f, G::WhirlwindHalfHeight + 1.f) == 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindKnockTest, "Pressure.Greatsword.WhirlwindKnock", GreatswordFlags)
bool FGreatswordWhirlwindKnockTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	const FVector Rush = FVector::ForwardVector, Up = FVector::UpVector * G::WhirlwindKnockUp;
	TestTrue(TEXT("others are pushed straight out, whatever their height"),
		G::WhirlwindKnockVelocity(FVector(0.f, -200.f, 120.f), Rush, false).Equals(FVector(0.f, -G::WhirlwindKnock, 0.f) + Up, 1e-2));
	TestTrue(TEXT("the one you ran into flies the way you rushed, harder"),
		G::WhirlwindKnockVelocity(FVector(100.f, 40.f, 0.f), Rush, true).Equals(Rush * G::WhirlwindImpactKnock + Up, 1e-2));
	TestTrue(TEXT("one right on top of you goes forward"), G::WhirlwindKnockVelocity(FVector::ZeroVector, Rush, false).Equals(Rush * G::WhirlwindKnock + Up, 1e-2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGreatswordWhirlwindSpinTest, "Pressure.Greatsword.WhirlwindSpin", GreatswordFlags)
bool FGreatswordWhirlwindSpinTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestEqual(TEXT("starts facing forward"), G::WhirlwindSpin(0.f, 10.f), 0.f);
	TestTrue(TEXT("winds back first"), FMath::IsNearlyEqual(G::WhirlwindSpin(G::WhirlwindStartup, 10.f), -G::SpinWindBack, 0.01f));
	// Whenever you let go, it goes on from there without a jump, the same way round, and ends facing forward.
	for (float Stop = 0.f; Stop <= G::WhirlwindStartup + G::WhirlwindTime; Stop += 0.03f)
	{
		const float Before = G::WhirlwindSpin(Stop, Stop), End = G::WhirlwindSpin(Stop + G::SpinFinishTime, Stop);
		TestTrue(TEXT("no jump"), FMath::IsNearlyEqual(G::WhirlwindSpin(Stop + 1e-4f, Stop), Before, 1.f));
		TestTrue(TEXT("at least half a turn more"), End - Before >= 179.9f);
		TestTrue(TEXT("ends facing forward"), FMath::IsNearlyZero(FRotator::NormalizeAxis(End), 0.1f));
	}
	return true;
}

#endif
