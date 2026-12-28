// PRESSURE - the coin (2026-12-27, Quinn): ULTRAKILL's Marksman coin as a weapon of its own. Switching to its slot throws one at
// once, and so does each press of the slot key or click after that. Shot in the air by a single-shot hitscan gun, it bends the
// shot to the next coin, then to an enemy. Pure rules, unit-tested (Tests/PressureCoinTest.cpp).
//
// From ULTRAKILL (ultrakill.wiki.gg/wiki/Revolver): four coins, one back every 4 s; it carries your momentum; any hitscan can hit
// it, a held beam cannot; +1 hit of damage per coin; a shot at the top of its arc or 2 s after the throw splits in two; it is dead
// once it lands and gone after 5 s; a punch from the top of its arc on sends it to an enemy. The throw's speeds and the reach
// are Claude's: the wiki gives none, and here you need the time to change weapons.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/PressureArsenal.h"

struct FPressureCoinRules
{
	static constexpr float RefillTime = 4.f;       // seconds for one coin to come back, one at a time
	static constexpr float ForwardSpeed = 800.f;   // cm/s along your aim
	static constexpr float UpSpeed = 700.f;        // cm/s on top of that
	static constexpr float Gravity = 1470.f;       // cm/s2: level aim peaks after about half a second
	static constexpr float MaxAge = 5.f;           // seconds before a coin still in the air vanishes
	static constexpr float HitReach = 45.f;        // cm a shot may pass from its middle
	static constexpr float DamagePerCoin = 1.f;    // hits added by each coin on the way
	static constexpr float SplitWindow = 0.07f;    // seconds either side of the top of the arc
	static constexpr float LateSplitAge = 2.f;     // seconds after the throw from which every shot splits
	static constexpr float SeekRange = 10000.f;    // cm to the next coin or enemy
	static constexpr float ExplosiveRange = 10000.f; // cm to your own rocket, grenade or orb
	static constexpr float PunchReach = 300.f;     // cm from your eyes
	static constexpr float PunchCone = 0.5f;       // cosine: within 60 degrees of your aim
	static constexpr float PunchLift = 130.f;      // cm above whoever it hit, where it bounces up again
	static constexpr float MaxRewind = 0.25f;      // seconds of lag made up for

	/** Guns that shoot coins: one instant bullet a shot. Not the shotguns or the flame arm (many pellets), nor the held beams. */
	static bool ShootsCoins(EPressureWeapon W)
	{
		if (W >= EPressureWeapon::Count) { return false; }
		const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
		return Spec.Mode == EPressureFireMode::Hitscan && Spec.Pellets == 1;
	}

	/** How it leaves your hand: along your aim and up, plus all of your own speed. */
	static FVector ThrowVelocity(const FVector& Aim, const FVector& Own) { return Aim.GetSafeNormal() * ForwardSpeed + FVector(0.0, 0.0, UpSpeed) + Own; }

	/** Where a coin now at At was Seconds ago, on its way through the air: what a lagging shooter was aiming at. */
	static FVector Rewound(const FVector& At, const FVector& Velocity, float Seconds)
	{
		return At - Velocity * Seconds - FVector(0.0, 0.0, 0.5 * Gravity * Seconds * Seconds);
	}

	/** True when a shot now splits in two. UpwardSpeed: the coin's; 0 at the top of its arc. */
	static bool Splits(float UpwardSpeed, float Age) { return Age >= LateSplitAge || FMath::Abs(UpwardSpeed) <= Gravity * SplitWindow; }

	/** It can be punched from the top of its arc on. */
	static bool CanPunch(float UpwardSpeed) { return UpwardSpeed <= Gravity * SplitWindow; }

	/** A shot's share of a full hit after Coins coins. */
	static float DamageScale(float GunScale, int32 Coins) { return GunScale + DamagePerCoin * FMath::Max(0, Coins); }

	/** How far along Dir (unit) the shot is when it passes a coin at Coin, or -1 if it misses. */
	static float HitDistance(const FVector& Origin, const FVector& Dir, float Range, const FVector& Coin)
	{
		const float Along = FVector::DotProduct(Coin - Origin, Dir);
		return Along > 0.f && Along <= Range && FVector::DistSquared(Origin + Dir * Along, Coin) <= FMath::Square(HitReach) ? Along : -1.f;
	}

	/** One step of the refill: true when a coin comes back now. NextAt is 0 while the hand is full. */
	static bool Refill(int32 Coins, int32 Max, float Now, float& NextAt)
	{
		if (Coins >= Max) { NextAt = 0.f; return false; }
		if (NextAt <= 0.f) { NextAt = Now + RefillTime; return false; }
		if (Now < NextAt) { return false; }
		NextAt = Coins + 1 < Max ? NextAt + RefillTime : 0.f;
		return true;
	}
};
