// PRESSURE - the greatsword (advanced weapon, slot 7): numbers and pure rules, unit-tested.
//
// Quinn 2026-12-21: "make it work the exact same as vendetta from overwatch", without her sword throw (Soaring Slice) and
// her block (Warding Stance, and Projected Edge, which only fires from it). So:
// - Primary (Palatine Fang): two horizontal swings, then a third attack. Hold it to keep attacking. The third is not hers: Quinn
//   swapped her overhead for a dash forward with a stab (2026-12-21, after playing it).
// - Alt fire (Whirlwind Dash): a flat rush, then you spin where you steer for as long as you hold it, 3 s at most. It cuts everyone you
//   pass, once each.
// Two versions made that day were combined on 2026-12-22 (Quinn): the swings and the body's spin of one, the shorter stab and
// the held whirlwind of the other. Her Onslaught (faster with every hit) was in the first and was taken out then.
// Her ultimate is not here: Pressure has no ultimates (taken out 2026-12-20).
//
// The swings' numbers are hers from the Overwatch wiki (overwatch.weirdgloop.org/w/Vendetta, read 2026-12-21, 5v5 values), 1 m = 100 cm.
// The rest is ours, scaled to Pressure's arenas. Damage is relative: a swing deals what your combo rank deals, like every weapon
// here, and the other attacks keep her ratios to it.

#pragma once

#include "CoreMinimal.h"

struct FPressureGreatswordRules
{
	/** FPressureArsenalRules::FireKeys / FireSwingTime variants for the greatsword: the string's steps, then the whirlwind. */
	enum { SlashMove = 0, BackslashMove = 1, StabMove = 2, WhirlwindMove = 3 };

	// ---------------------------------------------------------------- the string (primary): swing, swing, stab
	struct FAttack
	{
		float Startup;  // before the blade can hit
		float Active;   // the blade hits for this long, following your aim
		float Recovery; // after that, before the next attack
		float Reach;
		float DamageScale;
		float Cycle() const { return Startup + Active + Recovery; }
	};
	static constexpr int32 StringLength = 3;
	// The stab (ours): a dash the way you look, along the floor if you stand on it and look down. It ends in the first enemy.
	static constexpr float StabRange = 550.f; // 1100 before 2026-12-21
	static constexpr float StabTime = 0.175f;
	static constexpr float StabRadius = 70.f;
	static constexpr float StabStopShort = 90.f;  // you stop this far from their middle, blade in them
	static constexpr float StabExitSpeed = 600.f; // forward speed you keep after a miss
	static constexpr float SwingDamage = 45.f; // hers; only the ratios below are used
	static const FAttack& Attack(int32 Step)
	{
		static const FAttack Attacks[] = {
			{ 0.2f,  0.2f,  0.1f, 430.f, 1.f },
			{ 0.1f,  0.2f,  0.1f, 430.f, 1.f },
			{ 0.2f,  StabTime, 0.4f, StabRange, 120.f / SwingDamage }, // the stab: her overhead's damage, our timing
		};
		return Attacks[FMath::Clamp(Step, 0, StringLength - 1)];
	}
	static constexpr float StringWindow = 0.9f; // attack again within this of the last one ending to go on; later starts over
	/** The step after Previous when its attack ended SinceEnd seconds ago (negative: not over yet). */
	static int32 NextStep(int32 Previous, float SinceEnd)
	{
		return SinceEnd < StringWindow ? (Previous + 1) % StringLength : 0;
	}
	static bool IsStab(int32 Step) { return Step == StabMove; }

	// A swing's shape (ours: the wiki gives reach only).
	static constexpr float SwingHalfAngle = 60.f;   // degrees to each side of your aim
	static constexpr float SwingHalfHeight = 150.f; // cm above and below your aim, to the middle of the body
	static constexpr float BodyRadius = 55.f;
	/** Whether a swing passes through a body whose middle is at Local, seen from your eyes (X along the aim, Y right, Z up). Reach is checked apart. */
	static bool InArc(const FVector& Local)
	{
		return Local.X > -BodyRadius && FMath::Abs(Local.Z) <= SwingHalfHeight
			&& FMath::Abs(Local.Y) <= FMath::Max(Local.X, 0.0) * FMath::Tan(FMath::DegreesToRadians(SwingHalfAngle)) + BodyRadius;
	}

	// ---------------------------------------------------------------- the whirlwind (alt fire)
	static constexpr float WhirlwindDistance = 900.f;
	static constexpr float WhirlwindTime = 0.5f;          // the opening rush
	static constexpr float WhirlwindMaxTime = 3.f;        // you spin while alt fire is held, at most this long
	static constexpr float WhirlwindRingEvery = 0.5f;     // the ring is drawn again this often
	static constexpr float WhirlwindRadius = 350.f;       // from your path: nobody further is cut
	static constexpr float WhirlwindFullDamageTo = 200.f; // full damage this close to your path, falling to Min at the radius
	static constexpr float WhirlwindMinDamage = 0.5f;
	static constexpr float WhirlwindKnock = 500.f;        // outward from your path, plus a little up
	static constexpr float WhirlwindKnockUp = 200.f;
	static constexpr float WhirlwindCooldown = 8.f;

	/** The whirlwind ends when you let go, or by itself after WhirlwindMaxTime. */
	static bool IsWhirlwindOver(float Elapsed, bool bHeld) { return !bHeld || Elapsed >= WhirlwindMaxTime; }
	/** The swing pose's alpha while spinning: past the wind-up it goes round the one full turn in the keys (0.1 to 0.6). */
	static float WhirlwindPoseAlpha(float Alpha) { return Alpha < 0.1f ? Alpha : 0.1f + FMath::Fmod(Alpha - 0.1f, 0.5f); }

	/** The whirlwind rushes flat: the aim with its pitch taken out (forward if you look straight up or down). */
	static FVector WhirlwindDir(const FVector& Aim, const FVector& Forward)
	{
		const FVector Out = Flat(Aim);
		return Out.IsNearlyZero() ? Flat(Forward) : Out;
	}
	/** Damage scale for a victim this far from your path; 0 = not cut. */
	static float WhirlwindDamageScale(float DistanceFromPath)
	{
		if (DistanceFromPath > WhirlwindRadius) { return 0.f; }
		if (DistanceFromPath <= WhirlwindFullDamageTo) { return 1.f; }
		const float T = (DistanceFromPath - WhirlwindFullDamageTo) / (WhirlwindRadius - WhirlwindFullDamageTo);
		return FMath::Lerp(1.f, WhirlwindMinDamage, T);
	}
	/** A cut victim is thrown out from the nearest point on your path, and a little up. Straight ahead if they stand on it. */
	static FVector WhirlwindKnockVelocity(const FVector& Victim, const FVector& PathStart, const FVector& PathEnd)
	{
		const FVector Nearest = FMath::ClosestPointOnSegment(Victim, PathStart, PathEnd);
		FVector Out = Flat(Victim - Nearest);
		if (Out.IsNearlyZero()) { Out = Flat(PathEnd - PathStart); }
		return Out * WhirlwindKnock + FVector::UpVector * WhirlwindKnockUp;
	}

	// The spin everyone sees (ours): your body winds back as you set off, turns with the sword held out for as long as
	// you hold it, then half a turn or more carries it round to face forward again.
	static constexpr float SpinRate = 1200.f; // degrees a second
	static constexpr float SpinWindBack = 50.f;
	static constexpr float SpinWindUp = 0.1f;
	static constexpr float SpinFinishTime = 0.35f;
	/** Degrees the body is turned Since seconds after the start, when it stopped at StoppedAt (later than Since: not yet). */
	static float WhirlwindSpin(float Since, float StoppedAt)
	{
		auto Turning = [](float T)
		{
			return T < SpinWindUp ? -SpinWindBack * FMath::SmoothStep(0.f, SpinWindUp, T) : SpinRate * (T - SpinWindUp) - SpinWindBack;
		};
		if (Since <= StoppedAt) { return Turning(FMath::Max(Since, 0.f)); }
		const float From = Turning(StoppedAt);
		const float To = 360.f * FMath::CeilToFloat((From + 180.f) / 360.f); // at least half a turn more
		return FMath::Lerp(From, To, 1.f - FMath::Square(1.f - FMath::Min((Since - StoppedAt) / SpinFinishTime, 1.f)));
	}

	/** The unit horizontal part of V (zero if V is vertical or zero). */
	static FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.f).GetSafeNormal(); }
};
