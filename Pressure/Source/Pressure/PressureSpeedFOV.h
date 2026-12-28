// PRESSURE - speed-driven FOV widening. Pure rules, unit-tested (Tests/PressureSpeedFOVTest.cpp).
//
// Widens the view by scale rather than fixed degrees, so it feels the same at every base FOV setting and
// can never reach 180: NewFOV = 2 * atan(tan(BaseFOV / 2) * Scale).

#pragma once

#include "CoreMinimal.h"

struct FPressureSpeedFOVRules
{
	static constexpr float DefaultFullSpeed = 1600.f; // cm/s (the max slide speed)
	static constexpr float DefaultMaxScale = 1.3f;    // 90 -> ~104.9, 120 -> ~132.1
	static constexpr float ReduceMotionScale = 0.25f; // extra scale kept when Reduce motion is on
	static constexpr float InterpSpeed = 8.f;         // FInterpTo rate toward the target scale

	/** Target view scale (1 = base FOV setting) for horizontal Speed between WalkSpeed and FullSpeed. */
	static float TargetScale(float Speed, float WalkSpeed, float FullSpeed, float MaxScale, bool bReduceMotion)
	{
		if (FullSpeed <= WalkSpeed || MaxScale <= 1.f)
		{
			return 1.f;
		}
		const float Alpha = FMath::Clamp((Speed - WalkSpeed) / (FullSpeed - WalkSpeed), 0.f, 1.f);
		const float Extra = (MaxScale - 1.f) * Alpha * (bReduceMotion ? ReduceMotionScale : 1.f);
		return 1.f + Extra;
	}

	/** Speed widening and punches together never pass this many degrees (or your own setting, if that is wider). */
	static constexpr float MaxFOV = 135.f;
	static float Combine(float BaseFOV, float SpeedFOV, float Punch) { return FMath::Min(SpeedFOV + Punch, FMath::Max(BaseFOV, MaxFOV)); }

	/** Applies view Scale to BaseFOV (degrees) via tangent scaling so the result never reaches 180. */
	static float ApplyScale(float BaseFOV, float Scale)
	{
		if (Scale <= 1.f)
		{
			return BaseFOV;
		}
		const float HalfRad = FMath::DegreesToRadians(FMath::Clamp(BaseFOV, 1.f, 179.f) * 0.5f);
		return 2.f * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(HalfRad) * Scale));
	}
};
