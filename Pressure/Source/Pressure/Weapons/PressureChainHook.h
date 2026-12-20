// PRESSURE - the chain hook (2026-12-20): a thrown hook on a chain that catches an enemy and drags them in. Pure rules, unit-tested (Tests/PressureChainHookTest.cpp).

#pragma once

#include "CoreMinimal.h"

/** Lifecycle phase of a single chain hook throw. */
enum class EChainHookPhase : uint8 { Idle, Flying, Pulling, Cooldown };

/** What happened since the last step. */
struct FChainHookEvent
{
	/** Thrown. */
	bool bFire = false;
	/** The hook touched a living enemy. */
	bool bCaught = false;
	/** It hit a wall, reached full range, or the thrower died while it flew. */
	bool bMissed = false;
	/** The victim is in front of the thrower. */
	bool bArrived = false;
	/** Victim or thrower gone or dead. */
	bool bTargetLost = false;
	/** A wall came between them. */
	bool bBlocked = false;
	/** Pulled for MaxPull seconds. */
	bool bTimedOut = false;
	/** The recharge timer finished. */
	bool bCooldownDone = false;
};

struct FPressureChainHookRules
{
	/** Maximum throw distance (cm). */
	static constexpr float Range = 2000.f;
	/** Outbound speed of the hook head (cm/s). */
	static constexpr float FlightSpeed = 4000.f;
	/** Sweep radius of the hook head (cm): generous, as the hook is big. */
	static constexpr float HookRadius = 35.f;
	/** Speed the victim is dragged back toward the thrower (cm/s). */
	static constexpr float PullSpeed = 2200.f;
	/** Distance between thrower and victim when the pull ends (cm). */
	static constexpr float ArriveDistance = 250.f;
	/** Maximum duration of a pull before it releases (s). */
	static constexpr float MaxPull = 1.2f;
	/** Recharge duration after catching an enemy (s). */
	static constexpr float Cooldown = 6.f;
	/** Recharge duration after a miss (s). */
	static constexpr float MissCooldown = 3.f;

	/** Idle -> Flying on bFire. Flying -> Pulling on bCaught, -> Cooldown on bMissed (bCaught wins if both).
	 *  Pulling -> Cooldown on any of bArrived, bTargetLost, bBlocked, bTimedOut. Cooldown -> Idle on bCooldownDone.
	 *  Anything else: stay. */
	static EChainHookPhase Next(EChainHookPhase Phase, const FChainHookEvent& E)
	{
		switch (Phase)
		{
		case EChainHookPhase::Idle:
			return E.bFire ? EChainHookPhase::Flying : Phase;
		case EChainHookPhase::Flying:
			return E.bCaught ? EChainHookPhase::Pulling : E.bMissed ? EChainHookPhase::Cooldown : Phase;
		case EChainHookPhase::Pulling:
			return (E.bArrived || E.bTargetLost || E.bBlocked || E.bTimedOut) ? EChainHookPhase::Cooldown : Phase;
		case EChainHookPhase::Cooldown:
			return E.bCooldownDone ? EChainHookPhase::Idle : Phase;
		default:
			return Phase;
		}
	}

	/** The recharge after this throw: Cooldown if it caught someone, MissCooldown if not. */
	static float CooldownFor(bool bCaught)
	{
		return bCaught ? Cooldown : MissCooldown;
	}

	/** Where the hook's head is, Elapsed seconds after leaving From along Dir (unit): it stops at Range. Negative Elapsed = From. */
	static FVector HeadAt(const FVector& From, const FVector& Dir, float Elapsed)
	{
		if (Elapsed <= 0.f)
		{
			return From;
		}
		const double Dist = FMath::Min(static_cast<double>(Elapsed) * static_cast<double>(FlightSpeed), static_cast<double>(Range));
		return From + Dir * Dist;
	}

	/** The recharge left to show, 0..1 (1 = ready): 1 when Idle; 0 while Flying or Pulling; during Cooldown,
	 *  SecondsInCooldown / CooldownLength clamped to 0..1 (CooldownLength <= 0 counts as ready). */
	static float ReadyAlpha(EChainHookPhase Phase, float SecondsInCooldown, float CooldownLength)
	{
		switch (Phase)
		{
		case EChainHookPhase::Idle:
			return 1.f;
		case EChainHookPhase::Flying:
		case EChainHookPhase::Pulling:
			return 0.f;
		case EChainHookPhase::Cooldown:
			return CooldownLength <= 0.f ? 1.f : FMath::Clamp(SecondsInCooldown / CooldownLength, 0.f, 1.f);
		default:
			return 0.f;
		}
	}

	/** True when the pull is done because the two are close enough: Distance <= ArriveDistance. */
	static bool HasArrived(float Distance)
	{
		return Distance <= ArriveDistance;
	}
};
