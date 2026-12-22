// PRESSURE - the greatsword (advanced weapon, slot 7): numbers and pure rules, unit-tested.
//
// Quinn 2026-12-21: "make it work the exact same as vendetta from overwatch", without her sword throw (Soaring Slice) and
// her block (Warding Stance, and Projected Edge, which only fires from it). So:
// - Primary (Palatine Fang): two horizontal swings, then a third attack. Hold it to keep attacking. The third is not hers: Quinn
//   swapped her overhead for a dash forward with a stab (2026-12-21, after playing it).
// - Alt fire (Whirlwind Dash): a flat, spinning rush into a circular slash. Letting go ends the rush early (Quinn, same day).
// - Onslaught: every attack that lands makes you faster for a while.
// Her ultimate is not here: Pressure has no ultimates (taken out 2026-12-20).
//
// The numbers are hers from the Overwatch wiki (overwatch.weirdgloop.org/w/Vendetta, read 2026-12-21, 5v5 values), 1 m = 100 cm.
// Lines marked "ours" are not given there. Damage is relative: a swing deals what your combo rank deals, like every weapon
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
	static constexpr float StabRange = 1100.f;
	static constexpr float StabTime = 0.35f;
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

	// ---------------------------------------------------------------- Onslaught (passive, while you hold the sword)
	static constexpr int32 OnslaughtMax = 5;
	static constexpr float OnslaughtTime = 7.5f;      // every stack goes at once; landing an attack starts it again (ours)
	static constexpr float OnslaughtAttack = 0.05f;   // attack speed per stack
	static constexpr float OnslaughtMove = 0.03f;     // walking speed per stack
	static float AttackSpeed(int32 Stacks) { return 1.f + OnslaughtAttack * FMath::Clamp(Stacks, 0, OnslaughtMax); }
	static float MoveSpeed(int32 Stacks) { return 1.f + OnslaughtMove * FMath::Clamp(Stacks, 0, OnslaughtMax); }

	// ---------------------------------------------------------------- the whirlwind (alt fire)
	static constexpr float WhirlwindStartup = 0.1f;
	static constexpr float WhirlwindDistance = 1140.f;
	static constexpr float WhirlwindTime = 0.6f;          // of the rush
	static constexpr float WhirlwindRecovery = 0.75f;     // before you can swing
	static constexpr float WhirlwindCooldown = 10.f;
	static constexpr float WhirlwindRadius = 650.f;       // of the slash where the rush ends
	static constexpr float WhirlwindHalfHeight = 200.f;
	static constexpr float WhirlwindFullDamageTo = 350.f; // full damage this close, falling to Min at the radius
	static constexpr float WhirlwindMinDamage = 0.5f;
	static constexpr float WhirlwindDamage = 70.f / SwingDamage;
	static constexpr float WhirlwindImpactKnock = 1770.f; // the enemy you run into
	static constexpr float WhirlwindKnock = 580.f;        // everyone else, outward
	static constexpr float WhirlwindKnockUp = 150.f;      // ours: enough to leave the floor, or friction eats the knock

	/** The whirlwind rushes flat: the aim with its pitch taken out (forward if you look straight up or down). */
	static FVector WhirlwindDir(const FVector& Aim, const FVector& Forward)
	{
		const FVector Out = Flat(Aim);
		return Out.IsNearlyZero() ? Flat(Forward) : Out;
	}
	/** Damage falloff for a victim at Offset from the middle of the slash (a cylinder); 0 = not cut. */
	static float WhirlwindFalloff(const FVector& Offset)
	{
		const float Distance = Offset.Size2D();
		if (Distance > WhirlwindRadius || FMath::Abs(Offset.Z) > WhirlwindHalfHeight) { return 0.f; }
		return FMath::GetMappedRangeValueClamped(FVector2f(WhirlwindFullDamageTo, WhirlwindRadius), FVector2f(1.f, WhirlwindMinDamage), Distance);
	}
	/** The enemy you ran into flies the way you rushed; the others are pushed out from the slash. */
	static FVector WhirlwindKnockVelocity(const FVector& Offset, const FVector& RushDir, bool bImpact)
	{
		const FVector Out = Flat(Offset);
		const FVector Way = bImpact || Out.IsNearlyZero() ? Flat(RushDir) : Out;
		return Way * (bImpact ? WhirlwindImpactKnock : WhirlwindKnock) + FVector::UpVector * WhirlwindKnockUp;
	}

	// The spin everyone sees (ours): your body winds back during the startup, turns with the sword held out for as long as the rush
	// lasts, then the last slash carries it round to face forward again.
	static constexpr float SpinRate = 1200.f; // degrees a second
	static constexpr float SpinWindBack = 50.f;
	static constexpr float SpinFinishTime = 0.35f;
	/** Degrees the body is turned Since seconds after the start, when the rush stopped at StoppedAt (later than Since: not yet). */
	static float WhirlwindSpin(float Since, float StoppedAt)
	{
		auto Turning = [](float T)
		{
			return T < WhirlwindStartup ? -SpinWindBack * FMath::SmoothStep(0.f, WhirlwindStartup, T) : SpinRate * (T - WhirlwindStartup) - SpinWindBack;
		};
		if (Since <= StoppedAt) { return Turning(FMath::Max(Since, 0.f)); }
		const float From = Turning(StoppedAt);
		const float To = 360.f * FMath::CeilToFloat((From + 180.f) / 360.f); // at least half a turn more
		return FMath::Lerp(From, To, 1.f - FMath::Square(1.f - FMath::Min((Since - StoppedAt) / SpinFinishTime, 1.f)));
	}

	/** The unit horizontal part of V (zero if V is vertical or zero). */
	static FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.f).GetSafeNormal(); }
};
