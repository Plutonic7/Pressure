// PRESSURE - mantle rules: exit speed, climb time and jump clearance. Pure, unit-tested (Tests/PressureMantleTest.cpp).

#pragma once

#include "CoreMinimal.h"

struct FPressureMantle
{
	static constexpr float PressedGap = 2.f;         // cm from the wall that counts as touching it
	static constexpr float MinApproachSpeed = 50.f;  // cm/s toward the wall that counts as approaching
	static constexpr float ShortestClimb = 0.01f;    // s, so nothing ever divides by zero

	/** Speed out of a mantle: Kept of the speed you carried into the ledge, at least Floor, at most Cap. */
	static float ExitSpeed(float EntrySpeed, float Kept, float Floor, float Cap)
	{
		return FMath::Clamp(FMath::Max(EntrySpeed, 0.f) * Kept, Floor, FMath::Max(Cap, Floor));
	}

	/** Seconds to climb a ledge Height above your feet: MinDuration at MinHeight, rising to MaxDuration at MaxHeight. */
	static float ClimbDuration(float Height, float MinHeight, float MaxHeight, float MinDuration, float MaxDuration)
	{
		const float Alpha = MaxHeight > MinHeight ? FMath::Clamp((Height - MinHeight) / (MaxHeight - MinHeight), 0.f, 1.f) : 1.f;
		return FMath::Max(FMath::Lerp(MinDuration, MaxDuration, Alpha), ShortestClimb);
	}

	/** How far your feet will have moved up after Time seconds in the air. Gravity is positive; past the apex it is FallMultiplier heavier. */
	static float HeightAfter(float Time, float VerticalSpeed, float Gravity, float FallMultiplier)
	{
		const float RiseTime = Gravity > 0.f ? FMath::Clamp(VerticalSpeed / Gravity, 0.f, Time) : Time;
		const float FallTime = Time - RiseTime;
		const float SpeedAfterRise = VerticalSpeed - Gravity * RiseTime;
		return VerticalSpeed * RiseTime - 0.5f * Gravity * FMath::Square(RiseTime)
			+ SpeedAfterRise * FallTime - 0.5f * Gravity * FallMultiplier * FMath::Square(FallTime);
	}

	/**
	 *  True if your jump already carries your feet over the ledge by the time you reach the wall face, so grabbing it
	 *  would steal the jump. LedgeHeight is above your feet, Gap is from the capsule's surface to the wall.
	 */
	static bool WillClear(float LedgeHeight, float Gap, float ApproachSpeed, float VerticalSpeed, float Gravity, float FallMultiplier)
	{
		if (Gap <= PressedGap || ApproachSpeed < MinApproachSpeed)
		{
			return false;
		}
		return HeightAfter(Gap / ApproachSpeed, VerticalSpeed, Gravity, FallMultiplier) >= LedgeHeight;
	}
};
