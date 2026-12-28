// PRESSURE - the Gauntlets (2026-12-23, docs/plans/2026-12-23-gauntlets-design.md): numbers and pure rules, unit-tested.
//
// A pair of heavy fists, inspired by Doomfist, that decide where enemies go:
// - Primary: tap to shove; hold and let go to ram forward and drive the first enemy into a wall.
// - Alt fire: an uppercut, or a ground pound if you look down. The look at the click decides, and a move that is still
//   recovering does nothing: it never becomes the other one.
// Damage scales are shares of what your combo rank deals, like the greatsword's.

#pragma once

#include "CoreMinimal.h"

struct FPressureGauntletRules
{
	/** Also the FPressureArsenalRules::FireKeys / FireSwingTime variants. */
	enum class EMove : uint8 { Shove, Ram, Uppercut, Slam };

	static float Cooldown(EMove Move)
	{
		switch (Move)
		{
		case EMove::Ram:   return 4.f;
		case EMove::Shove: return 0.6f;
		default:           return 6.f;
		}
	}
	static constexpr float ServerSlack = 0.2f; // a little early is fine (latency)

	// ---------------------------------------------------------------- the push (primary)
	static constexpr float TapTime = 0.2f;    // let go sooner and it is a shove
	static constexpr float ChargeTime = 1.f;  // held this long: full
	static constexpr float ChargeSlack = 0.15f;
	/** 0 for a tap, 1 once held for ChargeTime. */
	static float Charge(float Held) { return FMath::Clamp((Held - TapTime) / (ChargeTime - TapTime), 0.f, 1.f); }
	static EMove PushMove(float Held, bool bRamReady) { return bRamReady && Held >= TapTime ? EMove::Ram : EMove::Shove; }
	/** The charge the server allows: what the owner claims, but no more than it saw them hold. */
	static float ServerCharge(float Claimed, float ServerHeld)
	{
		return FMath::IsFinite(Claimed) ? FMath::Clamp(Claimed, 0.f, Charge(ServerHeld + ChargeSlack)) : 0.f;
	}

	static constexpr float ShoveReach = 300.f;
	static constexpr float ShoveDamage = 0.8f;
	static constexpr float ShoveOut = 700.f;
	static constexpr float ShoveUp = 150.f;

	static constexpr float RamSpeed = 3000.f;
	static constexpr float RamRadius = 70.f;
	static constexpr float RamStopShort = 90.f; // you stop this far from their middle
	static constexpr float RamExitSpeed = 600.f; // forward speed you keep after a miss
	static constexpr float RamOut = 1500.f;
	static constexpr float RamUp = 250.f;
	static float RamDistance(float Charged) { return FMath::Lerp(400.f, 1000.f, FMath::Clamp(Charged, 0.f, 1.f)); }
	static float RamDamage(float Charged) { return FMath::Lerp(1.5f, 2.5f, FMath::Clamp(Charged, 0.f, 1.f)); }

	/** Upward speed for the next push of a ram you jumped in: the jump's own, never more than a jump gives, unless the ram climbs faster. */
	static double RamJumpRise(double PushUp, double CurrentUp, double JumpSpeed) { return FMath::Max(PushUp, FMath::Min(CurrentUp, JumpSpeed)); }

	// Driven into a wall: one more strike.
	static constexpr float WallWithin = 600.f;
	static constexpr float WallTime = 0.6f;
	static constexpr float WallReach = 80.f;
	static constexpr float WallDamage = 1.f;

	// ---------------------------------------------------------------- alt fire
	static constexpr float LookDownDegrees = 20.f;
	/** Looking clearly down is the ground pound; anything else, level included, the uppercut. */
	static EMove AltMove(const FVector& Aim)
	{
		return Aim.GetSafeNormal().Z < -FMath::Sin(FMath::DegreesToRadians(LookDownDegrees)) ? EMove::Slam : EMove::Uppercut;
	}

	static constexpr float UppercutReach = 300.f;
	static constexpr float UppercutRise = 450.f;
	static constexpr float UppercutDamage = 1.5f;
	/** The speed up that rises UppercutRise under Gravity (cm/s2, positive). */
	static float UppercutLift(float Gravity) { return FMath::Sqrt(2.f * FMath::Max(Gravity, 0.f) * UppercutRise); }

	static constexpr float SlamHopSpeed = 400.f; // (350 before the heavier gravity of 2026-12-27) off the ground first, so there is something to come down from
	static constexpr float SlamHopTime = 0.25f;
	static constexpr float SlamSpeed = 3000.f;
	static constexpr float SlamMaxTime = 1.5f;   // no floor by then: it just ends
	static constexpr float SlamMinDegrees = 45.f;
	static constexpr float SlamFullFall = 800.f;
	static constexpr float SlamHalfHeight = 200.f; // enemies this far above or below the landing are missed
	static constexpr float SlamPop = 400.f;
	/** Where the dive goes: the aim, but at least SlamMinDegrees down, so a shallow look is not a long flight. */
	static FVector SlamDir(const FVector& Aim)
	{
		const FRotator Look = Aim.Rotation();
		return FRotator(FMath::Min<double>(FRotator::NormalizeAxis(Look.Pitch), -SlamMinDegrees), Look.Yaw, 0.0).Vector();
	}
	static float SlamRadius(float Fall) { return FMath::Lerp(300.f, 600.f, FMath::Clamp(Fall / SlamFullFall, 0.f, 1.f)); }
	static float SlamDamage(float Fall) { return FMath::Lerp(1.f, 2.5f, FMath::Clamp(Fall / SlamFullFall, 0.f, 1.f)); }
	/** Share of the damage at Dist from the landing: all of it in the middle, half at the edge, none past it. */
	static float SlamFalloff(float Dist, float Radius) { return Dist > Radius ? 0.f : FMath::Lerp(1.f, 0.5f, FMath::Clamp(Dist / FMath::Max(Radius, 1.f), 0.f, 1.f)); }
};
