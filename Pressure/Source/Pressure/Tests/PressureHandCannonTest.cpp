// The hand cannon (Weapons/PressureHandCannon.h): its pace, its accuracy and its kick.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureHandCannon.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandCannonDeagleTest, "Pressure.HandCannon.LikeTheDeagle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHandCannonDeagleTest::RunTest(const FString&)
{
	using H = FPressureHandCannonRules;
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(EPressureWeapon::HandCannon);
	TestEqual(TEXT("0.8 s between shots"), Spec.Interval, 0.8f);
	TestTrue(TEXT("one shot a click"), Spec.bPerPress);
	TestEqual(TEXT("straight when still"), H::SpreadDeg(0.f, false), H::StillSpreadDeg);
	TestEqual(TEXT("still straight at a slow walk"), H::SpreadDeg(H::RunSpeed * 0.3f, false), H::StillSpreadDeg);
	TestEqual(TEXT("wild at a run"), H::SpreadDeg(H::RunSpeed, false), H::RunSpreadDeg);
	TestEqual(TEXT("no worse above a run"), H::SpreadDeg(H::RunSpeed * 3.f, false), H::RunSpreadDeg);
	TestEqual(TEXT("worst in the air"), H::SpreadDeg(0.f, true), H::AirSpreadDeg);
	TestEqual(TEXT("no kick at the shot"), H::Kick(0.f), 0.f);
	TestEqual(TEXT("full kick at the top"), H::Kick(H::KickRise), 1.f, 1e-3f);
	TestEqual(TEXT("settled before the next shot"), H::Kick(H::Interval), 0.f);
	return true;
}

#endif
