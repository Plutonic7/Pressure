// PRESSURE - how a landed hit feels (2026-12-27): its sound by weight and rank, the kick and shake of a melee hit, the
// flinch of whoever was hit, how a killed body flies, and the Freeze Ray's shatter. Pure rules, unit-tested
// (Tests/PressureHitFeelTest.cpp). Only the shatter changes damage; the rest is for looks and sound.

#pragma once

#include "CoreMinimal.h"
#include "Combat/PressureChill.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureGauntlets.h"
#include "Weapons/PressureGreatsword.h"

struct FPressureHitFeelRules
{
	// ---------------------------------------------------------------- weight
	/** A slow, big hit: the low sound, a strong flinch, and it shatters the frozen. Scale is the strike's share of a full hit,
	 *  so a Sawed-Off from across the room or the orb's small zaps stay light. */
	static bool IsHeavy(EPressureWeapon W, float Scale = 1.f)
	{
		switch (W)
		{
		case EPressureWeapon::HandCannon: case EPressureWeapon::Shotgun: case EPressureWeapon::SuperShotgun: case EPressureWeapon::SawedOff:
		case EPressureWeapon::SniperRifle: case EPressureWeapon::Railcannon: case EPressureWeapon::RocketArm: case EPressureWeapon::GrenadeLauncher:
		case EPressureWeapon::StakeGun: case EPressureWeapon::ReactorOrb: case EPressureWeapon::Axe: case EPressureWeapon::Greatsword:
		case EPressureWeapon::TrickCleaver: case EPressureWeapon::Gauntlets:
			return Scale >= HeavyScale;
		default:
			return false;
		}
	}
	static constexpr float HeavyScale = 0.5f;

	// ---------------------------------------------------------------- sound
	/** The hit sound climbs this much per combo rank. */
	static constexpr float PitchPerRank = 0.05f;
	static float HitPitch(int32 Rank) { return 1.f + PitchPerRank * FMath::Clamp(Rank, 0, 6); }
	/** Hits this close together make one sound, unless the later one is the bigger. */
	static constexpr float SoundGap = 0.03f;
	static bool PlaysSound(int32 Level, int32 LastLevel, float SinceLast) { return SinceLast >= SoundGap || Level > LastLevel; }

	// ---------------------------------------------------------------- your view when a melee hit lands
	static float ContactTrauma(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::Greatsword:   return 0.32f;
		case EPressureWeapon::Gauntlets:    return 0.28f;
		case EPressureWeapon::TrickCleaver: return 0.22f;
		case EPressureWeapon::Melee:        return 0.15f;
		default:                            return 0.12f;
		}
	}
	/** Degrees the view is knocked the way the blade travels (pitch up, yaw right and roll right are positive). */
	static FRotator Kick(EPressureWeapon W, int32 Variant)
	{
		using G = FPressureGreatswordRules;
		using EMove = FPressureGauntletRules::EMove;
		switch (W)
		{
		case EPressureWeapon::Greatsword:
			return Variant == G::SlashMove ? FRotator(-0.3f, -1.4f, -0.8f) // right to left
				: Variant == G::BackslashMove ? FRotator(-0.3f, 1.4f, 0.8f)
				: Variant == G::StabMove ? FRotator(1.2f, 0.f, 0.f) : FRotator(0.f, -0.7f, 0.f);
		case EPressureWeapon::TrickCleaver:
			return Variant == FPressureArsenalRules::CleaverLong ? FRotator(-0.4f, -1.1f, -0.6f) : FRotator(-1.1f, 0.f, 0.f);
		case EPressureWeapon::Gauntlets:
			return Variant == static_cast<int32>(EMove::Uppercut) ? FRotator(1.4f, 0.f, 0.f)
				: Variant == static_cast<int32>(EMove::Slam) ? FRotator(-1.4f, 0.f, 0.f) : FRotator(0.9f, 0.f, 0.f);
		case EPressureWeapon::ChainWhip: return Variant == 1 ? FRotator(0.f, 0.4f, 0.f) : Variant == 2 ? FRotator(-0.4f, 0.f, 0.f) : FRotator(0.f, -0.4f, 0.f);
		case EPressureWeapon::Melee:     return FRotator(0.6f, 0.f, 0.f);
		default:                         return FRotator::ZeroRotator;
		}
	}

	/** Seconds your swing (or the gun in your hands) freezes as a hit lands: longer for a shatter, longest for a kill. */
	static constexpr float KillPause = 1.6f;
	static constexpr float ShatterPause = 1.35f;
	static constexpr float MaxPause = 0.17f;
	static float HitPause(EPressureWeapon W, int32 Variant, bool bKill, bool bShatter)
	{
		float Pause = FPressureArsenalRules::HitStopSeconds(W, Variant);
		if (Pause <= 0.f && (bKill || bShatter) && IsHeavy(W)) { Pause = 0.04f; } // the heavy guns with none of their own
		return FMath::Min(Pause * (bKill ? KillPause : bShatter ? ShatterPause : 1.f), MaxPause);
	}

	// ---------------------------------------------------------------- a killed body
	/** The velocity (cm/s) a killing blow throws the body at, along Dir. */
	static FVector DeathThrow(EPressureWeapon W, const FVector& Dir)
	{
		struct FThrow { float Speed; float Up; };
		const FThrow T = [W]() -> FThrow
		{
			switch (W)
			{
			case EPressureWeapon::StakeGun:        return { 2200.f, 150.f }; // carried off on the stake
			case EPressureWeapon::SawedOff:        return { 1400.f, 350.f };
			case EPressureWeapon::SuperShotgun:    return { 1300.f, 350.f };
			case EPressureWeapon::Gauntlets:       return { 1300.f, 400.f };
			case EPressureWeapon::Railcannon:      return { 1100.f, 200.f };
			case EPressureWeapon::ReactorOrb:      return { 1100.f, 700.f };
			case EPressureWeapon::Shotgun:         return { 1000.f, 300.f };
			case EPressureWeapon::Greatsword:      return { 1000.f, 300.f };
			case EPressureWeapon::RocketArm: case EPressureWeapon::GrenadeLauncher: return { 900.f, 600.f };
			case EPressureWeapon::SniperRifle:     return { 900.f, 150.f };
			case EPressureWeapon::Axe: case EPressureWeapon::TrickCleaver: return { 800.f, 250.f };
			case EPressureWeapon::HandCannon:      return { 700.f, 200.f };
			default:                               return { 350.f, 100.f };
			}
		}();
		const FVector D = Dir.GetSafeNormal();
		return FVector(D.X, D.Y, FMath::Max(D.Z, 0.0)) * T.Speed + FVector(0.f, 0.f, T.Up); // never into the floor
	}
	/** Which way a greatsword swing flings its victim: with the blade (Right is the attacker's), a little forward. */
	static FVector SwordFling(int32 Move, const FVector& Dir, const FVector& Right)
	{
		const float Side = Move == FPressureGreatswordRules::SlashMove ? -1.f : Move == FPressureGreatswordRules::BackslashMove ? 1.f : 0.f;
		return (Dir * (Side == 0.f ? 1.f : 0.4f) + Right * Side).GetSafeNormal();
	}

	// ---------------------------------------------------------------- shatter
	/** A heavy hit on someone at full Chill breaks the ice: this much of its damage, and their Chill is gone. */
	static constexpr float ShatterDamage = 2.f;
	static bool Shatters(float Chill, bool bHeavy) { return bHeavy && Chill >= FPressureChillRules::Max; }
};

/** The view's knock from a melee hit, a shot, a blast or a wound: up to it within a few frames, then back. */
struct FPressureViewKick
{
	FRotator Target = FRotator::ZeroRotator;
	FRotator Shown = FRotator::ZeroRotator;

	float TargetBack = 0.f; // cm the eye is pushed back
	float Back = 0.f;
	float SettleRate = Settle;

	static float Size(const FRotator& R) { return FMath::Sqrt(FMath::Square(R.Pitch) + FMath::Square(R.Yaw) + FMath::Square(R.Roll)); }
	/** Replaces what is left of the last one, so one swing through three bodies kicks once; a smaller one never cuts a bigger one short. */
	void Add(const FRotator& Kick, float InBack = 0.f, float InSettle = Settle)
	{
		if (Size(Kick) < Size(Target)) { return; }
		Target = Kick;
		TargetBack = InBack;
		SettleRate = InSettle;
	}
	void Tick(float DeltaSeconds)
	{
		if (Target.IsZero() && Shown.IsZero()) { return; }
		const float Keep = FMath::Exp(-SettleRate * DeltaSeconds);
		const float Reach = 1.f - FMath::Exp(-Rise * DeltaSeconds);
		Target *= Keep;
		TargetBack *= Keep;
		Shown = Shown + (Target - Shown) * Reach;
		Back += (TargetBack - Back) * Reach;
		if (Target.IsNearlyZero(0.01f) && Shown.IsNearlyZero(0.01f)) { Target = Shown = FRotator::ZeroRotator; TargetBack = Back = 0.f; }
	}
	static constexpr float Settle = 10.f; // per second
	static constexpr float Rise = 45.f;
};

/** A body jerked away from a hit, for looks only: hit detection uses the capsule, which does not move. */
struct FPressureFlinch
{
	/** Which way (world, flat) and how many degrees the body leans. */
	FVector2D Lean = FVector2D::ZeroVector;

	static float Degrees(bool bHeavy) { return bHeavy ? 14.f : 3.f; }
	static float MaxDegrees(bool bHeavy) { return bHeavy ? 18.f : 7.f; }
	static constexpr float Settle = 9.f; // per second

	bool IsActive() const { return !Lean.IsZero(); }
	void Add(const FVector& Dir, bool bHeavy)
	{
		const FVector2D Flat = FVector2D(Dir.X, Dir.Y).GetSafeNormal();
		const double Most = FMath::Max<double>(Lean.Size(), MaxDegrees(bHeavy)); // a light hit never shortens a heavy flinch
		Lean = (Lean + Flat * Degrees(bHeavy)).GetClampedToMaxSize(Most);
	}
	void Tick(float DeltaSeconds)
	{
		Lean *= FMath::Exp(-Settle * DeltaSeconds);
		if (Lean.SizeSquared() < 0.01) { Lean = FVector2D::ZeroVector; }
	}
	/** The turn, in world space, that tips something upright the way it leans. */
	FQuat Turn() const
	{
		const FVector Way(Lean.X, Lean.Y, 0.f);
		return IsActive() ? FQuat(FVector::CrossProduct(FVector::UpVector, Way.GetSafeNormal()), FMath::DegreesToRadians(Lean.Size())) : FQuat::Identity;
	}
};
