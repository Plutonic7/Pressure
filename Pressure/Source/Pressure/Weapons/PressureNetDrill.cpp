// PRESSURE - console test command "PressureNetDrill" (2026-12-22): does the Freeze Ray make a joined player's own movement
// stutter? Run it in two copies of the game, a listen host and a client joined to it, both with "Net PktLag=50" and
// "p.NetShowCorrections 1". The client's player runs in circles. The host chills them, lets it drain, then lays ice under
// them, and logs where each phase starts (lines start "NETDRILL"); the corrections logged in between are the result. Both
// copies quit at the end. "PressureNetDrill wall" (2026-12-23), in both copies, has them wall run instead: a plain wall, one
// iced beforehand, and one iced under them as they go. Does nothing in shipping builds.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Combat/PressureChillComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/PressureDrillWall.h"
#include "Weapons/PressureIcePatch.h"
#include "Weapons/PressureIceSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogPressureNetDrill, Display, All);

namespace
{
	struct FNetDrill
	{
		float Clock = -4.f; // host: seconds into the drill; the first four let the client settle
		int32 Phase = -1;
		float HitsDue = 0.f;
		float NextSay = 0.f;
		float IceTime = 0.f;
		bool bWasClient = false;
		bool bWall = false;
		FPressureDrillWall Wall;
		float StartZ = 0.f;
	};

	struct FNetDrillPhase
	{
		const TCHAR* Name;
		float Ends;
	};
	// Hits come at the Freeze Ray's 20 a second. The Chill holds for 5 s after the last, then drains in 1.
	const FNetDrillPhase Phases[] = { { TEXT("unchilled"), 4.f }, { TEXT("chilling"), 6.f }, { TEXT("held"), 10.5f }, { TEXT("draining"), 13.f }, { TEXT("after"), 16.f }, { TEXT("fresh_ice"), 20.5f }, { TEXT("old_ice"), 24.5f } };

	// Each run starts with a teleport, whose own correction belongs to its "start" phase.
	const FNetDrillPhase WallPhases[] = { { TEXT("start1"), 0.5f }, { TEXT("plain_wall"), 1.5f }, { TEXT("start2"), 2.f }, { TEXT("old_wall_ice"), 3.f },
		{ TEXT("start3"), 3.5f }, { TEXT("fresh_wall_ice"), 4.5f }, { TEXT("start4"), 5.f }, { TEXT("plain_again"), 6.f } };

	void Quit(UWorld* World)
	{
		if (APlayerController* PC = World->GetFirstPlayerController()) { PC->ConsoleCommand(TEXT("quit")); }
	}

	/** Host: one tick of the wall drill. False when it is over. */
	bool TickWall(FNetDrill& D, UWorld* World, APressureCharacter* Runner)
	{
		UPressureMovementComponent* Move = Runner->GetPressureMovement();
		UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(World);
		int32 Now = 0;
		while (Now < UE_ARRAY_COUNT(WallPhases) && D.Clock >= WallPhases[Now].Ends) { ++Now; }
		if (Now != D.Phase)
		{
			if (D.Phase >= 0 && D.Phase % 2 == 1)
			{
				UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL result %s: height change %.0f cm, still wall running %d, speed %.0f"), WallPhases[D.Phase].Name,
					Runner->GetActorLocation().Z - D.StartZ, Move->IsWallRunning() ? 1 : 0, Runner->GetVelocity().Size2D());
			}
			D.Phase = Now;
			D.StartZ = Runner->GetActorLocation().Z;
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL phase %s"), Now < UE_ARRAY_COUNT(WallPhases) ? WallPhases[Now].Name : TEXT("done"));
			if (Now >= UE_ARRAY_COUNT(WallPhases)) { return false; }
			if (Now % 2 == 0)
			{
				if (Now == 0 && !FPressureDrillWall::Find(World, Runner->GetActorLocation(), 1300.f, 120.f, Runner, D.Wall))
				{
					UE_LOG(LogPressureNetDrill, Error, TEXT("NETDRILL no wall long enough"));
					return false;
				}
				for (TActorIterator<APressureIcePatch> It(World); It; ++It) { It->Destroy(); }
				const FVector Off = D.Wall.Normal;
				if (Now == 2)
				{
					for (float S = -50.f; S <= 1250.f; S += 55.f) { Ice->ServerPaint(Runner, D.Wall.Start + D.Wall.Along * S, Off, Move->GetWalkableFloorZ()); }
				}
				const FRotator Facing = (D.Wall.Along - Off * 0.1f).Rotation();
				Runner->GetController<APlayerController>()->ClientSetRotation(Facing);
				Runner->TeleportTo(D.Wall.Start + D.Wall.Along * 60.f + Off * 45.f, Facing);
				Move->SetMovementMode(MOVE_Falling);
				Move->Velocity = D.Wall.Along * 450.f - Off * 50.f;
			}
		}
		if (Now >= 4 && Now <= 5 && World->GetTimeSeconds() >= D.NextSay)
		{
			D.NextSay = World->GetTimeSeconds() + 0.1f;
			const FVector At = Runner->GetActorLocation();
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, At, At - D.Wall.Normal * 120.f, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(PressureNetDrill), false, Runner)))
			{
				Ice->ServerPaint(Runner, Hit.ImpactPoint, Hit.ImpactNormal, Move->GetWalkableFloorZ());
			}
		}
		return true;
	}

	bool TickDrill(TSharedRef<FNetDrill> D, float DeltaSeconds)
	{
		UWorld* World = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts()) { if (Context.WorldType == EWorldType::Game) { World = Context.World(); } }
		if (!World) { return true; }
		if (World->GetNetMode() == NM_Client)
		{
			APlayerController* PC = World->GetFirstPlayerController();
			if (APawn* Mine = PC ? PC->GetPawn() : nullptr)
			{
				D->bWasClient = true;
				// One lap every 4 s: always turning, so any difference in speed shows as a position error.
				if (D->bWall) { Mine->AddMovementInput(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector()); return true; } // the way the host faced you
				const float Angle = World->GetTimeSeconds() * UE_TWO_PI / 4.f;
				Mine->AddMovementInput(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f));
			}
			return true;
		}
		if (D->bWasClient) { Quit(World); return false; } // the host has gone
		APressureCharacter* Runner = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (It->IsValid() && !(*It)->IsLocalController()) { Runner = Cast<APressureCharacter>((*It)->GetPawn()); }
		}
		if (!Runner) { return true; }
		D->Clock += DeltaSeconds;
		if (D->Clock < 0.f) { return true; }
		if (D->bWall)
		{
			if (TickWall(*D, World, Runner)) { return true; }
			Quit(World);
			return false;
		}
		int32 Now = 0;
		while (Now < UE_ARRAY_COUNT(Phases) && D->Clock >= Phases[Now].Ends) { ++Now; }
		if (Now != D->Phase)
		{
			D->Phase = Now;
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL phase %s"), Now < UE_ARRAY_COUNT(Phases) ? Phases[Now].Name : TEXT("done"));
			if (Now >= UE_ARRAY_COUNT(Phases)) { Quit(World); return false; }
		}
		if (Now == 1)
		{
			for (D->HitsDue += DeltaSeconds * 20.f; D->HitsDue >= 1.f; D->HitsDue -= 1.f) { Runner->GetChill()->ServerHit(); }
		}
		const UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(Runner->GetCharacterMovement());
		if (Now >= 5)
		{
			// Ice laid under them as they go: from the second lap on they run on it, with gaps at the patches' edges.
			D->IceTime += Move->IsOnIce() ? DeltaSeconds : 0.f;
			const FVector At = Runner->GetActorLocation();
			FHitResult Floor;
			if (FMath::Frac(D->Clock * 5.f) < DeltaSeconds * 5.f && World->LineTraceSingleByChannel(Floor, At, At - FVector(0.f, 0.f, 400.f), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(PressureNetDrill), false, Runner)))
			{
				UPressureIceSubsystem::Get(World)->ServerPaint(Runner, Floor.ImpactPoint, Floor.ImpactNormal, Move->GetWalkableFloorZ());
			}
		}
		if (D->Clock >= D->NextSay)
		{
			D->NextSay = D->Clock + 0.5f;
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL t %.1f: chill %.1f, speed %.0f, on ice %.1f s so far, at %s"), D->Clock, Runner->GetChill()->GetChill(), Runner->GetVelocity().Size2D(), D->IceTime, *Runner->GetActorLocation().ToCompactString());
		}
		return true;
	}

	FAutoConsoleCommand NetDrillCommand(TEXT("PressureNetDrill"), TEXT("Two copies of the game: counts the movement corrections the Freeze Ray causes a joined player."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			TSharedRef<FNetDrill> D = MakeShared<FNetDrill>();
			D->bWall = Args.Contains(TEXT("wall"));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([D](float DeltaSeconds) { return TickDrill(D, DeltaSeconds); }));
		}));
}

#endif
