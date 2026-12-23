// PRESSURE - the hand cannon (2026-12-21, Quinn): to feel like CS:GO's Desert Eagle, with 0.8 s between shots so it cannot
// be spammed. Numbers and pure rules, unit-tested.
//
// From the Deagle: one shot a click, nearly straight when you are still or walking slowly, wild while running and worse in
// the air, and a hard kick of the view that settles back before the next shot. Not taken: the magazine and reload (nothing
// in Pressure reloads) and headshots (damage goes to the pressure gauge).

#pragma once

#include "CoreMinimal.h"

struct FPressureHandCannonRules
{
	static constexpr float Interval = 0.8f;          // between shots

	// ---------------------------------------------------------------- accuracy (cone half angle, degrees)
	static constexpr float StillSpreadDeg = 0.1f;
	static constexpr float RunSpreadDeg = 4.5f;
	static constexpr float AirSpreadDeg = 9.f;
	static constexpr float AccurateSpeed = 0.34f;    // of RunSpeed: below this you still shoot straight (CS's figure)
	static constexpr float RunSpeed = 520.f;         // cm/s: the walk speed, at which the running spread is full

	static float SpreadDeg(float GroundSpeed, bool bInAir)
	{
		if (bInAir) { return AirSpreadDeg; }
		const float Alpha = FMath::Clamp((GroundSpeed / RunSpeed - AccurateSpeed) / (1.f - AccurateSpeed), 0.f, 1.f);
		return FMath::Lerp(StillSpreadDeg, RunSpreadDeg, Alpha);
	}

	// ---------------------------------------------------------------- the kick of the view
	static constexpr float KickDeg = 5.f;            // up
	static constexpr float KickSideDeg = 0.8f;       // left or right, at random
	static constexpr float KickRise = 0.05f;         // seconds to the top
	static constexpr float KickTime = 0.6f;          // back to where you aimed, inside Interval

	/** How much of the kick is in the view Seconds after the shot: 0 at the shot, 1 at the top, 0 again after KickTime. */
	static float Kick(float Seconds)
	{
		if (Seconds <= 0.f || Seconds >= KickTime) { return 0.f; }
		if (Seconds < KickRise) { return Seconds / KickRise; }
		return FMath::Square(1.f - (Seconds - KickRise) / (KickTime - KickRise));
	}
};
