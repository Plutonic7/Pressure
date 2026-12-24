// Copyright Epic Games, Inc. All Rights Reserved.

#include "PressureGameMode.h"
#include "PressureHUD.h"
#include "Combat/PressurePlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "PressureShip.h"
#include "Weapons/PressureWeaponPickup.h"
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
	// shortcut: placed beside a player start from code; give the maps real pickup spots when they are designed.
	if (TActorIterator<APlayerStart> Start{ GetWorld() }; Start)
	{
		const EPressureWeapon Weapons[] = { EPressureWeapon::Railcannon, EPressureWeapon::Greatsword, EPressureWeapon::ReactorOrb, EPressureWeapon::FreezeRay, EPressureWeapon::Gauntlets };
		// The rail left, the greatsword right, the reactor orb between them; the freeze ray further left, to try it on the
		// dummies without earning a pick (2026-12-21); the gauntlets further right (2026-12-23).
		const float Side[] = { -250.f, 250.f, 0.f, -500.f, 500.f };
		static_assert(UE_ARRAY_COUNT(Side) == UE_ARRAY_COUNT(Weapons), "one spot per weapon");
		for (int32 i = 0; i < UE_ARRAY_COUNT(Weapons); ++i)
		{
			const FVector At = Start->GetActorLocation() + Start->GetActorForwardVector() * 300.f
				+ Start->GetActorRightVector() * Side[i];
			FHitResult Floor;
			const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0.f, 0.f, 1000.f), ECC_Visibility);
			APressureWeaponPickup::Drop(GetWorld(), bFloor ? FVector(Floor.ImpactPoint) : At, Weapons[i], true);
		}
		// Two vents (-14% pressure, back after 10 s), further out than the weapons (Quinn 2026-12-13).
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
