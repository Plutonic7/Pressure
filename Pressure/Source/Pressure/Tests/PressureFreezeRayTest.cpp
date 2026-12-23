// The Freeze Ray (2026-12-21, docs/plans/2026-12-21-freeze-ray-design.md): its table entries and where it can be had.

#include "Misc/AutomationTest.h"
#include "Combat/PressureRules.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"
#include "Materials/Material.h"
#include "Weapons/PressureBeam.h"
#include "Weapons/PressureIce.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags FreezeRayFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeRaySpecTest, "Pressure.FreezeRay.Spec", FreezeRayFlags)
bool FFreezeRaySpecTest::RunTest(const FString&)
{
	using W = EPressureWeapon;
	const FPressureWeaponSpec& F = FPressureArsenalRules::Spec(W::FreezeRay);
	const FPressureWeaponSpec& L = FPressureArsenalRules::Spec(W::LightningGun);
	TestEqual(TEXT("26 attacks: the Freeze Ray is the last"), static_cast<int32>(W::Count), 26);
	TestEqual(TEXT("named FREEZE RAY"), FString(F.Name), FString(TEXT("FREEZE RAY")));
	TestEqual(TEXT("short name FRZE"), FString(F.Short), FString(TEXT("FRZE")));
	TestTrue(TEXT("a held beam"), F.Mode == EPressureFireMode::Beam && !F.bPerPress && !F.bPierces);
	TestEqual(TEXT("20 ticks a second"), F.Interval, 0.05f);
	TestEqual(TEXT("12 m long"), F.Range, 1200.f);
	TestTrue(TEXT("shorter than the lightning gun"), F.Range < L.Range);
	TestEqual(TEXT("a little damage, so it is still an attack"), F.DamageScale, 0.1f);
	TestTrue(TEXT("less than the lightning gun"), F.DamageScale < L.DamageScale);
	TestEqual(TEXT("no charges"), F.MaxCharges, 0);
	TestEqual(TEXT("an Intermediate"), FPressureRules::Tier(W::FreezeRay), 2);
	TestTrue(TEXT("offered in the pick menu"), FPressureRules::IsIntermediate(W::FreezeRay));
	TestFalse(TEXT("not a Loadout pick"), FPressureLoadoutRules::IsLight(W::FreezeRay));
	int32 Intermediates = 0;
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i) { Intermediates += FPressureRules::IsIntermediate(static_cast<W>(i)) ? 1 : 0; }
	TestEqual(TEXT("the 9th Intermediate: the pick menu reads keys 1 to 9"), Intermediates, 9);
	const float FreezeCombo = FPressureRules::Tier(W::FreezeRay) * F.ComboScale;
	const float LightningCombo = FPressureRules::Tier(W::LightningGun) * L.ComboScale;
	TestEqual(TEXT("charges the combo like the lightning gun, though Intermediates score double"), FreezeCombo, LightningCombo);
	TestEqual(TEXT("held at the lightning gun's size"), FPressureArsenalRules::ViewScale(W::FreezeRay), 0.65f);
	TestEqual(TEXT("one hand, like the lightning gun"), FPressureArsenalRules::Hand(W::FreezeRay), 1);
	TestEqual(TEXT("Astra's grip: leans back 16 degrees"), static_cast<float>(FPressureArsenalRules::Grip(W::FreezeRay).Across.X), -0.287f, 0.001f);
	TestEqual(TEXT("the free hand under the barrel on inspect"), FPressureArsenalRules::InspectGrip(W::FreezeRay).Point, FVector(26.f, 0.f, -3.f));
	TestFalse(TEXT("its own combo word"), FString(FPressureArsenalRules::HitWord(W::FreezeRay, 0)).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeRayBeamTest, "Pressure.FreezeRay.Beam", FreezeRayFlags)
bool FFreezeRayBeamTest::RunTest(const FString&)
{
	const FVector Start(100.f, 50.f, 20.f), End(700.f, -150.f, 90.f);
	const FTransform Shaft = FPressureBeamRules::Shaft(Start, End, 9.f);
	// The engine cylinder runs from -50 to 50 along its Z.
	TestTrue(TEXT("one end at the lens"), Shaft.TransformPosition(FVector(0.f, 0.f, -50.f)).Equals(Start, 0.1f));
	TestTrue(TEXT("the other where it lands"), Shaft.TransformPosition(FVector(0.f, 0.f, 50.f)).Equals(End, 0.1f));
	TestEqual(TEXT("as wide as asked"), static_cast<float>(Shaft.GetScale3D().X) * 100.f, 9.f, 0.001f);
	TestFalse(TEXT("a beam of no length is still a valid shape"), FPressureBeamRules::Shaft(Start, Start, 9.f).ContainsNaN());
	// Made by Scripts/make_frost_beam_material.py.
	const UMaterial* Beam = LoadObject<UMaterial>(nullptr, TEXT("/Game/Pressure/Effects/M_FrostBeam.M_FrostBeam"));
	if (!TestNotNull(TEXT("the beam material exists"), Beam)) { return true; }
	float Value = 0.f;
	FLinearColor Tint;
	TestTrue(TEXT("it has a Motion parameter, so Reduce motion can stop it"), Beam->GetScalarParameterValue(TEXT("Motion"), Value));
	TestTrue(TEXT("and Opacity"), Beam->GetScalarParameterValue(TEXT("Opacity"), Value));
	TestTrue(TEXT("and Colour"), Beam->GetVectorParameterValue(TEXT("Colour"), Tint));
	TestTrue(TEXT("and can be drawn instanced"), Beam->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreezeRaySkateTest, "Pressure.FreezeRay.Skate", FreezeRayFlags)
bool FFreezeRaySkateTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	TestTrue(TEXT("a hit while sliding on ice at 12 m/s is a Skate"), R::IsSkate(true, 1200.f, 1, 0));
	TestFalse(TEXT("slower isn't"), R::IsSkate(true, 1199.f, 1, 0));
	TestFalse(TEXT("off ice, or not sliding, isn't"), R::IsSkate(false, 1600.f, 1, 0));
	TestFalse(TEXT("once per slide"), R::IsSkate(true, 1600.f, 3, 3));
	TestTrue(TEXT("the next slide can earn it again"), R::IsSkate(true, 1600.f, 4, 3));
	FPressureComboState C;
	C.Rank = 1;
	FPressureHitInfo Plain;
	Plain.Attack = EPressureWeapon::FreezeRay;
	FPressureHitInfo Skate = Plain;
	Skate.Bonus = EPressureTrick::Skate;
	TestTrue(TEXT("a Skate scores more than a plain beam hit"), C.Score(Skate) > C.Score(Plain));
	TestFalse(TEXT("not a kill trick"), FPressureRules::KillTrick(EPressureTrick::Skate));
	return true;
}

#endif
