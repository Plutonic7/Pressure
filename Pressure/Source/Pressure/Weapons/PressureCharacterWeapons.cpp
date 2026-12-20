// PRESSURE - your class loadout and six weapon slots, the shoto swing, keys, death and the harpoon plumbing.
//
// - On the ship you start with nothing; stations hand things out (Weapons/PressureStation.cpp).
// - Your own machine remembers what you wear on the ship and asks the server for it again in the match.
// - The swing animation is what you see only; hits are judged in PressureArsenalComponent.

#include "PressureCharacter.h"
#include "PressureHUD.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressurePlayerState.h"
#include "Weapons/PressureWeaponPickup.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "PressureMovementComponent.h"
#include "PressureShip.h"
#include "PressureShipSession.h"
#include "PressureGameUserSettings.h"
#include "Weapons/PressureSniper.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr float RespawnDelay = 3.f;
	constexpr float PickDelay = 10.f; // longer, to choose an earned weapon
	constexpr float ReelStopTimeout = 0.5f; // if the owner never answers, the server stops pulling anyway
	constexpr float LoadoutRequestWindow = 10.f; // seconds after spawn the server accepts a carried loadout
}

void APressureCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	// One universal character (2026-12-11): everyone has the grapple, the standard dash and punch.
	if (GetItemLevel(EPressureItem::Grapple) < 1)
	{
		ApplyItemUpgrade(EPressureItem::Grapple, 1);
	}
	SetAdvanced(GetAdvanced()); // slots 1-4 from the loadout; the intermediates you earned come back with you
}

EPressureWeapon APressureCharacter::GetAdvanced() const
{
	return Arsenal->GetSlot(FPressureArsenalRules::NumSlots - 1);
}

void APressureCharacter::SetAdvanced(EPressureWeapon W)
{
	if (!HasAuthority())
	{
		return;
	}
	const APressurePlayerState* State = GetPlayerState<APressurePlayerState>();
	const EPressureWeapon Slots[FPressureArsenalRules::NumSlots] = { Loadout[0], Loadout[1], Loadout[2], Loadout[3],
		State ? State->Intermediate0 : EPressureWeapon::Count, State ? State->Intermediate1 : EPressureWeapon::Count, W };
	Arsenal->ServerSetSlots(Slots);
}

void APressureCharacter::ApplyLoadout(const EPressureWeapon (&NewLoadout)[FPressureLoadoutRules::LoadoutSize])
{
	if (!HasAuthority())
	{
		return;
	}
	for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i)
	{
		Loadout[i] = NewLoadout[i];
	}
	bPendingLoadout = false;
	SetAdvanced(GetAdvanced()); // a weapon you were holding that is gone: the arsenal switches to slot 1
}

void APressureCharacter::ServerSetLoadout_Implementation(const TArray<EPressureWeapon>& Weapons)
{
	EPressureWeapon Clean[FPressureLoadoutRules::LoadoutSize];
	FPressureLoadoutRules::FromArray(Weapons, Clean); // made-up or broken loadouts become the default
	const FPressureComboNet& State = Combo->Get();
	if (FPressureLoadoutRules::CanApplyNow(State.bTree, State.Rank))
	{
		ApplyLoadout(Clean);
		return;
	}
	for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i)
	{
		PendingLoadout[i] = Clean[i];
	}
	bPendingLoadout = true; // no swapping mid-fight: it waits until the combo ends (Tick) or your respawn
}

void APressureCharacter::SendSavedLoadout()
{
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!IsLocallyControlled() || !Settings)
	{
		return;
	}
	EPressureWeapon Saved[FPressureLoadoutRules::LoadoutSize];
	Settings->GetLoadout(Saved);
	ServerSetLoadout(TArray<EPressureWeapon>(Saved, FPressureLoadoutRules::LoadoutSize));
}

void APressureCharacter::ServerRestoreLoadout_Implementation(uint8 GrappleLevel)
{
	// Once, right after spawning, and only level 1: the ship hands out nothing better.
	if (bLoadoutRestored || GetGameTimeSinceCreation() > LoadoutRequestWindow || GetWorld()->GetAuthGameMode<APressureShipGameMode>())
	{
		return;
	}
	bLoadoutRestored = true;
	ApplyItemUpgrade(EPressureItem::Grapple, FMath::Min<int32>(GrappleLevel, 1));
}

void APressureCharacter::SyncLoadout()
{
	if (!bLoadoutSent)
	{
		bLoadoutSent = true;
		SendSavedLoadout(); // your saved weapons, every spawn
	}
	UPressureShipSession* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UPressureShipSession>() : nullptr;
	if (!Session)
	{
		return;
	}
	if (!bLoadoutSyncStarted)
	{
		bLoadoutSyncStarted = true;
		bOnShip = static_cast<bool>(TActorIterator<APressureLaunchTable>(GetWorld()));
		// A map opened directly has nothing saved and keeps the default grapple.
		if (!bOnShip && Session->bHasLoadout)
		{
			ServerRestoreLoadout(Session->GrappleLevel);
		}
	}
	if (bOnShip)
	{
		Session->bHasLoadout = true;
		Session->GrappleLevel = static_cast<uint8>(GetItemLevel(EPressureItem::Grapple));
	}
}

// ---------------------------------------------------------------- attacks

void APressureCharacter::AttackPressed()
{
	Arsenal->FirePressed();
}

void APressureCharacter::AttackReleased()
{
	Arsenal->FireReleased();
}

void APressureCharacter::SelectWeapon(int32 Slot)
{
	Arsenal->RequestSlot(Slot);
}

void APressureCharacter::WeaponNext() { Arsenal->RequestCycle(1); }
void APressureCharacter::WeaponPrev() { Arsenal->RequestCycle(-1); }

// ---------------------------------------------------------------- harpoon reel and stagger

void APressureCharacter::ServerStartReel(APressureCharacter* Towards, float Speed)
{
	GetWorldTimerManager().ClearTimer(ReelStopTimer);
	if (IsLocallyControlled())
	{
		GetPressureMovement()->StartReel(Towards, Speed);
		return;
	}
	PendingReel = Towards;
	PendingReelSpeed = Speed;
	ClientStartReel(Towards, Speed);
}

void APressureCharacter::ClientStartReel_Implementation(APressureCharacter* Towards, float Speed)
{
	if (Towards)
	{
		GetPressureMovement()->StartReel(Towards, Speed);
		ServerReelStarted();
	}
}

void APressureCharacter::ServerReelStarted_Implementation()
{
	if (PendingReel)
	{
		GetPressureMovement()->StartReel(PendingReel, PendingReelSpeed);
		PendingReel = nullptr;
	}
}

void APressureCharacter::ServerStopReel()
{
	PendingReel = nullptr;
	if (IsLocallyControlled() || !GetController())
	{
		GetPressureMovement()->StopReel();
		return;
	}
	// Owner first, like starting: stopping here at once would snap them back over the moves still in flight.
	ClientStopReel();
	GetWorldTimerManager().SetTimer(ReelStopTimer, FTimerDelegate::CreateWeakLambda(this,
		[this] { GetPressureMovement()->StopReel(); }), ReelStopTimeout, false);
}

void APressureCharacter::ClientStopReel_Implementation()
{
	GetPressureMovement()->StopReel();
	ServerReelStopped();
}

void APressureCharacter::ServerReelStopped_Implementation()
{
	GetWorldTimerManager().ClearTimer(ReelStopTimer);
	GetPressureMovement()->StopReel();
}

void APressureCharacter::BeginPassThrough(float Seconds)
{
	if (Seconds <= 0.f) { return; }
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetWorldTimerManager().SetTimer(PassTimer, FTimerDelegate::CreateWeakLambda(this,
		[this] { GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block); }), Seconds, false);
}

void APressureCharacter::ServerLaunch(const FVector& Velocity, float PassThroughSeconds)
{
	if (IsLocallyControlled() || !GetController())
	{
		BeginPassThrough(PassThroughSeconds);
		GetPressureMovement()->StopReel();
		{
			TGuardValue<bool> Own(bOwnLaunch, true); // ours, not a jump pad's
			LaunchCharacter(Velocity, true, true);
		}
		return;
	}
	PendingLaunch = FVector(FVector_NetQuantize(Velocity));
	PendingPass = PassThroughSeconds;
	ClientLaunch(Velocity, PassThroughSeconds);
}

void APressureCharacter::ClientLaunch_Implementation(FVector_NetQuantize Velocity, float PassThroughSeconds)
{
	BeginPassThrough(PassThroughSeconds);
	GetPressureMovement()->StopReel();
	{
		TGuardValue<bool> Own(bOwnLaunch, true); // ours, not a jump pad's
		LaunchCharacter(Velocity, true, true);
	}
	ServerLaunched();
}

void APressureCharacter::ServerLaunched_Implementation()
{
	if (PendingLaunch.IsSet())
	{
		BeginPassThrough(PendingPass);
		GetPressureMovement()->StopReel(); // here, not earlier, so the reel ends on the same move as on their side
		{
			TGuardValue<bool> Own(bOwnLaunch, true); // ours, not a jump pad's
			LaunchCharacter(PendingLaunch.GetValue(), true, true);
		}
		PendingLaunch.Reset();
	}
}

void APressureCharacter::ApplyStagger(float Seconds)
{
	SetStaggeredFor(Seconds);
	if (!IsLocallyControlled())
	{
		ClientStagger(Seconds);
	}
}

void APressureCharacter::ClientStagger_Implementation(float Seconds)
{
	SetStaggeredFor(Seconds);
}

void APressureCharacter::SetStaggeredFor(float Seconds)
{
	GetPressureMovement()->SetStaggered(true);
	GetWorldTimerManager().SetTimer(StaggerTimer, FTimerDelegate::CreateWeakLambda(this,
		[this] { GetPressureMovement()->SetStaggered(false); }), Seconds, false);
}

bool APressureCharacter::IsStaggered() const
{
	return GetPressureMovement()->IsStaggered();
}

// ---------------------------------------------------------------- death

void APressureCharacter::Die()
{
	bDead = true;
	OnRep_Dead();
	Combo->ServerDied();
	if (GetAdvanced() < EPressureWeapon::Count)
	{
		// Dropped where you die, on the floor, for anyone to take.
		FHitResult Floor;
		const FVector From = GetActorLocation();
		const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, From, From - FVector(0.f, 0.f, 2000.f), ECC_Visibility,
			FCollisionQueryParams(SCENE_QUERY_STAT(PressureDrop), false, this));
		APressureWeaponPickup::Drop(GetWorld(), bFloor ? FVector(Floor.ImpactPoint) : From, GetAdvanced());
		SetAdvanced(EPressureWeapon::Count);
	}
	const APressurePlayerState* State = GetPlayerState<APressurePlayerState>();
	const bool bPick = State && FPressureRules::PicksPending(State->SCombos, State->PicksTaken) > 0;
	GetWorldTimerManager().SetTimer(RespawnTimer, this, &APressureCharacter::Respawn, bPick ? PickDelay : RespawnDelay, false);
}

void APressureCharacter::ServerChoosePick_Implementation(EPressureWeapon W)
{
	APressurePlayerState* State = GetPlayerState<APressurePlayerState>();
	if (!bDead || !State || !FPressureRules::IsIntermediate(W) || FPressureRules::PicksPending(State->SCombos, State->PicksTaken) <= 0
		|| State->Intermediate0 == W || State->Intermediate1 == W)
	{
		return;
	}
	EPressureWeapon Slots[2] = { State->Intermediate0, State->Intermediate1 };
	FPressureRules::TakePick(Slots, W);
	State->Intermediate0 = Slots[0];
	State->Intermediate1 = Slots[1];
	++State->PicksTaken;
	GetWorldTimerManager().SetTimer(RespawnTimer, this, &APressureCharacter::Respawn, 0.5f, false);
}

void APressureCharacter::ServerVent(float Percent)
{
	if (HasAuthority() && !bDead && Percent > 0.f)
	{
		Pressure = FMath::Max(0.f, Pressure - Percent);
	}
}

void APressureCharacter::NoteCombat()
{
	LastCombatTime = GetWorld()->GetTimeSeconds();
}

void APressureCharacter::ServerCaughtInBurst()
{
	if (HasAuthority() && !bDead)
	{
		// Not TakeDamage: winning a close fight must not also cut your combo time.
		Pressure = FPressureGauge::AfterBurst(Pressure);
		NoteCombat();
	}
}

void APressureCharacter::ClearGrappleCooldown()
{
	ClearGrappleCooldownLocal();
	if (!IsLocallyControlled())
	{
		ClientClearGrappleCooldown();
	}
}

void APressureCharacter::ClientClearGrappleCooldown_Implementation()
{
	ClearGrappleCooldownLocal();
}

void APressureCharacter::ClearGrappleCooldownLocal()
{
	GetPressureMovement()->ClearGrappleCooldown();
}

void APressureCharacter::OnRep_Dead()
{
	if (!bDead)
	{
		return;
	}
	PressureCombat::ShowBurst(this);
	Arsenal->FireReleased();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (IsLocallyControlled())
	{
		DisableInput(Cast<APlayerController>(GetController()));
	}
	else
	{
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetSimulatePhysics(true);
	}
}

void APressureCharacter::Respawn()
{
	AController* MyController = GetController();
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	EPressureWeapon Keep[FPressureLoadoutRules::LoadoutSize]; // a change you made mid-combo applies now
	for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i)
	{
		Keep[i] = bPendingLoadout ? PendingLoadout[i] : Loadout[i];
	}
	const int32 Grapple = GetItemLevel(EPressureItem::Grapple);
	if (!MyController || !GameMode)
	{
		Destroy();
		return;
	}
	MyController->UnPossess();
	Destroy();
	GameMode->RestartPlayer(MyController);
	if (APressureCharacter* Fresh = Cast<APressureCharacter>(MyController->GetPawn()))
	{
		Fresh->ApplyLoadout(Keep);
		Fresh->ApplyItemUpgrade(EPressureItem::Grapple, Grapple);
		Fresh->bLoadoutRestored = true; // or the loadout saved on the ship would overwrite this one
	}
}

void APressureCharacter::MeleePressed()
{
	Arsenal->ShotoPressed();
}

void APressureCharacter::AltFirePressed()
{
	Arsenal->AltFirePressed();
}

void APressureCharacter::AltFireReleased()
{
	Arsenal->AltFireReleased();
}

float APressureCharacter::ScopeLookScale() const
{
	const float Scope = Arsenal ? Arsenal->GetScopeAlpha() : 0.f;
	if (Scope <= 0.f || !FirstPersonCameraComponent)
	{
		return 1.f;
	}
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	return FPressureSniperRules::LookScale(Settings ? Settings->FieldOfView : 90.f, FirstPersonCameraComponent->FieldOfView);
}


void APressureCharacter::PressureShotoShots()
{
	// A look at the Shoto sequence without needing a person at the keys: V now, then a screenshot at four moments of it.
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return; }
	PC->SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f)); // look level, like a player
	// Whip twice, then the Shoto twice; each swing is photographed a moment after it starts, so the trail has had time to grow.
	Arsenal->RequestSlot(0);
	const float Delays[] = { 0.1f, 0.18f, 0.26f, 0.34f };
	for (int32 i = 0; i < 4; ++i)
	{
		FTimerHandle Fire, Shoot;
		const float At = i < 2 ? 2.f : 6.f;
		GetWorldTimerManager().SetTimer(Fire, FTimerDelegate::CreateWeakLambda(this, [this, i] { Arsenal->FirePressed(); Arsenal->FireReleased(); }), At, false);
		GetWorldTimerManager().SetTimer(Shoot, FTimerDelegate::CreateWeakLambda(this, [PC, i] { PC->ConsoleCommand(FString::Printf(TEXT("HighResShot 1280x720 filename=shoto_%d"), i)); }), At + Delays[i], false);
	}
}
