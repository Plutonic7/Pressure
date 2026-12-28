// How a landed hit feels (Combat/PressureHitFeel.h): weight, sound, view kick, flinch, thrown bodies and the shatter.

#include "Misc/AutomationTest.h"
#include "Combat/PressureHitFeel.h"
#include "PressureShake.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags HitFeelFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using R = FPressureHitFeelRules;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitFeelSoundTest, "Pressure.HitFeel.Sound", HitFeelFlags)
bool FHitFeelSoundTest::RunTest(const FString&)
{
	TestTrue(TEXT("the greatsword is heavy"), R::IsHeavy(EPressureWeapon::Greatsword));
	TestFalse(TEXT("the machine gun is light"), R::IsHeavy(EPressureWeapon::MachineGun));
	TestFalse(TEXT("a punch is light"), R::IsHeavy(EPressureWeapon::Melee));
	TestFalse(TEXT("a sawed-off from across the room is light"), R::IsHeavy(EPressureWeapon::SawedOff, 0.2f));
	TestEqual(TEXT("no combo, the plain pitch"), R::HitPitch(0), 1.f);
	for (int32 Rank = 1; Rank <= 6; ++Rank) { TestTrue(TEXT("each rank sounds higher"), R::HitPitch(Rank) > R::HitPitch(Rank - 1)); }
	TestEqual(TEXT("and it stops at the top rank"), R::HitPitch(50), R::HitPitch(6));
	TestFalse(TEXT("two hits in one frame make one sound"), R::PlaysSound(0, 0, 0.f));
	TestTrue(TEXT("unless the second is a kill"), R::PlaysSound(2, 1, 0.f));
	TestTrue(TEXT("a machine gun's rounds each sound"), R::PlaysSound(0, 0, 0.08f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitFeelKickTest, "Pressure.HitFeel.Kick", HitFeelFlags)
bool FHitFeelKickTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	TestTrue(TEXT("a greatsword shakes more than a fist"), R::ContactTrauma(EPressureWeapon::Greatsword) > R::ContactTrauma(EPressureWeapon::Melee));
	for (int32 W = 0; W < static_cast<int32>(EPressureWeapon::Count); ++W)
	{
		TestTrue(TEXT("no melee hit shakes like a blast"), R::ContactTrauma(static_cast<EPressureWeapon>(W)) <= 0.35f);
		for (int32 V = 0; V < 5; ++V)
		{
			const FRotator K = R::Kick(static_cast<EPressureWeapon>(W), V);
			TestTrue(TEXT("no kick turns the view more than 2 degrees"), FMath::Abs(K.Pitch) <= 2.f && FMath::Abs(K.Yaw) <= 2.f && FMath::Abs(K.Roll) <= 2.f);
		}
	}
	const EPressureWeapon Sword = EPressureWeapon::Greatsword;
	TestTrue(TEXT("the pause grows: hit, shatter, kill"), R::HitPause(Sword, 0, false, false) < R::HitPause(Sword, 0, false, true) && R::HitPause(Sword, 0, false, true) < R::HitPause(Sword, 0, true, false));
	TestEqual(TEXT("a rifle never pauses"), R::HitPause(EPressureWeapon::AssaultRifle, 0, true, false), 0.f);
	for (int32 W = 0; W < static_cast<int32>(EPressureWeapon::Count); ++W) { TestTrue(TEXT("no pause is long enough to feel stuck"), R::HitPause(static_cast<EPressureWeapon>(W), 1, true, true) <= R::MaxPause); }
	TestTrue(TEXT("the slash kicks left"), R::Kick(EPressureWeapon::Greatsword, G::SlashMove).Yaw < 0.f);
	TestTrue(TEXT("the backslash kicks right"), R::Kick(EPressureWeapon::Greatsword, G::BackslashMove).Yaw > 0.f);

	FPressureViewKick Kick;
	Kick.Add(FRotator(0.f, -1.4f, 0.f));
	float Peak = 0.f, PeakAt = 0.f;
	for (int32 i = 1; i <= 240; ++i)
	{
		Kick.Tick(1.f / 240.f);
		if (Kick.Shown.Yaw < Peak) { Peak = Kick.Shown.Yaw; PeakAt = i / 240.f; }
	}
	TestTrue(TEXT("it peaks within 0.06 s"), PeakAt < 0.06f);
	TestTrue(TEXT("at more than half its size, never past it"), Peak < -0.7f && Peak >= -1.4f);
	TestTrue(TEXT("and a second later it is over"), Kick.Shown.IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitFeelFlinchTest, "Pressure.HitFeel.Flinch", HitFeelFlags)
bool FHitFeelFlinchTest::RunTest(const FString&)
{
	FPressureFlinch F;
	F.Add(FVector::ForwardVector, true);
	TestTrue(TEXT("the head goes the way the shot went"), F.Turn().RotateVector(FVector::UpVector).X > 0.2);
	const double Heavy = F.Lean.Size();
	F.Add(FVector::ForwardVector, false);
	TestTrue(TEXT("a light hit never shortens a heavy flinch"), F.Lean.Size() >= Heavy);
	for (int32 i = 0; i < 50; ++i) { F.Add(FVector::ForwardVector, true); }
	TestTrue(TEXT("and hits never pile up past the limit"), F.Lean.Size() <= FPressureFlinch::MaxDegrees(true) + 0.01);
	FPressureFlinch Stream; // a machine gun
	for (int32 i = 0; i < 60; ++i)
	{
		if (i % 5 == 0) { Stream.Add(FVector::ForwardVector, false); }
		Stream.Tick(1.f / 60.f);
	}
	TestTrue(TEXT("a stream of bullets keeps it small"), Stream.Lean.Size() <= FPressureFlinch::MaxDegrees(false));
	for (int32 i = 0; i < 60; ++i) { F.Tick(1.f / 60.f); }
	TestFalse(TEXT("upright again within a second"), F.IsActive());
	FPressureFlinch Down;
	Down.Add(FVector::DownVector, true);
	TestFalse(TEXT("a hit from straight above leans nobody"), Down.IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitFeelThrowTest, "Pressure.HitFeel.DeathThrow", HitFeelFlags)
bool FHitFeelThrowTest::RunTest(const FString&)
{
	using G = FPressureGreatswordRules;
	for (int32 W = 0; W < static_cast<int32>(EPressureWeapon::Count); ++W)
	{
		const FVector V = R::DeathThrow(static_cast<EPressureWeapon>(W), FVector(1.f, 0.f, -1.f));
		TestTrue(TEXT("along the shot, and off the floor even when shot from above"), V.X > 0.f && V.Z > 0.f);
	}
	const FVector Ahead = FVector::ForwardVector;
	TestTrue(TEXT("a shotgun throws harder than a rifle"), R::DeathThrow(EPressureWeapon::Shotgun, Ahead).Size() > 2.f * R::DeathThrow(EPressureWeapon::AssaultRifle, Ahead).Size());
	TestTrue(TEXT("a stake throws fastest"), R::DeathThrow(EPressureWeapon::StakeGun, Ahead).X > R::DeathThrow(EPressureWeapon::SawedOff, Ahead).X);
	TestTrue(TEXT("the slash flings left"), R::SwordFling(G::SlashMove, Ahead, FVector::RightVector).Y < -0.8);
	TestTrue(TEXT("the backslash flings right"), R::SwordFling(G::BackslashMove, Ahead, FVector::RightVector).Y > 0.8);
	TestTrue(TEXT("the stab flings straight ahead"), R::SwordFling(G::StabMove, Ahead, FVector::RightVector).Equals(Ahead));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitFeelShatterTest, "Pressure.HitFeel.Shatter", HitFeelFlags)
bool FHitFeelShatterTest::RunTest(const FString&)
{
	TestTrue(TEXT("full Chill and a heavy hit shatter"), R::Shatters(FPressureChillRules::Max, true));
	TestFalse(TEXT("nearly full does not"), R::Shatters(FPressureChillRules::Max - FPressureChillRules::PerHit, true));
	TestFalse(TEXT("a light hit does not"), R::Shatters(FPressureChillRules::Max, false));
	TestFalse(TEXT("the beam itself does not"), R::IsHeavy(EPressureWeapon::FreezeRay));
	return true;
}

#endif
