// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/PressureHitFeel.h"
#include "PressureShake.h"
#include "PressureCameraManager.generated.h"

/**
 *  First Person camera manager.
 *  Limits min/max look pitch, tilts the view while wall running (if enabled in settings), and shakes it (PressureShake.h).
 */
UCLASS()
class APressureCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:

	/** Constructor */
	APressureCameraManager();

	/** Camera roll while wall running (degrees, away from the wall). */
	UPROPERTY(EditAnywhere, Category="Pressure")
	float WallRunTilt = 12.f;

	/** How fast the tilt eases in and out. */
	UPROPERTY(EditAnywhere, Category="Pressure")
	float TiltInterpSpeed = 10.f;

	/** The part of WallRunTilt shown as you jump at a wall, before the run starts, so you feel it coming (2026-12-27). */
	UPROPERTY(EditAnywhere, Category="Pressure")
	float WallRunLeadIn = 0.4f;

	/** Screen shake: adds trauma (0..1), capped at Cap so a held weapon can't build it without limit. Local and cosmetic.
	 *  Share is how much of it shakes the view; the controller rumbles with all of it. */
	void AddTrauma(float Amount, float Cap = 1.f, float Share = 1.f);
	float GetTrauma() const { return Trauma; }
	/** Shakes Who's view, if Who is a pawn controlled on this machine (does nothing for anyone else, or on a server). */
	static void ShakePawn(const AActor* Who, float Amount, float Cap = 1.f, float Share = 1.f);
	/** Knocks Who's view (degrees, FPressureHitFeelRules::Kick), under the same conditions. */
	static void KickPawn(const AActor* Who, const FRotator& Kick, float Back = 0.f, float Settle = FPressureViewKick::Settle);
	/** Pushes Who's view along Along (world), under the same conditions: a hit taken. */
	static void PushPawn(const AActor* Who, const FVector& Along, float Degrees);
	/** Who landed at this fall speed (cm/s), under the same conditions. */
	static void LandPawn(const AActor* Who, float FallSpeed);
	/** A blast at At: every local player's view shakes, and is pushed away from it, by how close they are (FPressureShakeRules::ExplosionTrauma). */
	static void ShakeNear(const UWorld* World, const FVector& At, float Radius);

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	float CurrentTilt = 0.f;
	float Trauma = 0.f;
	float RumbleTrauma = 0.f;
	FPressureViewKick Kick;
	FPressureLandDip LandDip;
	/** This pawn's camera, if it is controlled on this machine. */
	static APressureCameraManager* LocalCamera(const AActor* Who);
	void Push(const FVector& Along, float Degrees);
	float NextRumble = 0.f; // controller rumble follows the trauma, refreshed this often
	uint64 RumbleHandle = 0; // one rumble, restarted at each refresh (not a new one piled on each time)
};
