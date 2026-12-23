// PRESSURE - console test command "PressureNetDrill" (2026-12-22): does the Freeze Ray make a joined player's own movement
// stutter? Run it in two copies of the game, a listen host and a client joined to it, both with "Net PktLag=50" and
// "p.NetShowCorrections 1". The client's player runs in circles. The host chills them, lets it drain, then lays ice under
// them, and logs where each phase starts (lines start "NETDRILL"); the corrections logged in between are the result. Both
// copies quit at the end. Does nothing in shipping builds.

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
	};

	struct FNetDrillPhase
	{
		const TCHAR* Name;
		float Ends;
	};
	// Hits come at the Freeze Ray's 20 a second. The Chill holds for 5 s after the last, then drains in 1.
	const FNetDrillPhase Phases[] = { { TEXT("unchilled"), 4.f }, { TEXT("chilling"), 6.f }, { TEXT("held"), 10.5f }, { TEXT("draining"), 13.f }, { TEXT("after"), 16.f }, { TEXT("fresh_ice"), 20.5f }, { TEXT("old_ice"), 24.5f } };

	void Quit(UWorld* World)
	{
		if (APlayerController* PC = World->GetFirstPlayerController()) { PC->ConsoleCommand(TEXT("quit")); }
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
		FConsoleCommandDelegate::CreateLambda([]
		{
			TSharedRef<FNetDrill> D = MakeShared<FNetDrill>();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([D](float DeltaSeconds) { return TickDrill(D, DeltaSeconds); }));
		}));
}

#endif
