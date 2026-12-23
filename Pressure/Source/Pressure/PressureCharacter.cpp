// Copyright Epic Games, Inc. All Rights Reserved.

#include "PressureCharacter.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Misc/PackageName.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Pressure.h"
#include "PressureGameUserSettings.h"
#include "Weapons/PressureSniper.h"
#include "PressureAirPuff.h"
#include "PressureSlideDust.h"
#include "PressureBodyMesh.h"
#include "PressureViewArms.h"
#include "PressureMovementComponent.h"
#include "PressurePlayerController.h"
#include "PressureHUD.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PressureShake.h"
#include "Engine/SkeletalMesh.h"

APressureCharacter::APressureCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPressureMovementComponent>(ACharacter::CharacterMovementComponentName)
		.SetDefaultSubobjectClass<UPressureBodyMesh>(ACharacter::MeshComponentName)) // arms posed to hold the weapon
{
	Arsenal = CreateDefaultSubobject<UPressureArsenalComponent>(TEXT("Arsenal"));
	Harpoon = CreateDefaultSubobject<UPressureHarpoonComponent>(TEXT("Harpoon"));
	ChainHook = CreateDefaultSubobject<UPressureChainHookComponent>(TEXT("ChainHook"));
	Combo = CreateDefaultSubobject<UPressureComboComponent>(TEXT("Combo"));
	Chill = CreateDefaultSubobject<UPressureChillComponent>(TEXT("Chill"));
	FPressureLoadoutRules::DefaultLoadout(Loadout);
	FPressureLoadoutRules::DefaultLoadout(PendingLoadout);
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);
	
	// Create the first person mesh that will be viewed only by this character's owner
	FirstPersonMesh = CreateDefaultSubobject<UPressureViewArms>(TEXT("First Person Mesh"));

	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));
	// You can't see your own character: the first-person arms are hidden too. They keep animating
	// (the camera is attached to their head bone), they just never draw.
	FirstPersonMesh->SetHiddenInGame(true);
	FirstPersonMesh->SetCastShadow(false);
	// Must stay AlwaysTickPoseAndRefreshBones: the camera rides the (hidden) head bone, and hidden bones only
	// keep updating with this option.
	FirstPersonMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Create the Camera Component
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("First Person Camera"));
	FirstPersonCameraComponent->SetupAttachment(FirstPersonMesh, FName("head"));
	FirstPersonCameraComponent->SetRelativeLocationAndRotation(FVector(-2.8f, 5.89f, 0.0f), FRotator(0.0f, 90.0f, -90.0f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	// configure the character comps
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

	// Your own legs (see LegsMesh). The body mesh and its Anim Blueprint are set in the character
	// Blueprint, so UpdateLegs copies them over the first time you take control.
	LegsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Legs Mesh"));
	LegsMesh->SetupAttachment(GetCapsuleComponent());
	LegsMesh->SetOnlyOwnerSee(true);
	LegsMesh->SetCollisionProfileName(FName("NoCollision"));
	LegsMesh->SetCastShadow(false); // the full body already casts your shadow
	LegsMesh->SetHiddenInGame(true);
	LegsMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	GetCapsuleComponent()->SetCapsuleSize(34.0f, 96.0f);

	// Movement tuning lives in UPressureMovementComponent. Only jump count is an ACharacter setting.
	JumpMaxCount = 2; // double jump

	// Imported by Scripts/import_body_animations.py into /Game/Pressure/Animations (always cooked).
	SlideAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_Slide.A_Slide")));
	CrouchIdleAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_CrouchIdle.A_CrouchIdle")));
	CrouchWalkAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_CrouchWalkFwd.A_CrouchWalkFwd")));
	MantleAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_Mantle_Body.A_Mantle_Body"))); // GASP A_Mantle legs + the first-person arms
	BodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Pressure/Characters/Fordkeeper/SK_Fordkeeper.SK_Fordkeeper"))); // hooded Fordkeeper stand-in (Stage 2 replaces it)
	FirstPersonBodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Pressure/Characters/Fordkeeper/SK_Fordkeeper_FP.SK_Fordkeeper_FP")));

	// Grapple rope: the engine's basic cylinder (100 cm tall, centred), stretched between you and the hook.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RopeMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	GrappleRope = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Grapple Rope"));
	GrappleRope->SetupAttachment(GetCapsuleComponent());
	GrappleRope->SetStaticMesh(RopeMesh.Object);
	GrappleRope->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrappleRope->SetCastShadow(false);
	GrappleRope->SetUsingAbsoluteLocation(true);
	GrappleRope->SetUsingAbsoluteRotation(true);
	GrappleRope->SetUsingAbsoluteScale(true);
	GrappleRope->SetHiddenInGame(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LinkMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	GrappleLinks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Grapple Links"));
	GrappleLinks->SetupAttachment(GetCapsuleComponent());
	GrappleLinks->SetStaticMesh(LinkMesh.Object);
	GrappleLinks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrappleLinks->SetCastShadow(false);
	GrappleLinks->SetUsingAbsoluteLocation(true);
	GrappleLinks->SetUsingAbsoluteRotation(true);
	GrappleLinks->SetUsingAbsoluteScale(true);
	GrappleLinks->SetHiddenInGame(true);
	SlideDust = CreateDefaultSubobject<UPressureSlideDust>(TEXT("Slide Dust"));
	SlideDust->SetupAttachment(GetCapsuleComponent());

	InitItemComponents(); // upgradable item models on the arms (PressureCharacterItems.cpp)
}

UPressureMovementComponent* APressureCharacter::GetPressureMovement() const
{
	return Cast<UPressureMovementComponent>(GetCharacterMovement());
}

void APressureCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{	
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &APressureCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &APressureCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APressureCharacter::MoveInput);

		// Looking/Aiming (separate sensitivities for stick and mouse)
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &APressureCharacter::LookInput);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &APressureCharacter::MouseLookInput);

		// Slide and dash: their Input Actions are created by the player controller at runtime.
		if (const APressurePlayerController* PC = Cast<APressurePlayerController>(GetController()))
		{
			EnhancedInputComponent->BindAction(PC->GetSlideAction(), ETriggerEvent::Started, this, &APressureCharacter::SlidePressed);
			EnhancedInputComponent->BindAction(PC->GetSlideAction(), ETriggerEvent::Completed, this, &APressureCharacter::SlideReleased);
			EnhancedInputComponent->BindAction(PC->GetDashAction(), ETriggerEvent::Started, this, &APressureCharacter::DashPressed);
			EnhancedInputComponent->BindAction(PC->GetAttackAction(), ETriggerEvent::Started, this, &APressureCharacter::AttackPressed);
			EnhancedInputComponent->BindAction(PC->GetAttackAction(), ETriggerEvent::Completed, this, &APressureCharacter::AttackReleased);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(0), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<0>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(1), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<1>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(2), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<2>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(3), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<3>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(4), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<4>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(5), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<5>);
			EnhancedInputComponent->BindAction(PC->GetWeaponAction(6), ETriggerEvent::Started, this, &APressureCharacter::WeaponKey<6>);
			EnhancedInputComponent->BindAction(PC->GetWeaponNextAction(), ETriggerEvent::Started, this, &APressureCharacter::WeaponNext);
			EnhancedInputComponent->BindAction(PC->GetWeaponPrevAction(), ETriggerEvent::Started, this, &APressureCharacter::WeaponPrev);
			EnhancedInputComponent->BindAction(PC->GetMeleeAction(), ETriggerEvent::Started, this, &APressureCharacter::MeleePressed);
			EnhancedInputComponent->BindAction(PC->GetAltFireAction(), ETriggerEvent::Started, this, &APressureCharacter::AltFirePressed);
			EnhancedInputComponent->BindAction(PC->GetAltFireAction(), ETriggerEvent::Completed, this, &APressureCharacter::AltFireReleased);
		}
	}
	else
	{
		UE_LOG(LogPressure, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}


void APressureCharacter::MoveInput(const FInputActionValue& Value)
{
	// get the Vector2D move axis
	FVector2D MovementVector = Value.Get<FVector2D>();

	// pass the axis values to the move input
	DoMove(MovementVector.X, MovementVector.Y);

}

void APressureCharacter::LookInput(const FInputActionValue& Value)
{
	// get the Vector2D look axis (gamepad stick)
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	const float Sensitivity = Settings ? Settings->ControllerSensitivity : 1.f;
	const float InvertY = (Settings && Settings->bInvertLookY) ? -1.f : 1.f;

	// pass the axis values to the aim input
	DoAim(LookAxisVector.X * Sensitivity * ScopeLookScale(), LookAxisVector.Y * Sensitivity * InvertY * ScopeLookScale());
}

void APressureCharacter::MouseLookInput(const FInputActionValue& Value)
{
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	const float Sensitivity = Settings ? Settings->MouseSensitivity : 1.f;
	const float InvertY = (Settings && Settings->bInvertLookY) ? -1.f : 1.f;

	DoAim(LookAxisVector.X * Sensitivity * ScopeLookScale(), LookAxisVector.Y * Sensitivity * InvertY * ScopeLookScale()); // slower through the scope
}

void APressureCharacter::SlidePressed()
{
	UPressureMovementComponent* PressureMovement = GetPressureMovement();
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!PressureMovement)
	{
		return;
	}
	if (Settings && Settings->bToggleSlide)
	{
		bSlideToggledOn = !bSlideToggledOn;
		PressureMovement->SetWantsToSlide(bSlideToggledOn);
	}
	else
	{
		PressureMovement->SetWantsToSlide(true);
	}
}

void APressureCharacter::SlideReleased()
{
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (Settings && Settings->bToggleSlide)
	{
		return; // toggle mode: release does nothing
	}
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		PressureMovement->SetWantsToSlide(false);
	}
}

void APressureCharacter::DashPressed()
{
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		PressureMovement->RequestDash();
	}
}

const TCHAR* APressureCharacter::SfxAssetName(ESfx Sfx)
{
	switch (Sfx)
	{
	case ESfx::Jump:           return TEXT("S_Jump");
	case ESfx::Land:           return TEXT("S_Land");
	case ESfx::Slide:          return TEXT("S_SlideLoop");
	case ESfx::Dash:           return TEXT("S_Dash");
	case ESfx::WallRun:        return TEXT("S_WallRun");
	case ESfx::Mantle:         return TEXT("S_Mantle");
	case ESfx::GrappleFire:    return TEXT("S_GrappleFire");
	case ESfx::GrappleRelease: return TEXT("S_GrappleRelease");
	case ESfx::WallRunLoop:    return TEXT("S_WallRunLoop");
	case ESfx::BarGrab:        return TEXT("S_BarGrab");
	case ESfx::JumpPad:        return TEXT("Movement/S_JumpPad");
	case ESfx::GrappleHit:     return TEXT("Movement/S_GrappleHit");
	default:                   return TEXT("");
	}
}

void APressureCharacter::PlaySfx(ESfx Sfx, float Volume, float Pitch)
{
	const int32 Index = static_cast<int32>(Sfx);
	if (!LoadedSounds.IsValidIndex(Index) || !LoadedSounds[Index])
	{
		return;
	}
	// Clear and precise: the same sound never overlaps itself. A repeat restarts it.
	if (OneShotAudio.Num() <= Index)
	{
		OneShotAudio.SetNum(static_cast<int32>(ESfx::Count));
	}
	TObjectPtr<UAudioComponent>& Audio = OneShotAudio[Index];
	if (!Audio)
	{
		Audio = UGameplayStatics::SpawnSoundAttached(LoadedSounds[Index], GetRootComponent(), NAME_None,
			FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, Volume, Pitch, 0.f, nullptr, nullptr, false);
		return;
	}
	Audio->Stop();
	Audio->SetVolumeMultiplier(Volume);
	Audio->SetPitchMultiplier(Pitch);
	Audio->Play();
}

void APressureCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	PlaySfx(ESfx::Jump, 0.7f, FMath::FRandRange(0.95f, 1.05f)); // the effort grunt was removed (2026-12-11)
	if (JumpCurrentCount >= 2) // a double jump (a wall bounce or a hop counts as the first)
	{
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		if (IsLocallyControlled())
		{
			APressureAirPuff::Spawn(GetWorld(), Feet, Settings && Settings->bReduceMotion);
		}
		if (HasAuthority())
		{
			MulticastAirPuff(Feet);
		}
	}
}

void APressureCharacter::MulticastAirPuff_Implementation(FVector_NetQuantize Feet)
{
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!IsLocallyControlled())
	{
		APressureAirPuff::Spawn(GetWorld(), Feet, Settings && Settings->bReduceMotion);
	}
}

bool APressureCharacter::CanJumpWhileFalling() const
{
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	return PressureMovement && UPressureMovementComponent::InJumpWindow(PressureMovement->GetTimeSinceGrounded(), PressureMovement->CoyoteTime);
}

float APressureCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead)
	{
		return 0.f;
	}
	const float Actual = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (HasAuthority() && Actual > 0.f)
	{
		Pressure = FPressureGauge::Raise(Pressure, Actual);
		NoteCombat();
		if (!EventInstigator || EventInstigator != GetController())
		{
			Combo->ServerTookHit();
		}
		if (FPressureGauge::IsFull(Pressure))
		{
			Die();
			PressureCombat::Burst(this);
		}
	}
	return Actual;
}

void APressureCharacter::PlayShotoDraw()
{
	ShotoDrawEnd = GetWorld()->GetTimeSeconds() + FPressureArsenalRules::ShotoDrawTime + FPressureArsenalRules::ShotoSwipeTime + FPressureArsenalRules::ShotoSheatheTime;
}

void APressureCharacter::SetThirdPersonView(bool bOn)
{
	GetMesh()->SetOwnerNoSee(!bOn);
	// The body is drawn as a "world space representation" of a first-person view; in third person it must draw like any mesh.
	GetMesh()->SetFirstPersonPrimitiveType(bOn ? EFirstPersonPrimitiveType::None : EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = !bOn;
	FirstPersonCameraComponent->bEnableFirstPersonScale = !bOn;
	if (Arsenal) { Arsenal->SetOwnerSeesBody(bOn); }
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (!Part->bOnlyOwnerSee && Part->GetStaticMesh() && Part->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Shoto"))) { Part->SetOwnerNoSee(!bOn); }
	}
}

void APressureCharacter::EndAbilityCamera()
{
	if (!bAbilityCamera)
	{
		return;
	}
	bAbilityCamera = false;
	AbilityCameraStart = 0.f;
	AbilityCameraEnd = 0.f;
	if (!bThirdPerson)
	{
		SetThirdPersonView(false);
	}
}

void APressureCharacter::StartAbilityCamera(float Seconds)
{
	if (!IsLocallyControlled() || bDead || bThirdPerson || Seconds <= 0.f || !GetWorld())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (bAbilityCamera && Now < AbilityCameraEnd)
	{
		AbilityCameraEnd = FMath::Max(AbilityCameraEnd, Now + Seconds);
		return;
	}
	bAbilityCamera = true;
	AbilityCameraStart = Now;
	AbilityCameraEnd = Now + Seconds;
	SetThirdPersonView(true);
}

void APressureCharacter::StopAbilityCamera()
{
	if (bAbilityCamera && GetWorld())
	{
		AbilityCameraEnd = FMath::Min(AbilityCameraEnd, GetWorld()->GetTimeSeconds() + AbilityCameraBlendTime);
	}
}

FVector APressureCharacter::ThirdPersonEyeLocation(const FVector& Pivot, const FRotator& Look, float Distance) const
{
	FVector Eye = Pivot - Look.Vector() * Distance + FRotationMatrix(Look).GetScaledAxis(EAxis::Y) * (40.f * Distance / 260.f);
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureThirdPerson), false, this);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Wall, Pivot, Eye, ECC_Camera, Params))
	{
		Eye = Wall.ImpactPoint + Wall.ImpactNormal * 12.f;
	}
	return Eye;
}

void APressureCharacter::PressureThirdPerson()
{
	if (!IsLocallyControlled())
	{
		return;
	}
	bThirdPerson = !bThirdPerson;
	EndAbilityCamera();
	bOrbiting = false;
	OrbitOffset = FRotator::ZeroRotator;
	SetThirdPersonView(bThirdPerson);
}

void APressureCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (bAbilityCamera)
	{
		const UWorld* World = GetWorld();
		const float Now = World ? World->GetTimeSeconds() : AbilityCameraEnd;
		if (!IsLocallyControlled() || bDead || Now >= AbilityCameraEnd)
		{
			EndAbilityCamera();
		}
		else
		{
			const float InT = FMath::Clamp((Now - AbilityCameraStart) / AbilityCameraBlendTime, 0.f, 1.f);
			const float OutT = FMath::Clamp((AbilityCameraEnd - Now) / AbilityCameraBlendTime, 0.f, 1.f);
			const float T = FMath::Min(InT, OutT);
			const float Alpha = T * T * (3.f - 2.f * T); // smooth ease in/out
			const FRotator Look = GetControlRotation();
			const FVector Pivot = GetActorLocation() + FVector(0.f, 0.f, AbilityCameraPivotHeight);
			const FVector Desired = ThirdPersonEyeLocation(Pivot, Look, AbilityCameraDistance);
			OutResult.Location = FMath::Lerp(OutResult.Location, Desired, Alpha);
			OutResult.Rotation = Look;
			return;
		}
	}
	if (!bThirdPerson)
	{
		return;
	}
	const FRotator Look = GetControlRotation() + OrbitOffset;
	// Zoomed in, the camera looks lower, at the hands and the held weapon rather than the head, and the side offset shrinks with it.
	const float Zoom = FMath::GetRangePct(ThirdPersonMinDistance, 260.f, ThirdPersonDistance);
	const FVector Pivot = GetActorLocation() + FVector(0.f, 0.f, FMath::Lerp(30.f, 60.f, FMath::Clamp(Zoom, 0.f, 1.f)));
	OutResult.Location = ThirdPersonEyeLocation(Pivot, Look, ThirdPersonDistance);
	OutResult.Rotation = Look;
}

FRotator APressureCharacter::GetBaseAimRotation() const
{
	if (const AController* C = GetController())
	{
		return C->GetControlRotation();
	}
	return Super::GetBaseAimRotation();
}

void APressureCharacter::ZoomThirdPerson(float Step)
{
	if (bThirdPerson)
	{
		PressureZoom(ThirdPersonDistance * (Step < 0.f ? 0.8f : 1.25f)); // each press 20% closer or 25% further, so it feels even at any range
	}
}

void APressureCharacter::PressureZoom(float Distance)
{
	ThirdPersonDistance = FMath::Clamp(Distance, ThirdPersonMinDistance, ThirdPersonMaxDistance);
}

void APressureCharacter::PressureDamage(float Amount)
{
	ServerPressureDamage(Amount);
}

void APressureCharacter::PressureRank(int32 Rank)
{
	if (HasAuthority() && Combo)
	{
		Combo->DebugSetRank(Rank);
	}
}

void APressureCharacter::ServerPressureDamage_Implementation(float Amount)
{
	// Host only: a joined player must not be able to vent themselves from the console.
	if (!IsLocallyControlled())
	{
		return;
	}
	if (Amount >= 0.f)
	{
		UGameplayStatics::ApplyDamage(this, Amount, GetController(), this, UDamageType::StaticClass());
	}
	else
	{
		Pressure = FPressureGauge::Raise(Pressure, Amount); // negative = vent
	}
}

void APressureCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// Louder for harder landings.
	const float Impact = FMath::Clamp(-GetVelocity().Z / 1000.f, 0.25f, 1.f);
	PlaySfx(ESfx::Land, Impact, FMath::FRandRange(0.9f, 1.1f));

	// Jump buffer: a jump pressed just before touching down fires now. Only on your own machine:
	// the jump then goes to the server like any other jump press.
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	if (IsLocallyControlled() && PressureMovement && !bPressedJump && GetWorld()
		&& UPressureMovementComponent::InJumpWindow(GetWorld()->GetTimeSeconds() - LastBufferedJumpTime, PressureMovement->JumpBufferTime))
	{
		Jump();
	}
	LastBufferedJumpTime = -10.f;
}

bool APressureCharacter::IsGrapplingForEffects() const
{
	if (GetLocalRole() == ROLE_SimulatedProxy)
	{
		return bRepGrappling;
	}
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	return PressureMovement && PressureMovement->IsGrappling();
}

void APressureCharacter::UpdateMovementSounds()
{
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	if (!PressureMovement)
	{
		return;
	}
	// Movement modes replicate to every machine, so these play for other players too.
	const bool bSliding = PressureMovement->IsSliding();
	const bool bWallRunning = PressureMovement->IsWallRunning();
	const bool bMantling = PressureMovement->IsMantling();
	const bool bOnBar = PressureMovement->IsOnMonkeyBar();
	const bool bDashing = PressureMovement->IsDashing(); // only known to you and the server
	const bool bGrappling = IsGrapplingForEffects();

	// Slide: a looping scrape while it lasts.
	if (bSliding && !bWasSliding)
	{
		const int32 Index = static_cast<int32>(ESfx::Slide);
		if (LoadedSounds.IsValidIndex(Index) && LoadedSounds[Index])
		{
			SlideAudio = UGameplayStatics::SpawnSoundAttached(LoadedSounds[Index], GetRootComponent(), NAME_None,
				FVector(0.f, 0.f, -40.f), EAttachLocation::KeepRelativeOffset, true, 0.5f); // loops sit quietly under the one-shots
		}
	}
	else if (!bSliding && bWasSliding && SlideAudio)
	{
		SlideAudio->FadeOut(0.15f, 0.f);
		SlideAudio = nullptr;
	}

	// Wall run: a scrape as you hit the wall, then a looping run along it while it lasts.
	if (bWallRunning && !bWasWallRunning)
	{
		PlaySfx(ESfx::WallRun, 0.7f);
		const int32 Index = static_cast<int32>(ESfx::WallRunLoop);
		if (LoadedSounds.IsValidIndex(Index) && LoadedSounds[Index])
		{
			WallRunAudio = UGameplayStatics::SpawnSoundAttached(LoadedSounds[Index], GetRootComponent(), NAME_None,
				FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, 0.5f);
		}
	}
	else if (!bWallRunning && bWasWallRunning && WallRunAudio)
	{
		WallRunAudio->FadeOut(0.15f, 0.f);
		WallRunAudio = nullptr;
	}
	if (WallRunAudio)
	{
		// Faster runs sound a little higher.
		WallRunAudio->SetPitchMultiplier(FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1300.f), FVector2D(0.9f, 1.2f), GetVelocity().Size2D()));
	}

	if (bMantling && !bWasMantling)       { PlaySfx(ESfx::Mantle, 0.8f); PlayMantleArms(); } // both hands on the ledge in your own view
	if (bOnBar && !bWasOnBar)             { PlaySfx(ESfx::BarGrab, 0.8f, FMath::FRandRange(0.95f, 1.05f)); }
	if (bDashing && !bWasDashing)         { PlaySfx(ESfx::Dash, 0.8f); }
	if (bGrappling && !bWasGrappling)     { PlaySfx(PressureMovement->GetGrappleState().bEnemy ? ESfx::GrappleHit : ESfx::GrappleFire, 0.9f); }
	if (!bGrappling && bWasGrappling)     { PlaySfx(ESfx::GrappleRelease, 0.6f); }
	// The meat hook: the grapple's bite and release sounds, a little lower and heavier.
	const bool bMeatHooked = (GetLocalRole() == ROLE_SimulatedProxy ? RepMeatHookTarget.Get() : PressureMovement->GetMeatHookTarget()) != nullptr;
	if (bMeatHooked && !bWasMeatHooked)   { PlaySfx(ESfx::GrappleHit, 1.f, 0.8f); }
	if (!bMeatHooked && bWasMeatHooked)   { PlaySfx(ESfx::GrappleRelease, 0.7f, 0.85f); }
	bWasMeatHooked = bMeatHooked;

	bWasSliding = bSliding;
	bWasWallRunning = bWallRunning;
	bWasMantling = bMantling;
	bWasOnBar = bOnBar;
	bWasDashing = bDashing;
	bWasGrappling = bGrappling;
}

void APressureCharacter::GrapplePressed()
{
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		// Say why nothing happens: without this a missing grapple or a far wall looks like a broken key.
		const APlayerController* PC = Cast<APlayerController>(GetController());
		if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr)
		{
			FHitResult Hit;
			if (!PressureMovement->IsGrappling() && PressureMovement->GetGrappleCooldownRemaining() <= 0.f
				&& !PressureMovement->FindGrappleTarget(Hit))
			{
				HUD->ShowNotice(TEXT("NO ANCHOR IN RANGE"));
			}
		}
		PressureMovement->RequestGrapple();
	}
}

void APressureCharacter::GrappleReleased()
{
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement(); Settings && !Settings->bToggleGrapple && PressureMovement && PressureMovement->IsGrappling())
	{
		PressureMovement->RequestGrapple(); // hold mode: letting go of the key lets go of the rope
	}
}

void APressureCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// The owner already knows (it predicts its own grapple), so only send it to everyone else.
	DOREPLIFETIME_CONDITION(APressureCharacter, bRepGrappling, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(APressureCharacter, RepGrappleAnchor, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(APressureCharacter, RepMeatHookTarget, COND_SkipOwner);
	DOREPLIFETIME(APressureCharacter, Pressure);
	DOREPLIFETIME(APressureCharacter, bDead);
	DOREPLIFETIME(APressureCharacter, ItemLevels);
}

void APressureCharacter::UpdateGrappleRope()
{
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	if (!GrappleRope || !PressureMovement)
	{
		return;
	}

	// The server publishes the hook state for other players' machines.
	if (HasAuthority())
	{
		bRepGrappling = PressureMovement->IsGrappling();
		RepGrappleAnchor = PressureMovement->GetGrappleAnchor();
		RepMeatHookTarget = PressureMovement->GetMeatHookTarget();
	}

	// Simulated proxies (other players on your screen) use the replicated copy; everyone else has the real state.
	const bool bUseReplicated = GetLocalRole() == ROLE_SimulatedProxy;
	const AActor* Hooked = bUseReplicated ? RepMeatHookTarget.Get() : PressureMovement->GetMeatHookTarget();
	// The meat hook uses the same chain, to the middle of whoever it is in (the two never run at once). So does the thrown
	// chain hook (2026-12-20), whose own component replicates where its hook is, when neither of the others is out.
	FVector ChainEnd = FVector::ZeroVector;
	const bool bGrappleOut = (bUseReplicated ? bRepGrappling : PressureMovement->IsGrappling()) || Hooked;
	const bool bChainOut = !bGrappleOut && ChainHook && ChainHook->GetChainEnd(ChainEnd);
	const bool bGrappling = bGrappleOut || bChainOut;
	const FVector Anchor = bChainOut ? ChainEnd : Hooked ? UPressureMovementComponent::MeatHookPoint(Hooked)
		: bUseReplicated ? FVector(RepGrappleAnchor) : PressureMovement->GetGrappleAnchor();
	if (!bGrappling)
	{
		GrappleRope->SetHiddenInGame(true);
		GrappleLinks->SetHiddenInGame(true);
		return;
	}

	// Your own rope leaves from just below and left of your view so you can see it; other players'
	// ropes leave from the chest.
	FVector Start = GetActorLocation() + FVector(0.f, 0.f, 40.f);
	if (IsLocallyControlled())
	{
		const FTransform View = FirstPersonCameraComponent->GetComponentTransform();
		Start = View.GetLocation() + View.GetRotation().GetForwardVector() * 40.f
			- View.GetRotation().GetRightVector() * 18.f - View.GetRotation().GetUpVector() * 22.f;
		if (Hooked || bChainOut)
		{
			// Both hooks leave from the chain hook in your hand, in the middle of your view.
			Start = View.GetLocation() + View.GetRotation().GetForwardVector() * 60.f - View.GetRotation().GetUpVector() * 16.f;
		}
	}

	const FVector Span = Anchor - Start;
	const float Length = Span.Size();
	if (Length < 1.f)
	{
		GrappleRope->SetHiddenInGame(true);
		GrappleLinks->SetHiddenInGame(true);
		return;
	}
	if (!bRopeStyled)
	{
		bRopeStyled = true;
		if (UMaterialInterface* Style = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Effects/M_GrappleRope"))) { GrappleRope->SetMaterial(0, Style); GrappleLinks->SetMaterial(0, Style); }
	}
	GrappleRope->SetWorldLocationAndRotation(Start + Span * 0.5f, FRotationMatrix::MakeFromZ(Span / Length).Rotator());
	GrappleRope->SetWorldScale3D(FVector(GrappleRopeThickness * 0.35f / 100.f, GrappleRopeThickness * 0.35f / 100.f, Length / 100.f));
	GrappleRope->SetHiddenInGame(false);

	// Glowing links, each turned a quarter turn from the last so the chain reads from every side.
	constexpr float Spacing = 15.f;
	const FVector Dir = Span / Length;
	const FQuat Aim = FRotationMatrix::MakeFromZ(Dir).ToQuat();
	const int32 Links = FMath::Clamp(FMath::FloorToInt(Length / Spacing), 2, 240);
	GrappleLinks->ClearInstances();
	for (int32 i = 0; i < Links; ++i)
	{
		const FQuat Turn = Aim * FQuat(FVector::UpVector, (i % 2) * HALF_PI);
		GrappleLinks->AddInstance(FTransform(Turn, Start + Dir * (Spacing * (i + 0.5f)), FVector(0.07f, 0.03f, 0.2f)), true);
	}
	GrappleLinks->SetHiddenInGame(false);
}

bool APressureCharacter::CanJumpInternal_Implementation() const
{
	// The engine forbids jumping while crouched; the slide key crouches, and jumping out of a
	// slide is a core move, so only the movement component's rules apply here.
	if (const UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		FVector WallNormal;
		if (PressureMovement->FindWallJumpWall(WallNormal))
		{
			return PressureMovement->CanAttemptJump(); // wall jumps don't need a spare double jump
		}
	}
	return JumpIsAllowedInternal();
}

void APressureCharacter::BeginPlay()
{
	// Before Super so the anim instances start on the final mesh.
	if (USkeletalMesh* Model = BodyMesh.LoadSynchronous())
	{
		GetMesh()->SetSkeletalMeshAsset(Model);
		USkeletalMesh* FirstPersonModel = FirstPersonBodyMesh.LoadSynchronous();
		FirstPersonMesh->SetSkeletalMeshAsset(FirstPersonModel ? FirstPersonModel : Model);
	}
	Super::BeginPlay();
#if !UE_BUILD_SHIPPING
	if (IsLocallyControlled() && FParse::Param(FCommandLine::Get(), TEXT("ShotoShots")))
	{
		FTimerHandle Auto;
		GetWorldTimerManager().SetTimer(Auto, FTimerDelegate::CreateWeakLambda(this, [this] { PressureShotoShots(); }), 8.f, false); // let the level settle first
	}
#endif

	// Optional: until the animation pack is imported these are missing and the fallback pose is used.
	auto LoadIfPresent = [](const TSoftObjectPtr<UAnimSequenceBase>& Soft) -> UAnimSequenceBase*
	{
		return FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName()) ? Soft.LoadSynchronous() : nullptr;
	};
	LoadedSlideAnim = LoadIfPresent(SlideAnimation);
	LoadedCrouchIdleAnim = LoadIfPresent(CrouchIdleAnimation);
	LoadedCrouchWalkAnim = LoadIfPresent(CrouchWalkAnimation);
	LoadedMantleAnim = LoadIfPresent(MantleAnimation);
	LoadedShotoDrawAnim = FPackageName::DoesPackageExist(TEXT("/Game/Pressure/Animations/A_ShotoDraw")) ? LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Pressure/Animations/A_ShotoDraw")) : nullptr;

	// Sounds are optional too (generated by Scripts/generate_movement_sounds.py).
	LoadedSounds.SetNum(static_cast<int32>(ESfx::Count));
	for (int32 i = 0; i < LoadedSounds.Num(); ++i)
	{
		const FString Package = FString::Printf(TEXT("/Game/Pressure/Audio/%s"), SfxAssetName(static_cast<ESfx>(i)));
		if (FPackageName::DoesPackageExist(Package))
		{
			LoadedSounds[i] = LoadObject<USoundBase>(nullptr, *Package);
		}
	}

	if (HasAuthority())
	{
		Pressure = 0.f;
	}

	BeginPlayItems();
	ApplyUserSettings();
}

void APressureCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	ApplyUserSettings();
}

void APressureCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bAbilityCamera && (!IsLocallyControlled() || bDead || (GetWorld() && GetWorld()->GetTimeSeconds() >= AbilityCameraEnd)))
	{
		EndAbilityCamera();
	}
	UpdateBodyPose(DeltaSeconds);
	UpdateLegs();
	UpdateBodyAnimation();
	UpdateGrappleRope();
	UpdateMovementSounds();
	TickItems(DeltaSeconds);

	if (HasAuthority() && !bDead)
	{
		Pressure = FPressureGauge::Drain(Pressure, GetWorld()->GetTimeSeconds() - LastCombatTime, DeltaSeconds);
	}

	// A loadout picked mid-combo goes on as soon as the combo is over.
	if (HasAuthority() && Combo && FPressureLoadoutRules::ShouldApplyPending(bPendingLoadout, Combo->Get().Rank))
	{
		ApplyLoadout(PendingLoadout);
	}

	// Speed-driven FOV widening in every movement state (your own camera only).
	if (IsLocallyControlled())
	{
		UpdateFrostScreen(DeltaSeconds);
		const UPressureMovementComponent* PressureMovement = GetPressureMovement();
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		const float TargetScale = PressureMovement
			? FPressureSpeedFOVRules::TargetScale(GetVelocity().Size2D(), PressureMovement->MaxWalkSpeed, SpeedFOVFullSpeed, SpeedFOVMaxScale, Settings && Settings->bReduceMotion)
			: 1.f;
		CurrentFOVScale = FMath::FInterpTo(CurrentFOVScale, TargetScale, DeltaSeconds, FPressureSpeedFOVRules::InterpSpeed);
		FOVPunch = FMath::FInterpTo(FOVPunch, 0.f, DeltaSeconds, FPressureShakeRules::PunchSettle);
		const float BaseFOV = Settings ? Settings->FieldOfView : 90.f;
		// The heavy-shot punch adds on top and scales with the screen shake setting (and Reduce motion).
		const float NormalFOV = FPressureSpeedFOVRules::ApplyScale(BaseFOV, CurrentFOVScale) + FOVPunch * (Settings ? Settings->GetShakeScale() : 1.f);
		// The sniper's scope zooms in over its raise (2026-12-20); past LensAlpha the hands and gun hide behind the lens overlay.
		const float Scope = Arsenal ? Arsenal->GetScopeAlpha() : 0.f;
		FirstPersonCameraComponent->SetFieldOfView(FPressureSniperRules::FOV(NormalFOV, Scope));
		const bool bLens = Scope >= FPressureSniperRules::LensAlpha;
		if (bLens != bScopeHidHands && FirstPersonMesh)
		{
			bScopeHidHands = bLens;
			FirstPersonMesh->SetVisibility(!bLens, true);
		}
	}
}

void APressureCharacter::UpdateFrostScreen(float DeltaSeconds)
{
	const float ChillNow = Chill ? Chill->GetChill() : 0.f;
	const float Target = FPressureChillRules::FrostOnScreen(IsLocallyControlled() && !bDead, ChillNow) ? FPressureChillRules::FrostReach(ChillNow) : 0.f;
	FrostShownReach = FPressureChillRules::FrostShown(FrostShownReach, Target, DeltaSeconds, bDead);
	if (!FrostMaterial)
	{
		FrostMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Effects/M_FrostScreen.M_FrostScreen"));
	}
	if (!FrostScreen)
	{
		// Never chilled yet: nothing drawn.
		if (FrostShownReach <= 0.f || !FrostMaterial || !FirstPersonCameraComponent)
		{
			return;
		}
		FrostScreen = UMaterialInstanceDynamic::Create(FrostMaterial, this);
		FirstPersonCameraComponent->PostProcessSettings.AddBlendable(FrostScreen, 0.f);
	}
	// Frozen: nothing in the pattern moves; only how far in it reaches.
	FrostScreen->SetScalarParameterValue(TEXT("Reach"), FrostShownReach);
	// Weight 0 skips the pass, so a thawed player pays nothing for it. The third-person and ability views keep it: CalcCamera
	// starts from this camera's view, post-process included, and only moves it.
	for (FWeightedBlendable& Blendable : FirstPersonCameraComponent->PostProcessSettings.WeightedBlendables.Array)
	{
		if (Blendable.Object == FrostScreen)
		{
			Blendable.Weight = FrostShownReach > 0.f ? 1.f : 0.f;
		}
	}
}

void APressureCharacter::UpdateBodyAnimation()
{
	USkeletalMeshComponent* Body = GetMesh();
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	if (!Body || !PressureMovement)
	{
		return;
	}

	// Your own full body is hidden and stays on its normal Anim Blueprint (your first-person arms copy
	// its pose, and the camera rides on them). Other players' bodies, and your own legs, play these.
	// Each machine picks the animation from replicated state (movement mode and crouch), so nothing
	// extra is sent over the network.
	if (!IsLocallyControlled() || bThirdPerson || bAbilityCamera)
	{
		ApplyBodyAnim(Body, ChooseBodyAnim(CurrentBodyAnim, BodyMantleAnimEndTime, true), CurrentBodyAnim, BodyMantleAnimEndTime);
	}
	else if (CurrentBodyAnim != EBodyAnim::Default)
	{
		ApplyBodyAnim(Body, EBodyAnim::Default, CurrentBodyAnim, BodyMantleAnimEndTime);
	}

	if (bLegsSetUp && IsLocallyControlled())
	{
		ApplyBodyAnim(LegsMesh, ChooseBodyAnim(CurrentLegsAnim, LegsMantleAnimEndTime, false), CurrentLegsAnim, LegsMantleAnimEndTime);
	}
}

APressureCharacter::EBodyAnim APressureCharacter::ChooseBodyAnim(EBodyAnim Current, float MantleAnimEndTime, bool bWholeBody) const
{
	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	if (bWholeBody && LoadedShotoDrawAnim && GetWorld() && GetWorld()->GetTimeSeconds() < ShotoDrawEnd)
	{
		return EBodyAnim::ShotoDraw;
	}
	if (PressureMovement->IsMantling() && LoadedMantleAnim)
	{
		return EBodyAnim::Mantle;
	}
	if (PressureMovement->IsSliding())
	{
		return LoadedSlideAnim ? EBodyAnim::Slide : EBodyAnim::Default;
	}
	if (bIsCrouched && LoadedCrouchIdleAnim)
	{
		return (LoadedCrouchWalkAnim && GetVelocity().Size2D() > 40.f) ? EBodyAnim::CrouchWalk : EBodyAnim::CrouchIdle;
	}
	// The mantle clip ends with a recovery after the climb itself is over. Let it finish (it used to
	// be cut off half way, the moment the climb ended), unless you've already left the ledge.
	if (Current == EBodyAnim::Mantle && GetWorld() && GetWorld()->GetTimeSeconds() < MantleAnimEndTime && !PressureMovement->IsFalling())
	{
		return EBodyAnim::Mantle;
	}
	return EBodyAnim::Default;
}

void APressureCharacter::ApplyBodyAnim(USkeletalMeshComponent* Target, EBodyAnim Desired, EBodyAnim& Current, float& MantleAnimEndTime)
{
	if (!Target)
	{
		return;
	}
	if (Desired != Current)
	{
		switch (Desired)
		{
		case EBodyAnim::ShotoDraw:
			Target->PlayAnimation(LoadedShotoDrawAnim, false);
			Target->SetPlayRate(LoadedShotoDrawAnim->GetPlayLength() / (FPressureArsenalRules::ShotoDrawTime + FPressureArsenalRules::ShotoSwipeTime + FPressureArsenalRules::ShotoSheatheTime));
			break;
		case EBodyAnim::Slide:      Target->PlayAnimation(LoadedSlideAnim, true); break;
		case EBodyAnim::CrouchIdle: Target->PlayAnimation(LoadedCrouchIdleAnim, true); break;
		case EBodyAnim::CrouchWalk: Target->PlayAnimation(LoadedCrouchWalkAnim, true); break;
		case EBodyAnim::Mantle:
		{
			// The clip has a climb and a recovery. Play all of it: the climb lines up with the mantle
			// movement, the recovery plays out just after you're on the ledge.
			// A_Mantle_Body: the upper body is your first-person mantle clip exactly, so others see the
			// same arms you do; the legs vault (ArtSource/Animations/build_mantle_body_anim.py).
			const UPressureMovementComponent* PressureMovement = GetPressureMovement();
			const float Total = FMath::Max(0.1f, PressureMovement->GetMantleClimbDuration() + MantleAnimRecoveryTime);
			Target->PlayAnimation(LoadedMantleAnim, false);
			Target->SetPlayRate(LoadedMantleAnim->GetPlayLength() / Total);
			MantleAnimEndTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f) + Total;
			break;
		}
		default:                    Target->SetAnimationMode(EAnimationMode::AnimationBlueprint); break; // back to the normal Anim Blueprint
		}
		// Keep the grip over body clips, including the draw. Mantling needs both hands free.
		if (UPressureBodyMesh* PoseMesh = Cast<UPressureBodyMesh>(Target))
		{
			PoseMesh->bHoldOverClip = Desired != EBodyAnim::Mantle && Desired != EBodyAnim::Default;
		}
		Current = Desired;
	}

	if (Current == EBodyAnim::CrouchWalk)
	{
		Target->SetPlayRate(FMath::Clamp(GetVelocity().Size2D() / CrouchWalkAnimSpeed, 0.5f, 2.f));
	}
}

void APressureCharacter::UpdateLegs()
{
	const bool bShow = IsLocallyControlled() && IsPlayerControlled() && !bThirdPerson && !bAbilityCamera; // the full body shows in third person
	USkeletalMeshComponent* Body = GetMesh();
	if (!LegsMesh || !Body)
	{
		return;
	}

	// First time you control this character: copy the body mesh, its Anim Blueprint and materials,
	// then hide everything from the chest up.
	if (bShow && !bLegsSetUp && Body->GetSkeletalMeshAsset())
	{
		LegsMesh->SetSkeletalMeshAsset(Body->GetSkeletalMeshAsset());
		LegsMesh->SetAnimInstanceClass(Body->GetAnimClass());
		for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
		{
			LegsMesh->SetMaterial(i, Body->GetMaterial(i));
		}
		bLegsSetUp = true;
		if (LegsMesh->GetBoneIndex(LegsHiddenFromBone) != INDEX_NONE)
		{
			LegsMesh->HideBoneByName(LegsHiddenFromBone, EPhysBodyOp::PBO_None);
		}
		else
		{
			UE_LOG(LogPressure, Warning, TEXT("Legs mesh: bone '%s' not found, showing the whole body"), *LegsHiddenFromBone.ToString());
		}
		bLegsSetUp = true;
	}
	LegsMesh->SetHiddenInGame(!(bShow && bLegsSetUp));
	if (!bShow || !bLegsSetUp)
	{
		return;
	}

	// Feet on the floor for the current capsule size, like the body, but without the view drop (the
	// body mesh drops when you crouch so the camera goes down; your legs shouldn't sink into the floor).
	// Pulled back a little so looking down shows legs, not the inside of your hips.
	const ACharacter* Defaults = GetClass()->GetDefaultObject<ACharacter>();
	const float CapsuleShrink = Defaults->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
		- GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	FVector Location = Defaults->GetMesh()->GetRelativeLocation();
	Location.Z += CapsuleShrink;
	Location.X -= LegsBackOffset;
	LegsMesh->SetRelativeLocationAndRotation(Location, Defaults->GetMesh()->GetRelativeRotation());
}

void APressureCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdateBodyPose(0.f); // re-apply right away, so the engine's mesh adjustment never shows for a frame
}

void APressureCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdateBodyPose(0.f);
}

void APressureCharacter::UpdateBodyPose(float DeltaSeconds)
{
	// The camera rides on the body mesh's head. When crouching, the engine shrinks the capsule
	// and raises the mesh by the same amount so the feet stay on the floor, which leaves the
	// head (and your view) where it was. Here we lower the mesh on purpose instead.
	const ACharacter* Defaults = GetClass()->GetDefaultObject<ACharacter>();
	USkeletalMeshComponent* Body = GetMesh();
	if (!Defaults || !Defaults->GetMesh() || !Body)
	{
		return;
	}

	const UPressureMovementComponent* PressureMovement = GetPressureMovement();
	const bool bSliding = PressureMovement && PressureMovement->IsSliding();
	const bool bLocal = IsLocallyControlled();
	const float LowDrop = bSliding ? SlideViewDrop : (bIsCrouched ? CrouchViewDrop : 0.f);

	// Your own first-person view: the whole body (and so the arms and camera) drops the full amount.
	// Other players, and your own body in the debug third person (which plays the same clips, see
	// UpdateBodyAnimation): with animations, the body stays on the floor and the animation shows the pose;
	// without them (pack not imported yet), a half drop plus a lean back is the fallback.
	// (FordKeeper review 2026-12-18: the full drop on top of the crouch clip sank the feet below the floor.)
	float TargetDrop = LowDrop;
	float TargetLean = 0.f;
	if (!bLocal || bThirdPerson || bAbilityCamera)
	{
		const bool bAnimated = bSliding ? LoadedSlideAnim != nullptr : (bIsCrouched && LoadedCrouchIdleAnim != nullptr);
		TargetDrop = bAnimated ? 0.f : LowDrop * 0.5f;
		// Leaning would also tilt your own first-person arms, so only other players see it.
		TargetLean = (bSliding && !bAnimated) ? SlideLeanBack : 0.f;
	}
	if (DeltaSeconds > 0.f)
	{
		CurrentViewDrop = FMath::FInterpTo(CurrentViewDrop, TargetDrop, DeltaSeconds, BodyHeightInterpSpeed);
		CurrentLean = FMath::FInterpTo(CurrentLean, TargetLean, DeltaSeconds, BodyHeightInterpSpeed);
	}

	// Mesh height that keeps the feet on the floor for the current capsule size, minus our drop.
	const float CapsuleShrink = Defaults->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
		- GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	FVector NewLocation = Defaults->GetMesh()->GetRelativeLocation();
	NewLocation.Z += CapsuleShrink - CurrentViewDrop;
	// Lean back around the feet (pitch up = top of the body tips backward).
	const FQuat NewRotation = FRotator(CurrentLean, 0.f, 0.f).Quaternion() * Defaults->GetMesh()->GetRelativeRotation().Quaternion();

	// Keep any network-smoothing offset the movement component has applied to other players' meshes.
	const FVector SmoothingOffset = Body->GetRelativeLocation() - BaseTranslationOffset;
	const FQuat SmoothingRotation = Body->GetRelativeRotation().Quaternion() * BaseRotationOffset.Inverse();

	BaseTranslationOffset = NewLocation;
	BaseRotationOffset = NewRotation;
	Body->SetRelativeLocationAndRotation(NewLocation + SmoothingOffset, SmoothingRotation * NewRotation);
}

void APressureCharacter::ApplyUserSettings()
{
	if (!IsLocallyControlled())
	{
		return; // settings are the local player's preferences
	}
	if (const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		FirstPersonCameraComponent->SetFieldOfView(Settings->FieldOfView);
	}
}

void APressureCharacter::DoAim(float Yaw, float Pitch)
{
	if (GetController())
	{
		if (bOrbiting)
		{
			OrbitOffset.Yaw += Yaw * 2.5f;
			OrbitOffset.Pitch = FMath::Clamp(OrbitOffset.Pitch - Pitch * 2.5f, -80.f, 80.f);
			return;
		}
		// pass the rotation inputs
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void APressureCharacter::DoMove(float Right, float Forward)
{
	if (GetController())
	{
		// pass the move inputs
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void APressureCharacter::DoJumpStart()
{
	if (Arsenal && Arsenal->TrySuperJump())
	{
		return; // the greatsword's super jump replaces the ordinary one
	}
	// Holding jump = bunny hop on every landing (see UPressureMovementComponent::ProcessLanded),
	// unless the player turned that off in the settings menu.
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		PressureMovement->SetWantsToHop(!Settings || Settings->bHoldToBunnyHop);
	}

	// Jump buffer: a press with no jump left (falling, double jump spent) fires on landing instead.
	if (GetCharacterMovement() && GetCharacterMovement()->IsFalling() && !CanJump() && GetWorld())
	{
		LastBufferedJumpTime = GetWorld()->GetTimeSeconds();
	}

	// pass Jump to the character
	Jump();
}

void APressureCharacter::DoJumpEnd()
{
	if (UPressureMovementComponent* PressureMovement = GetPressureMovement())
	{
		PressureMovement->SetWantsToHop(false);
	}

	// pass StopJumping to the character
	StopJumping();
}

void APressureCharacter::LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride)
{
	if (!bOwnLaunch && GetPressureMovement()) // jump pads: always 5 units (500 cm) up whatever you bring in, 5% shorter along (Quinn 2026-12-13)
	{
		LaunchVelocity.X *= 0.95f;
		LaunchVelocity.Y *= 0.95f;
		LaunchVelocity.Z = FMath::Sqrt(2.f * FMath::Abs(GetWorld()->GetGravityZ() * GetPressureMovement()->GravityScale) * 500.f);
		bXYOverride = true;
		bZOverride = true;
	}
	Super::LaunchCharacter(LaunchVelocity, bXYOverride, bZOverride);
	if (HasAuthority() && GetCombo()) { GetCombo()->NoteLaunched(); }
	if (bOwnLaunch)
	{
		return;
	}
	// A jump pad: the sound on every machine that sees it, the combo points (D only) on the server.
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlaySfx(ESfx::JumpPad, 0.8f);
	}
	if (HasAuthority() && GetPressureMovement())
	{
		GetPressureMovement()->OnMoveEvent.Broadcast(EPressureMoveKind::JumpPad);
	}
}
