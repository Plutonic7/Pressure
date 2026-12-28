// The sawed-off shotgun (Weapons/PressureSawedOff.h): point-blank damage that falls away, and the shove back along your aim.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"
#include "Weapons/PressureSawedOff.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags SawedOffFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSawedOffDamageFalloffTest, "Pressure.SawedOff.DamageFalloff", SawedOffFlags)
bool FSawedOffDamageFalloffTest::RunTest(const FString&)
{
	using R = FPressureSawedOffRules;
	TestEqual(TEXT("point blank: full damage"), R::DamageScale(0.f), R::CloseScale);
	TestEqual(TEXT("still full at the edge of point blank"), R::DamageScale(R::PointBlank), R::CloseScale);
	TestTrue(TEXT("over twice a normal hit up close"), R::DamageScale(100.f) >= 2.f);
	TestTrue(TEXT("less every step further out"), R::DamageScale(400.f) > R::DamageScale(600.f) && R::DamageScale(600.f) > R::DamageScale(800.f));
	TestEqual(TEXT("a tickle past the fall-off"), R::DamageScale(R::FallOffEnd), R::FarScale);
	TestEqual(TEXT("and no less beyond it"), R::DamageScale(5000.f), R::FarScale);
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(EPressureWeapon::SawedOff);
	TestTrue(TEXT("a short reach: the table's range ends soon after the fall-off"), Spec.Range > R::FallOffEnd && Spec.Range <= 1500.f);
	TestTrue(TEXT("a spread weapon"), Spec.Pellets > 1 && Spec.SpreadDeg > 0.f);
	TestTrue(TEXT("one blast per click"), Spec.bPerPress);
	TestTrue(TEXT("pickable in the loadout"), FPressureLoadoutRules::CanPick(EPressureWeapon::SawedOff));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSawedOffRecoilTest, "Pressure.SawedOff.Recoil", SawedOffFlags)
bool FSawedOffRecoilTest::RunTest(const FString&)
{
	using R = FPressureSawedOffRules;
	const FVector Forward(1.f, 0.f, 0.f);
	const FVector Back = R::Recoil(FVector::ZeroVector, Forward);
	TestEqual(TEXT("shooting forward shoves you straight back"), Back, FVector(-R::RecoilSpeed, 0.f, 0.f));
	TestEqual(TEXT("added to your speed, not instead of it"), R::Recoil(FVector(0.f, 300.f, 0.f), Forward).Y, 300.0);
	const FVector Down(0.f, 0.f, -1.f);
	TestEqual(TEXT("shooting the floor lifts you"), R::Recoil(FVector::ZeroVector, Down).Z, static_cast<double>(R::RecoilSpeed));
	TestEqual(TEXT("even mid-fall: the fall is cancelled first"), R::Recoil(FVector(0.f, 0.f, -1200.f), Down).Z, static_cast<double>(R::RecoilSpeed));
	TestEqual(TEXT("rising already: the lift adds"), R::Recoil(FVector(0.f, 0.f, 200.f), Down).Z, static_cast<double>(R::RecoilSpeed + 200.f));
	TestTrue(TEXT("a rocket at your feet throws you far harder"), FPressureArsenalRules::SelfBlastPush(EPressureWeapon::RocketArm) * 0.7f > 2.f * R::RecoilSpeed);
	TestTrue(TEXT("and harder than your other blasts"), FPressureArsenalRules::SelfBlastPush(EPressureWeapon::RocketArm) > FPressureArsenalRules::SelfBlastPush(EPressureWeapon::GrenadeLauncher));
	TestTrue(TEXT("shooting up pushes you down"), R::Recoil(FVector::ZeroVector, FVector::UpVector).Z < 0.f);
	TestEqual(TEXT("a long aim vector is the same as a unit one"), R::Recoil(FVector::ZeroVector, Forward * 5.f), Back);
	return true;
}

#endif
