// PRESSURE - the basic melee attack on V (2026-12-21, in place of the Shoto): one punch with whichever hand is free, whatever
// you hold. It always does the same damage, at every combo rank. Pure numbers, unit tested (Pressure.Melee.*).

#pragma once

#include "CoreMinimal.h"
#include "PressureGripPose.h"

struct FPressureMeleeRules
{
	/** Points on the victim's 0-100 gauge, never multiplied by your rank. Ten punches fill it. */
	static constexpr float Damage = 10.f;
	/** Seconds from the press until the hand is back, the fist going out, and staying out. */
	static constexpr float SwingTime = 0.34f;
	static constexpr float OutTime = 0.07f;
	static constexpr float HoldTime = 0.06f;

	/** How far out the fist is, Age seconds after the press: 0 at rest, 1 at full reach. */
	static float Reach(float Age)
	{
		if (Age <= 0.f || Age >= SwingTime) { return 0.f; }
		if (Age < OutTime) { return 1.f - FMath::Square(1.f - Age / OutTime); }
		return 1.f - FMath::SmoothStep(OutTime + HoldTime, SwingTime, Age);
	}
	/** Your own view (cm, camera space): where the free hand waits out of sight, and where the punch ends. Side: -1 left hand, 1 right. */
	static FVector ViewRest(float Side) { return FVector(26.f, 36.f * Side, -50.f); }
	static FVector ViewStrike(float Side) { return FVector(62.f, 7.f * Side, -7.f); }
	/** The body others see: the end of the punch from that arm's shoulder, turned with the aim. */
	static FVector BodyStrike(float Side) { return FVector(52.f, -14.f * Side, 2.f); }
	/** A closed fist, knuckles forward, thumb side turned up and in. */
	/** How far past a weapon grip the fingers close, so the empty hand is a fist (UPressureBodyMesh::SetCurl). */
	static constexpr float FistCurl = 1.6f;
	static FPressureGrip Fist(float Side) { return { FVector::ZeroVector, FVector::ForwardVector, FVector(0.f, 0.7f * Side, -0.7f), 1.2f, 1.2f }; }
};
