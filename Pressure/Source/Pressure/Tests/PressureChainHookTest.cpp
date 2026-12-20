// The chain hook (Weapons/PressureChainHook.h): phase machine, flight path, recharge and pacing.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureChainHook.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ChainHookFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainHookPhasesTest, "Pressure.ChainHook.Phases", ChainHookFlags)
bool FChainHookPhasesTest::RunTest(const FString&)
{
	using R = FPressureChainHookRules;

	// Every valid transition.
	{
		FChainHookEvent E;
		E.bFire = true;
		TestTrue(TEXT("Idle transitions to Flying on bFire"), R::Next(EChainHookPhase::Idle, E) == EChainHookPhase::Flying);
	}
	{
		FChainHookEvent E;
		E.bCaught = true;
		TestTrue(TEXT("Flying transitions to Pulling on bCaught"), R::Next(EChainHookPhase::Flying, E) == EChainHookPhase::Pulling);
	}
	{
		FChainHookEvent E;
		E.bMissed = true;
		TestTrue(TEXT("Flying transitions to Cooldown on bMissed"), R::Next(EChainHookPhase::Flying, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bArrived = true;
		TestTrue(TEXT("Pulling transitions to Cooldown on bArrived"), R::Next(EChainHookPhase::Pulling, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bTargetLost = true;
		TestTrue(TEXT("Pulling transitions to Cooldown on bTargetLost"), R::Next(EChainHookPhase::Pulling, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bBlocked = true;
		TestTrue(TEXT("Pulling transitions to Cooldown on bBlocked"), R::Next(EChainHookPhase::Pulling, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bTimedOut = true;
		TestTrue(TEXT("Pulling transitions to Cooldown on bTimedOut"), R::Next(EChainHookPhase::Pulling, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bCooldownDone = true;
		TestTrue(TEXT("Cooldown transitions to Idle on bCooldownDone"), R::Next(EChainHookPhase::Cooldown, E) == EChainHookPhase::Idle);
	}

	// Empty event leaves every phase unchanged.
	const FChainHookEvent Empty;
	TestTrue(TEXT("empty event leaves Idle unchanged"), R::Next(EChainHookPhase::Idle, Empty) == EChainHookPhase::Idle);
	TestTrue(TEXT("empty event leaves Flying unchanged"), R::Next(EChainHookPhase::Flying, Empty) == EChainHookPhase::Flying);
	TestTrue(TEXT("empty event leaves Pulling unchanged"), R::Next(EChainHookPhase::Pulling, Empty) == EChainHookPhase::Pulling);
	TestTrue(TEXT("empty event leaves Cooldown unchanged"), R::Next(EChainHookPhase::Cooldown, Empty) == EChainHookPhase::Cooldown);

	// Priority and ignored events.
	{
		FChainHookEvent E;
		E.bCaught = true;
		E.bMissed = true;
		TestTrue(TEXT("bCaught wins over bMissed while Flying"), R::Next(EChainHookPhase::Flying, E) == EChainHookPhase::Pulling);
	}
	{
		FChainHookEvent E;
		E.bFire = true;
		TestTrue(TEXT("bFire does nothing while Flying"), R::Next(EChainHookPhase::Flying, E) == EChainHookPhase::Flying);
		TestTrue(TEXT("bFire does nothing while Pulling"), R::Next(EChainHookPhase::Pulling, E) == EChainHookPhase::Pulling);
		TestTrue(TEXT("bFire does nothing while Cooldown"), R::Next(EChainHookPhase::Cooldown, E) == EChainHookPhase::Cooldown);
	}
	{
		FChainHookEvent E;
		E.bArrived = true;
		TestTrue(TEXT("bArrived does nothing while Flying"), R::Next(EChainHookPhase::Flying, E) == EChainHookPhase::Flying);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainHookFlightTest, "Pressure.ChainHook.Flight", ChainHookFlags)
bool FChainHookFlightTest::RunTest(const FString&)
{
	using R = FPressureChainHookRules;
	const FVector From(120.0, -340.0, 80.0);
	const FVector Dir = FVector(1.0, 2.0, 2.0).GetSafeNormal();

	TestTrue(TEXT("HeadAt at 0 s is From"), R::HeadAt(From, Dir, 0.f).Equals(From, 1e-3));
	TestTrue(TEXT("HeadAt at 0.25 s is FlightSpeed * 0.25 along Dir"), R::HeadAt(From, Dir, 0.25f).Equals(From + Dir * static_cast<double>(R::FlightSpeed * 0.25f), 1e-3));
	TestTrue(TEXT("HeadAt at 10 s stops at Range"), R::HeadAt(From, Dir, 10.f).Equals(From + Dir * static_cast<double>(R::Range), 1e-3));
	TestTrue(TEXT("HeadAt at negative time is From"), R::HeadAt(From, Dir, -1.f).Equals(From, 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainHookRechargeTest, "Pressure.ChainHook.Recharge", ChainHookFlags)
bool FChainHookRechargeTest::RunTest(const FString&)
{
	using R = FPressureChainHookRules;
	TestTrue(TEXT("CooldownFor(true) equals Cooldown"), FMath::IsNearlyEqual(R::CooldownFor(true), R::Cooldown, 1e-4f));
	TestTrue(TEXT("CooldownFor(false) equals MissCooldown"), FMath::IsNearlyEqual(R::CooldownFor(false), R::MissCooldown, 1e-4f));
	TestTrue(TEXT("a miss recharges faster than a catch"), R::CooldownFor(false) < R::CooldownFor(true));

	TestTrue(TEXT("ReadyAlpha is 1 when Idle"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Idle, 0.f, R::Cooldown), 1.f, 1e-4f));
	TestTrue(TEXT("ReadyAlpha is 0 when Flying"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Flying, 0.f, R::Cooldown), 0.f, 1e-4f));
	TestTrue(TEXT("ReadyAlpha is 0 when Pulling"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Pulling, 0.f, R::Cooldown), 0.f, 1e-4f));
	TestTrue(TEXT("ReadyAlpha is 0.5 halfway through Cooldown"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Cooldown, R::Cooldown * 0.5f, R::Cooldown), 0.5f, 1e-4f));
	TestTrue(TEXT("ReadyAlpha clamps to 1 past the end of Cooldown"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Cooldown, R::Cooldown + 2.f, R::Cooldown), 1.f, 1e-4f));
	TestTrue(TEXT("ReadyAlpha is 1 when CooldownLength is 0"), FMath::IsNearlyEqual(R::ReadyAlpha(EChainHookPhase::Cooldown, 0.f, 0.f), 1.f, 1e-4f));

	TestTrue(TEXT("HasArrived is true at ArriveDistance"), R::HasArrived(R::ArriveDistance));
	TestFalse(TEXT("HasArrived is false just over ArriveDistance"), R::HasArrived(R::ArriveDistance + 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainHookPaceTest, "Pressure.ChainHook.Pace", ChainHookFlags)
bool FChainHookPaceTest::RunTest(const FString&)
{
	using R = FPressureChainHookRules;
	TestTrue(TEXT("hook reaches full range in under 1 s"), (R::Range / R::FlightSpeed) < 1.f);
	TestTrue(TEXT("pull from full range finishes inside MaxPull"), ((R::Range - R::ArriveDistance) / R::PullSpeed) < R::MaxPull);
	return true;
}

#endif
