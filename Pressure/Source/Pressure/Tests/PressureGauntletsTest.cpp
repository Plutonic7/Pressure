// The Gauntlets (2026-12-23, docs/plans/2026-12-23-gauntlets-design.md): which attack a click is, and how strong.

#include "Misc/AutomationTest.h"
#include "Combat/PressureRules.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureGauntlets.h"
#include "Weapons/PressureLoadout.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags GauntletFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	FVector Looking(float Pitch, float Yaw = 30.f) { return FRotator(Pitch, Yaw, 0.f).Vector(); }
}

using GR = FPressureGauntletRules;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGauntletsLook, "Pressure.Gauntlets.Look", GauntletFlags)
bool FGauntletsLook::RunTest(const FString&)
{
	for (const float Pitch : { 89.f, 60.f, 0.f, -19.f })
	{
		TestTrue(FString::Printf(TEXT("looking %.0f is the uppercut"), Pitch), GR::AltMove(Looking(Pitch)) == GR::EMove::Uppercut);
	}
	for (const float Pitch : { -21.f, -45.f, -90.f })
	{
		TestTrue(FString::Printf(TEXT("looking %.0f is the ground pound"), Pitch), GR::AltMove(Looking(Pitch)) == GR::EMove::Slam);
	}
	TestTrue(TEXT("straight down dives straight down"), GR::SlamDir(FVector::DownVector).Equals(FVector::DownVector, 0.001f));
	const FVector Shallow = GR::SlamDir(Looking(-21.f));
	TestEqual(TEXT("a shallow look is steepened to 45 degrees"), static_cast<float>(Shallow.Rotation().Pitch), -45.f, 0.1f);
	TestEqual(TEXT("and keeps its heading"), static_cast<float>(Shallow.Rotation().Yaw), 30.f, 0.1f);
	TestEqual(TEXT("a steep look is left alone"), static_cast<float>(GR::SlamDir(Looking(-70.f)).Rotation().Pitch), -70.f, 0.1f);
	TestTrue(TEXT("always a unit direction"), Shallow.IsNormalized());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGauntletsCharge, "Pressure.Gauntlets.Charge", GauntletFlags)
bool FGauntletsCharge::RunTest(const FString&)
{
	TestEqual(TEXT("a tap is no charge"), GR::Charge(0.1f), 0.f);
	TestEqual(TEXT("halfway"), GR::Charge(0.6f), 0.5f, 0.001f);
	TestEqual(TEXT("full at 1 s"), GR::Charge(1.f), 1.f, 0.001f);
	TestEqual(TEXT("never past full"), GR::Charge(3.f), 1.f);
	TestTrue(TEXT("a tap shoves"), GR::PushMove(0.1f, true) == GR::EMove::Shove);
	TestTrue(TEXT("a hold rams"), GR::PushMove(0.5f, true) == GR::EMove::Ram);
	TestTrue(TEXT("a hold shoves while the ram recovers"), GR::PushMove(0.5f, false) == GR::EMove::Shove);
	TestEqual(TEXT("the server believes an honest claim"), GR::ServerCharge(0.5f, 0.6f), 0.5f);
	TestTrue(TEXT("and cuts one it did not see held"), GR::ServerCharge(1.f, 0.3f) < 0.5f);
	TestEqual(TEXT("late packets do not cost a full charge"), GR::ServerCharge(1.f, 0.9f), 1.f, 0.001f);
	TestEqual(TEXT("never negative"), GR::ServerCharge(-5.f, 1.f), 0.f);
	TestEqual(TEXT("a broken number is no charge"), GR::ServerCharge(NAN, 1.f), 0.f);
	TestEqual(TEXT("ram 4 m"), GR::RamDistance(0.f), 400.f);
	TestEqual(TEXT("to 10 m"), GR::RamDistance(1.f), 1000.f);
	TestEqual(TEXT("ram damage 1.5"), GR::RamDamage(0.f), 1.5f);
	TestEqual(TEXT("to 2.5"), GR::RamDamage(1.f), 2.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGauntletsRamJump, "Pressure.Gauntlets.RamJump", GauntletFlags)
bool FGauntletsRamJump::RunTest(const FString&)
{
	TestEqual(TEXT("a level ram keeps the jump"), GR::RamJumpRise(0.0, 690.0, 690.0), 690.0);
	TestEqual(TEXT("and lets it slow down as it rises"), GR::RamJumpRise(0.0, 300.0, 690.0), 300.0);
	TestEqual(TEXT("a jump lifts you out of a dive"), GR::RamJumpRise(-1000.0, 690.0, 690.0), 690.0);
	TestEqual(TEXT("a steep ram climbs faster than a jump"), GR::RamJumpRise(2000.0, 690.0, 690.0), 2000.0);
	TestEqual(TEXT("but ends with no more than a jump"), GR::RamJumpRise(1.0, 2000.0, 690.0), 690.0);
	TestEqual(TEXT("falling is never kept"), GR::RamJumpRise(1.0, -400.0, 690.0), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGauntletsFall, "Pressure.Gauntlets.Fall", GauntletFlags)
bool FGauntletsFall::RunTest(const FString&)
{
	TestEqual(TEXT("4.5 m up at the game's gravity"), GR::UppercutLift(1225.f), 1050.f, 1.f);
	TestEqual(TEXT("no fall: 3 m"), GR::SlamRadius(0.f), 300.f);
	TestEqual(TEXT("8 m: 6 m"), GR::SlamRadius(800.f), 600.f);
	TestEqual(TEXT("further is no wider"), GR::SlamRadius(2000.f), 600.f);
	TestEqual(TEXT("landing above where you started counts as no fall"), GR::SlamRadius(-300.f), 300.f);
	TestEqual(TEXT("damage 1"), GR::SlamDamage(0.f), 1.f);
	TestEqual(TEXT("to 2.5"), GR::SlamDamage(800.f), 2.5f);
	TestEqual(TEXT("and no more"), GR::SlamDamage(2000.f), 2.5f);
	TestEqual(TEXT("full in the middle"), GR::SlamFalloff(0.f, 600.f), 1.f);
	TestEqual(TEXT("half at the edge"), GR::SlamFalloff(600.f, 600.f), 0.5f);
	TestEqual(TEXT("nothing past it"), GR::SlamFalloff(601.f, 600.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGauntletsWeapon, "Pressure.Gauntlets.Weapon", GauntletFlags)
bool FGauntletsWeapon::RunTest(const FString&)
{
	using W = EPressureWeapon;
	TestTrue(TEXT("at rest the fists point ahead"), FPressureArsenalRules::GauntletTurn(FVector::ZeroVector).IsNearlyZero());
	TestTrue(TEXT("a raised fist tilts up, so the forearm stays in the cuff"), FPressureArsenalRules::GauntletTurn(FVector(0.f, 0.f, 30.f)).Pitch > 30.0);
	const FPressureWeaponSpec& S = FPressureArsenalRules::Spec(W::Gauntlets);
	TestEqual(TEXT("named GAUNTLETS"), FString(S.Name), FString(TEXT("GAUNTLETS")));
	TestTrue(TEXT("melee, no charges"), S.Mode == EPressureFireMode::Melee && S.MaxCharges == 0);
	TestEqual(TEXT("the shove's pace is the table's"), S.Interval, GR::Cooldown(GR::EMove::Shove));
	TestEqual(TEXT("ram 4 s"), GR::Cooldown(GR::EMove::Ram), 4.f);
	TestEqual(TEXT("uppercut 6 s"), GR::Cooldown(GR::EMove::Uppercut), 6.f);
	TestEqual(TEXT("ground pound 6 s"), GR::Cooldown(GR::EMove::Slam), 6.f);
	TestEqual(TEXT("top tier, like the Greatsword"), FPressureRules::Tier(W::Gauntlets), FPressureRules::Tier(W::Greatsword));
	TestTrue(TEXT("can be picked"), FPressureLoadoutRules::CanPick(W::Gauntlets));
	TestTrue(TEXT("every weapon still fits a 32-bit mask"), static_cast<int32>(W::Count) <= 32);
	return true;
}

#endif
