// The sniper rifle (Weapons/PressureSniper.h): the scope's zoom, look speed, spread and damage.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"
#include "Weapons/PressureSniper.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags SniperFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSniperScopeTest, "Pressure.Sniper.Scope", SniperFlags)
bool FSniperScopeTest::RunTest(const FString&)
{
	using R = FPressureSniperRules;
	TestEqual(TEXT("at the hip"), R::ScopeAlpha(0.f), 0.f);
	TestTrue(TEXT("half way up after half the raise"), FMath::IsNearlyEqual(R::ScopeAlpha(R::ScopeInTime * 0.5f), 0.5f));
	TestEqual(TEXT("fully raised"), R::ScopeAlpha(R::ScopeInTime), 1.f);
	TestEqual(TEXT("and no further"), R::ScopeAlpha(5.f), 1.f);
	TestEqual(TEXT("your own FOV at the hip"), R::FOV(100.f, 0.f), 100.f);
	TestEqual(TEXT("the scope's FOV raised"), R::FOV(100.f, 1.f), R::ScopedFOV);
	TestTrue(TEXT("zooms in, whatever your FOV setting"), R::ScopedFOV < 60.f);
	TestEqual(TEXT("look speed unchanged at your own FOV"), R::LookScale(90.f, 90.f), 1.f);
	TestTrue(TEXT("slower through the scope"), R::LookScale(90.f, R::ScopedFOV) < 0.3f);
	TestTrue(TEXT("never faster than at the hip"), R::LookScale(60.f, 90.f) <= 1.f);
	TestTrue(TEXT("quick enough to quickscope"), R::ScopeInTime <= 0.1f);
	TestTrue(TEXT("the server's slack never makes an instant shot a scoped one"), !R::IsFullyScoped(true, 0.f));
	TestEqual(TEXT("scoped sensitivity does nothing at the hip"), R::ScopedSensitivity(0.5f, 0.f), 1.f);
	TestEqual(TEXT("and applies in full through the scope"), R::ScopedSensitivity(0.5f, 1.f), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSniperShotTest, "Pressure.Sniper.Shot", SniperFlags)
bool FSniperShotTest::RunTest(const FString&)
{
	using R = FPressureSniperRules;
	TestEqual(TEXT("a raised scope shoots dead straight"), R::SpreadDeg(1.f), 0.f);
	TestEqual(TEXT("the hip wanders"), R::SpreadDeg(0.f), R::HipSpreadDeg);
	TestTrue(TEXT("a scoped hit is the big one"), R::DamageScale(true, R::ScopeInTime) >= 2.f);
	TestEqual(TEXT("a hip shot is an ordinary hit"), R::DamageScale(false, 10.f), R::HipDamage);
	TestEqual(TEXT("a quick-scope too soon counts as the hip"), R::DamageScale(true, 0.f), R::HipDamage);
	TestTrue(TEXT("the server forgives one trip of lag"), R::IsFullyScoped(true, R::ScopeInTime - R::ServerSlack * 0.5f));
	TestEqual(TEXT("and shoots straight then"), R::ServerSpreadDeg(true, R::ScopeInTime), 0.f);
	TestEqual(TEXT("not from the hip"), R::ServerSpreadDeg(false, 0.f), R::HipSpreadDeg);
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(EPressureWeapon::SniperRifle);
	TestTrue(TEXT("one bullet per click"), Spec.Pellets == 1 && Spec.bPerPress);
	TestTrue(TEXT("a long reach"), Spec.Range >= 15000.f);
	TestTrue(TEXT("a slow bolt"), Spec.Interval >= 1.f);
	TestTrue(TEXT("pickable in the loadout"), FPressureLoadoutRules::IsLight(EPressureWeapon::SniperRifle));
	return true;
}

#endif
