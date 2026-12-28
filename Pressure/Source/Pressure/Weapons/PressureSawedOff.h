// PRESSURE - the sawed-off shotgun (2026-12-20): enormous damage at point blank that falls away fast, and a small kick
// that nudges you the opposite way to your aim. Pure rules, unit-tested (Tests/PressureSawedOffTest.cpp).

#pragma once

#include "CoreMinimal.h"

struct FPressureSawedOffRules
{
	/** Full damage out to here (cm)... */
	static constexpr float PointBlank = 250.f;
	/** ...then it falls away to FarScale by here, and stays there to the end of its range. */
	static constexpr float FallOffEnd = 900.f;
	/** Of a normal hit's damage, at point blank: well over twice the shotgun's. */
	static constexpr float CloseScale = 2.5f;
	static constexpr float FarScale = 0.2f;
	/** cm/s the blast shoves you, straight back along your aim. A nudge (900 before 2026-12-27): the rocket is the one to jump with. */
	static constexpr float RecoilSpeed = 350.f;

	/** How much of a normal hit's damage pellets land with at this distance from the muzzle (cm). */
	static float DamageScale(float Distance)
	{
		const float T = FMath::Clamp((Distance - PointBlank) / (FallOffEnd - PointBlank), 0.f, 1.f);
		return FMath::Lerp(CloseScale, FarScale, T);
	}

	/**
	 * Your velocity after firing along Aim (unit). The shove is added to what you had, so it carries momentum. When it
	 * points up (you shot downward) any fall is cancelled first, so a shot at the floor always lifts you, even mid-fall.
	 */
	static FVector Recoil(const FVector& Velocity, const FVector& Aim)
	{
		const FVector Push = -Aim.GetSafeNormal() * RecoilSpeed;
		FVector Out = Velocity + Push;
		if (Push.Z > 0.f)
		{
			Out.Z = FMath::Max(Velocity.Z, 0.f) + Push.Z;
		}
		return Out;
	}
};
