// PRESSURE - the basic melee attack: the same damage at every rank, and a punch that goes out and comes back.

#include "Combat/PressureRules.h"
#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureMelee.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace { constexpr EAutomationTestFlags MeleeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeleeFlatDamage, "Pressure.Melee.FlatDamageAtEveryRank", MeleeFlags)
bool FMeleeFlatDamage::RunTest(const FString&)
{
	for (int32 Rank = 0; Rank <= FPressureRules::MaxRank; ++Rank)
	{
		TestEqual(FString::Printf(TEXT("a punch at rank %d"), Rank), FPressureRules::StrikeDamage(Rank, 1.f, FPressureMeleeRules::Damage), FPressureMeleeRules::Damage);
		TestEqual(FString::Printf(TEXT("a weapon at rank %d still follows the rank"), Rank), FPressureRules::StrikeDamage(Rank, 0.5f, 0.f), FPressureRules::Damage(Rank) * 0.5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeleePunch, "Pressure.Melee.PunchGoesOutAndBack", MeleeFlags)
bool FMeleePunch::RunTest(const FString&)
{
	using R = FPressureMeleeRules;
	TestEqual(TEXT("at rest before"), R::Reach(0.f), 0.f);
	TestEqual(TEXT("fully out"), R::Reach(R::OutTime), 1.f, 0.001f);
	TestEqual(TEXT("stays out a moment"), R::Reach(R::OutTime + R::HoldTime), 1.f, 0.001f);
	TestEqual(TEXT("back at the end"), R::Reach(R::SwingTime), 0.f);
	TestTrue(TEXT("home before the next punch"), R::SwingTime <= FPressureArsenalRules::Spec(EPressureWeapon::Melee).Interval);
	return true;
}

#endif
