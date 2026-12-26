// The built-in arsenal's pure rules: weapon table, slot cycling, power-weapon charges.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureArsenal.h"
#include "Combat/PressureRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ArsenalFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void EmptyAll(FPressureCharges& C)
	{
		while (C.TrySpend(EPressureWeapon::Railcannon)) {} // the only weapon with charges
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalSpecs, "Pressure.Arsenal.Specs", ArsenalFlags)
bool FArsenalSpecs::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	TestEqual(TEXT("27 attacks (the Sawed-Off, Bone Die, Sniper Rifle and Chain Hook joined on 2026-12-20, the Machine Gun and Freeze Ray on 2026-12-21, the Gauntlets on 2026-12-23)"), static_cast<int32>(EPressureWeapon::Count), 27);
	using W = EPressureWeapon;
	for (const W Basic : { W::AssaultRifle, W::Shotgun, W::Knives, W::ChainWhip, W::FlameArm, W::LightningGun, W::TrickCleaver, W::SawedOff })
	{
		TestTrue(TEXT("slots 1-3 have a fire rate, not a cooldown (under 2 s)"), R::Spec(Basic).Interval > 0.f && R::Spec(Basic).Interval < 2.f);
		// The assault rifle and lightning gun are the automatic exceptions (2026-12-16): they fire while held.
		const bool bAutomatic = Basic == W::AssaultRifle || Basic == W::LightningGun;
		TestEqual(TEXT("the others fire once per click, never every frame"), R::Spec(Basic).bPerPress, !bAutomatic);
	}
	// Firing while held must not out-damage the Saw it replaced: about one full hit per 0.3 s.
	for (const W Auto : { W::AssaultRifle, W::LightningGun })
	{
		const float HitsPerSecond = R::Spec(Auto).DamageScale / R::Spec(Auto).Interval;
		TestTrue(TEXT("about the Saw's damage per second"), HitsPerSecond > 2.5f && HitsPerSecond < 3.5f);
	}
	// Combo meter per second, too: the rifle's 9 bullets charge it about as much as the Saw's 3.3 hits did.
	const float RifleChargePerSecond = R::Spec(W::AssaultRifle).ComboScale / R::Spec(W::AssaultRifle).Interval;
	TestTrue(TEXT("rifle bullets charge less combo"), R::Spec(W::AssaultRifle).ComboScale < 1.f && RifleChargePerSecond > 2.5f && RifleChargePerSecond < 3.5f);
	TestTrue(TEXT("the assault rifle is hitscan (so it has tracers)"), R::Spec(W::AssaultRifle).Mode == EPressureFireMode::Hitscan);
	TestTrue(TEXT("the lightning gun is a beam"), R::Spec(W::LightningGun).Mode == EPressureFireMode::Beam);
	TestTrue(TEXT("a short beam, like Quake's"), R::Spec(W::LightningGun).Range < 2500.f);
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i)
	{
		// The held guns deal less per shot: the rifle, the lightning gun, the machine gun and the freeze ray.
		if (i != static_cast<int32>(W::AssaultRifle) && i != static_cast<int32>(W::LightningGun) && i != static_cast<int32>(W::MachineGun) && i != static_cast<int32>(W::FreezeRay))
		{
			TestEqual(TEXT("other weapons deal a full hit"), R::Spec(static_cast<W>(i)).DamageScale, 1.f);
		}
		if (i != static_cast<int32>(W::AssaultRifle) && i != static_cast<int32>(W::MachineGun) && i != static_cast<int32>(W::FreezeRay)) // the freeze ray: half, as an Intermediate scores double
		{
			TestEqual(TEXT("and charge a full hit's combo"), R::Spec(static_cast<W>(i)).ComboScale, 1.f);
		}
	}
	// The machine gun (2026-12-21): held, faster and looser than the rifle, a little more damage a second, no more combo a second.
	const FPressureWeaponSpec& MG = R::Spec(W::MachineGun);
	const FPressureWeaponSpec& Rifle = R::Spec(W::AssaultRifle);
	TestTrue(TEXT("the machine gun is a held hitscan gun"), MG.Mode == EPressureFireMode::Hitscan && !MG.bPerPress);
	TestTrue(TEXT("it fires faster than the rifle"), MG.Interval < Rifle.Interval);
	TestTrue(TEXT("and looser"), MG.SpreadDeg > Rifle.SpreadDeg);
	const float MGDamagePerSecond = MG.DamageScale / MG.Interval, RifleDamagePerSecond = Rifle.DamageScale / Rifle.Interval;
	TestTrue(TEXT("a little more damage a second than the rifle, not much"), MGDamagePerSecond > RifleDamagePerSecond && MGDamagePerSecond < RifleDamagePerSecond * 1.25f);
	TestTrue(TEXT("and about the rifle's combo a second"), FMath::IsNearlyEqual(MG.ComboScale / MG.Interval, Rifle.ComboScale / Rifle.Interval, 0.75f));
	for (const W Mid : { W::HandCannon, W::SuperShotgun, W::Nailgun, W::RocketArm, W::Axe, W::Coin, W::GrenadeLauncher, W::StakeGun })
	{
		// The super shotgun fires at Doom Eternal's pace instead, about 1.05 s a shot (Quinn 2026-12-20; Pressure.SuperShotgun.Pace).
		if (Mid != W::SuperShotgun && Mid != W::HandCannon) // the hand cannon: 0.8 s (Pressure.HandCannon)
		{
			TestEqual(TEXT("slots 4-5 cool down for 2 s"), R::Spec(Mid).Interval, 2.f);
		}
		TestEqual(TEXT("with no charges on top"), R::Spec(Mid).MaxCharges, 0);
	}
	TestEqual(TEXT("rail charges"), R::Spec(EPressureWeapon::Railcannon).MaxCharges, 1);
	TestEqual(TEXT("the reactor orb is one charge, like the rail"), R::Spec(W::ReactorOrb).MaxCharges, 1);
	TestTrue(TEXT("and winds up before it leaves"), R::Spec(W::ReactorOrb).ChargeUpTime > 0.f);
	for (const EPressureWeapon W : { EPressureWeapon::AssaultRifle, EPressureWeapon::HandCannon, EPressureWeapon::Shotgun, EPressureWeapon::Nailgun })
	{
		TestEqual(TEXT("basic weapons are unlimited"), R::Spec(W).MaxCharges, 0);
	}
	TestEqual(TEXT("10 pellets"), R::Spec(EPressureWeapon::Shotgun).Pellets, 10);
	TestTrue(TEXT("rail pierces"), R::Spec(EPressureWeapon::Railcannon).bPierces);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalCycle, "Pressure.Arsenal.Cycle", ArsenalFlags)
bool FArsenalCycle::RunTest(const FString&)
{
	using W = EPressureWeapon;
	const W Slots[] = { W::AssaultRifle, W::Shotgun, W::Knives, W::ChainWhip, W::Count, W::Count, W::Railcannon };
	TestEqual(TEXT("skips empty slots 5 and 6"), FPressureArsenalRules::CycleSlot(Slots, 3, 1, ~0u), 6);
	TestEqual(TEXT("wraps down"), FPressureArsenalRules::CycleSlot(Slots, 0, -1, ~0u), 6);
	TestEqual(TEXT("wraps up from slot 7"), FPressureArsenalRules::CycleSlot(Slots, 6, 1, ~0u), 0);
	TestEqual(TEXT("only usable weapons"), FPressureArsenalRules::CycleSlot(Slots, 0, 1, 1u << static_cast<int32>(W::Knives)), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalChargesClamp, "Pressure.Arsenal.ChargesClamp", ArsenalFlags)
bool FArsenalChargesClamp::RunTest(const FString&)
{
	FPressureCharges C;
	TestTrue(TEXT("starts full"), C.TrySpend(EPressureWeapon::Railcannon));
	TestFalse(TEXT("nothing left"), C.TrySpend(EPressureWeapon::Railcannon));
	TestEqual(TEXT("never negative"), C.Get(EPressureWeapon::Railcannon), 0);
	C.AddDamage(1000.f);
	TestEqual(TEXT("never above max"), C.Get(EPressureWeapon::Railcannon), 1);
	TestTrue(TEXT("unlimited weapons always fire"), C.TrySpend(EPressureWeapon::Shotgun) && C.TrySpend(EPressureWeapon::Shotgun));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalChargesFromDamage, "Pressure.Arsenal.ChargesFromDamage", ArsenalFlags)
bool FArsenalChargesFromDamage::RunTest(const FString&)
{
	FPressureCharges C;
	EmptyAll(C);
	C.AddDamage(60.f);
	TestEqual(TEXT("60 is not enough"), C.Get(EPressureWeapon::Railcannon), 0);
	C.AddDamage(60.f);
	TestEqual(TEXT("120 gives one"), C.Get(EPressureWeapon::Railcannon), 1);
	EmptyAll(C);
	C.AddDamage(80.f);
	TestEqual(TEXT("the spare 20 carried over"), C.Get(EPressureWeapon::Railcannon), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalBeamCounts, "Pressure.Arsenal.BeamCountsHit", ArsenalFlags)
bool FArsenalBeamCounts::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	float Last = -100.f;
	int32 Counted = 0;
	for (int32 Tick = 0; Tick < 40; ++Tick) // 2 s of beam at 20 ticks a second
	{
		Counted += R::BeamCountsHit(Last, Tick * R::Spec(EPressureWeapon::LightningGun).Interval) ? 1 : 0;
	}
	TestEqual(TEXT("two seconds of beam: 4 combo hits, not 40"), Counted, 4);
	Last = -100.f;
	TestTrue(TEXT("the first tick counts"), R::BeamCountsHit(Last, 10.f));
	TestFalse(TEXT("one just after does not"), R::BeamCountsHit(Last, 10.05f));
	TestTrue(TEXT("half a second later it does"), R::BeamCountsHit(Last, 10.5f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalKills, "Pressure.Arsenal.RifleKillRefills", ArsenalFlags)
bool FArsenalKills::RunTest(const FString&)
{
	FPressureCharges C;
	EmptyAll(C);
	C.OnKill(false, true);
	TestEqual(TEXT("assault rifle kill refills (the Saw's perk)"), C.Get(EPressureWeapon::Railcannon), 1);
	EmptyAll(C);
	C.OnKill(true, false);
	TestEqual(TEXT("stylish kill gives one"), C.Get(EPressureWeapon::Railcannon), 1);
	EmptyAll(C);
	C.OnKill(false, false);
	TestEqual(TEXT("plain kill gives nothing"), C.Get(EPressureWeapon::Railcannon), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalSwitch, "Pressure.Arsenal.SwitchCancelsPending", ArsenalFlags)
bool FArsenalSwitch::RunTest(const FString&)
{
	FPressureSwitchState S;
	S.Start(EPressureWeapon::Railcannon, 10.f);
	S.bChargeUpPending = true;
	S.Start(EPressureWeapon::Shotgun, 11.f);
	TestFalse(TEXT("the pending charge-up is dropped"), S.bChargeUpPending);
	TestTrue(TEXT("now holding the shotgun"), S.Weapon == EPressureWeapon::Shotgun);
	TestFalse(TEXT("still transforming"), S.CanFire(11.11f));
	TestTrue(TEXT("may fire before the transform ends"), S.CanFire(11.13f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalFireRate, "Pressure.Arsenal.ServerFireRate", ArsenalFlags)
bool FArsenalFireRate::RunTest(const FString&)
{
	float Next = 0.f;
	TestTrue(TEXT("first shot"), FPressureArsenalRules::TakeShot(Next, 10.f, 1.f));
	TestFalse(TEXT("spam is refused"), FPressureArsenalRules::TakeShot(Next, 10.1f, 1.f));
	TestTrue(TEXT("a shot arriving a little early (jitter) counts"), FPressureArsenalRules::TakeShot(Next, 10.7f, 1.f));
	TestFalse(TEXT("but early shots don't add up to a faster gun"), FPressureArsenalRules::TakeShot(Next, 11.2f, 1.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalRocketSelf, "Pressure.Arsenal.RocketSelfDamageFloor", ArsenalFlags)
bool FArsenalRocketSelf::RunTest(const FString&)
{
	auto WithRoomFor = [](float Damage) { return FPressureGauge::Full - FPressureGauge::FromDamage(Damage); };
	TestEqual(TEXT("a quarter of the blast"), FPressureArsenalRules::SelfDamage(60.f, 0.f), 15.f);
	TestEqual(TEXT("a rocket jump leaves room for 15 more"), FPressureArsenalRules::SelfDamage(60.f, WithRoomFor(20.f)), 5.f, 0.001f);
	TestEqual(TEXT("already that full: no protection"), FPressureArsenalRules::SelfDamage(60.f, WithRoomFor(10.f)), 15.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalPullout, "Pressure.Arsenal.Pullout", ArsenalFlags)
bool FArsenalPullout::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	TestEqual(TEXT("firing opens on the switch time"), R::SwitchTime, 0.2f);
	TestTrue(TEXT("the flourish outlasts the switch"), R::PulloutTime > R::SwitchTime);
	const int32 Count = static_cast<int32>(EPressureWeapon::Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const EPressureWeapon W = static_cast<EPressureWeapon>(i);
		const R::FPulloutPose Start = R::PulloutPose(W, 0.f);
		const R::FPulloutPose End = R::PulloutPose(W, 1.f);
		TestTrue(TEXT("every weapon starts displaced"), !Start.Offset.IsNearlyZero());
		TestTrue(TEXT("every weapon ends at rest"), End.Offset.IsNearlyZero(0.01f) && End.Rotation.IsNearlyZero(0.01f));
		// Each weapon's draw is its own: no two share a pose a tenth of the way in.
		for (int32 j = i + 1; j < Count; ++j)
		{
			const R::FPulloutPose Other = R::PulloutPose(static_cast<EPressureWeapon>(j), 0.1f);
			const R::FPulloutPose Mine = R::PulloutPose(W, 0.1f);
			TestTrue(TEXT("draws differ"), !Mine.Offset.Equals(Other.Offset, 1.f) || !Mine.Rotation.Equals(Other.Rotation, 1.f));
		}
	}
	// Firing motions: every weapon returns to rest, and the whip really swings.
	for (int32 i = 0; i < Count; ++i)
	{
		const EPressureWeapon Fired = static_cast<EPressureWeapon>(i);
		TestTrue(TEXT("a shot starts at rest"), R::FireSwingPose(Fired, 0.f).Offset.IsNearlyZero(0.01f));
		TestTrue(TEXT("a shot ends at rest"), R::FireSwingPose(Fired, 1.f).Offset.IsNearlyZero(0.01f) && R::FireSwingPose(Fired, 1.f).Rotation.IsNearlyZero(0.01f));
		TestTrue(TEXT("a shot takes some time"), R::FireSwingTime(Fired) > 0.05f);
	}
	TestTrue(TEXT("the whip swings wide"), R::FireSwingPose(EPressureWeapon::ChainWhip, 0.45f).Offset.Size() > 30.f && FMath::Abs(R::FireSwingPose(EPressureWeapon::ChainWhip, 0.65f).Rotation.Yaw) > 50.f);
	TestTrue(TEXT("a gun only kicks"), R::FireSwingPose(EPressureWeapon::Shotgun, 0.25f).Offset.Size() < 10.f);
	TestTrue(TEXT("knives flick twice"), FMath::Abs(R::PulloutPose(EPressureWeapon::Knives, 0.f).Rotation.Roll) >= 720.f);
	TestTrue(TEXT("coin tosses over twice"), FMath::Abs(R::PulloutPose(EPressureWeapon::Coin, 0.f).Rotation.Pitch) >= 720.f);
	// The flick: leaves the finger and lands back on it flat, highest halfway, tumbling the whole way.
	TestTrue(TEXT("coin starts on the finger"), R::CoinToss(0.f, 1.f).Offset.IsNearlyZero(0.01f) && R::CoinToss(0.f, 1.f).Rotation.IsNearlyZero(0.01f));
	TestTrue(TEXT("coin lands on the finger"), R::CoinToss(1.f, 1.f).Offset.IsNearlyZero(0.01f));
	TestTrue(TEXT("coin lands flat"), FMath::IsNearlyZero(FMath::Fmod(R::CoinToss(1.f, 1.f).Rotation.Pitch, 360.f), 0.01f) && FMath::IsNearlyZero(R::CoinToss(1.f, 1.f).Rotation.Roll, 0.01f));
	TestTrue(TEXT("coin turns over and over"), FMath::Abs(R::CoinToss(1.f, 1.f).Rotation.Pitch) >= 3.f * 360.f);
	TestTrue(TEXT("coin is highest halfway"), FMath::IsNearlyEqual(R::CoinToss(0.5f, 1.f).Offset.Z, R::CoinRise, 0.01f) && R::CoinToss(0.25f, 1.f).Offset.Z < R::CoinRise);
	TestTrue(TEXT("coin goes up, not sideways"), R::CoinToss(0.5f, 1.f).Offset.Z > 2.f * FMath::Abs(R::CoinToss(0.5f, 1.f).Offset.Y));
	// Eases out with a small overshoot, never wildly past rest.
	for (int32 i = 0; i < Count; ++i)
	{
		const float Over = R::PulloutStyle(static_cast<EPressureWeapon>(i)).Overshoot;
		TestTrue(TEXT("eased out"), R::PulloutEase(0.5f, Over) > 0.7f);
		float Peak = 0.f;
		for (int32 s = 0; s <= 20; ++s)
		{
			Peak = FMath::Max(Peak, R::PulloutEase(s / 20.f, Over));
		}
		TestTrue(TEXT("overshoot stays small"), Peak < 1.25f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalSlayer, "Pressure.Arsenal.SlayerWhip", ArsenalFlags)
bool FArsenalSlayer::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	const EPressureWeapon W = EPressureWeapon::ChainWhip;
	TestEqual(TEXT("wind-up slows"), R::SwingSpeedScale(W, 0.1f), 0.75f);
	TestEqual(TEXT("live cut is full speed"), R::SwingSpeedScale(W, 0.4f), 1.f);
	TestEqual(TEXT("recovery slows"), R::SwingSpeedScale(W, 0.8f), 0.85f);
	TestEqual(TEXT("idle full speed"), R::SwingSpeedScale(W, 5.f), 1.f);
	TestEqual(TEXT("other weapons unaffected"), R::SwingSpeedScale(EPressureWeapon::AssaultRifle, 0.1f), 1.f);
	TestTrue(TEXT("whip freezes on a hit"), R::HitStopSeconds(W) > 0.f);
	TestEqual(TEXT("guns do not"), R::HitStopSeconds(EPressureWeapon::AssaultRifle), 0.f);
	TestEqual(TEXT("greatsword is two-handed"), R::Hand(EPressureWeapon::Greatsword), 0);
	TestEqual(TEXT("knives are left-handed"), R::Hand(EPressureWeapon::Knives), -1);
	TestEqual(TEXT("the rest are right-handed"), R::Hand(EPressureWeapon::Shotgun), 1);
	TestEqual(TEXT("whip string: right then left"), R::NextWhipStep(0, 0.3f), 1);
	TestEqual(TEXT("then the backhand"), R::NextWhipStep(1, 0.3f), 2);
	TestEqual(TEXT("then it starts over"), R::NextWhipStep(2, 0.3f), 0);
	TestEqual(TEXT("a pause resets it"), R::NextWhipStep(1, 2.f), 0);
	TestTrue(TEXT("left swings the other way"), R::FireSwingPose(EPressureWeapon::ChainWhip, 0.22f, 1).Offset.Y * R::FireSwingPose(EPressureWeapon::ChainWhip, 0.22f, 0).Offset.Y < 0.f);
	TestTrue(TEXT("the backhand differs from both"), !R::FireSwingPose(EPressureWeapon::ChainWhip, 0.65f, 2).Offset.Equals(R::FireSwingPose(EPressureWeapon::ChainWhip, 0.65f, 0).Offset, 1.f));
	for (int32 i = 0; i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		const EPressureWeapon Each = static_cast<EPressureWeapon>(i);
		TestTrue(TEXT("every weapon shouts a different word when hot"), FString(R::HitWord(Each, 0)) != FString(R::HitWord(Each, 3)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalInspect, "Pressure.Arsenal.Inspect", ArsenalFlags)
bool FArsenalInspect::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	for (int32 i = 0; i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		const EPressureWeapon W = static_cast<EPressureWeapon>(i);
		bool bMoves = false;
		for (const float A : { 0.f, 1.f })
		{
			const R::FInspectPose P = R::InspectPose(W, A);
			TestTrue(TEXT("inspect starts and ends at rest"), P.Offset.IsNearlyZero(0.01f) && P.Rotation.Quaternion().AngularDistance(FQuat::Identity) < 0.01f
				&& P.Hand <= 0.f && P.HandOffset.IsNearlyZero(0.01f) && P.Lift <= 0.f); // the ball only shows with the hand up
		}
		for (float A = 0.f; A <= 1.f; A += 0.01f)
		{
			const R::FInspectPose P = R::InspectPose(W, A);
			bMoves |= !P.Offset.IsNearlyZero(0.5f) || P.Rotation.Quaternion().AngularDistance(FQuat::Identity) > 0.1f;
			if (P.Ball >= 0.f)
			{
				TestTrue(TEXT("the kusarigama ball stays near the crosshair"), R::InspectHandRest().Z + P.HandOffset.Z + P.Ball < 2.f); // 15% higher than before (Quinn 2026-12-13): up to the crosshair
			}
		}
		TestTrue(TEXT("every weapon has an inspect"), bMoves);
	}
	float Highest = 0.f;
	for (float A = 0.f; A <= 1.f; A += 0.01f) { Highest = FMath::Max(Highest, R::InspectPose(EPressureWeapon::ChainWhip, A).Ball); }
	TestTrue(TEXT("the ball is really tossed"), Highest > FPressureArsenalRules::InspectBallSeat + 5.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalNewWeapons, "Pressure.Arsenal.NewWeapons", ArsenalFlags)
bool FArsenalNewWeapons::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	using W = EPressureWeapon;
	// Tiers: the grenade launcher and stake gun are intermediates (earned picks), the reactor orb advanced, the cleaver basic.
	TestEqual(TEXT("grenade launcher is intermediate"), FPressureRules::Tier(W::GrenadeLauncher), 2);
	TestEqual(TEXT("stake gun is intermediate"), FPressureRules::Tier(W::StakeGun), 2);
	TestEqual(TEXT("the reactor orb is advanced"), FPressureRules::Tier(W::ReactorOrb), 6);
	TestEqual(TEXT("the trick cleaver is basic"), FPressureRules::Tier(W::TrickCleaver), 1);
	// Grenades: an arc, a bounce, a fuse; a smaller blast than the rocket's.
	TestTrue(TEXT("grenades go off on a fuse"), R::GrenadeFuse > 1.f && R::GrenadeFuse < 3.f);
	TestTrue(TEXT("and bounce, losing speed"), R::GrenadeBounciness > 0.f && R::GrenadeBounciness < 1.f);
	TestTrue(TEXT("a grenade's blast is smaller than a rocket's"), R::Spec(W::GrenadeLauncher).SplashRadius > 0.f
		&& R::Spec(W::GrenadeLauncher).SplashRadius < R::Spec(W::RocketArm).SplashRadius);
	TestTrue(TEXT("shot out of the air, it blasts wider"), R::ShotDetonationRadius > 1.f);
	// The stake: pins only with a wall close behind.
	TestTrue(TEXT("a wall right behind pins"), R::StakePins(true, 100.f));
	TestTrue(TEXT("up to 3 m behind"), R::StakePins(true, R::StakePinWallDistance));
	TestFalse(TEXT("further is a knockback"), R::StakePins(true, R::StakePinWallDistance + 1.f));
	TestFalse(TEXT("no wall, no pin"), R::StakePins(false, 0.f));
	TestTrue(TEXT("the stake is fast"), R::Spec(W::StakeGun).ProjectileSpeed > R::Spec(W::RocketArm).ProjectileSpeed);
	// The reactor orb: slow, and it zaps the nearest few in range.
	TestTrue(TEXT("the orb is slow"), R::Spec(W::ReactorOrb).ProjectileSpeed < 1000.f);
	TestTrue(TEXT("the orb's blast is the biggest"), R::Spec(W::ReactorOrb).SplashRadius > R::Spec(W::RocketArm).SplashRadius);
	const TArray<FVector> Enemies = { FVector(500, 0, 0), FVector(100, 0, 0), FVector(900, 0, 0), FVector(0, 300, 0), FVector(0, 0, 650) };
	const TArray<int32> Zapped = R::OrbZapTargets(FVector::ZeroVector, Enemies);
	TestEqual(TEXT("at most three at a time"), Zapped.Num(), R::OrbZapMax);
	TestTrue(TEXT("nearest first"), Zapped.Num() == 3 && Zapped[0] == 1 && Zapped[1] == 3 && Zapped[2] == 0);
	TestFalse(TEXT("never past its range"), Zapped.Contains(2));
	TestEqual(TEXT("nobody near, nobody zapped"), R::OrbZapTargets(FVector::ZeroVector, { FVector(5000, 0, 0) }).Num(), 0);
	TestTrue(TEXT("a zap stings; the blast is the real hit"), R::OrbZapDamageScale < 0.5f);
	// The trick cleaver's two forms.
	TestTrue(TEXT("the long form reaches further"), R::CleaverReach(true) > R::CleaverReach(false));
	TestTrue(TEXT("and swings slower"), R::CleaverInterval(true) > R::CleaverInterval(false)
		&& R::FireSwingTime(W::TrickCleaver, R::CleaverLong) > R::FireSwingTime(W::TrickCleaver, R::CleaverShort));
	TestEqual(TEXT("the short form's reach is its spec range"), R::CleaverReach(false), R::Spec(W::TrickCleaver).Range);
	TestEqual(TEXT("the long sweep slows you"), R::SwingSpeedScale(W::TrickCleaver, 0.5f, R::CleaverLong), 0.8f);
	TestEqual(TEXT("the short cleave does not"), R::SwingSpeedScale(W::TrickCleaver, 0.5f, R::CleaverShort), 1.f);
	for (const int32 Form : { R::CleaverShort, R::CleaverLong, R::CleaverFlip })
	{
		TestTrue(TEXT("every cleaver motion ends at rest"), R::FireSwingPose(W::TrickCleaver, 1.f, Form).Offset.IsNearlyZero(0.01f)
			&& R::FireSwingPose(W::TrickCleaver, 1.f, Form).Rotation.IsNearlyZero(0.01f));
	}
	TestTrue(TEXT("the flip differs from a cleave"), !R::FireSwingPose(W::TrickCleaver, 0.5f, R::CleaverFlip).Offset.Equals(R::FireSwingPose(W::TrickCleaver, 0.5f, R::CleaverShort).Offset, 1.f));
	TestTrue(TEXT("a transform can't be spammed"), R::CleaverTransformCooldown >= R::FireSwingTime(W::TrickCleaver, R::CleaverFlip));
	// Tricks: shooting your own grenade is a kill trick like the rocket's; the stake pin and cleaver flip are bonuses.
	TestTrue(TEXT("grenade shot is a kill trick"), FPressureRules::KillTrick(EPressureTrick::Grenade));
	// The shotgun's core eject (2026-12-17): a smaller blast than a grenade's, a shorter fuse, and a cheaper self-blast.
	TestTrue(TEXT("the core's blast is smaller than a grenade's"), R::CoreRadius > 0.f && R::CoreRadius < R::Spec(W::GrenadeLauncher).SplashRadius);
	TestTrue(TEXT("its fuse is shorter"), R::CoreFuse < R::GrenadeFuse);
	TestTrue(TEXT("it can't be spammed"), R::CoreCooldown >= 2.f);
	TestTrue(TEXT("a core jump costs less than a rocket jump"), R::CoreSelfSplash < R::Spec(W::RocketArm).SelfSplash);
	// Hit-stop: heavier blows freeze longer; light guns not at all.
	TestTrue(TEXT("the cleaver's long form stops longer than its short"), R::HitStopSeconds(W::TrickCleaver, R::CleaverLong) > R::HitStopSeconds(W::TrickCleaver, R::CleaverShort));
	TestTrue(TEXT("the greatsword stops longer than the whip"), R::HitStopSeconds(W::Greatsword) > R::HitStopSeconds(W::ChainWhip));
	TestTrue(TEXT("heavy guns stop briefly"), R::HitStopSeconds(W::SuperShotgun) > 0.f && R::HitStopSeconds(W::StakeGun) > 0.f && R::HitStopSeconds(W::Railcannon) > 0.f);
	TestEqual(TEXT("the rifle never stops"), R::HitStopSeconds(W::AssaultRifle), 0.f);
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i) { TestTrue(TEXT("every stop is short"), R::HitStopSeconds(static_cast<W>(i), R::CleaverLong) <= 0.12f); }
	TestFalse(TEXT("a pin is not"), FPressureRules::KillTrick(EPressureTrick::Pin));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalInspectFreeHandTest, "Pressure.Arsenal.InspectFreeHandHoldsTheWeapon", ArsenalFlags)
bool FArsenalInspectFreeHandTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	using W = EPressureWeapon;
	// Every weapon whose inspect brings the free hand up must give that hand somewhere on the weapon to hold (2026-12-19: it used
	// to reach a point in the air beside it). The kusarigama's hand tosses the ball instead.
	for (int32 i = 0; i < static_cast<int32>(W::Count); ++i)
	{
		const W Weapon = static_cast<W>(i);
		if (Weapon == W::ChainWhip || Weapon == W::Melee || Weapon == W::Grapple) { continue; }
		const bool bHandComesUp = R::InspectPose(Weapon, 0.5f).Hand > 0.5f;
		TestTrue(FString::Printf(TEXT("%s: a free hand that comes up has a grip on the weapon"), R::Spec(Weapon).Name),
			!bHandComesUp || R::InspectGrip(Weapon).HalfDepth > 0.f);
	}
	TestTrue(TEXT("two-handed weapons keep their support grip through the inspect"),
		R::InspectGrip(W::Railcannon).Point.Equals(R::SupportGrip(W::Railcannon).Point));
	TestEqual(TEXT("the coin inspect leaves the other hand down"), R::InspectPose(W::Coin, 0.5f).Hand, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalCoinThumbFlickTest, "Pressure.Arsenal.CoinThumbFlicksUpAndBack", ArsenalFlags)
bool FArsenalCoinThumbFlickTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	TestEqual(TEXT("at rest before the click"), R::CoinThumbLift(-0.1f), 0.f);
	TestEqual(TEXT("tucked at the click"), R::CoinThumbLift(0.f), 0.f);
	TestEqual(TEXT("fully up once it strikes the coin"), R::CoinThumbLift(R::CoinThumbUpTime), 1.f);
	const float Mid = R::CoinThumbLift(R::CoinThumbUpTime + R::CoinThumbBackTime * 0.5f);
	TestTrue(TEXT("on its way back down"), Mid > 0.f && Mid < 1.f);
	TestEqual(TEXT("back where it was"), R::CoinThumbLift(R::CoinThumbUpTime + R::CoinThumbBackTime + 0.01f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalKusaBallHandTest, "Pressure.Arsenal.KusaBallHandOpensToTossAndClosesToCatch", ArsenalFlags)
bool FArsenalKusaBallHandTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	using W = EPressureWeapon;
	// The ball is in the hand before the toss (A 0.2), at its highest at A 0.525, and caught again by A 0.8.
	TestEqual(TEXT("closed on the ball before the toss"), R::InspectPose(W::ChainWhip, 0.2f).HandClosed, 1.f);
	TestTrue(TEXT("open while the ball is at the top"), R::InspectPose(W::ChainWhip, 0.525f).HandClosed < 0.1f);
	TestEqual(TEXT("closed again once it is caught"), R::InspectPose(W::ChainWhip, 0.8f).HandClosed, 1.f);
	TestTrue(TEXT("an open hand is nearly flat"), R::KusaBallCurl(0.f) < 0.3f);
	TestTrue(TEXT("a closed hand cups the ball, past a plain grip"), R::KusaBallCurl(1.f) > 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArsenalCoinTwirlTest, "Pressure.Arsenal.CoinInspectTwirlsOnEdgeAndLandsFlat", ArsenalFlags)
bool FArsenalCoinTwirlTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	using W = EPressureWeapon;
	TestEqual(TEXT("stood on its edge mid-twirl"), R::InspectPose(W::Coin, 0.4f).Rotation.Roll, -90.0);
	TestEqual(TEXT("spun whole turns by the end"), R::InspectPose(W::Coin, 1.f).Rotation.Yaw, R::CoinTwirlTurns * 360.0);
	TestEqual(TEXT("lying flat again at the end"), R::InspectPose(W::Coin, 1.f).Rotation.Roll, 0.0);
	TestEqual(TEXT("no free hand"), R::InspectPose(W::Coin, 0.4f).Hand, 0.f);
	return true;
}

#endif
