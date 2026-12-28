// PRESSURE - the thrown greatsword (advanced weapon): numbers and phase machine. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"

enum class EHarpoonPhase : uint8 { Idle, Flying, Attached, Kicking, Cooldown };

/** What happened since the last step. */
struct FHarpoonEvent
{
	bool bFire = false;
	bool bHitPlayer = false;
	bool bHitWorldOrNothing = false;
	bool bArrived = false;
	bool bTargetDashed = false;
	bool bTargetLost = false;
	bool bTimedOut = false;
	bool bCooldownDone = false;
};

struct FPressureHarpoonRules
{
	static constexpr float Range = 2000.f;
	static constexpr float FlightSpeed = 3500.f;  // slow enough to shoot your own blade out of the air
	static constexpr float ArriveDistance = 200.f;
	static constexpr float KickKnockback = 1200.f;
	static constexpr float SelfLaunchBack = 800.f;
	static constexpr float SelfLaunchUp = 805.f;    // 700 -> 805 (2026-12-27): the same 200 cm rise under the heavier gravity
	static constexpr float Cooldown = 8.f;
	static constexpr float MissCooldown = 4.f;
	static constexpr float MaxAttached = 1.5f;

	/** Two harpoons on each other: the server hooks the first, the second one misses. */
	static bool ResolveAttach(bool bTargetAlreadyHarpoonedMe) { return !bTargetAlreadyHarpoonedMe; }

	static EHarpoonPhase Next(EHarpoonPhase Phase, const FHarpoonEvent& E)
	{
		switch (Phase)
		{
		case EHarpoonPhase::Idle:     return E.bFire ? EHarpoonPhase::Flying : Phase;
		case EHarpoonPhase::Flying:   return E.bHitPlayer ? EHarpoonPhase::Attached : E.bHitWorldOrNothing ? EHarpoonPhase::Cooldown : Phase;
		case EHarpoonPhase::Attached:
			if (E.bTargetDashed || E.bTargetLost || E.bTimedOut) { return EHarpoonPhase::Cooldown; }
			return E.bArrived ? EHarpoonPhase::Kicking : Phase;
		case EHarpoonPhase::Kicking:  return EHarpoonPhase::Cooldown; // the kick is instant
		default:                      return E.bCooldownDone ? EHarpoonPhase::Idle : Phase;
		}
	}
};
