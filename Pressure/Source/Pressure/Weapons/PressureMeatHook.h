// PRESSURE - the super shotgun, Doom Eternal style: both barrels in one flat, wide blast. The meat hook (now the chain hook's right
// click that drags you to an enemy. Pure rules, unit-tested (Tests/PressureMeatHookTest.cpp).

#pragma once

#include "CoreMinimal.h"

/** Why the meat hook let go (None = still on). */
enum class EMeatHookEnd : uint8 { None, TargetLost, Switched, Jumped, Arrived, Blocked, TimedOut };

/**
 * The meat hook (2026-12-20). Right click with the chain hook out (the super shotgun's until later that day) latches onto the enemy nearest the crosshair and
 * hauls you toward them. While hooked you can still steer (air strafe) and shoot; the chain snaps when you jump (you keep
 * your speed and get the jump on top), arrive, lose sight of them, switch weapons, or they die. It recharges after it lets go.
 */
struct FPressureMeatHookRules
{
	static constexpr float Range = 2000.f;            // cm: 20 m
	static constexpr float LockDegrees = 8.f;         // an enemy this far off the crosshair can still be hooked
	static constexpr float PullSpeed = 1800.f;        // cm/s toward the target: past the grapple's 1564, under the 1900 hard cap on horizontal speed
	static constexpr float PullAcceleration = 14000.f; // cm/s^2: full pull speed in about a sixth of a second from a stand
	static constexpr float SideDrag = 1.5f;           // per second: sideways speed (a swing) fades, so you still close in
	static constexpr float ArriveDistance = 170.f;    // cm between you and the middle of their body: there
	static constexpr float MaxHeld = 1.8f;            // s: a hook can't hold forever (20 m takes about 1.1 s)
	static constexpr float Cooldown = 4.f;            // s, counted from when it lets go
	static constexpr float ServerCooldownSlack = 0.25f; // s: the server forgives this much early (latency)

	/** Whether this enemy can be hooked: in range, near the crosshair, the hook recharged and the chain hook in hand. */
	static bool CanLatch(float Distance, float DegreesOffAim, float CooldownLeft, bool bHoldingHook)
	{
		return bHoldingHook && CooldownLeft <= 0.f && Distance <= Range && DegreesOffAim <= LockDegrees;
	}

	/** Checked every movement step while hooked; the first reason that applies wins. */
	static EMeatHookEnd Release(bool bTargetAlive, bool bHoldingHook, bool bJumped, float Distance, bool bLineClear, float Held)
	{
		if (!bTargetAlive)          { return EMeatHookEnd::TargetLost; }
		if (!bHoldingHook)          { return EMeatHookEnd::Switched; }
		if (bJumped)                { return EMeatHookEnd::Jumped; }
		if (Distance <= ArriveDistance) { return EMeatHookEnd::Arrived; }
		if (!bLineClear)            { return EMeatHookEnd::Blocked; }
		if (Held >= MaxHeld)        { return EMeatHookEnd::TimedOut; }
		return EMeatHookEnd::None;
	}

	/**
	 * One step of the pull. Speed toward the target climbs to PullSpeed (never cut if you are already faster); speed across
	 * the line is kept but fades, so strafing swings you round them before you close in.
	 */
	static FVector PullVelocity(const FVector& Velocity, const FVector& ToTarget, float DeltaSeconds)
	{
		const FVector Dir = ToTarget.GetSafeNormal();
		if (Dir.IsNearlyZero())
		{
			return Velocity;
		}
		const float Along = FVector::DotProduct(Velocity, Dir);
		const FVector Side = (Velocity - Dir * Along) * FMath::Max(0.f, 1.f - SideDrag * DeltaSeconds);
		const float NewAlong = Along >= PullSpeed ? Along : FMath::Min(PullSpeed, Along + PullAcceleration * DeltaSeconds);
		return Dir * NewAlong + Side;
	}
};

/**
 * The super shotgun's blast (2026-12-20): two barrels fire together, each throwing a ring of seven pellets round a centre
 * one. The rings are wider than tall and sit a little apart, so the spread is a flat oval like Doom Eternal's, the same every
 * shot apart from a small jitter.
 */
struct FPressureSuperShotgunRules
{
	static constexpr int32 Barrels = 2;
	static constexpr int32 PelletsPerBarrel = 8;
	static constexpr int32 Pellets = Barrels * PelletsPerBarrel;
	static constexpr float HalfWidthDeg = 6.f;  // each ring's half width
	static constexpr float HalfHeightDeg = 3.f; // ...and half height
	static constexpr float BarrelGapDeg = 1.5f; // each barrel's ring centre, left and right of the aim
	static constexpr float JitterDeg = 0.4f;    // so the holes are not identical every shot

	/** Pellet I's angle from the aim in degrees: X to the right, Y up. */
	static FVector2D PelletOffset(int32 I)
	{
		const int32 Barrel = (I / PelletsPerBarrel) % Barrels;
		const int32 K = I % PelletsPerBarrel;
		const float CentreX = (Barrel == 0 ? -1.f : 1.f) * BarrelGapDeg;
		if (K == 0)
		{
			return FVector2D(CentreX, 0.f);
		}
		// The second barrel's ring is turned half a step, so the two rings fill each other's gaps.
		const float Angle = (K - 1) * (2.f * PI / (PelletsPerBarrel - 1)) + Barrel * (PI / (PelletsPerBarrel - 1));
		return FVector2D(CentreX + FMath::Cos(Angle) * HalfWidthDeg, FMath::Sin(Angle) * HalfHeightDeg);
	}

	/** Pellet I's direction for a shot aimed along Aim (unit). Up is the world's up, so the oval stays flat as you look up or down. */
	static FVector PelletDir(const FVector& Aim, int32 I)
	{
		FVector Right = FVector::CrossProduct(FVector::UpVector, Aim).GetSafeNormal();
		if (Right.IsNearlyZero())
		{
			Right = FVector::RightVector; // straight up or down: any flat sideways will do
		}
		const FVector Up = FVector::CrossProduct(Aim, Right).GetSafeNormal();
		const FVector2D Off = PelletOffset(I);
		return (Aim + Right * FMath::Tan(FMath::DegreesToRadians(Off.X)) + Up * FMath::Tan(FMath::DegreesToRadians(Off.Y))).GetSafeNormal();
	}
};
