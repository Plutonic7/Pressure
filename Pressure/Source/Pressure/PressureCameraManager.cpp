// Copyright Epic Games, Inc. All Rights Reserved.


#include "PressureCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "PressureGameUserSettings.h"
#include "PressureMovementComponent.h"
#include "PressureShake.h"

APressureCameraManager::APressureCameraManager()
{
	// set the min/max pitch (you can look almost straight down, to see your legs)
	ViewPitchMin = -85.0f;
	ViewPitchMax = 80.0f;
}

void APressureCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	float TargetTilt = 0.f;
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!Settings || Settings->bCameraTilt)
	{
		if (const ACharacter* Character = Cast<ACharacter>(OutVT.Target))
		{
			if (const UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(Character->GetCharacterMovement()))
			{
				if (Move->IsWallRunning())
				{
					// Lean away from the wall: wall on the right rolls the view left.
					TargetTilt = Move->IsWallOnRight() ? -WallRunTilt : WallRunTilt;
				}
				else if (bool bRight = false; Character->IsLocallyControlled())
				{
					// Jumping at a wall: some of the lean already, more the closer it is. Not when merely passing one.
					float Close = 0.f;
					if (Move->CouldWallRunSoon(bRight, Close))
					{
						const FVector ToWall = Character->GetActorRightVector() * (bRight ? 1.f : -1.f);
						if (FVector::DotProduct(Move->Velocity, ToWall) > 50.f || FVector::DotProduct(Move->GetCurrentAcceleration().GetSafeNormal(), ToWall) > 0.2f)
						{
							TargetTilt = (bRight ? -WallRunTilt : WallRunTilt) * WallRunLeadIn * (0.5f + 0.5f * Close);
						}
					}
				}
			}
		}
	}

	CurrentTilt = FMath::FInterpTo(CurrentTilt, TargetTilt, DeltaTime, TiltInterpSpeed);
	OutVT.POV.Rotation.Roll += CurrentTilt;

	// Screen shake moves only the view; aim reads the control rotation, so shots go where the crosshair was.
	Trauma = FPressureShakeRules::Decay(Trauma, DeltaTime);
	RumbleTrauma = FPressureShakeRules::Decay(RumbleTrauma, DeltaTime);
	const FPressureShakeRules::FOffset Shake = FPressureShakeRules::Offset(Trauma, GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f, Settings ? Settings->GetShakeScale() : 1.f);
	OutVT.POV.Location += OutVT.POV.Rotation.RotateVector(Shake.Location);
	Kick.Tick(DeltaTime);
	LandDip.Tick(DeltaTime);
	const float MotionScale = Settings ? Settings->GetShakeScale() : 1.f;
	const float KickScale = MotionScale * FMath::Min(OutVT.POV.FOV / 90.f, 1.f); // through a scope the same turn looks far bigger
	OutVT.POV.Location += OutVT.POV.Rotation.RotateVector(FVector(-Kick.Back * KickScale, 0.f, 0.f)) + FVector(0.f, 0.f, LandDip.Dip * MotionScale);
	OutVT.POV.Rotation += Shake.Rotation + Kick.Shown * KickScale + FRotator(LandDip.Dip * FPressureLandDip::PitchPerCm * MotionScale, 0.f, 0.f);

	// The controller rumbles with the shake (2026-12-17): short pulses, renewed while the trauma lasts.
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	if (PCOwner && PCOwner->IsLocalController() && (!Settings || Settings->bRumble) && Now >= NextRumble)
	{
		const float Strength = FPressureShakeRules::RumbleFor(RumbleTrauma) * (Settings ? FMath::Clamp(Settings->ScreenShake, 0.f, 1.f) : 1.f);
		if (Strength > 0.f)
		{
			RumbleHandle = PCOwner->PlayDynamicForceFeedback(Strength, FPressureShakeRules::RumbleEvery * 1.5f, true, true, true, true, EDynamicForceFeedbackAction::Start, RumbleHandle);
			NextRumble = Now + FPressureShakeRules::RumbleEvery;
		}
	}
}

void APressureCameraManager::AddTrauma(float Amount, float Cap, float Share)
{
	Trauma = FPressureShakeRules::Add(Trauma, Amount * Share, Cap * Share);
	RumbleTrauma = FPressureShakeRules::Add(RumbleTrauma, Amount, Cap);
}

APressureCameraManager* APressureCameraManager::LocalCamera(const AActor* Who)
{
	const APawn* Pawn = Cast<APawn>(Who);
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? Cast<APressureCameraManager>(PC->PlayerCameraManager) : nullptr;
}

void APressureCameraManager::ShakePawn(const AActor* Who, float Amount, float Cap, float Share)
{
	if (APressureCameraManager* Camera = Amount > 0.f ? LocalCamera(Who) : nullptr) { Camera->AddTrauma(Amount, Cap, Share); }
}

void APressureCameraManager::KickPawn(const AActor* Who, const FRotator& Kick, float Back, float Settle)
{
	if (APressureCameraManager* Camera = Kick.IsZero() ? nullptr : LocalCamera(Who)) { Camera->Kick.Add(Kick, Back, Settle); }
}

void APressureCameraManager::PushPawn(const AActor* Who, const FVector& Along, float Degrees)
{
	if (APressureCameraManager* Camera = LocalCamera(Who)) { Camera->Push(Along, Degrees); }
}

void APressureCameraManager::LandPawn(const AActor* Who, float FallSpeed)
{
	if (APressureCameraManager* Camera = LocalCamera(Who)) { Camera->LandDip.Land(FallSpeed); }
}

void APressureCameraManager::Push(const FVector& Along, float Degrees)
{
	const FRotator Level(0.f, GetCameraRotation().Yaw, 0.f);
	Kick.Add(FPressureShakeRules::PushKick(Level.UnrotateVector(Along), Degrees));
}

void APressureCameraManager::ShakeNear(const UWorld* World, const FVector& At, float Radius)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APressureCameraManager* Camera = PC && PC->IsLocalController() ? Cast<APressureCameraManager>(PC->PlayerCameraManager) : nullptr;
		if (Camera)
		{
			const FVector Away = Camera->GetCameraLocation() - At;
			const float Amount = FPressureShakeRules::ExplosionTrauma(Away.Size(), Radius);
			Camera->AddTrauma(Amount);
			if (Amount > 0.f) { Camera->Push(Away, FPressureShakeRules::PushDegrees(Amount)); }
		}
	}
}
