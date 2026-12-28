// The coin (Weapons/PressureCoin.h): what shoots it, its throw, the split, the damage it adds and its refill.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureCoin.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags CoinFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using C = FPressureCoinRules;
	using W = EPressureWeapon;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinGunsTest, "Pressure.Coin.WhichGunsShootIt", CoinFlags)
bool FCoinGunsTest::RunTest(const FString&)
{
	const TArray<W> Guns = { W::AssaultRifle, W::HandCannon, W::Railcannon, W::SniperRifle, W::MachineGun };
	for (int32 i = 0; i <= static_cast<int32>(W::Count); ++i)
	{
		const W Weapon = static_cast<W>(i);
		TestEqual(FString::Printf(TEXT("weapon %d"), i), C::ShootsCoins(Weapon), Guns.Contains(Weapon));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinThrowTest, "Pressure.Coin.Throw", CoinFlags)
bool FCoinThrowTest::RunTest(const FString&)
{
	const FVector Still = C::ThrowVelocity(FVector::ForwardVector, FVector::ZeroVector);
	TestTrue(TEXT("forward and up"), Still.X > 0.0 && Still.Z > 0.0 && FMath::IsNearlyZero(Still.Y));
	const FVector Own(300.0, -200.0, 500.0);
	TestTrue(TEXT("your own speed is added"), C::ThrowVelocity(FVector::ForwardVector, Own).Equals(Still + Own, 0.01));
	const float Top = Still.Z / C::Gravity;
	TestTrue(TEXT("time to change to a gun before the top of the arc"), Top > FPressureArsenalRules::FireAllowedAfter + 0.25f && Top < 0.7f);
	TestTrue(TEXT("and to shoot it before it is back at eye level"), 2.f * Top > 0.8f);
	// Rewinding a throw lands on where it really was.
	const float T = 0.6f, Back = 0.2f;
	auto At = [&](float S) { return Still * S - FVector(0.0, 0.0, 0.5 * C::Gravity * S * S); };
	const FVector VelocityNow = Still - FVector(0.0, 0.0, C::Gravity * T);
	TestTrue(TEXT("rewound along its arc"), C::Rewound(At(T), VelocityNow, Back).Equals(At(T - Back), 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinSplitTest, "Pressure.Coin.SplitAndPunchTiming", CoinFlags)
bool FCoinSplitTest::RunTest(const FString&)
{
	TestFalse(TEXT("not just after the throw"), C::Splits(C::UpSpeed, 0.f));
	TestTrue(TEXT("at the top"), C::Splits(0.f, 0.48f));
	TestFalse(TEXT("nor falling"), C::Splits(-400.f, 0.8f));
	TestTrue(TEXT("late: always"), C::Splits(-900.f, C::LateSplitAge));
	TestFalse(TEXT("no punch on the way up"), C::CanPunch(C::UpSpeed));
	TestTrue(TEXT("punched at the top"), C::CanPunch(0.f));
	TestTrue(TEXT("and falling"), C::CanPunch(-600.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinDamageTest, "Pressure.Coin.DamagePerCoin", CoinFlags)
bool FCoinDamageTest::RunTest(const FString&)
{
	TestEqual(TEXT("no coin: the gun's own"), C::DamageScale(1.f, 0), 1.f);
	TestEqual(TEXT("one coin doubles a full hit"), C::DamageScale(1.f, 1), 2.f);
	TestEqual(TEXT("four coins"), C::DamageScale(1.f, 4), 5.f);
	TestTrue(TEXT("a light bullet gains as much"), FMath::IsNearlyEqual(C::DamageScale(0.33f, 1), 1.33f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinHitTest, "Pressure.Coin.ShotPassesCloseEnough", CoinFlags)
bool FCoinHitTest::RunTest(const FString&)
{
	const FVector X = FVector::ForwardVector;
	TestEqual(TEXT("dead on"), C::HitDistance(FVector::ZeroVector, X, 1000.f, FVector(500, 0, 0)), 500.f);
	TestTrue(TEXT("just inside"), C::HitDistance(FVector::ZeroVector, X, 1000.f, FVector(500, C::HitReach - 1.f, 0)) > 0.f);
	TestTrue(TEXT("just outside"), C::HitDistance(FVector::ZeroVector, X, 1000.f, FVector(500, C::HitReach + 1.f, 0)) < 0.f);
	TestTrue(TEXT("behind you"), C::HitDistance(FVector::ZeroVector, X, 1000.f, FVector(-20, 0, 0)) < 0.f);
	TestTrue(TEXT("out of range"), C::HitDistance(FVector::ZeroVector, X, 1000.f, FVector(1100, 0, 0)) < 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoinRefillTest, "Pressure.Coin.FourAndRefill", CoinFlags)
bool FCoinRefillTest::RunTest(const FString&)
{
	const int32 Max = FPressureArsenalRules::Spec(W::Coin).MaxCharges;
	TestEqual(TEXT("four coins"), Max, 4);
	int32 Coins = 0;
	float Next = 0.f;
	for (int32 Tick = 0; Tick <= 170; ++Tick) // 17 s in tenths
	{
		if (C::Refill(Coins, Max, 100.f + Tick * 0.1f, Next)) { ++Coins; }
		if (Tick == 39) { TestEqual(TEXT("none before 4 s"), Coins, 0); }
		if (Tick == 41) { TestEqual(TEXT("one after 4 s"), Coins, 1); }
		if (Tick == 81) { TestEqual(TEXT("the next 4 s later"), Coins, 2); }
	}
	TestEqual(TEXT("full, and no more"), Coins, Max);
	TestEqual(TEXT("the clock stops when full"), Next, 0.f);
	// Damage and stylish kills refill the power weapons, not the coins: those only come back with time.
	FPressureCharges Held;
	while (Held.TrySpend(W::Coin)) {}
	Held.AddDamage(1000.f);
	TestEqual(TEXT("damage gives no coins"), Held.Get(W::Coin), 0);
	Held.AddOne(W::Coin);
	TestEqual(TEXT("the refill gives one"), Held.Get(W::Coin), 1);
	for (int32 i = 0; i < 9; ++i) { Held.AddOne(W::Coin); }
	TestEqual(TEXT("never above four"), Held.Get(W::Coin), Max);
	return true;
}

#endif
