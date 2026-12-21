// PRESSURE - console test command "PressureWeaponShots" (2026-12-20): plays the 2026-12-20 weapons without a person at the
// keys, like PressureShotoShots. It equips the Sawed-Off, Bone Die, Sniper Rifle and Chain Hook, uses each on the training
// dummies, saves screenshots with the HUD to Saved/WeaponShots/ and logs before-and-after numbers (lines start "WEAPONSHOTS"),
// then quits. "PressureWeaponShots 1" only raises the sniper's scope and photographs it (run it at each aspect ratio).
// Host only; it does nothing in shipping builds (Exec commands are compiled out).
#include "PressureCharacter.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "PressureMovementComponent.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureTarget.h"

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
	At(1.f, [this]
	{
		const EPressureWeapon Kit[FPressureLoadoutRules::LoadoutSize] = { EPressureWeapon::SawedOff, EPressureWeapon::BoneDie, EPressureWeapon::SniperRifle, EPressureWeapon::ChainHook };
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
	At(Clock += 0.3f, [this, Near, Before] { if (Near.IsValid()) { UE_LOG(LogPressureWeaponShots, Display, TEXT("WEAPONSHOTS sniper scoped shot: dummy hits %d -> %d, last damage %.1f"), *Before, Near->GetHits(), Near->GetLastDamage()); } Arsenal->AltFireReleased(); });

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
