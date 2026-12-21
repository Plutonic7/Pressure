// PRESSURE - the bone die (2026-12-20): a thrown die that swaps places with you on an odd face and busts on an even one; shoot it in flight to reroll it once. Pure rules, unit-tested (Tests/PressureBoneDieTest.cpp).

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

struct FPressureBoneDieRules
{
	/** Number of faces on the die. */
	static constexpr int32 Faces = 6;
	/** Out-of-hand launch speed (cm/s). */
	static constexpr float ThrowSpeed = 1400.f;
	/** Added to the normalised aim's Z before normalising, so it is tossed in an arc. */
	static constexpr float ThrowLift = 0.25f;
	/** Gravity multiplier applied during flight. */
	static constexpr float GravityScale = 1.f;
	/** Restitution coefficient on bounce. */
	static constexpr float Bounciness = 0.35f;
	/** Friction coefficient on bounce. */
	static constexpr float Friction = 0.5f;
	/** Below this speed a bounce ends its flight: it has settled. */
	static constexpr float StopSpeed = 60.f;
	/** Seconds before it resolves where it is, even if still moving. */
	static constexpr float MaxFlight = 3.f;
	/** Distance (cm) a shot may pass from the die's centre and still reroll it. */
	static constexpr float RerollReach = 60.f;
	/** Upward speed (cm/s) added when rerolled, so you see it jump. */
	static constexpr float RerollPop = 350.f;
	/** Edge length of the die (cm). */
	static constexpr float Size = 14.f;
	/** Seconds the die lingers where you stood after a swap. */
	static constexpr float ShowSwap = 0.5f;

	/** A fair roll, 1 to Faces. */
	static int32 Roll(FRandomStream& Random)
	{
		return Random.RandRange(1, Faces);
	}

	/** True on an odd face (1, 3, 5): you swap places. False for even faces and for anything outside 1..Faces. */
	static bool Swaps(int32 Face)
	{
		return Face >= 1 && Face <= Faces && (Face % 2) == 1;
	}

	/** It can be rerolled once, and only while still in flight. */
	static bool CanReroll(bool bAlreadyRerolled, bool bSettled)
	{
		return !bAlreadyRerolled && !bSettled;
	}

	/**
	 * Unit outward normal of a face in the die's local space; a standard die, opposite faces sum to 7:
	 * 1 = +Z, 6 = -Z, 2 = +X, 5 = -X, 3 = +Y, 4 = -Y. Anything outside 1..6: FVector::ZeroVector.
	 */
	static FVector FaceNormal(int32 Face)
	{
		switch (Face)
		{
		case 1: return FVector(0.0, 0.0, 1.0);
		case 2: return FVector(1.0, 0.0, 0.0);
		case 3: return FVector(0.0, 1.0, 0.0);
		case 4: return FVector(0.0, -1.0, 0.0);
		case 5: return FVector(-1.0, 0.0, 0.0);
		case 6: return FVector(0.0, 0.0, -1.0);
		default: return FVector::ZeroVector;
		}
	}

	/**
	 * The die's rotation that turns Face to world up (+Z), then spins it Yaw degrees about world Z (so settled dice don't all
	 * face the same way). FaceUp(F, Yaw).RotateVector(FaceNormal(F)) equals +Z for every face and every yaw.
	 * Outside 1..6: FRotator::ZeroRotator.
	 */
	static FRotator FaceUp(int32 Face, float Yaw)
	{
		const FVector Normal = FaceNormal(Face);
		if (Normal.IsZero())
		{
			return FRotator::ZeroRotator;
		}
		const FQuat Align = FQuat::FindBetweenNormals(Normal, FVector::UpVector);
		const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Yaw)));
		return (Spin * Align).Rotator();
	}

	/** The throw direction: Aim (any length) with ThrowLift added to its Z, normalised. Zero aim: straight forward +X. */
	static FVector ThrowDir(const FVector& Aim)
	{
		const FVector Dir = Aim.GetSafeNormal();
		if (Dir.IsZero())
		{
			return FVector::ForwardVector;
		}
		return (Dir + FVector(0.0, 0.0, static_cast<double>(ThrowLift))).GetSafeNormal();
	}

	/**
	 * Where the thrower's capsule centre goes when it swaps with a die resting at DieAt: the die's centre sits Size/2 above the
	 * floor, the capsule's centre CapsuleHalfHeight above it, plus 2 cm clearance. Returns DieAt + Z * (CapsuleHalfHeight - Size/2 + 2).
	 */
	static FVector SwapSpot(const FVector& DieAt, float CapsuleHalfHeight)
	{
		return DieAt + FVector(0.0, 0.0, static_cast<double>(CapsuleHalfHeight - Size * 0.5f + 2.f));
	}
};
