// PRESSURE - console test command "PressureNetDrill" (2026-12-22): does the Freeze Ray make a joined player's own movement
// stutter? Run it in two copies of the game, a listen host and a client joined to it, both with "Net PktLag=50" and
// "p.NetShowCorrections 1". The client's player runs in circles. The host chills them, lets it drain, then lays ice under
// them, and logs where each phase starts (lines start "NETDRILL"); the corrections logged in between are the result. Both
// copies quit at the end. "PressureNetDrill wall" (2026-12-23), in both copies, has them wall run instead: a plain wall, one
// iced beforehand, and one iced under them as they go. "PressureNetDrill gauntlets" (2026-12-23), in both copies: the joined
// player does each gauntlet move, and the greatsword's string and stab to compare with; "gauntlets_hit"
// puts the host's player in front of them. "PressureNetDrill coin" (2026-12-27), in both copies: the joined player throws a
// coin and shoots it with the hand cannon, six times; the host logs how each coin ended. Does nothing in shipping builds.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Combat/PressureChillComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureCoinActor.h"
#include "Weapons/PressureTarget.h"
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
		bool bMoves = false;
		bool bCoin = false;
		int32 Coins = 0;                    // host: how many are out
		float CoinOut = 0.f;                // host: when the last one left the hand
		int32 Shots = 0;
		int32 TargetHits = 0;
		bool bInWay = false; // the host's player stands in front, to be hit
		FVector Spot = FVector::ZeroVector; // host: where each move starts
		float Yaw = 0.f;
		float Top = 0.f;
		int32 Doing = -1;                   // client: the move the host asked for
		float Since = 0.f;
		int32 Step = 0;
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

	// The host faces the joined player for each one; the pitch says which it is, so nothing else needs sending.
	const TCHAR* const Moves[] = { TEXT("greatsword"), TEXT("shove"), TEXT("ram"), TEXT("uppercut"), TEXT("pound"), TEXT("rest"), TEXT("up_and_down"),
		TEXT("ram_jump"), TEXT("rest_2"), TEXT("ram_late_jump") };
	constexpr float MovePitch = 2.f; // degrees up per move
	constexpr float MoveReady = 1.4f, MoveTime = 3.4f; // the teleport and the switch, then the move

	/** Host: one tick of the gauntlets drill. False when it is over. */
	bool TickMoves(FNetDrill& D, UWorld* World, APressureCharacter* Runner)
	{
		const int32 Move = FMath::FloorToInt32(D.Clock / MoveTime);
		const int32 Now = Move * 2 + (D.Clock - Move * MoveTime >= MoveReady ? 1 : 0);
		D.Top = FMath::Max<float>(D.Top, Runner->GetActorLocation().Z);
		if (Now == D.Phase) { return true; }
		if (D.Phase >= 0 && D.Phase % 2 == 1)
		{
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL result %s: moved %.0f cm flat, top %.0f cm up, ended %.0f cm up"), Moves[D.Phase / 2],
				FVector::Dist2D(Runner->GetActorLocation(), D.Spot), D.Top - D.StartZ, Runner->GetActorLocation().Z - D.StartZ);
		}
		const bool bFirst = D.Phase < 0;
		D.Phase = Now;
		if (Move >= UE_ARRAY_COUNT(Moves)) { UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL phase done")); return false; }
		UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL phase %s%s"), Now % 2 == 0 ? TEXT("ready_") : TEXT(""), Moves[Move]);
		D.StartZ = D.Top = Runner->GetActorLocation().Z;
		if (Now % 2 == 1) { return true; }
		if (bFirst)
		{
			D.Spot = Runner->GetActorLocation();
			// The clearest way to go, so the moves are not cut short by a wall.
			float Best = 0.f;
			for (int32 i = 0; i < 16; ++i)
			{
				FHitResult Hit;
				const float Yaw = i * 22.5f;
				const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
				const float Room = World->SweepSingleByChannel(Hit, D.Spot, D.Spot + Dir * 2500.f, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PressureNetDrill), false, Runner)) ? Hit.Distance : 2500.f;
				if (Room > Best) { Best = Room; D.Yaw = Yaw; }
			}
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL room ahead: %.0f cm"), Best);
			// The host's own player may have spawned in the way, and would stop the stab and the ram.
			for (TActorIterator<APressureCharacter> It(World); It; ++It)
			{
				if (*It == Runner) { continue; }
				const FVector To = It->GetActorLocation() - D.Spot, Dir = FRotator(0.f, D.Yaw, 0.f).Vector();
				UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL host's player: %.0f cm ahead, %.0f cm aside"), FVector::DotProduct(To, Dir), (To - Dir * FVector::DotProduct(To, Dir)).Size());
				It->TeleportTo(D.Spot + Dir * (D.bInWay ? 100.f : -600.f), It->GetActorRotation(), false, true);
			}
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Knives, EPressureWeapon::HandCannon, EPressureWeapon::SniperRifle, EPressureWeapon::Coin,
				EPressureWeapon::SuperShotgun, EPressureWeapon::Greatsword, EPressureWeapon::Gauntlets };
			Runner->GetArsenal()->ServerSetSlots(Kit);
		}
		const FRotator Facing((Move + 1) * MovePitch, D.Yaw, 0.f);
		Runner->GetController<APlayerController>()->ClientSetRotation(Facing);
		Runner->GetCharacterMovement()->StopMovementImmediately();
		Runner->TeleportTo(D.Spot, FRotator(0.f, D.Yaw, 0.f));
		return true;
	}

	/** Client: does whichever move the host's facing asks for. */
	void PlayMoves(FNetDrill& D, APlayerController* PC, APressureCharacter* Me, float DeltaSeconds)
	{
		const float Pitch = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
		const int32 Asked = FMath::RoundToInt32(Pitch / MovePitch) - 1;
		if (Asked >= 0 && Asked < UE_ARRAY_COUNT(Moves) && Asked != D.Doing && FMath::Abs(Pitch - (Asked + 1) * MovePitch) < 0.2f) { D.Doing = Asked; D.Since = 0.f; D.Step = 0; }
		if (D.Doing < 0) { return; }
		D.Since += DeltaSeconds;
		UPressureArsenalComponent* Arsenal = Me->GetArsenal();
		auto Due = [&](int32 Step, float When) { if (D.Step != Step || D.Since < When) { return false; } ++D.Step; return true; };
		auto LookDown = [&] { PC->SetControlRotation(FRotator(-80.f, PC->GetControlRotation().Yaw, 0.f)); };
		constexpr float Go = MoveReady + 0.05f;
		if (Due(0, 0.3f)) { Arsenal->RequestSlot(D.Doing == 0 ? 5 : 6); }
		switch (D.Doing)
		{
		case 0: // held through slash, slash, stab
			if (Due(1, Go)) { Arsenal->FirePressed(); }
			if (Due(2, Go + 1.2f)) { Arsenal->FireReleased(); }
			break;
		case 1:
			if (Due(1, Go)) { Arsenal->FirePressed(); }
			if (Due(2, Go + 0.08f)) { Arsenal->FireReleased(); }
			break;
		case 2:
			if (Due(1, Go - 1.f)) { Arsenal->FirePressed(); }
			if (Due(2, Go + 0.1f)) { Arsenal->FireReleased(); }
			break;
		case 3:
			if (Due(1, Go)) { Arsenal->AltFirePressed(); }
			break;
		case 4:
			if (Due(1, Go)) { LookDown(); Arsenal->AltFirePressed(); }
			break;
		case 5: case 8: break; // standing still, while the uppercut and the pound, or the ram, cool
		case 7: case 9: // level, so the jump is all the height; the ram reaches this screen a round trip after the release
			if (Due(1, Go - 1.f)) { PC->SetControlRotation(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f)); Arsenal->FirePressed(); }
			if (Due(2, Go + 0.1f)) { Arsenal->FireReleased(); }
			if (Due(3, Go + (D.Doing == 7 ? 0.25f : 0.45f))) { Me->Jump(); }
			if (Due(4, Go + 0.55f)) { Me->StopJumping(); }
			break;
		default:
			if (Due(1, Go)) { Arsenal->AltFirePressed(); }
			if (Due(2, Go + 0.8f)) { LookDown(); Arsenal->AltFirePressed(); }
			break;
		}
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

	constexpr float CoinTry = 5.f; // seconds a throw, so there is always a coin back
	constexpr int32 CoinTries = 6;

	/** Client: throws a coin by its slot, changes to the hand cannon and shoots at the coin where this screen shows it. */
	void PlayCoins(FNetDrill& D, UWorld* World, APlayerController* PC, APressureCharacter* Me, float DeltaSeconds)
	{
		UPressureArsenalComponent* Arsenal = Me->GetArsenal();
		if (Arsenal->GetSlot(3) != EPressureWeapon::Coin) { return; } // the host's kit has not arrived
		D.Since += DeltaSeconds;
		auto Due = [&](int32 Step, float When) { if (D.Step != Step || D.Since < When) { return false; } ++D.Step; return true; };
		if (Due(0, 0.5f)) { PC->SetControlRotation(FRotator(10.f, PC->GetControlRotation().Yaw, 0.f)); Arsenal->RequestSlot(3); }
		if (Due(1, 0.65f)) { Arsenal->RequestSlot(1); }
		if (Due(2, 1.05f))
		{
			int32 Seen = 0;
			for (TActorIterator<APressureCoin> It(World); It; ++It) { ++Seen; PC->SetControlRotation((It->GetActorLocation() - Me->GetPawnViewLocation()).Rotation()); }
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL client shoots: %d coins in sight, %d left"), Seen, Arsenal->GetCharges().Get(EPressureWeapon::Coin));
			Arsenal->FirePressed();
		}
		if (Due(3, 1.15f)) { Arsenal->FireReleased(); }
		if (D.Since >= CoinTry) { D.Since = 0.f; D.Step = 0; }
	}

	/** Host: one tick of the coin drill. False when it is over. */
	bool TickCoins(FNetDrill& D, UWorld* World, APressureCharacter* Runner)
	{
		if (D.Phase < 0)
		{
			D.Phase = 0;
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Knives, EPressureWeapon::HandCannon, EPressureWeapon::SniperRifle, EPressureWeapon::Coin,
				EPressureWeapon::SuperShotgun, EPressureWeapon::Greatsword, EPressureWeapon::Gauntlets };
			Runner->GetArsenal()->ServerSetSlots(Kit);
			// 9 m from a dummy, in the open, for the shots to find.
			for (TActorIterator<APressureTarget> It(World); It && D.Shots == 0; ++It)
			{
				for (int32 i = 0; i < 8; ++i)
				{
					const FVector Spot = It->GetActorLocation() + FRotator(0.f, i * 45.f, 0.f).Vector() * 900.f + FVector(0.f, 0.f, 100.f);
					if (PressureCombat::CanSee(World, Spot, *It) && Runner->TeleportTo(Spot, Runner->GetActorRotation())) { D.Shots = 1; break; }
				}
			}
			D.Shots = 0;
		}
		int32 Out = 0, Hits = 0;
		for (TActorIterator<APressureCoin> It(World); It; ++It) { ++Out; }
		for (TActorIterator<APressureTarget> It(World); It; ++It) { Hits += It->GetHits(); }
		if (Out > D.Coins) { D.CoinOut = D.Clock; D.TargetHits = Hits; }
		if (Out < D.Coins)
		{
			// A coin nobody shoots takes a second to come down and lies there a moment.
			const float Lasted = D.Clock - D.CoinOut;
			++D.Phase;
			D.Shots += Lasted < 0.95f ? 1 : 0;
			UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL result coin %d: %s after %.2f s, %d dummy hits"), D.Phase, Lasted < 0.95f ? TEXT("shot") : TEXT("missed"), Lasted, Hits - D.TargetHits);
		}
		D.Coins = Out;
		if (D.Clock < CoinTry * (CoinTries + 1)) { return true; }
		UE_LOG(LogPressureNetDrill, Display, TEXT("NETDRILL coins thrown %d, shot %d"), D.Phase, D.Shots);
		return false;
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
				if (D->bCoin) { if (APressureCharacter* Me = Cast<APressureCharacter>(Mine)) { PlayCoins(*D, World, PC, Me, DeltaSeconds); } return true; }
				if (D->bMoves) { if (APressureCharacter* Me = Cast<APressureCharacter>(Mine)) { PlayMoves(*D, PC, Me, DeltaSeconds); } return true; }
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
		if (D->bCoin)
		{
			if (TickCoins(*D, World, Runner)) { return true; }
			Quit(World);
			return false;
		}
		if (D->bMoves)
		{
			if (TickMoves(*D, World, Runner)) { return true; }
			Quit(World);
			return false;
		}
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
			D->bCoin = Args.Contains(TEXT("coin"));
			D->bInWay = Args.Contains(TEXT("gauntlets_hit"));
			D->bMoves = D->bInWay || Args.Contains(TEXT("gauntlets"));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([D](float DeltaSeconds) { return TickDrill(D, DeltaSeconds); }));
		}));
}

#endif
