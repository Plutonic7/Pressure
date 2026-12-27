// Copyright Epic Games, Inc. All Rights Reserved.

#include "PressureGameMode.h"
#include "PressureHUD.h"
#include "Combat/PressurePlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "PressureShip.h"
#include "Weapons/PressureHealthPack.h"

APressureGameMode::APressureGameMode()
{
	// Crosshair, speedometer, dash cooldown and FPS counter.
	HUDClass = APressureHUD::StaticClass();
	PlayerStateClass = APressurePlayerState::StaticClass();
}

void APressureGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (APressurePlayerState* State = NewPlayer->GetPlayerState<APressurePlayerState>())
	{
		// Free-for-all (Plan.md): every player is their own team, so every other player is an enemy.
		State->Team = static_cast<uint8>(Joined++); // before the pawn spawns
	}
	Super::PostLogin(NewPlayer);
}

void APressureGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (IsA(APressureShipGameMode::StaticClass()))
	{
		return;
	}
	// shortcut: placed beside a player start from code; give the maps real vent spots when they are designed.
	if (TActorIterator<APlayerStart> Start{ GetWorld() }; Start)
	{
		// Two vents (-14% pressure, back after 10 s), ahead of the start (Quinn 2026-12-13).
		for (int32 i = 0; i < 2; ++i)
		{
			const FVector At = Start->GetActorLocation() + Start->GetActorForwardVector() * 700.f
				+ Start->GetActorRightVector() * (i == 0 ? -250.f : 250.f);
			FHitResult Floor;
			const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0.f, 0.f, 1000.f), ECC_Visibility);
			GetWorld()->SpawnActor<APressureHealthPack>((bFloor ? FVector(Floor.ImpactPoint) : At) + FVector(0.f, 0.f, 50.f), FRotator::ZeroRotator);
		}
	}
}
