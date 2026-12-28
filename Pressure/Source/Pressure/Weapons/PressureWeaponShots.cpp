// PRESSURE - console test command "PressureWeaponShots" (2026-12-20): plays the 2026-12-20 weapons without a person at the
// keys, so it can be checked on its own. It equips the Sawed-Off, Bone Die, Sniper Rifle and Chain Hook, uses each on the training
// dummies, saves screenshots with the HUD to Saved/WeaponShots/ and logs before-and-after numbers (lines start "WEAPONSHOTS"),
// then quits. "PressureWeaponShots 1" only raises the sniper's scope and photographs it (run it at each aspect ratio).
// "PressureWeaponShots 2" plays the reworked greatsword (2026-12-21): its string (slash, slash, stab) on a dummy, then the whirlwind.
// "PressureWeaponShots 4" holds the lightning gun on a dummy, sweeps it off, and lets go (2026-12-21).
// "PressureWeaponShots 5" punches a dummy (V) at ranks D, B and S, with weapons in either hand and both, and flicks and shoots a coin (2026-12-21).
// "PressureWeaponShots 7" plays the freeze ray (2026-12-21): Chill on a dummy, an ice strip, speed lost on and off ice, and
// frame times before and with 60 patches down.
// "PressureWeaponShots 6" chills you yourself (2026-12-22) and photographs the frost on your screen at half and full Chill, in
// third person, and after it thaws.
// "PressureWeaponShots 8" ices a wall with the freeze ray (2026-12-23): a strip, the corner at its foot, and a patch by its end.
// "PressureWeaponShots 9" plays the gauntlets (2026-12-23): every move on a dummy, a ram into a wall, and as others see them.
// "PressureWeaponShots 10" plays how hits feel (2026-12-27): a flinch, a shatter, a thrown dummy and a thrown body.
// "PressureWeaponShots 12" measures the camera (2026-12-27): kicks, pushes, zoom, the landing dip and the lean into a wall run.
// "PressureWeaponShots 13" fires the sawed-off and the rocket at your feet and logs how high each throws you (2026-12-27).
// "PressureWeaponShots 11" measures the gauntlets' moves over open floor and cut short, and logs PASS or FAIL.
// Host only; it does nothing in shipping builds (Exec commands are compiled out).
#include "PressureCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "PressureMovementComponent.h"
#include "PressureCameraManager.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureTarget.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Weapons/PressureDrillWall.h"
#include "Weapons/PressureIcePatch.h"
#include "Weapons/PressureIceSubsystem.h"
#include "Misc/App.h"

DEFINE_LOG_CATEGORY_STATIC(LogPressureWeaponShots, Display, All);

namespace
{
	/** The training dummies visible from Eye within Reach, nearest first. */
	TArray<APressureTarget*> VisibleDummies(const APressureCharacter& Me, const FVector& Eye, float Reach)
	{
		TArray<APressureTarget*> Out;
		for (TActorIterator<APressureTarget> It(Me.GetWorld()); It; ++It)
		{
			const FVector At = UPressureMovementComponent::MeatHookPoint(*It);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShots), false, &Me);
			Params.AddIgnoredActor(*It);
			FHitResult Wall;
			if (FVector::Dist(Eye, At) <= Reach && !Me.GetWorld()->LineTraceSingleByChannel(Wall, Eye, At, ECC_Visibility, Params))
			{
				Out.Add(*It);
			}
		}
		Out.Sort([&](const APressureTarget& A, const APressureTarget& B) { return FVector::Dist(Eye, A.GetActorLocation()) < FVector::Dist(Eye, B.GetActorLocation()); });
		return Out;
	}

	/** Moves Me to the floor spot, 10-14 m from some dummy, that sees the most dummies within Reach. Returns how many it sees. */
	int32 MoveNearDummies(APressureCharacter& Me, float Reach)
	{
		UWorld* World = Me.GetWorld();
		const float HalfHeight = Me.GetSimpleCollisionHalfHeight();
		const float EyeHeight = Me.BaseEyeHeight;
		FVector Best = FVector::ZeroVector;
		int32 BestSeen = 0;
		for (TActorIterator<APressureTarget> It(World); It; ++It)
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS dummy %s at %s"), *It->GetName(), *It->GetActorLocation().ToString());
			for (int32 Step = 0; Step < 16; ++Step)
			{
				for (const float Distance : { 1400.f, 1000.f })
				{
					const FVector Dir = FRotator(0.f, Step * 22.5f, 0.f).Vector();
					const FVector Spot = It->GetActorLocation() + Dir * Distance;
					FHitResult Floor;
					FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShotsFloor), false, &Me);
					if (!World->LineTraceSingleByChannel(Floor, Spot + FVector(0.f, 0.f, 400.f), Spot - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params))
					{
						continue;
					}
					const FVector Stand = Floor.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 5.f);
					if (!Me.TeleportTo(Stand, Me.GetActorRotation(), true))
					{
						continue; // no room to stand
					}
					const int32 Seen = VisibleDummies(Me, Stand + FVector(0.f, 0.f, EyeHeight), Reach).Num();
					if (Seen > BestSeen)
					{
						BestSeen = Seen;
						Best = Stand;
					}
				}
			}
		}
		if (BestSeen > 0)
		{
			Me.TeleportTo(Best, Me.GetActorRotation());
		}
		return BestSeen;
	}
}

void APressureCharacter::PressureWeaponShots(int32 Mode)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !HasAuthority())
	{
		UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS needs the host's own character"));
		return;
	}
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("WeaponShots"));
	IFileManager::Get().MakeDirectory(*Folder, true);
	float Clock = 0.f;
	auto At = [this](float Seconds, TFunction<void()> Step)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, MoveTemp(Step)), FMath::Max(Seconds, 0.01f), false);
	};
	auto Shot = [Folder](const FString& Name)
	{
		const FString Path = Folder / Name + TEXT(".png");
		FScreenshotRequest::RequestScreenshot(Path, true, false); // with the HUD
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS screenshot %s"), *Path);
	};
	// Held a few frames: a press is acted on by the arsenal's next tick, so a same-frame release would fire nothing.
	auto Click = [this]
	{
		Arsenal->FirePressed();
		FTimerHandle Release;
		GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(this, [this] { Arsenal->FireReleased(); }), 0.15f, false);
	};
	auto Look = [this, PC](const FVector& Point) { PC->SetControlRotation((Point - GetPawnViewLocation()).Rotation()); };

	const int32 Moved = MoveNearDummies(*this, 1900.f);
	const TArray<APressureTarget*> Dummies = VisibleDummies(*this, GetActorLocation() + FVector(0.f, 0.f, BaseEyeHeight), 1900.f);
	UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS start mode %d at %s: %d dummies in sight within 19 m (best spot: %d)"), Mode, *GetActorLocation().ToString(), Dummies.Num(), Moved);
	// Each weapon starts from the same spot: the sawed-off and the die move you.
	const FVector Home = GetActorLocation();
	auto GoHome = [this, Home] { TeleportTo(Home, GetActorRotation()); GetCharacterMovement()->StopMovementImmediately(); };
	// A second in, after the game has put on your saved loadout.
	At(1.f, [this, Mode]
	{
		// Mode 3 swaps the chain hook for the machine gun; modes 7 and 8 put the freeze ray in slot 5.
		EPressureWeapon Kit[FPressureLoadoutRules::LoadoutSize];
		FPressureLoadoutRules::DefaultLoadout(Kit);
		Kit[0] = EPressureWeapon::SawedOff;
		Kit[1] = EPressureWeapon::BoneDie;
		Kit[2] = EPressureWeapon::SniperRifle;
		Kit[3] = Mode == 3 ? EPressureWeapon::MachineGun : Mode == 4 ? EPressureWeapon::LightningGun : EPressureWeapon::ChainHook;
		if (Mode == 7 || Mode == 8) { Kit[4] = EPressureWeapon::FreezeRay; }
		ApplyLoadout(Kit);
		FString Slots;
		for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i) { Slots += FString(FPressureArsenalRules::Spec(Arsenal->GetSlot(i)).Name) + TEXT(", "); }
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS slots now: %s"), *Slots);
	});
	Clock = 1.f;
	TWeakObjectPtr<APressureTarget> Near = Dummies.Num() > 0 ? Dummies[0] : nullptr;
	TWeakObjectPtr<APressureTarget> Far = Dummies.Num() > 0 ? Dummies.Last() : nullptr;
	TWeakObjectPtr<APressureTarget> Second = Dummies.Num() > 1 ? Dummies[Dummies.Num() - 2] : nullptr;

	if (Mode == 1)
	{
		// The scope alone, for the 16:10 / 16:9 / 21:9 checks.
		At(1.5f, [this] { Arsenal->RequestSlot(2); });
		At(2.8f, [this, Look, Near] { if (Near.IsValid()) { Look(UPressureMovementComponent::MeatHookPoint(Near.Get())); } Arsenal->AltFirePressed(); });
		At(3.6f, [this, Shot, PC] { int32 X = 0, Y = 0; PC->GetViewportSize(X, Y); Shot(FString::Printf(TEXT("scope_%dx%d"), X, Y)); });
		At(4.6f, [PC] { PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 3)
	{
		// The machine gun (slot 4): held, then held down on a dummy for 1.5 s.
		TSharedRef<int32> HitsBefore = MakeShared<int32>(0);
		auto HitsNow = [this]
		{
			int32 Sum = 0;
			for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Sum += It->GetHits(); }
			return Sum;
		};
		At(1.5f, [this] { Arsenal->RequestSlot(3); });
		At(2.6f, [this, PC, Shot] { PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); Shot(TEXT("machinegun_held")); });
		At(3.f, [this, Look, Near, HitsNow, HitsBefore]
		{
			if (Near.IsValid()) { Look(UPressureMovementComponent::MeatHookPoint(Near.Get())); }
			*HitsBefore = HitsNow();
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS machine gun: holding %s, dummy %.0f cm away"), FPressureArsenalRules::Spec(Arsenal->GetCurrent()).Name,
				Near.IsValid() ? FVector::Dist(GetActorLocation(), Near->GetActorLocation()) : -1.f);
			Arsenal->FirePressed();
		});
		At(3.7f, [Shot] { Shot(TEXT("machinegun_firing")); });
		At(4.5f, [this, HitsNow, HitsBefore]
		{
			Arsenal->FireReleased();
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS machine gun after 1.5 s held: hits %d -> %d"), *HitsBefore, HitsNow());
		});
		At(5.f, [PC] { PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 4)
	{
		// The lightning gun (slot 4): the bolt on a dummy, then swung off it while still held, then released.
		auto HitsNow = [this]
		{
			int32 Sum = 0;
			for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Sum += It->GetHits(); }
			return Sum;
		};
		TSharedRef<int32> HitsBefore = MakeShared<int32>(0);
		At(1.5f, [this] { Arsenal->RequestSlot(3); });
		At(2.8f, [this, Look, Near, HitsNow, HitsBefore]
		{
			if (Near.IsValid()) { Look(UPressureMovementComponent::MeatHookPoint(Near.Get())); }
			*HitsBefore = HitsNow();
			Arsenal->FirePressed();
		});
		At(3.3f, [Shot] { Shot(TEXT("lightning_on_target")); });
		At(3.8f, [this, HitsNow, HitsBefore, PC]
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS lightning gun held 1 s: holding %s, hits %d -> %d"), FPressureArsenalRules::Spec(Arsenal->GetCurrent()).Name, *HitsBefore, HitsNow());
			PC->SetControlRotation(GetControlRotation() + FRotator(4.f, 25.f, 0.f));
		});
		At(3.83f, [Shot] { Shot(TEXT("lightning_swung")); });
		At(4.3f, [this] { Arsenal->FireReleased(); });
		At(4.4f, [Shot] { Shot(TEXT("lightning_released")); });
		At(5.f, [PC] { PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 7)
	{
		// Average frame time from now over Seconds, logged under Label.
		auto FrameTime = [this, At](float Seconds, const FString& Label)
		{
			const uint64 Frames = GFrameCounter;
			const double Start = FPlatformTime::Seconds();
			At(Seconds, [this, Frames, Start, Label]
			{
				const double Ms = 1000.0 * (FPlatformTime::Seconds() - Start) / FMath::Max<uint64>(GFrameCounter - Frames, 1);
				const UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld());
				UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS frame %s: %.2f ms (%.0f fps), %d ice patches"), *Label, Ms, 1000.0 / Ms, Ice ? Ice->Num() : 0);
			});
		};
		auto Patches = [this] { const UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld()); return Ice ? Ice->Num() : 0; };
		// Speed after Seconds of gliding at 1200 cm/s with no input, from where you stand.
		auto Glide = [this, At](const FVector& Dir, float Seconds, const FString& Label)
		{
			GetCharacterMovement()->Velocity = Dir.GetSafeNormal2D() * 1200.f;
			At(Seconds, [this, Label, Seconds]
			{
				const UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(GetCharacterMovement());
				UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS glide %s: 1200 -> %.0f cm/s after %.2f s (on ice now: %d)"), *Label, GetVelocity().Size2D(), Seconds, Move && Move->IsOnIce() ? 1 : 0);
			});
		};
		FrameTime(0.9f, TEXT("before"));
		At(1.6f, [this] { Arsenal->RequestSlot(4); });
		At(2.6f, [this, PC, Shot] { PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); Shot(TEXT("freezeray_held")); });
		// Held on a dummy for 2.2 s: the Chill bar should fill (40 ticks).
		At(2.9f, [this, Look, Near]
		{
			if (Near.IsValid()) { Look(UPressureMovementComponent::MeatHookPoint(Near.Get())); }
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS freeze ray: holding %s, dummy %.0f cm away"), FPressureArsenalRules::Spec(Arsenal->GetCurrent()).Name,
				Near.IsValid() ? FVector::Dist(GetActorLocation(), Near->GetActorLocation()) : -1.f);
			Arsenal->FirePressed();
		});
		At(3.6f, [Shot, Near] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS chill after 0.7 s: %.1f"), UPressureChillComponent::ChillOf(Near.Get())); Shot(TEXT("freezeray_beam")); });
		At(5.1f, [this, Shot, Near]
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS chill after 2.2 s: %.1f"), UPressureChillComponent::ChillOf(Near.Get()));
			Shot(TEXT("freezeray_chilled"));
			Arsenal->FireReleased();
		});
		// Paint the floor ahead: aimed down and swept to the right for 1.5 s.
		TSharedRef<float> Yaw = MakeShared<float>(0.f);
		At(5.4f, [this, PC, Yaw] { *Yaw = GetControlRotation().Yaw; PC->SetControlRotation(FRotator(-40.f, *Yaw - 20.f, 0.f)); Arsenal->FirePressed(); });
		for (int32 Step = 1; Step <= 15; ++Step)
		{
			At(5.4f + Step * 0.1f, [PC, Yaw, Step] { PC->SetControlRotation(FRotator(-40.f, *Yaw - 20.f + Step * 2.7f, 0.f)); });
		}
		At(7.0f, [this, Shot, Patches] { Arsenal->FireReleased(); UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS ice strip: %d patches"), Patches()); Shot(TEXT("freezeray_ice")); });
		// The same 1200 cm/s glide off ice (behind you) and on the strip.
		At(7.3f, [this, Home, Yaw, Glide]
		{
			const FVector Back = -FRotator(0.f, *Yaw, 0.f).Vector();
			TeleportTo(Home + Back * 300.f, GetActorRotation());
			Glide(Back, 0.15f, TEXT("off ice"));
		});
		At(7.8f, [this, At, Yaw, Glide]
		{
			APressureIcePatch* First = nullptr;
			for (TActorIterator<APressureIcePatch> It(GetWorld()); It; ++It) { First = *It; break; }
			if (!First) { UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS no ice to glide on")); return; }
			TeleportTo(First->GetActorLocation() + FVector(0.f, 0.f, 100.f), GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
			At(0.3f, [this, Yaw, Glide] { Glide(FRotator(0.f, *Yaw + 90.f, 0.f).Vector(), 0.15f, TEXT("on ice")); });
		});
		// 60 patches round where you started, then the frame time again.
		At(8.8f, [this, Home]
		{
			UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld());
			for (int32 I = 0; Ice && I < 64; ++I)
			{
				const FVector Above = Home + FVector((I % 8 - 3.5f) * 170.f, (I / 8 - 3.5f) * 170.f, 0.f);
				FHitResult Floor;
				if (GetWorld()->LineTraceSingleByChannel(Floor, Above, Above - FVector(0.f, 0.f, 500.f), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(PressureWeaponShotsIce), false, this)))
				{
					Ice->ServerPaint(this, FVector(Floor.ImpactPoint), Floor.ImpactNormal, GetCharacterMovement()->GetWalkableFloorZ());
				}
			}
			TeleportTo(Home, GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
		});
		At(9.2f, [this, PC, Shot, FrameTime, Yaw] { PC->SetControlRotation(FRotator(-30.f, *Yaw, 0.f)); Shot(TEXT("freezeray_60patches")); });
		At(9.5f, [FrameTime] { FrameTime(0.8f, TEXT("with patches")); }); // clear of the screenshot's frame
		// The same view with every patch gone: the fair comparison for what 60 patches cost.
		At(10.4f, [this, FrameTime]
		{
			for (TActorIterator<APressureIcePatch> It(GetWorld()); It; ++It) { It->Destroy(); }
			FrameTime(1.f, TEXT("same view, patches removed"));
		});
		// The beam from outside: it must leave the gun in the body's hands.
		At(11.6f, [this, PC, Yaw] { PC->SetControlRotation(FRotator(-12.f, *Yaw, 0.f)); PressureThirdPerson(); Arsenal->FirePressed(); });
		At(12.6f, [Shot] { Shot(TEXT("freezeray_third")); });
		At(12.8f, [this] { Arsenal->FireReleased(); PressureThirdPerson(); });
		// Ice on the nearest ramp: it should lie along the slope.
		At(13.f, [this, PC]
		{
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShotsRamp), false, this);
			const float WalkableZ = GetCharacterMovement()->GetWalkableFloorZ();
			FHitResult Best;
			for (int32 I = 0; I < 10000; ++I)
			{
				const FVector Above = GetActorLocation() + FVector((I % 100 - 50) * 100.f, (I / 100 - 50) * 100.f, 600.f);
				FHitResult Floor;
				if (GetWorld()->LineTraceSingleByChannel(Floor, Above, Above - FVector(0.f, 0.f, 1200.f), ECC_Visibility, Params) && !Floor.bStartPenetrating
					&& Floor.ImpactNormal.Z < 0.97f && Floor.ImpactNormal.Z >= WalkableZ
					&& (!Best.bBlockingHit || FVector::DistSquared(Floor.ImpactPoint, GetActorLocation()) < FVector::DistSquared(Best.ImpactPoint, GetActorLocation())))
				{
					Best = Floor;
				}
			}
			if (!Best.bBlockingHit) { UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS no ramp near")); return; }
			const FVector Normal = Best.ImpactNormal;
			const FVector Down = FVector(Normal.X, Normal.Y, 0.f).GetSafeNormal();
			const FVector Along = FVector::CrossProduct(Normal, Down).GetSafeNormal();
			UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld());
			for (int32 Step = -1; Step <= 1; ++Step) { Ice->ServerPaint(this, FVector(Best.ImpactPoint) + Along * Step * 80.f, Normal, WalkableZ); }
			// 60 cm up the slope: on the patch now, but off it when patches lay flat (their height check failed or the ice floated).
			const FVector Uphill = FVector::CrossProduct(Along, Normal).GetSafeNormal();
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS ramp %.0f degrees at %s: %d patches, 60 cm along the slope on ice: %d and %d"), FMath::RadiansToDegrees(FMath::Acos(Normal.Z)),
				*Best.ImpactPoint.ToString(), Ice->Num(), Ice->IsOnIce(FVector(Best.ImpactPoint) + Uphill * 60.f) ? 1 : 0, Ice->IsOnIce(FVector(Best.ImpactPoint) - Uphill * 60.f) ? 1 : 0);
			TeleportTo(FVector(Best.ImpactPoint) + Down * 320.f + Along * 150.f + FVector(0.f, 0.f, 160.f), GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
			const FVector Point = Best.ImpactPoint;
			PC->SetControlRotation((Point - GetPawnViewLocation()).Rotation() + FRotator(12.f, 0.f, 0.f)); // the ice below the area's name
		});
		At(13.7f, [Shot] { Shot(TEXT("freezeray_ramp")); });
		At(14.3f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 8)
	{
		FPressureDrillWall Wall;
		if (!FPressureDrillWall::Find(GetWorld(), Home, 700.f, 650.f, this, Wall))
		{
			UE_LOG(LogPressureWeaponShots, Error, TEXT("WEAPONSHOTS no long wall near"));
			PC->ConsoleCommand(TEXT("quit"));
			return;
		}
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS wall at %s facing %s"), *Wall.Start.ToString(), *Wall.Normal.ToString());
		const FVector Mid = Wall.Start + Wall.Along * 350.f;
		auto Count = [this](const TCHAR* What)
		{
			int32 Walls = 0, Floors = 0;
			for (TActorIterator<APressureIcePatch> It(GetWorld()); It; ++It) { (FPressureIceRules::IsWall(It->GetActorUpVector()) ? Walls : Floors)++; }
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS %s: %d wall patches, %d floor patches"), What, Walls, Floors);
		};
		At(1.4f, [this, Mid, Wall] { TeleportTo(Mid + Wall.Normal * 550.f - FVector(0.f, 0.f, 300.f), GetActorRotation()); GetCharacterMovement()->StopMovementImmediately(); Arsenal->RequestSlot(4); });
		// The beam itself, swept along the wall.
		At(2.8f, [this, Look, Mid, Wall] { Look(Mid - Wall.Along * 250.f - FVector(0.f, 0.f, 130.f)); Arsenal->FirePressed(); });
		for (int32 Step = 1; Step <= 20; ++Step) { At(2.8f + Step * 0.08f, [Look, Mid, Wall, Step] { Look(Mid + Wall.Along * (Step * 25.f - 250.f) - FVector(0.f, 0.f, 130.f)); }); }
		At(4.5f, [Shot, Count] { Count(TEXT("strip")); Shot(TEXT("wallice_strip")); });
		// Down the wall and out over the floor at its foot.
		for (int32 Step = 0; Step <= 20; ++Step)
		{
			At(4.7f + Step * 0.07f, [Look, Mid, Wall, Step] { Look(Mid - FVector(0.f, 0.f, FMath::Min(420.f, 130.f + Step * 25.f)) + Wall.Normal * FMath::Max(0.f, (Step - 11) * 25.f)); });
		}
		At(6.3f, [this, Shot, Count] { Arsenal->FireReleased(); Count(TEXT("corner")); Shot(TEXT("wallice_corner")); });
		// Where the wall ends, sideways: walk along it until it does, and lay one just short of that.
		At(6.6f, [this, Look, Wall]
		{
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShotsWall), false, this);
			for (float S = 0.f; S < 12000.f; S += 10.f)
			{
				const FVector P = Wall.Start + Wall.Along * S;
				FHitResult Hit;
				if (GetWorld()->LineTraceSingleByChannel(Hit, P + Wall.Normal * 10.f, P - Wall.Normal * 10.f, ECC_Visibility, Params)) { continue; }
				UPressureIceSubsystem::Get(GetWorld())->ServerPaint(this, P - Wall.Along * 30.f, Wall.Normal, GetCharacterMovement()->GetWalkableFloorZ());
				UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS wall ends %.0f cm along"), S);
				GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				GetCharacterMovement()->StopMovementImmediately();
				TeleportTo(P + Wall.Normal * 350.f - Wall.Along * 60.f, GetActorRotation());
				Look(P);
				return;
			}
			UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS the wall doesn't end within 120 m"));
		});
		At(7.2f, [Shot] { Shot(TEXT("wallice_edge")); });
		At(7.9f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 13)
	{
		TSharedRef<float> Hurt = MakeShared<float>(0.f);
		TSharedRef<float> Top = MakeShared<float>(0.f);
		FTimerHandle Every;
		GetWorldTimerManager().SetTimer(Every, FTimerDelegate::CreateWeakLambda(this, [this, Top, Hurt, Home] { *Top = FMath::Max<float>(*Top, GetActorLocation().Z - Home.Z); *Hurt = FMath::Max(*Hurt, GetPressure()); }), 0.01f, true);
		At(1.6f, [this] { Arsenal->RequestSlot(0); });
		At(2.6f, [this, PC, Top, Click] { PC->SetControlRotation(FRotator(-85.f, GetControlRotation().Yaw, 0.f)); *Top = 0.f; Click(); });
		At(4.2f, [this, Top, GoHome] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS push: sawed-off at your feet, %.0f cm up"), *Top); GoHome(); Arsenal->RequestSlot(5); });
		At(5.4f, [Top, Click] { *Top = 0.f; Click(); });
		At(7.6f, [Top, PC, Hurt] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS push: rocket at your feet, %.0f cm up, your pressure peaked at %.1f%%"), *Top, *Hurt); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 12)
	{
		// Samples the view every frame against where you aim, and logs the furthest it went during each step.
		struct FSample { FRotator Most = FRotator::ZeroRotator; float Low = 0.f; float Narrow = 360.f; float Wide = 0.f; float LeanBefore = 0.f; float LeanOn = 0.f; };
		TSharedRef<FSample> S = MakeShared<FSample>();
		FTimerHandle Every;
		GetWorldTimerManager().SetTimer(Every, FTimerDelegate::CreateWeakLambda(this, [this, PC, S]
		{
			const APlayerCameraManager* Camera = PC->PlayerCameraManager;
			const FRotator Off = (Camera->GetCameraRotation() - GetControlRotation()).GetNormalized();
			if (FMath::Abs(Off.Pitch) > FMath::Abs(S->Most.Pitch)) { S->Most.Pitch = Off.Pitch; }
			if (FMath::Abs(Off.Yaw) > FMath::Abs(S->Most.Yaw)) { S->Most.Yaw = Off.Yaw; }
			if (FMath::Abs(Off.Roll) > FMath::Abs(S->Most.Roll)) { S->Most.Roll = Off.Roll; }
			S->Low = FMath::Min<float>(S->Low, Camera->GetCameraLocation().Z - FirstPersonCameraComponent->GetComponentLocation().Z);
			S->Narrow = FMath::Min(S->Narrow, Camera->GetFOVAngle());
			S->Wide = FMath::Max(S->Wide, Camera->GetFOVAngle());
			float& Lean = GetPressureMovement()->IsWallRunning() ? S->LeanOn : S->LeanBefore;
			if (FMath::Abs(Off.Roll) > FMath::Abs(Lean)) { Lean = Off.Roll; }
		}), 0.005f, true);
		auto Begin = [S] { *S = FSample(); };
		auto Report = [S](const TCHAR* What)
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS camera %s: pitch %.2f yaw %.2f roll %.2f, eye %.1f cm, FOV %.1f to %.1f, lean before the wall %.1f, on it %.1f"), What,
				S->Most.Pitch, S->Most.Yaw, S->Most.Roll, S->Low, S->Narrow, S->Wide, S->LeanBefore, S->LeanOn);
		};
		At(1.5f, [this]
		{
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Railcannon, EPressureWeapon::SuperShotgun, EPressureWeapon::AssaultRifle, EPressureWeapon::Coin,
				EPressureWeapon::Knives, EPressureWeapon::ChainWhip, EPressureWeapon::Greatsword };
			Arsenal->ServerSetSlots(Kit);
		});
		At(1.7f, [this] { Arsenal->RequestSlot(1); });
		At(2.4f, [this] { Arsenal->RequestSlot(0); });
		At(3.f, [PC, this, Begin] { PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); Begin(); });
		At(3.2f, [Report] { Report(TEXT("at rest")); });
		At(3.25f, [Begin, Click] { Begin(); Click(); });
		At(4.7f, [this, Report] { Report(TEXT("rail, charge and shot")); Arsenal->RequestSlot(1); });
		At(5.3f, [Begin, Click] { Begin(); Click(); });
		At(5.6f, [this, Report] { Report(TEXT("super shotgun")); Arsenal->RequestSlot(2); });
		At(6.6f, [this, Begin] { Begin(); Arsenal->FirePressed(); });
		At(7.2f, [this, Report] { Arsenal->FireReleased(); Report(TEXT("rifle held 0.6 s")); });
		At(7.6f, [this, Begin] { Begin(); DashPressed(); });
		At(8.1f, [this, Report, GoHome] { Report(TEXT("dash")); GoHome(); });
		At(8.7f, [this, Begin] { Begin(); APressureCameraManager::ShakeNear(GetWorld(), GetPawnViewLocation() - GetActorRightVector() * 150.f, 350.f); });
		At(9.1f, [this, Report, Begin] { Report(TEXT("blast on the left")); Begin(); APressureCameraManager::PushPawn(this, -GetActorForwardVector(), FPressureShakeRules::PushDegrees(FPressureShakeRules::HurtTrauma(30.f))); });
		At(9.5f, [Report] { Report(TEXT("hit from the front")); });
		At(9.6f, [this, Begin, Home] { Begin(); TeleportTo(Home + FVector(0.f, 0.f, 900.f), GetActorRotation()); });
		At(11.4f, [Report, GoHome] { Report(TEXT("a 9 m drop")); GoHome(); });
		At(11.8f, [this, Begin] { Begin(); Jump(); });
		At(12.8f, [this, Report, Begin, PC, Home]
		{
			StopJumping();
			Report(TEXT("a plain jump"));
			// The nearest tall wall: jump along it, drifting in from 3.5 m up.
			FVector Spot = FVector::ZeroVector, Out = FVector::ZeroVector;
			float Best = 6000.f;
			for (int32 i = 0; i < 32; ++i)
			{
				const FVector Dir = FRotator(0.f, i * 11.25f, 0.f).Vector();
				const FVector From = Home + FVector(0.f, 0.f, 200.f);
				FHitResult Wall;
				if (GetWorld()->LineTraceSingleByObjectType(Wall, From, From + Dir * Best, FCollisionObjectQueryParams(ECC_WorldStatic)) && FMath::Abs(Wall.ImpactNormal.Z) < 0.1f && Wall.Distance > 300.f)
				{
					Best = Wall.Distance;
					Spot = Wall.ImpactPoint;
					Out = Wall.ImpactNormal.GetSafeNormal2D();
				}
			}
			if (Out.IsZero()) { UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS no wall to run on")); return; }
			const FVector Along = FVector::CrossProduct(FVector::UpVector, Out);
			TeleportTo(Spot + Out * 190.f, Along.Rotation());
			PC->SetControlRotation(Along.Rotation());
			GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			GetCharacterMovement()->Velocity = Along * 700.f - Out * 350.f + FVector(0.f, 0.f, 300.f);
			Begin();
		});
		for (int32 i = 0; i < 40; ++i) { At(12.81f + i * 0.01f, [this] { AddMovementInput(GetActorForwardVector()); }); }
		At(13.4f, [Report] { Report(TEXT("into a wall run")); });
		At(13.8f, [PC] { PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 10)
	{
		// Each strike goes through ServerStrike, as a weapon's does, but across your view, so the lean and the flight can be seen. A second body stands in for another player.
		TSharedRef<TWeakObjectPtr<APressureCharacter>> Other = MakeShared<TWeakObjectPtr<APressureCharacter>>();
		auto Hit = [this](AActor* Victim, EPressureWeapon W, float Flat, const FVector& Dir)
		{
			if (!Victim) { return; }
			FPressureStrike Strike;
			Strike.Victim = Victim;
			Strike.Attack = W;
			Strike.SourceRank = 3; // high enough to finish
			Strike.Point = UPressureMovementComponent::MeatHookPoint(Victim);
			Strike.Dir = Dir;
			Strike.FlatDamage = Flat;
			Combo->ServerStrike(Strike);
		};
		auto Burst = [At, Shot](float From, const TCHAR* Name, int32 Count, float Every)
		{
			for (int32 i = 0; i < Count; ++i) { At(From + i * Every, [Shot, Name, i] { Shot(FString::Printf(TEXT("%s_%d"), Name, i)); }); }
		};
		At(1.6f, [this, Near, Look, Home, Other]
		{
			if (!Near.IsValid()) { return; }
			const FVector Away = (Home - Near->GetActorLocation()).GetSafeNormal2D();
			TeleportTo(FVector(Near->GetActorLocation().X, Near->GetActorLocation().Y, Home.Z) + Away * 380.f, GetActorRotation());
			Look(UPressureMovementComponent::MeatHookPoint(Near.Get()));
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Away) * 170.f;
			*Other = GetWorld()->SpawnActor<APressureCharacter>(GetClass(), FVector(Near->GetActorLocation().X, Near->GetActorLocation().Y, Home.Z) + Side + Away * 80.f, Away.Rotation(), Params);
		});
		At(2.6f, [Shot] { Shot(TEXT("feel_rest")); });
		At(3.f, [this, Hit, Near, Other] { Hit(Near.Get(), EPressureWeapon::Greatsword, 20.f, GetActorRightVector()); Hit(Other->Get(), EPressureWeapon::Greatsword, 20.f, GetActorRightVector()); });
		Burst(3.03f, TEXT("feel_flinch"), 3, 0.1f);
		At(4.f, [Near] { if (UPressureChillComponent* Chill = Near.IsValid() ? Near->FindComponentByClass<UPressureChillComponent>() : nullptr) { for (int32 i = 0; i < 40; ++i) { Chill->ServerHit(); } } });
		At(4.3f, [Shot] { Shot(TEXT("feel_frozen")); });
		At(4.6f, [this, Hit, Near] { Hit(Near.Get(), EPressureWeapon::Greatsword, 20.f, GetActorRightVector()); });
		Burst(4.64f, TEXT("feel_shatter"), 3, 0.1f);
		At(5.2f, [Near] { if (Near.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS shatter: %.1f damage from a hit of 20, chill now %.1f"), Near->GetLastDamage(), UPressureChillComponent::ChillOf(Near.Get())); } });
		At(5.6f, [this, Hit, Near] { Hit(Near.Get(), EPressureWeapon::SuperShotgun, 400.f, GetActorRightVector()); });
		Burst(5.7f, TEXT("feel_dummy"), 4, 0.2f);
		At(7.f, [Hit, Other, this]
		{
			if (Other->IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS body at %s"), *(*Other)->GetMesh()->GetBoneLocation(TEXT("pelvis")).ToString()); }
			Hit(Other->Get(), EPressureWeapon::Greatsword, 400.f, -GetActorRightVector());
		});
		Burst(7.1f, TEXT("feel_body"), 4, 0.2f);
		At(8.2f, [Other] { if (Other->IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS body after 1.2 s at %s"), *(*Other)->GetMesh()->GetBoneLocation(TEXT("pelvis")).ToString()); } });
		At(9.f, [PC] { PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 9)
	{
		auto DummyAt = [this, PC, Near, Home](float Distance, float Pitch)
		{
			if (!Near.IsValid()) { return; }
			const FVector Away = (Home - Near->GetActorLocation()).GetSafeNormal2D();
			TeleportTo(FVector(Near->GetActorLocation().X, Near->GetActorLocation().Y, Home.Z) + Away * Distance, GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation(FRotator(Pitch, (-Away).Rotation().Yaw, 0.f));
		};
		struct FMark { int32 Hits = 0; FVector Me = FVector::ZeroVector; FVector Dummy = FVector::ZeroVector; };
		TSharedRef<FMark> From = MakeShared<FMark>();
		auto Mark = [this, Near, From] { From->Me = GetActorLocation(); if (Near.IsValid()) { From->Hits = Near->GetHits(); From->Dummy = Near->GetActorLocation(); } };
		auto Report = [this, Near, From](const TCHAR* What)
		{
			if (!Near.IsValid()) { return; }
			const FVector Me = GetActorLocation() - From->Me, It = Near->GetActorLocation() - From->Dummy;
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS gauntlets %s: %d hits, last damage %.2f; I moved %.0f flat %.0f up, the dummy %.0f flat %.0f up; charge %.2f; cooling: shove %.2f ram %.2f uppercut %.2f slam %.2f"),
				What, Near->GetHits() - From->Hits, Near->GetLastDamage(), Me.Size2D(), Me.Z, It.Size2D(), It.Z, Arsenal->GetGauntletCharge(),
				Arsenal->GetGauntletCooldown(0), Arsenal->GetGauntletCooldown(1), Arsenal->GetGauntletCooldown(2), Arsenal->GetGauntletCooldown(3));
		};
		At(1.5f, [this]
		{
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Knives, EPressureWeapon::HandCannon, EPressureWeapon::SniperRifle, EPressureWeapon::Coin,
				EPressureWeapon::SuperShotgun, EPressureWeapon::ChainWhip, EPressureWeapon::Gauntlets };
			Arsenal->ServerSetSlots(Kit);
		});
		At(2.f, [this] { Arsenal->RequestSlot(6); });
		At(2.8f, [DummyAt] { DummyAt(500.f, 0.f); });
		At(3.3f, [Shot] { Shot(TEXT("gauntlets_held")); });
		// A shove, then one with the other fist.
		At(3.6f, [this, DummyAt, Mark] { DummyAt(200.f, -5.f); Mark(); Arsenal->FirePressed(); });
		At(3.68f, [this] { Arsenal->FireReleased(); });
		At(3.82f, [Shot] { Shot(TEXT("gauntlets_shove_left")); });
		At(4.5f, [Report] { Report(TEXT("shove")); });
		At(4.6f, [this, DummyAt, Mark] { DummyAt(200.f, -5.f); Arsenal->FirePressed(); });
		At(4.68f, [this] { Arsenal->FireReleased(); });
		At(4.82f, [Shot] { Shot(TEXT("gauntlets_shove_right")); });
		// A full ram from 8 m.
		At(5.6f, [this, DummyAt, Mark] { DummyAt(800.f, 0.f); Mark(); Arsenal->FirePressed(); });
		At(6.2f, [Shot] { Shot(TEXT("gauntlets_charge_half")); });
		At(6.75f, [Shot, Report] { Shot(TEXT("gauntlets_charge_full")); Report(TEXT("charged")); });
		At(6.85f, [this] { Arsenal->FireReleased(); });
		At(7.0f, [Shot] { Shot(TEXT("gauntlets_ram")); });
		At(7.9f, [Report] { Report(TEXT("ram from 8 m")); });
		At(8.4f, [this, DummyAt, Mark] { DummyAt(200.f, 0.f); Mark(); Arsenal->AltFirePressed(); });
		At(8.6f, [Shot] { Shot(TEXT("gauntlets_uppercut")); });
		At(9.2f, [Report] { Report(TEXT("uppercut, near the top")); });
		At(10.8f, [Report] { Report(TEXT("uppercut, landed")); });
		At(11.f, [this, DummyAt, Mark] { DummyAt(200.f, -60.f); Mark(); Arsenal->AltFirePressed(); });
		for (int32 i = 0; i < 3; ++i) { At(11.2f + 0.13f * i, [Shot, i] { Shot(FString::Printf(TEXT("gauntlets_pound_%d"), i)); }); }
		At(11.6f, [Report] { Report(TEXT("pound from the ground")); });
		// Full ram with the dummy 3 m from a wall: a second hit when it reaches the wall.
		At(11.8f, [this, PC, Near, Mark]
		{
			FPressureDrillWall Wall;
			if (!Near.IsValid() || !FPressureDrillWall::Find(GetWorld(), GetActorLocation(), 400.f, 100.f, this, Wall)) { UE_LOG(LogPressureWeaponShots, Warning, TEXT("WEAPONSHOTS no wall")); return; }
			const FVector Spot = Wall.Start + Wall.Along * 200.f;
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShots), false, this);
			Params.AddIgnoredActor(Near.Get());
			if (!GetWorld()->LineTraceSingleByChannel(Floor, Spot + Wall.Normal * 300.f, Spot + Wall.Normal * 300.f - FVector(0.f, 0.f, 1000.f), ECC_Visibility, Params)) { return; }
			Near->SetActorLocation(Floor.ImpactPoint);
			const bool bRoom = TeleportTo(Floor.ImpactPoint + Wall.Normal * 500.f + FVector(0.f, 0.f, GetSimpleCollisionHalfHeight() + 5.f), GetActorRotation());
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS gauntlets at a wall, room %d"), bRoom);
			PC->SetControlRotation(FRotator(0.f, (-Wall.Normal).Rotation().Yaw, 0.f));
			Mark();
			Arsenal->FirePressed();
		});
		At(12.9f, [this] { Arsenal->FireReleased(); });
		At(13.2f, [Shot] { Shot(TEXT("gauntlets_wall")); });
		At(13.3f, [Shot] { Shot(TEXT("gauntlets_cooldowns")); });
		At(14.f, [Report] { Report(TEXT("ram into a wall (2 hits)")); });
		// Up with the uppercut, down with the pound. A pound that is still cooling must not become an uppercut.
		At(15.f, [this, DummyAt, Mark, GoHome] { GoHome(); DummyAt(200.f, -60.f); Mark(); Arsenal->AltFirePressed(); });
		At(15.3f, [Report, Shot] { Report(TEXT("pound while cooling (nothing)")); Shot(TEXT("gauntlets_cooling_notice")); });
		At(17.6f, [this, DummyAt, Mark] { DummyAt(200.f, 0.f); Mark(); Arsenal->AltFirePressed(); });
		At(18.4f, [this, PC, Report] { Report(TEXT("uppercut again")); PC->SetControlRotation(FRotator(-80.f, GetControlRotation().Yaw, 0.f)); Arsenal->AltFirePressed(); });
		for (int32 i = 0; i < 3; ++i) { At(18.45f + 0.13f * i, [Shot, i] { Shot(FString::Printf(TEXT("gauntlets_dive_%d"), i)); }); }
		At(19.2f, [Report] { Report(TEXT("pound from the top")); });
		At(19.4f, [this, DummyAt] { DummyAt(180.f, 0.f); Arsenal->MeleePressed(); });
		At(19.5f, [Shot] { Shot(TEXT("gauntlets_punch")); });
		// Letting go as you switch away throws nothing and keeps nothing.
		At(20.f, [this, DummyAt, Mark] { DummyAt(200.f, 0.f); Mark(); Arsenal->FirePressed(); });
		At(20.6f, [this] { Arsenal->RequestSlot(1); });
		At(20.7f, [this] { Arsenal->FireReleased(); });
		At(21.4f, [Report, Shot] { Report(TEXT("switched away while charging (nothing)")); Shot(TEXT("gauntlets_gone")); });
		// As others see it.
		At(21.5f, [this, DummyAt] { DummyAt(400.f, 0.f); Arsenal->RequestSlot(6); PressureThirdPerson(); OrbitOffset = FRotator(-5.f, 145.f, 0.f); });
		At(22.6f, [this, Shot] { Shot(TEXT("gauntlets_body")); });
		At(22.7f, [this] { Arsenal->FirePressed(); });
		At(23.7f, [Shot] { Shot(TEXT("gauntlets_body_charge")); });
		At(23.8f, [this] { Arsenal->FireReleased(); });
		At(23.9f, [Shot] { Shot(TEXT("gauntlets_body_ram")); });
		At(24.6f, [this, DummyAt] { DummyAt(200.f, 0.f); Arsenal->AltFirePressed(); });
		At(24.8f, [Shot] { Shot(TEXT("gauntlets_body_uppercut")); });
		// The pound's ring, which your own body hides from your own eyes.
		At(26.5f, [this, PC, DummyAt] { DummyAt(200.f, -60.f); Arsenal->AltFirePressed(); PC->SetControlRotation(FRotator(-10.f, GetControlRotation().Yaw, 0.f)); });
		for (int32 i = 0; i < 3; ++i) { At(26.75f + 0.12f * i, [Shot, i] { Shot(FString::Printf(TEXT("gauntlets_body_pound_%d"), i)); }); }
		At(27.4f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 11)
	{
		// Each gauntlet move over open floor, and cut short: none may fling you further than the move itself (2026-12-23).
		float Yaw = 0.f, Room = 0.f;
		for (int32 i = 0; i < 16; ++i)
		{
			FHitResult Hit;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWeaponShots), false, this);
			const float Clear = GetWorld()->SweepSingleByChannel(Hit, Home, Home + FRotator(0.f, i * 22.5f, 0.f).Vector() * 4000.f, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(50.f), Params) ? Hit.Distance : 4000.f;
			if (Clear > Room) { Room = Clear; Yaw = i * 22.5f; }
		}
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS open floor: %.0f cm"), Room);
		TSharedRef<float> Top = MakeShared<float>(0.f);
		for (int32 i = 0; i < 500; ++i) { At(3.f + i * 0.05f, [this, Top] { *Top = FMath::Max<float>(*Top, GetActorLocation().Z); }); }
		auto Ready = [this, PC, GoHome, Yaw, Top](float Pitch) { GoHome(); *Top = GetActorLocation().Z; PC->SetControlRotation(FRotator(Pitch, Yaw, 0.f)); };
		auto Judge = [this, Home, Top](const TCHAR* What, float Value, float Min, float Max)
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS %s %s: %.0f cm, allowed %.0f to %.0f"), Value >= Min && Value <= Max ? TEXT("PASS") : TEXT("FAIL"), What, Value, Min, Max);
		};
		auto Flat = [this, Home] { return static_cast<float>(FVector::Dist2D(GetActorLocation(), Home)); };
		At(1.5f, [this]
		{
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Knives, EPressureWeapon::HandCannon, EPressureWeapon::SniperRifle, EPressureWeapon::Coin,
				EPressureWeapon::SuperShotgun, EPressureWeapon::ChainWhip, EPressureWeapon::Gauntlets };
			Arsenal->ServerSetSlots(Kit);
		});
		At(2.f, [this] { Arsenal->RequestSlot(6); });
		At(3.f, [this, Ready] { Ready(85.f); Arsenal->FirePressed(); });
		At(4.15f, [this] { Arsenal->FireReleased(); });
		At(4.25f, [this] { Arsenal->RequestSlot(1); });
		At(7.4f, [Judge, Top, Home] { Judge(TEXT("ram up, switched away: height"), *Top - Home.Z, 150.f, 1200.f); });
		At(7.5f, [this] { Arsenal->RequestSlot(6); });
		At(8.4f, [this, Ready, Near]
		{
			Ready(0.f);
			if (Near.IsValid()) { Near->SetActorLocation(GetActorLocation() - GetControlRotation().Vector() * 80.f - FVector(0.f, 0.f, GetSimpleCollisionHalfHeight())); }
			Arsenal->FirePressed();
		});
		At(9.55f, [this] { Arsenal->FireReleased(); });
		At(10.4f, [this, Judge, Flat, Near] { Judge(TEXT("ram with an enemy at your back: distance"), Flat(), 800.f, 1500.f); if (Near.IsValid()) { Near->SetActorLocation(Near->GetActorLocation() + FVector(0.f, 0.f, 3000.f)); } });
		At(10.5f, [this, Ready] { Ready(-30.f); Arsenal->AltFirePressed(); });
		At(12.4f, [Judge, Flat] { Judge(TEXT("pound looking 30 degrees down: distance"), Flat(), 0.f, 400.f); });
		At(12.6f, [this, Ready] { Ready(0.f); Arsenal->FirePressed(); });
		At(13.75f, [this] { Arsenal->FireReleased(); });
		At(13.9f, [this] { Arsenal->AltFirePressed(); });
		At(16.2f, [Judge, Flat] { Judge(TEXT("ram cut short by an uppercut: distance"), Flat(), 300.f, 1700.f); });
		// Jumps in the ram (2026-12-24): over open floor, into an enemy, and over cover 80 cm high.
		At(16.4f, [Ready] { Ready(0.f); });
		At(17.f, [this] { Arsenal->FirePressed(); });
		At(18.2f, [this] { Arsenal->FireReleased(); });
		At(18.35f, [this] { DoJumpStart(); });
		At(18.45f, [this] { DoJumpEnd(); });
		At(18.7f, [this, Judge] { Judge(TEXT("jump in a ram: jumps used"), JumpCurrentCount, 1.f, 1.f); });
		At(19.1f, [Judge, Flat, Top, Home] { Judge(TEXT("jump in a ram: height"), *Top - Home.Z, 150.f, 230.f); Judge(TEXT("jump in a ram: distance"), Flat(), 900.f, 1700.f); });
		At(21.f, [this, Ready, Near]
		{
			Ready(0.f);
			if (Near.IsValid()) { Near->SetActorLocation(GetActorLocation() + GetControlRotation().Vector() * 500.f - FVector(0.f, 0.f, GetSimpleCollisionHalfHeight())); }
		});
		At(21.2f, [this] { Arsenal->FirePressed(); });
		At(22.5f, [this] { Arsenal->FireReleased(); });
		At(22.55f, [this] { DoJumpStart(); });
		At(22.65f, [this] { DoJumpEnd(); });
		At(23.3f, [Judge, Flat, Top, Home, Near]
		{
			Judge(TEXT("jump in a ram that hits: height"), *Top - Home.Z, 5.f, 120.f);
			Judge(TEXT("jump in a ram that hits: distance"), Flat(), 250.f, 520.f);
			if (Near.IsValid()) { Near->SetActorLocation(Near->GetActorLocation() + FVector(0.f, 0.f, 3000.f)); }
		});
		At(25.f, [this, Ready]
		{
			Ready(0.f);
			const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetSimpleCollisionHalfHeight());
			if (AStaticMeshActor* Cover = GetWorld()->SpawnActor<AStaticMeshActor>(Feet + GetControlRotation().Vector() * 450.f + FVector(0.f, 0.f, 40.f), FRotator(0.f, GetControlRotation().Yaw, 0.f)))
			{
				Cover->SetMobility(EComponentMobility::Movable);
				Cover->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Cover->SetActorScale3D(FVector(0.5f, 6.f, 0.8f));
			}
		});
		At(25.3f, [this] { Arsenal->FirePressed(); });
		At(26.6f, [this] { Arsenal->FireReleased(); });
		At(26.63f, [this] { DoJumpStart(); });
		At(26.73f, [this] { DoJumpEnd(); });
		At(27.5f, [Judge, Flat] { Judge(TEXT("jump in a ram over cover: distance"), Flat(), 700.f, 1700.f); });
		At(27.7f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 6)
	{
		auto ChillMe = [this](int32 Hits)
		{
			for (int32 i = 0; i < Hits; ++i) { Chill->ServerHit(); }
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS my chill: %.1f"), Chill->GetChill());
		};
		At(1.5f, [this, PC] { PC->SetControlRotation(FRotator(-5.f, GetControlRotation().Yaw, 0.f)); });
		At(1.6f, [Shot] { Shot(TEXT("frost_none")); });
		At(1.7f, [ChillMe] { ChillMe(20); });
		At(3.0f, [this, Shot] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS frost reach %.3f"), FrostShownReach); Shot(TEXT("frost_half")); });
		At(3.1f, [ChillMe] { ChillMe(20); });
		At(4.4f, [this, Shot] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS frost reach %.3f"), FrostShownReach); Shot(TEXT("frost_full")); });
		At(4.5f, [this] { PressureThirdPerson(); });
		At(5.3f, [Shot] { Shot(TEXT("frost_third")); });
		At(5.4f, [this] { PressureThirdPerson(); });
		// The Chill waits 5 s after the last hit, then drains in about a second.
		At(10.6f, [this, Shot] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS thawed: chill %.1f, frost reach %.3f"), Chill->GetChill(), FrostShownReach); Shot(TEXT("frost_gone")); });
		At(11.f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 2)
	{
		// The greatsword (slot 7). Each move starts a set distance from the nearest dummy, looking at it.
		auto DummyAt = [this, PC, Near, Home](float Distance)
		{
			if (!Near.IsValid()) { return; }
			const FVector Away = (Home - Near->GetActorLocation()).GetSafeNormal2D();
			TeleportTo(FVector(Near->GetActorLocation().X, Near->GetActorLocation().Y, Home.Z) + Away * Distance, GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation((UPressureMovementComponent::MeatHookPoint(Near.Get()) - GetPawnViewLocation()).Rotation());
		};
		auto HitsNow = [this]
		{
			int32 Sum = 0;
			for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Sum += It->GetHits(); }
			return Sum;
		};
		TSharedRef<int32> HitsBefore = MakeShared<int32>(0);
		TSharedRef<FVector> From = MakeShared<FVector>(FVector::ZeroVector);
		At(1.5f, [this] { SetAdvanced(EPressureWeapon::Greatsword); });
		At(2.f, [this] { Arsenal->RequestSlot(FPressureArsenalRules::NumSlots - 1); });
		At(3.2f, [this, PC, Shot] { PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); Shot(TEXT("greatsword_held")); });
		auto Report = [this, Near, HitsNow, HitsBefore, From](const TCHAR* What)
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS %s: hits %d -> %d, last damage %.2f, moved %.0f cm flat and %.0f up, dummy %.0f cm away, spinning %d, whirlwind cooldown %.2f"),
				What, *HitsBefore, HitsNow(), Near.IsValid() ? Near->GetLastDamage() : 0.f, FVector::Dist2D(*From, GetActorLocation()), GetActorLocation().Z - From->Z,
				Near.IsValid() ? FVector::Dist2D(GetActorLocation(), Near->GetActorLocation()) : -1.f, Arsenal->IsWhirling(), Arsenal->GetWhirlwindCooldown());
		};
		auto Mark = [this, HitsNow, HitsBefore, From] { *HitsBefore = HitsNow(); *From = GetActorLocation(); };
		// The string, held down 3 m from the dummy: a swing, a swing back, the stab (which stops 90 cm from it).
		At(3.6f, [this, DummyAt, Mark] { DummyAt(300.f); Mark(); Arsenal->FirePressed(); });
		At(3.85f, [Shot] { Shot(TEXT("greatsword_swing")); });
		At(4.25f, [Shot] { Shot(TEXT("greatsword_swing_back")); });
		At(4.4f, [Report] { Report(TEXT("two swings")); });
		At(4.8f, [this] { Arsenal->FireReleased(); });
		At(5.4f, [Report] { Report(TEXT("stab from 3 m")); });
		// From 6.2 m the swings miss and the 5.5 m stab carries you there.
		At(6.8f, [this, DummyAt, Mark] { DummyAt(620.f); Mark(); Arsenal->FirePressed(); });
		At(7.95f, [this, Shot] { Arsenal->FireReleased(); Shot(TEXT("greatsword_stab")); });
		At(8.7f, [Report, Shot] { Report(TEXT("stab from 6.2 m")); Shot(TEXT("greatsword_stab_landed")); });
		// The whirlwind held: a 9 m rush through the dummy, then spinning until it stops by itself after 3 s.
		At(9.8f, [this, DummyAt, Mark] { DummyAt(700.f); Mark(); Arsenal->AltFirePressed(); });
		At(10.f, [Shot] { Shot(TEXT("greatsword_whirlwind_1")); });
		At(10.15f, [Shot] { Shot(TEXT("greatsword_whirlwind_2")); });
		At(10.7f, [Report] { Report(TEXT("whirlwind through the dummy, 0.9 s")); });
		At(11.8f, [Report, Shot] { Report(TEXT("whirlwind held 2 s")); Shot(TEXT("greatsword_whirlwind_3")); });
		At(12.9f, [Shot] { Shot(TEXT("greatsword_whirlwind_4")); });
		At(13.3f, [this, Report] { Report(TEXT("whirlwind held 3.5 s")); Arsenal->AltFireReleased(); });
		At(13.8f, [Shot] { Shot(TEXT("greatsword_after")); });
		// The second, away from the dummy, let go after 0.3 s.
		At(18.4f, [this, PC, DummyAt, Mark]
		{
			DummyAt(300.f);
			PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw + 180.f, 0.f));
			Mark();
			Arsenal->AltFirePressed();
		});
		At(18.7f, [this] { Arsenal->AltFireReleased(); });
		At(19.6f, [Report] { Report(TEXT("whirlwind let go after 0.3 s")); });
		At(20.f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	if (Mode == 5)
	{
		auto DummyAt = [this, PC, Near, Home](float Distance)
		{
			if (!Near.IsValid()) { return; }
			const FVector Away = (Home - Near->GetActorLocation()).GetSafeNormal2D();
			TeleportTo(FVector(Near->GetActorLocation().X, Near->GetActorLocation().Y, Home.Z) + Away * Distance, GetActorRotation());
			GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation((UPressureMovementComponent::MeatHookPoint(Near.Get()) - GetPawnViewLocation()).Rotation());
		};
		TSharedRef<int32> Before = MakeShared<int32>(0);
		auto Mark = [Near, Before] { *Before = Near.IsValid() ? Near->GetHits() : 0; };
		auto Report = [this, Near, Before](const FString& What)
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS melee %s: holding %s, rank %d, %d hits, last damage %.2f, coins %d"), *What, FPressureArsenalRules::Spec(Arsenal->GetCurrent()).Name,
				GetCombo()->GetRank(), Near.IsValid() ? Near->GetHits() - *Before : -1, Near.IsValid() ? Near->GetLastDamage() : 0.f, Arsenal->GetCharges().Get(EPressureWeapon::Coin));
		};
		At(1.5f, [this]
		{
			const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::Knives, EPressureWeapon::HandCannon, EPressureWeapon::SniperRifle, EPressureWeapon::Coin,
				EPressureWeapon::SuperShotgun, EPressureWeapon::ChainWhip, EPressureWeapon::Greatsword };
			Arsenal->ServerSetSlots(Kit);
		});
		// One punch at 1.8 m per weapon, at a different rank each time.
		const int32 Slots[] = { 0, 1, 2, 5, 6 };
		const int32 Ranks[] = { 0, 2, 4, 0, 2 };
		for (int32 i = 0; i < 5; ++i)
		{
			const float T = 2.f + i * 1.6f;
			const int32 Slot = Slots[i], Rank = Ranks[i];
			At(T, [this, Slot] { Arsenal->RequestSlot(Slot); });
			At(T + 0.9f, [this, DummyAt, Mark, Rank] { DummyAt(180.f); GetCombo()->DebugSetRank(Rank); Mark(); Arsenal->MeleePressed(); });
			At(T + 1.f, [Shot, Slot] { Shot(FString::Printf(TEXT("melee_slot%d"), Slot)); });
			At(T + 1.4f, [Report] { Report(TEXT("one punch")); });
		}
		At(10.4f, [this, DummyAt, Mark] { DummyAt(420.f); Mark(); Arsenal->MeleePressed(); });
		At(10.8f, [Report] { Report(TEXT("from 4.2 m")); });
		At(11.f, [DummyAt, Mark] { DummyAt(180.f); Mark(); });
		for (int32 i = 0; i < 20; ++i) { At(11.1f + i * 0.05f, [this] { Arsenal->MeleePressed(); }); }
		At(12.4f, [Report] { Report(TEXT("mashed for 1 s")); });
		// The coin: V while it is in the air punches and leaves it alone; fire still shoots it.
		At(12.6f, [this] { Arsenal->RequestSlot(3); });
		At(13.6f, [this, DummyAt, Mark, Report, Click] { DummyAt(800.f); Mark(); Report(TEXT("coin before")); Click(); });
		At(13.9f, [this] { Arsenal->MeleePressed(); });
		At(13.97f, [Shot, Report] { Shot(TEXT("melee_coin")); Report(TEXT("coin after V")); });
		At(14.1f, [this] { Arsenal->FirePressed(); Arsenal->FireReleased(); });
		At(14.7f, [Report] { Report(TEXT("coin after fire")); });
		// As others see it.
		At(14.9f, [this, DummyAt] { DummyAt(180.f); Arsenal->RequestSlot(1); PressureThirdPerson(); OrbitOffset = FRotator(-5.f, 115.f, 0.f); });
		At(16.f, [this] { Arsenal->MeleePressed(); });
		At(16.1f, [Shot] { Shot(TEXT("melee_body")); });
		At(16.4f, [this] { Arsenal->RequestSlot(2); });
		At(17.4f, [this] { Arsenal->MeleePressed(); });
		At(17.5f, [Shot] { Shot(TEXT("melee_body_two_hands")); });
		At(18.2f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
		return;
	}

	// 1. Sawed-Off: shoot the floor; the kick should lift you about 900 cm/s.
	At(Clock += 0.5f, [this] { Arsenal->RequestSlot(0); });
	At(Clock += 1.f, [this, PC] { PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); });
	At(Clock += 0.1f, [Shot] { Shot(TEXT("sawedoff_held")); }); // the model at a level aim
	At(Clock += 0.1f, [this, PC] { PC->SetControlRotation(FRotator(-85.f, GetControlRotation().Yaw, 0.f)); });
	At(Clock += 0.3f, [this, Click]
	{
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sawedoff before: holding %s, velocity Z %.0f"), FPressureArsenalRules::Spec(Arsenal->GetCurrent()).Name, GetVelocity().Z);
		Click();
	});
	At(Clock += 0.1f, [this] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sawedoff after 0.1 s: velocity Z %.0f"), GetVelocity().Z); });
	At(Clock += 0.25f, [this, Shot] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sawedoff after 0.35 s: height %.0f"), GetActorLocation().Z); Shot(TEXT("sawedoff_floor")); });

	// 2. Bone Die: two throws; an odd face moves you to it.
	At(Clock += 2.f, [this, GoHome] { GoHome(); Arsenal->RequestSlot(1); });
	for (int32 Throw = 0; Throw < 2; ++Throw)
	{
		const float ThrowAt = Clock + 1.2f + Throw * 4.5f;
		At(ThrowAt, [this, PC, Click, Throw, GoHome]
		{
			GoHome();
			PC->SetControlRotation(FRotator(-5.f, GetControlRotation().Yaw + Throw * 90.f, 0.f));
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS bonedie throw %d from %s"), Throw, *GetActorLocation().ToString());
			Click();
		});
		At(ThrowAt + 0.45f, [Shot, Throw] { Shot(FString::Printf(TEXT("bonedie_flight_%d"), Throw)); });
		At(ThrowAt + 3.8f, [this, Throw] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS bonedie throw %d: now at %s"), Throw, *GetActorLocation().ToString()); });
	}
	Clock += 1.2f + 9.f;

	// 3. Sniper Rifle: a hip shot, then a scoped shot, at the nearest dummy.
	At(Clock += 0.5f, [this, GoHome] { GoHome(); Arsenal->RequestSlot(2); });
	TSharedRef<int32> Before = MakeShared<int32>(0);
	At(Clock += 1.3f, [this, Look, Click, Near, Before]
	{
		if (!Near.IsValid()) { return; }
		Look(UPressureMovementComponent::MeatHookPoint(Near.Get()));
		*Before = Near->GetHits();
		Click();
	});
	At(Clock += 0.3f, [Near, Before] { if (Near.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper hip shot: dummy hits %d -> %d, last damage %.1f"), *Before, Near->GetHits(), Near->GetLastDamage()); } });
	At(Clock += 0.4f, [this] { Arsenal->AltFirePressed(); });
	At(Clock += 0.6f, [this, Shot] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper scope alpha %.2f, view %.1f degrees"), Arsenal->GetScopeAlpha(), GetFirstPersonCameraComponent()->FieldOfView); Shot(TEXT("sniper_scoped")); });
	At(Clock += 0.4f, [this, Look, Click, Near, Before]
	{
		if (!Near.IsValid()) { return; }
		Look(UPressureMovementComponent::MeatHookPoint(Near.Get()));
		*Before = Near->GetHits();
		Click();
	});
	At(Clock += 0.3f, [this, Near, Before] { if (Near.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper scoped shot: dummy hits %d -> %d, last damage %.1f"), *Before, Near->GetHits(), Near->GetLastDamage()); } UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper after the shot: scope alpha %.2f"), Arsenal->GetScopeAlpha()); Arsenal->AltFireReleased(); });
	// A quickscope: fire a tenth of a second after raising it.
	At(Clock += 1.6f, [this] { Arsenal->AltFirePressed(); });
	At(Clock += 0.1f, [this, Look, Click, Near, Before]
	{
		if (!Near.IsValid()) { return; }
		Look(UPressureMovementComponent::MeatHookPoint(Near.Get()));
		*Before = Near->GetHits();
		Click();
	});
	At(Clock += 0.3f, [this, Near, Before] { if (Near.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper quickscope: dummy hits %d -> %d, last damage %.1f"), *Before, Near->GetHits(), Near->GetLastDamage()); } Arsenal->AltFireReleased(); });

	// 4. Chain Hook: throw at the farthest dummy in sight; it should be dragged to about 2.5 m.
	At(Clock += 1.f, [this, GoHome] { GoHome(); Arsenal->RequestSlot(3); });
	At(Clock += 1.3f, [this, Look, Click, Far]
	{
		if (!Far.IsValid()) { return; }
		Look(UPressureMovementComponent::MeatHookPoint(Far.Get()));
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS chainhook throw: dummy %.0f cm away"), FVector::Dist2D(GetActorLocation(), Far->GetActorLocation()));
		Click();
	});
	At(Clock += 0.25f, [Shot] { Shot(TEXT("chainhook_flight")); });
	At(Clock += 1.6f, [this, Shot, Far]
	{
		if (Far.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS chainhook after 1.85 s: dummy %.0f cm away"), FVector::Dist2D(GetActorLocation(), Far->GetActorLocation())); }
		Shot(TEXT("chainhook_after"));
	});

	// 5. Meat hook (the Chain Hook's alt fire): at another dummy; it should pull you to it.
	At(Clock += 0.5f, [this, Look, Second, GoHome]
	{
		GoHome();
		if (!Second.IsValid()) { return; }
		Look(UPressureMovementComponent::MeatHookPoint(Second.Get()));
		UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS meathook: dummy %.0f cm away"), FVector::Dist(GetActorLocation(), Second->GetActorLocation()));
		Arsenal->AltFirePressed();
	});
	At(Clock += 0.3f, [Shot] { Shot(TEXT("meathook_pull")); });
	At(Clock += 1.5f, [this, Second]
	{
		if (Second.IsValid())
		{
			UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS meathook after 1.8 s: dummy %.0f cm away, still hooked %d, last end reason %d (0 none 1 lost 2 switched 3 jumped 4 arrived 5 blocked 6 timed out)"),
				FVector::Dist(GetActorLocation(), Second->GetActorLocation()), GetPressureMovement()->IsMeatHooked() ? 1 : 0, static_cast<int32>(GetPressureMovement()->GetLastMeatHookEnd()));
		}
	});
	At(Clock += 1.f, [PC] { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
}
