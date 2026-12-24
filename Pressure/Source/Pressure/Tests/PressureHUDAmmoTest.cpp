// PRESSURE - the ammo display by the crosshair: what it says for each weapon, and that it stays clear of its neighbours.
#include "Misc/AutomationTest.h"
#include "PressureHUDAmmo.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags AmmoFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FPressureWeaponSpec AmmoSpec(int32 MaxCharges, float Interval)
	{
		FPressureWeaponSpec Spec = FPressureArsenalRules::Spec(EPressureWeapon::AssaultRifle);
		Spec.MaxCharges = MaxCharges;
		Spec.Interval = Interval;
		return Spec;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoChargesTest, "Pressure.HUD.Ammo.Charges", AmmoFlags)
bool FAmmoChargesTest::RunTest(const FString&)
{
	using namespace PressureHUDAmmo;
	const FView Full = Of(AmmoSpec(1, 6.f), 1, 1.f);
	TestFalse(TEXT("a limited weapon is not unlimited"), Full.bUnlimited);
	TestFalse(TEXT("one left is not empty"), Full.bEmpty);
	TestEqual(TEXT("one of one"), Full.Label(), FString(TEXT("1/1")));
	TestFalse(TEXT("ready: no arc"), Full.bArc);
	const FView Empty = Of(AmmoSpec(1, 6.f), 0, 1.f);
	TestTrue(TEXT("none left"), Empty.bEmpty);
	TestEqual(TEXT("none of one"), Empty.Label(), FString(TEXT("0/1")));
	const FView Some = Of(AmmoSpec(12, 6.f), 7, 1.f);
	TestEqual(TEXT("more than one charge"), Some.Label(), FString(TEXT("7/12")));
	TestEqual(TEXT("never past the maximum"), Of(AmmoSpec(3, 1.f), 9, 1.f).Label(), FString(TEXT("3/3")));
	TestEqual(TEXT("never below none"), Of(AmmoSpec(3, 1.f), -1, 1.f).Label(), FString(TEXT("0/3")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoReadinessTest, "Pressure.HUD.Ammo.Readiness", AmmoFlags)
bool FAmmoReadinessTest::RunTest(const FString&)
{
	using namespace PressureHUDAmmo;
	const FView Slow = Of(AmmoSpec(0, 2.f), 0, 0.25f);
	TestTrue(TEXT("unlimited"), Slow.bUnlimited);
	TestFalse(TEXT("unlimited is never empty"), Slow.bEmpty);
	TestTrue(TEXT("a long wait shows"), Slow.bArc);
	TestEqual(TEXT("a quarter of the way"), Slow.Fill, 0.25f);
	TestFalse(TEXT("and goes once ready"), Of(AmmoSpec(0, 2.f), 0, 1.f).bArc);
	TestTrue(TEXT("the shortest wait worth showing"), Of(AmmoSpec(0, LongWait), 0, 0.5f).bArc);
	for (const float Ready : { 0.f, 0.3f, 0.99f, 1.f })
	{
		TestFalse(TEXT("rapid fire never flickers"), Of(AmmoSpec(0, 0.11f), 0, Ready).bArc);
		TestFalse(TEXT("nor does a held beam"), Of(AmmoSpec(0, 0.05f), 0, Ready).bArc);
	}
	// With no charge the cooldown running out would not mean you can fire, so the arc stays empty until one comes back.
	const FView Dry = Of(AmmoSpec(1, 6.f), 0, 0.9f);
	TestTrue(TEXT("empty: the arc is there"), Dry.bArc);
	TestEqual(TEXT("empty: and holds nothing"), Dry.Fill, 0.f);
	TestTrue(TEXT("even when the weapon has cooled down"), Of(AmmoSpec(1, 6.f), 0, 1.f).bArc);
	TestTrue(TEXT("even on a fast weapon"), Of(AmmoSpec(5, 0.1f), 0, 1.f).bArc);
	const FView Back = Of(AmmoSpec(1, 6.f), 1, 0.5f);
	TestTrue(TEXT("a charge back while still cooling"), Back.bArc && !Back.bEmpty);
	TestEqual(TEXT("shows the cooldown again"), Back.Fill, 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoEveryWeaponTest, "Pressure.HUD.Ammo.EveryWeapon", AmmoFlags)
bool FAmmoEveryWeaponTest::RunTest(const FString&)
{
	using namespace PressureHUDAmmo;
	const FPressureCharges Charges; // starts full
	for (int32 i = 0; i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		const EPressureWeapon W = static_cast<EPressureWeapon>(i);
		const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
		const FView View = Of(Spec, Charges.Get(W), 1.f);
		TestTrue(FString::Printf(TEXT("%s shows a count or the unlimited mark"), Spec.Name), View.bUnlimited == View.Label().IsEmpty());
		TestFalse(FString::Printf(TEXT("%s does not start empty"), Spec.Name), View.bEmpty);
	}
	TestEqual(TEXT("the railcannon holds one"), Of(FPressureArsenalRules::Spec(EPressureWeapon::Railcannon), 1, 1.f).Label(), FString(TEXT("1/1")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoGlintTest, "Pressure.HUD.Ammo.Glint", AmmoFlags)
bool FAmmoGlintTest::RunTest(const FString&)
{
	using namespace PressureHUDAmmo;
	using W = EPressureWeapon;
	FGlint G = Advance({}, W::RocketArm, false, 5.f);
	TestEqual(TEXT("a ready weapon drawn: no glint"), GlintAlpha(G, 5.f, false), 0.f);
	G = Advance(G, W::RocketArm, true, 6.f);
	TestEqual(TEXT("cooling: no glint"), GlintAlpha(G, 6.f, false), 0.f);
	G = Advance(G, W::RocketArm, false, 8.f);
	TestEqual(TEXT("ready again"), GlintAlpha(G, 8.f, false), 1.f);
	TestEqual(TEXT("not with reduce motion"), GlintAlpha(G, 8.f, true), 0.f);
	G = Advance(G, W::RocketArm, false, 8.f + GlintTime * 0.5f);
	TestEqual(TEXT("fades"), GlintAlpha(G, 8.f + GlintTime * 0.5f, false), 0.5f, 0.001f);
	TestEqual(TEXT("over"), GlintAlpha(G, 8.f + GlintTime, false), 0.f, 0.001f);
	G = Advance(G, W::RocketArm, true, 9.f);
	G = Advance(G, W::AssaultRifle, false, 9.1f);
	TestEqual(TEXT("switching weapon is not becoming ready"), GlintAlpha(G, 9.1f, false), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoLayoutTest, "Pressure.HUD.Ammo.Layout", AmmoFlags)
bool FAmmoLayoutTest::RunTest(const FString&)
{
	using namespace PressureHUDAmmo;
	UPressureGameUserSettings* Settings = NewObject<UPressureGameUserSettings>();
	Settings->ResetPressureSettings(); // the object starts with the machine's saved ini
	const FLayout Default = FLayout::Make(FPressureCrosshairShape::Make(*Settings, 1.f, FVector2D::ZeroVector), 1.f);
	TestTrue(TEXT("small: close to the default crosshair"), Default.Radius <= 34.f);

	int32 Bad = 0;
	auto Check = [&](const TCHAR* What, bool bOk, float Scale)
	{
		if (!bOk && ++Bad <= 10)
		{
			AddError(FString::Printf(TEXT("%s: scale %.2f, style %d, length %.0f, thickness %.0f, gap %.0f"), What, Scale, Settings->CrosshairStyle,
				Settings->CrosshairSize, Settings->CrosshairThickness, Settings->CrosshairGap));
		}
	};
	for (const float Scale : { 720.f / 1080.f, 1.f, 1200.f / 1080.f, 1440.f / 1080.f, 2.f })
	{
		const float Px = FMath::Max(1.f, FMath::RoundToFloat(Scale)); // as APressureHUD::DrawCrosshair
		for (int32 Style = 0; Style <= static_cast<int32>(EPressureCrosshairStyle::TShape); ++Style)
		{
			for (const float Length : { 2.f, 6.f, 40.f })
			{
				for (const float Thickness : { 1.f, 2.f, 10.f })
				{
					for (const float Gap : { 0.f, 3.f, 30.f })
					{
						Settings->CrosshairStyle = Style;
						Settings->CrosshairSize = Length;
						Settings->CrosshairThickness = Thickness;
						Settings->CrosshairGap = Gap;
						const FPressureCrosshairShape Shape = FPressureCrosshairShape::Make(*Settings, Px, FVector2D::ZeroVector);
						const FLayout L = FLayout::Make(Shape, Scale);
						const float Half = L.Thick * 0.5f + 1.f; // with its dark edge
						// The outline, and a pixel of air.
						if (Shape.bCircle)
						{
							Check(TEXT("the circle touches the arc"), L.Radius - Half >= Shape.Radius + Shape.Thick * 0.5f + 2.f, Scale);
						}
						for (int32 i = 0; i <= 20; ++i)
						{
							for (const float R : { L.Radius - Half, L.Radius + Half })
							{
								const FVector2D P = OnArc(FVector2D::ZeroVector, R, i / 20.f);
								for (const FBox2D& Rect : Shape.Rects)
								{
									Check(TEXT("a crosshair line touches the arc"), !Rect.ExpandBy(2.f).IsInside(P), Scale);
								}
								Check(TEXT("the wall run words touch the arc"), P.X < 110.f * Scale || P.Y < -10.f * Scale, Scale);
							}
						}
						// The count grows up and right from its corner.
						const FBox2D Count(FVector2D(L.Corner.X, L.Corner.Y - 24.f * Scale), FVector2D(L.Corner.X + 80.f * Scale, L.Corner.Y));
						for (const FBox2D& Rect : Shape.Rects)
						{
							Check(TEXT("a crosshair line touches the count"), !Rect.ExpandBy(2.f).Intersect(Count), Scale);
						}
						Check(TEXT("the count touches the arc"), L.Corner.Size() > L.Radius + Half, Scale);
						// The hit marker (a kill's slashes end 25 px out), grapple brackets (corners 18 px out), wall run words (from 10 px above centre).
						const float HitEnd = 25.f * Scale + FMath::Max(2.f, FMath::RoundToFloat(2.5f * Scale)) * 0.5f + 1.f;
						Check(TEXT("the hit marker touches the arc"), L.Radius - Half >= HitEnd, Scale);
						Check(TEXT("the grapple brackets touch the arc"), L.Radius - Half > 18.f * Scale * UE_SQRT_2, Scale);
						Check(TEXT("the count is beside the wall run words"), L.Corner.Y < -10.f * Scale, Scale);
					}
				}
			}
		}
	}
	TestEqual(TEXT("layouts that touch something"), Bad, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoSettingTest, "Pressure.Settings.ShowAmmo", AmmoFlags)
bool FAmmoSettingTest::RunTest(const FString&)
{
	UPressureGameUserSettings* Settings = NewObject<UPressureGameUserSettings>();
	Settings->bShowAmmo = false;
	Settings->ResetPressureSettings();
	TestTrue(TEXT("on by default"), Settings->bShowAmmo);
	const FProperty* Property = UPressureGameUserSettings::StaticClass()->FindPropertyByName(TEXT("bShowAmmo"));
	TestTrue(TEXT("saved, and found by its menu row"), Property && Property->HasAnyPropertyFlags(CPF_Config));
	return true;
}

#endif
