// PRESSURE - the greatsword (advanced weapon, slot 7): numbers and pure rules, unit-tested.
//
// Reworked 2026-12-21 (Quinn):
// - Primary fire is a string: two heavy slashes, then on the third attack a stab the way you look (pitch included) that
//   dashes you forward. A stab that lands stops you at the victim with the blade in them. On the ground, a stab aimed down
//   slides along the floor instead of into it. (A push off the stabbed victim was tried the same day and taken out.)
// - Held since later that day: it spins while alt fire is down, for at most 3 s.
// - Alt fire is a whirlwind, after Vendetta's Whirlwind Dash (Overwatch 2): a flat rush forward into a spinning slash
//   that cuts everyone near your path, seen in third person while it lasts (as Vendetta's is). Vendetta's own numbers (fan wiki, 2025: 11.4 m, 0.6 s, damage 70 -> 35 from 3.5 m
//   to 6.5 m, 10 s cooldown) are scaled down to Pressure's arenas below.
// A stab that misses still carries you the full range, and the super jump (jump during the window after the dash) stays.

#pragma once

#include "CoreMinimal.h"

struct FPressureGreatswordRules
{
	/** FPressureArsenalRules::FireKeys / FireSwingTime variants for the greatsword: the string's steps, then the whirlwind. */
	enum { SlashMove = 0, BackslashMove = 1, StabMove = 2, WhirlwindMove = 3 };

	// ---------------------------------------------------------------- the string (primary): slash, slash, stab
	static constexpr int32 StringLength = 3;        // the last step is the stab
	static constexpr float SlashInterval = 0.55f;   // between attacks in the string (the weapon's Interval)
	static constexpr float StringWindow = 1.2f;     // attack again within this to go on to the next step; later starts over
	static constexpr float SlashReach = 350.f;      // a long blade: further than the cleaver's short form (250)
	static constexpr float SlashRadius = 110.f;     // and a wide arc
	static constexpr float SlashTime = 0.5f;        // the slash's motion on screen
	/** The step after Previous (0 and 1 slash, 2 stabs) when the last attack was SecondsSince ago. */
	static int32 NextStep(int32 Previous, float SecondsSince)
	{
		return SecondsSince < StringWindow ? (Previous + 1) % StringLength : 0;
	}
	static bool IsStab(int32 Step) { return Step == StringLength - 1; }

	// ---------------------------------------------------------------- the stab (the string's third attack)
	static constexpr float StabRange = 550.f;      // the most the dash carries you (1100 before 2026-12-21)
	static constexpr float StabTime = 0.175f;      // to cover the full range: halved with it, so the dash is as fast as before
	static constexpr float StabRadius = 70.f;      // the point's sweep: narrower than the old dash's 90 cm cut
	static constexpr float StabStopShort = 90.f;   // you stop this far before the victim's centre, blade in them
	static constexpr float StabCooldown = 3.f;     // after the stab, before the string can start again (6 s before the rework)

	// The miss: as the old dash, the speed drains away at the end and the super jump is open for a moment.
	static constexpr float DrainTime = 0.3f;       // halved with the range (2026-12-21), so a miss carries you half as far
	static constexpr float DrainMaxDistance = 400.f; // the drain never carries you further than this
	static constexpr float SuperJumpWindow = 1.4f;
	static constexpr float SuperJumpSpeed = 1500.f;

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
	static constexpr float WhirlwindSpins = 2.f;          // turns of the blade on screen during the rush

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

	/** The unit horizontal part of V (zero if V is vertical or zero). */
	static FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.f).GetSafeNormal(); }
};
