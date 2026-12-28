// Screen shake (PressureShake.h): trauma in, smooth shake out, scaled by the player's setting.

#include "Misc/AutomationTest.h"
#include "PressureShake.h"
#include "Combat/PressureHitFeel.h"
#include "PressureGameUserSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ShakeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeTrauma, "Pressure.Shake.Trauma", ShakeFlags)
bool FShakeTrauma::RunTest(const FString&)
{
	using R = FPressureShakeRules;
	TestEqual(TEXT("adds up"), R::Add(0.2f, 0.3f), 0.5f, 0.001f);
	TestEqual(TEXT("never past 1"), R::Add(0.9f, 0.5f), 1.f);
	TestEqual(TEXT("a held weapon stops at its cap"), R::Add(0.19f, 0.05f, 0.2f), 0.2f, 0.001f);
	TestEqual(TEXT("but a cap never lowers a bigger shake already running"), R::Add(0.8f, 0.05f, 0.2f), 0.8f);
	TestEqual(TEXT("nothing negative"), R::Add(0.4f, -1.f), 0.4f);
	float T = 1.f;
	for (int32 i = 0; i < 120; ++i) { T = R::Decay(T, 1.f / 60.f); }
	TestEqual(TEXT("drains to nothing within a second"), T, 0.f);
	TestEqual(TEXT("never below 0"), R::Decay(0.1f, 1.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeOffset, "Pressure.Shake.Offset", ShakeFlags)
bool FShakeOffset::RunTest(const FString&)
{
	using R = FPressureShakeRules;
	const R::FOffset None = R::Offset(0.f, 1.234f, 1.f);
	TestTrue(TEXT("no trauma, no shake"), None.Rotation.IsNearlyZero() && None.Location.IsNearlyZero());
	const R::FOffset Off = R::Offset(1.f, 1.234f, 0.f);
	TestTrue(TEXT("the setting at 0 turns it off"), Off.Rotation.IsNearlyZero() && Off.Location.IsNearlyZero());
	float Biggest = 0.f, Small = 0.f;
	for (float Time = 0.f; Time < 2.f; Time += 0.013f)
	{
		const R::FOffset Full = R::Offset(1.f, Time, 1.f);
		TestTrue(TEXT("stays within its limits"), FMath::Abs(Full.Rotation.Pitch) <= R::MaxPitch + 0.01f && FMath::Abs(Full.Rotation.Yaw) <= R::MaxYaw + 0.01f
			&& FMath::Abs(Full.Rotation.Roll) <= R::MaxRoll + 0.01f && Full.Location.GetAbsMax() <= R::MaxOffset + 0.01f);
		Biggest = FMath::Max(Biggest, FMath::Abs(Full.Rotation.Roll));
		Small = FMath::Max(Small, FMath::Abs(R::Offset(0.5f, Time, 1.f).Rotation.Roll));
	}
	TestTrue(TEXT("full trauma really shakes"), Biggest > 0.5f);
	TestTrue(TEXT("half the trauma is a quarter of the shake (trauma squared)"), Small < Biggest * 0.3f);
	// Smooth noise, not jitter: a sixtieth of a second apart, the view barely moves.
	const float Step = FMath::Abs(R::Offset(1.f, 0.5f, 1.f).Rotation.Pitch - R::Offset(1.f, 0.5f + 1.f / 240.f, 1.f).Rotation.Pitch);
	TestTrue(TEXT("smooth from frame to frame"), Step < R::MaxPitch * 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeSources, "Pressure.Shake.Sources", ShakeFlags)
bool FShakeSources::RunTest(const FString&)
{
	using R = FPressureShakeRules;
	using W = EPressureWeapon;
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i)
	{
		const float Kick = R::FireTrauma(static_cast<W>(i));
		TestTrue(TEXT("every weapon's kick is in range"), Kick >= 0.f && Kick <= 0.6f);
	}
	TestTrue(TEXT("the rail kicks hardest of the guns"), R::FireTrauma(W::Railcannon) > R::FireTrauma(W::SuperShotgun));
	TestTrue(TEXT("the super shotgun out-kicks the shotgun"), R::FireTrauma(W::SuperShotgun) > R::FireTrauma(W::Shotgun));
	TestTrue(TEXT("the rifle's bullets are small"), R::FireTrauma(W::AssaultRifle) < 0.1f);
	TestEqual(TEXT("melee shakes on contact, not on the swing"), R::FireTrauma(W::TrickCleaver), 0.f);
	TestTrue(TEXT("a held beam can't build a big shake"), R::HeldCap(W::LightningGun) <= 0.25f);
	TestEqual(TEXT("a blast's centre"), R::ExplosionTrauma(0.f, 300.f), 0.6f, 0.001f);
	float Last = 1.f;
	for (float D = 0.f; D <= 1200.f; D += 50.f)
	{
		const float Here = R::ExplosionTrauma(D, 300.f);
		TestTrue(TEXT("falls off with distance"), Here <= Last + KINDA_SMALL_NUMBER);
		Last = Here;
	}
	TestEqual(TEXT("nothing past three radii"), R::ExplosionTrauma(901.f, 300.f), 0.f);
	TestTrue(TEXT("bigger hits shake more"), R::HurtTrauma(60.f) > R::HurtTrauma(10.f));
	TestTrue(TEXT("but never more than half"), R::HurtTrauma(1000.f) <= 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeFeel, "Pressure.Shake.PunchFlashRumble", ShakeFlags)
bool FShakeFeel::RunTest(const FString&)
{
	using R = FPressureShakeRules;
	using W = EPressureWeapon;
	TestTrue(TEXT("the rail punches the FOV"), R::FirePunch(W::Railcannon) > 0.f);
	TestTrue(TEXT("the orb punches hardest"), R::FirePunch(W::ReactorOrb) >= R::FirePunch(W::Railcannon));
	TestEqual(TEXT("the rifle never punches"), R::FirePunch(W::AssaultRifle), 0.f);
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i)
	{
		TestTrue(TEXT("a punch is a few degrees at most"), R::FirePunch(static_cast<W>(i)) >= 0.f && R::FirePunch(static_cast<W>(i)) <= 6.f);
		const FLinearColor Flash = R::MuzzleFlash(static_cast<W>(i));
		if (FPressureArsenalRules::Spec(static_cast<W>(i)).Mode == EPressureFireMode::Melee) { TestEqual(TEXT("melee weapons have no muzzle"), Flash.A, 0.f); }
	}
	TestTrue(TEXT("guns flash"), R::MuzzleFlash(W::Shotgun).A > 0.f && R::MuzzleFlash(W::Railcannon).A > 0.f);
	TestEqual(TEXT("a held beam does not strobe"), R::MuzzleFlash(W::LightningGun).A, 0.f);
	TestEqual(TEXT("no trauma, no rumble"), R::RumbleFor(0.f), 0.f);
	TestEqual(TEXT("a rifle bullet's kick is below the rumble floor"), R::RumbleFor(FPressureShakeRules::FireTrauma(W::AssaultRifle) * 0.9f), 0.f);
	TestTrue(TEXT("a rail shot rumbles"), R::RumbleFor(R::FireTrauma(W::Railcannon)) > 0.2f);
	TestTrue(TEXT("never past full"), R::RumbleFor(1.f) <= 1.f);
	TestEqual(TEXT("a bunny hop lands without a shake"), R::LandTrauma(600.f), 0.f);
	TestTrue(TEXT("a long drop shakes, a little"), R::LandTrauma(2500.f) > 0.f && R::LandTrauma(5000.f) <= 0.25f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeViewFeel, "Pressure.Shake.ViewFeel", ShakeFlags)
bool FShakeViewFeel::RunTest(const FString&)
{
	const float Dt = 1.f / 60.f;
	// Standing still, not looking around: the weapon rests.
	FPressureViewFeel Still;
	for (int32 i = 0; i < 120; ++i) { Still.Step(Dt, FRotator::ZeroRotator, 0.f, true, 0.f); }
	TestTrue(TEXT("at rest"), Still.Offset().IsNearlyZero(0.01f) && Still.Rotation().IsNearlyZero(0.01f));
	// Turning right: the weapon lags to the left, within its limit, and comes back once you stop.
	FPressureViewFeel Turn;
	for (int32 i = 0; i < 30; ++i) { Turn.Step(Dt, FRotator(0.f, 400.f, 0.f), 0.f, true, 0.f); }
	TestTrue(TEXT("turning right leaves it on the left"), Turn.Offset().Y < -0.5f);
	TestTrue(TEXT("within its limit"), FMath::Abs(Turn.Offset().Y) <= FPressureViewFeel::MaxSway + 0.01f);
	for (int32 i = 0; i < 120; ++i) { Turn.Step(Dt, FRotator::ZeroRotator, 0.f, true, 0.f); }
	TestTrue(TEXT("and settles back"), FMath::Abs(Turn.Offset().Y) < 0.05f);
	// Running bobs; in the air it does not.
	FPressureViewFeel Run;
	float Widest = 0.f;
	for (int32 i = 0; i < 120; ++i) { Run.Step(Dt, FRotator::ZeroRotator, 600.f, true, 0.f); Widest = FMath::Max(Widest, FMath::Abs(Run.Offset().Y)); }
	TestTrue(TEXT("running bobs"), Widest > 0.5f && Widest <= FPressureViewFeel::BobSide + 0.01f);
	for (int32 i = 0; i < 120; ++i) { Run.Step(Dt, FRotator::ZeroRotator, 600.f, false, 0.f); }
	TestTrue(TEXT("in the air it stops"), Run.BobWeight < 0.05f);
	// A hard landing dips the weapon, then it springs back.
	FPressureViewFeel Land;
	float Lowest = 0.f;
	Land.Step(Dt, FRotator::ZeroRotator, 0.f, true, 1500.f);
	for (int32 i = 0; i < 60; ++i) { Land.Step(Dt, FRotator::ZeroRotator, 0.f, true, 0.f); Lowest = FMath::Min(Lowest, Land.Dip); }
	TestTrue(TEXT("a landing dips it"), Lowest < -1.f && Lowest >= -FPressureViewFeel::MaxDip);
	TestTrue(TEXT("and it is back within a second"), FMath::Abs(Land.Dip) < 0.2f);
	TestEqual(TEXT("a small hop barely dips"), FPressureViewFeel::LandKick(300.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeKicks, "Pressure.Shake.Kicks", ShakeFlags)
bool FShakeKicks::RunTest(const FString&)
{
	using R = FPressureShakeRules;
	using W = EPressureWeapon;
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i)
	{
		const R::FFireKick K = R::FireKick(static_cast<W>(i));
		TestTrue(TEXT("no shot turns the view more than 2 degrees"), K.Up >= 0.f && K.Up <= 2.f && K.Back >= 0.f && K.Back <= 2.5f && K.Settle > 0.f);
		if (FPressureArsenalRules::Spec(static_cast<W>(i)).Mode == EPressureFireMode::Melee) { TestEqual(TEXT("melee kicks on contact, not on the swing"), K.Up, 0.f); }
	}
	TestTrue(TEXT("a rifle's rounds are small and snap back"), R::FireKick(W::AssaultRifle).Up < 0.4f && R::FireKick(W::AssaultRifle).Settle > R::FireKick(W::SuperShotgun).Settle);
	const FRotator Ahead = R::PushKick(FVector(-1.f, 0.f, 0.f), 1.5f), Left = R::PushKick(FVector(0.f, 1.f, 0.f), 1.5f);
	TestTrue(TEXT("a blast ahead throws the view up"), Ahead.Pitch > 1.f && FMath::IsNearlyZero(Ahead.Yaw));
	TestTrue(TEXT("a blast on the left throws it right"), Left.Yaw > 1.f && FMath::IsNearlyZero(Left.Pitch));
	TestTrue(TEXT("the biggest push stays under 2 degrees"), R::PushDegrees(1.f) <= 2.f);
	TestEqual(TEXT("charging starts from your own view"), R::ChargeTighten(0.f), 0.f);
	TestEqual(TEXT("and ends tight"), R::ChargeTighten(1.f), R::ChargeZoom);

	FPressureViewKick Kick; // a bigger one is not cut short by a smaller
	Kick.Add(FRotator(2.f, 0.f, 0.f), 2.5f, 6.f);
	Kick.Add(FRotator(0.25f, 0.f, 0.f), 0.4f, 22.f);
	TestEqual(TEXT("a rifle round does not end a rail's kick"), Kick.Target.Pitch, 2.0);
	for (int32 i = 0; i < 480; ++i) { Kick.Tick(1.f / 240.f); }
	TestTrue(TEXT("over within two seconds"), Kick.Shown.IsZero() && Kick.Back == 0.f);

	auto Lowest = [](float Fall, float Dt)
	{
		FPressureLandDip D;
		D.Land(Fall);
		float Low = 0.f;
		for (float T = 0.f; T < 1.5f; T += Dt) { D.Tick(Dt); Low = FMath::Min(Low, D.Dip); }
		return D.Dip == 0.f ? Low : 100.f; // 100: never came to rest
	};
	TestEqual(TEXT("a hop does not dip the view"), Lowest(600.f, 1.f / 60.f), 0.f);
	TestTrue(TEXT("a long fall dips it deeper"), Lowest(2000.f, 1.f / 60.f) < Lowest(1000.f, 1.f / 60.f) - 1.f);
	TestTrue(TEXT("within its limit"), Lowest(9000.f, 1.f / 60.f) >= -FPressureLandDip::MaxDip);
	TestEqual(TEXT("the same at 60 and 240 fps"), Lowest(2000.f, 1.f / 60.f), Lowest(2000.f, 1.f / 240.f), 0.3f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShakeSetting, "Pressure.Shake.Setting", ShakeFlags)
bool FShakeSetting::RunTest(const FString&)
{
	UPressureGameUserSettings* Settings = NewObject<UPressureGameUserSettings>();
	Settings->ResetPressureSettings();
	TestEqual(TEXT("on by default"), Settings->ScreenShake, 1.f);
	TestTrue(TEXT("rumble on by default"), Settings->bRumble);
	TestEqual(TEXT("zoom effects on by default"), Settings->GetZoomScale(), 1.f);
	Settings->ScreenShake = 0.f;
	TestEqual(TEXT("turning the shake off leaves the zoom"), Settings->GetZoomScale(), 1.f);
	Settings->ZoomEffects = 0.f;
	TestEqual(TEXT("which has its own slider"), Settings->GetZoomScale(), 0.f);
	Settings->ScreenShake = 1.f;
	TestEqual(TEXT("full scale"), Settings->GetShakeScale(), 1.f);
	Settings->ScreenShake = 0.5f;
	TestEqual(TEXT("the slider scales it"), Settings->GetShakeScale(), 0.5f);
	Settings->bReduceMotion = true;
	TestEqual(TEXT("Reduce motion caps it at a quarter"), Settings->GetShakeScale(), 0.125f);
	Settings->ScreenShake = 3.f;
	TestEqual(TEXT("out-of-range saves are clamped"), Settings->GetShakeScale(), 0.25f);
	TestTrue(TEXT("right click is the alt fire"), UPressureGameUserSettings::GetDefaultKey(UPressureGameUserSettings::ActionAltFire) == EKeys::RightMouseButton);
	TestTrue(TEXT("and it can be rebound"), UPressureGameUserSettings::GetRebindableActions().Contains(UPressureGameUserSettings::ActionAltFire));
	return true;
}

#endif
