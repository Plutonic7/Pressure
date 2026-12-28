// PRESSURE - the weapon table and charge rules.

#include "PressureArsenal.h"

const FPressureWeaponSpec& FPressureArsenalRules::Spec(EPressureWeapon W)
{
	using M = EPressureFireMode;
	// Starting numbers; all tuning. Damage comes from the attacker's combo rank (Combat/PressureRules.h).
	static const FPressureWeaponSpec Specs[] = {
		// name                   short          mode          pel spread every  range    pierce press  ch  up    self  radius  speed  damage combo
		// The assault rifle and lightning gun fire while held; their damage per shot is cut so they deal about what the Saw did per second (one hit / 0.3 s).
		// Each rifle bullet also charges the combo meter about a third as much (Quinn 2026-12-16), so 9 a second fill it like the Saw's 3 did.
		{ TEXT("ASSAULT RIFLE"),   TEXT("RIFL"), M::Hitscan,     1, 1.2f, 0.11f, 10000.f, false, false, 0, 0.f,   0.f,   0.f,     0.f, 0.33f, 0.35f },
		{ TEXT("HAND CANNON"),     TEXT("HAND"), M::Hitscan,     1,  0.f,  0.8f, 10000.f, true,   true, 0, 0.f,   0.f,   0.f,     0.f }, // spread: PressureHandCannon.h
		{ TEXT("SHOTGUN"),         TEXT("SHOT"), M::Hitscan,    10,  6.f,  0.9f,  3000.f, false,  true, 0, 0.f,   0.f,   0.f,     0.f },
		// Doom Eternal's (2026-12-20): both barrels at once in a flat oval (FPressureSuperShotgunRules), then a break-open reload, about 1.05 s a shot.
		// Pellets and spread here describe that pattern; the right click is the meat hook (Weapons/PressureMeatHook.h).
		{ TEXT("SUPER SHOTGUN"),   TEXT("SUPR"), M::Hitscan,    16,  6.f, 1.05f,  3000.f, false, false, 0, 0.f,   0.f,   0.f,     0.f },
		{ TEXT("NAILGUN"),         TEXT("NAIL"), M::Burst,       5, 1.5f,   2.f, 10000.f, false, true,  0, 0.f,   0.f,   0.f,  6000.f },
		{ TEXT("ROCKET ARM"),      TEXT("RCKT"), M::Projectile,  1,  0.f,   2.f, 10000.f, false, false, 0, 0.f,  60.f, 350.f,  3000.f },
		{ TEXT("RAILCANNON"),      TEXT("RAIL"), M::Hitscan,     1,  0.f,   6.f, 20000.f, true,  false, 1, 0.6f,  0.f,   0.f,     0.f },
		{ TEXT("THROWING KNIVES"), TEXT("KNIF"), M::Projectile,  1,  0.f,  0.35f, 10000.f, false, true,  0, 0.f,   0.f,   0.f,  5000.f },
		{ TEXT("KUSARIGAMA"),     TEXT("KUSA"), M::Melee,       1,  0.f,  0.28f,  500.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		{ TEXT("FLAME ARM"),       TEXT("FLAM"), M::Hitscan,     8, 14.f,  0.2f,   500.f, false,  true, 0, 0.f,   0.f,   0.f,     0.f },
		{ TEXT("AXE"),             TEXT("AXE"),  M::Axe,         1,  0.f,   2.f, 10000.f, false, true,  0, 0.f,   0.f,   0.f,  2600.f },
		// 2026-12-27: thrown (APressureCoin) and then shot with another gun; four, refilled by time alone (FPressureCoinRules).
		{ TEXT("COIN"),            TEXT("COIN"), M::Coin,        1,  0.f, 0.15f, 10000.f, false, true,  4, 0.f,   0.f,   0.f,   800.f },
		{ TEXT("GREATSWORD"),      TEXT("SWRD"), M::Melee,       1,  0.f,  0.5f,   430.f, false, false, 0, 0.f,   0.f,   0.f,     0.f },
		{ TEXT("MELEE"),           TEXT("MELE"), M::Melee,       1,  0.f, 0.5f,    250.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		// A weapon in its own slot since 2026-12-20: the attack button fires it (and lets go). The firing is the movement
		// component's grapple; Interval and Range here only repeat its GrappleCooldown and GrappleRange for the LOADOUT card.
		{ TEXT("GRAPPLE"),         TEXT("HOOK"), M::None,        0,  0.f,   6.f,  2200.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		// Quake's lightning gun: a held beam, about 19 m long (Quake's 768 units), 20 ticks a second.
		{ TEXT("LIGHTNING GUN"),   TEXT("BOLT"), M::Beam,        1,  0.f, 0.05f,  1900.f, false, false, 0, 0.f,   0.f,   0.f,     0.f, 0.15f },
		// 2026-12-16. Grenades arc and bounce (GrenadeFuse); a smaller blast than the rocket's, but they go round corners.
		{ TEXT("GRENADE LAUNCHER"),TEXT("GREN"), M::Projectile,  1,  0.f,   2.f, 10000.f, false, false, 0, 0.f,  50.f, 300.f,  2200.f },
		// A fast heavy stake: knockback, and a pin to a wall close behind (StakePins).
		{ TEXT("STAKE GUN"),       TEXT("STAK"), M::Projectile,  1,  0.f,   2.f, 10000.f, false, false, 0, 0.f,   0.f,   0.f,  7000.f },
		// The BFG: one charge, a short wind-up, a slow orb that zaps those near it (OrbZap*) and a huge blast.
		{ TEXT("REACTOR ORB"),     TEXT("ORB"),  M::Projectile,  1,  0.f,   6.f, 10000.f, false, false, 1, 0.4f, 80.f, 450.f,   900.f },
		// Short form numbers; the long form's reach and pace come from CleaverReach / CleaverInterval.
		{ TEXT("TRICK CLEAVER"),   TEXT("TRIK"), M::Melee,       1,  0.f,  0.4f,   250.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		// 2026-12-20. A wide, short blast: each victim's damage is scaled by distance (FPressureSawedOffRules::DamageScale,
		// 2.5x a normal hit within 2.5 m, 0.2x past 9 m), and every shot shoves you back along your aim.
		{ TEXT("SAWED-OFF"),       TEXT("SAWD"), M::Hitscan,    12,  9.f, 0.85f,  1200.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		// 2026-12-20. Thrown, not fired: APressureBoneDie (Range is only the card's rough reach). Odd face: you swap places with it.
		{ TEXT("BONE DIE"),        TEXT("DICE"), M::Projectile,  1,  0.f,  3.0f,  2500.f, false, true,  0, 0.f,   0.f,   0.f,  1400.f },
		// 2026-12-20. Spread and damage come from the scope (FPressureSniperRules): straight and 2.5x raised, a 4 degree cone from the hip.
		{ TEXT("SNIPER RIFLE"),    TEXT("SNPR"), M::Hitscan,     1,  0.f,  1.3f, 20000.f, true,  true,  0, 0.f,   0.f,   0.f,     0.f },
		// 2026-12-20. Thrown by UPressureChainHookComponent, not the fire modes; Interval and Range mirror its recharge and reach for the card.
		{ TEXT("CHAIN HOOK"),      TEXT("HOOK"), M::None,        0,  0.f,  6.f,   2000.f, false, true,  0, 0.f,   0.f,   0.f,     0.f },
		// 2026-12-21. Belt-fed: held down it fires 12.5 rounds a second, looser than the rifle and a little harder per second
		// (0.28 x 12.5 = 3.5 hits' worth, the rifle's 0.33 x 9 = 3). Each round charges the combo meter as the rifle's do.
		{ TEXT("MACHINE GUN"),     TEXT("MGUN"), M::Hitscan,     1, 2.5f, 0.08f, 10000.f, false, false, 0, 0.f,   0.f,   0.f,     0.f, 0.28f, 0.3f },
		// 2026-12-21. A held beam like the lightning gun's, 12 m long: a little damage, Chill on whoever it hits and ice where it
		// lands on a floor. Half the combo per hit, since an Intermediate scores double: it charges the meter like the lightning gun.
		{ TEXT("FREEZE RAY"),      TEXT("FRZE"), M::Beam,        1,  0.f, 0.05f,  1200.f, false, false, 0, 0.f,   0.f,   0.f,     0.f, 0.1f, 0.5f },
		// 2026-12-23. Interval and Range are the shove's; the ram, uppercut and ground pound keep their own time (FPressureGauntletRules).
		{ TEXT("GAUNTLETS"),       TEXT("FIST"), M::Melee,       1,  0.f,  0.6f,   300.f, false, false, 0, 0.f,   0.f,   0.f,     0.f },
	};
	static_assert(UE_ARRAY_COUNT(Specs) == static_cast<int32>(EPressureWeapon::Count), "one spec per weapon");
	return Specs[FMath::Min(static_cast<int32>(W), static_cast<int32>(EPressureWeapon::Count) - 1)];
}

bool FPressureCharges::TrySpend(EPressureWeapon W)
{
	if (FPressureArsenalRules::Spec(W).MaxCharges == 0)
	{
		return true;
	}
	int32& N = Left[static_cast<int32>(W)];
	if (N <= 0)
	{
		return false;
	}
	--N;
	return true;
}

void FPressureCharges::AddOne(EPressureWeapon W)
{
	int32& N = Left[static_cast<int32>(W)];
	N = FMath::Min(N + 1, FPressureArsenalRules::Spec(W).MaxCharges);
}

void FPressureCharges::AddToAll()
{
	for (int32 i = 0; i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		if (static_cast<EPressureWeapon>(i) != EPressureWeapon::Coin) { AddOne(static_cast<EPressureWeapon>(i)); } // coins come back with time alone
	}
}

void FPressureCharges::AddDamage(float Dealt)
{
	for (DamageBank += FMath::Max(0.f, Dealt); DamageBank >= FPressureArsenalRules::DamagePerCharge; DamageBank -= FPressureArsenalRules::DamagePerCharge)
	{
		AddToAll();
	}
}

void FPressureCharges::OnKill(bool bStyleRankSOrHigher, bool bRifleKill)
{
	if (bRifleKill)
	{
		RefillAll();
	}
	else if (bStyleRankSOrHigher)
	{
		AddToAll();
	}
}

void FPressureCharges::RefillAll()
{
	for (int32 i = 0; i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		Left[i] = FPressureArsenalRules::Spec(static_cast<EPressureWeapon>(i)).MaxCharges;
	}
}
