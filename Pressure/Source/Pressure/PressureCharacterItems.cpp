// PRESSURE - item models on the first-person arms, upgrades, and the one-time "inspect" animation.
// Design: docs/superpowers/specs/2026-12-09-upgrade-inspect-and-weapon-models-design.md
//
// - Arms (the first-person mesh) stay hidden except while an inspect plays or while you look down.
// - ApplyItemUpgrade is the hook the shop / Weapon Fusion will call. Levels replicate; the model swap,
//   arms and animation are cosmetic and owner-only.
// - The inspect clip plays on the first-person mesh only. The camera rides that mesh's head bone, so
//   for the clip's length the camera is held where it was (no jump when the clip's idle pose differs
//   from your running/jumping pose), then eases back onto the head.

#include "PressureCharacter.h"
#include "PressureViewArms.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "Pressure.h"
#include "UObject/ConstructorHelpers.h"
#include "PressureMovementComponent.h"

void APressureCharacter::InitItemComponents()
{
	ItemLevels.SetNum(static_cast<int32>(EPressureItem::Count));
	for (int32 i = 0; i < ItemLevels.Num(); ++i)
	{
		ItemLevels[i] = static_cast<uint8>(FPressureItemRules::StartLevel(static_cast<EPressureItem>(i)));
	}

	InspectLeftAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_Inspect_LeftHand.A_Inspect_LeftHand")));
	InspectRightAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_Inspect_RightHand.A_Inspect_RightHand")));
	MantleFirstPersonAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Pressure/Animations/A_Mantle_FP.A_Mantle_FP")));

	auto MakeDevice = [this](const TCHAR* Name, FName Bone, const FTransform& Offset)
	{
		UStaticMeshComponent* Device = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Device->SetupAttachment(GetFirstPersonMesh(), Bone);
		Device->SetRelativeTransform(Offset);
		Device->SetOnlyOwnerSee(true);
		Device->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		Device->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Device->SetCastShadow(false);
		Device->SetHiddenInGame(true);
		return Device;
	};
	GrappleDevice = MakeDevice(TEXT("Grapple Device"), GrappleBone, GrappleOffset);

}

void APressureCharacter::BeginPlayItems()
{
	auto LoadIfPresent = [](const TSoftObjectPtr<UAnimSequenceBase>& Soft) -> UAnimSequenceBase*
	{
		return FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName()) ? Soft.LoadSynchronous() : nullptr;
	};
	LoadedInspectLeft = LoadIfPresent(InspectLeftAnimation);
	LoadedInspectRight = LoadIfPresent(InspectRightAnimation);
	LoadedMantleFirstPerson = LoadIfPresent(MantleFirstPersonAnimation);

	// Re-apply placement (Blueprint/defaults may have changed the bones or offsets).
	GrappleDevice->AttachToComponent(GetFirstPersonMesh(), FAttachmentTransformRules::KeepRelativeTransform, GrappleBone);
	GrappleDevice->SetRelativeTransform(GrappleOffset);

	// When the arms show, never draw your own face (the camera is inside it) or a second pair of legs
	// (the legs mesh already draws them).
	USkeletalMeshComponent* Arms = GetFirstPersonMesh();
	for (const TCHAR* Bone : { TEXT("head"), TEXT("thigh_l"), TEXT("thigh_r") })
	{
		if (Arms->GetBoneIndex(Bone) != INDEX_NONE)
		{
			Arms->HideBoneByName(Bone, EPhysBodyOp::PBO_None);
		}
	}

	CameraRestRelative = GetFirstPersonCameraComponent()->GetRelativeTransform();
	if (IsLocallyControlled())
	{
		RefreshItemMeshes();
	}
}

int32 APressureCharacter::GetItemLevel(EPressureItem Item) const
{
	const int32 Index = static_cast<int32>(Item);
	return ItemLevels.IsValidIndex(Index) ? ItemLevels[Index] : 0;
}

void APressureCharacter::ApplyItemUpgrade(EPressureItem Item, int32 NewLevel)
{
	// Server only: the shop / Weapon Fusion decide levels. Clients can't grant themselves items.
	if (!HasAuthority())
	{
		UE_LOG(LogPressure, Warning, TEXT("ApplyItemUpgrade ignored on a client (server-authoritative)"));
		return;
	}
	const int32 Index = static_cast<int32>(Item);
	if (!ItemLevels.IsValidIndex(Index))
	{
		return;
	}
	const int32 Old = ItemLevels[Index];
	const int32 New = FPressureItemRules::ClampLevel(NewLevel);
	ItemLevels[Index] = static_cast<uint8>(New);
	// OnRep doesn't run on the server, so a listen-server host handles its own change here.
	HandleItemLevelChanged(Item, Old, New);
}

void APressureCharacter::ServerDebugSetItemLevel_Implementation(EPressureItem Item, int32 NewLevel)
{
#if !UE_BUILD_SHIPPING
	ApplyItemUpgrade(Item, NewLevel); // the PressureUpgrade console command; does nothing in shipping builds
#endif
}

void APressureCharacter::OnRep_ItemLevels(const TArray<uint8>& OldLevels)
{
	for (int32 i = 0; i < ItemLevels.Num(); ++i)
	{
		// OldLevels is this machine's value before the update (the constructor defaults on a fresh pawn).
		const int32 Old = OldLevels.IsValidIndex(i) ? OldLevels[i] : ItemLevels[i];
		if (Old != ItemLevels[i])
		{
			HandleItemLevelChanged(static_cast<EPressureItem>(i), Old, ItemLevels[i]);
		}
	}
}

void APressureCharacter::HandleItemLevelChanged(EPressureItem Item, int32 OldLevel, int32 NewLevel)
{
	// Item models, arms and the inspect are the owner's view only; other machines skip the mesh loads.
	if (!IsLocallyControlled())
	{
		return;
	}
	RefreshItemMeshes();
	// Levels restored right after spawn (respawn, saved loadout) don't play an inspect.
	const bool bSettled = HasActorBegunPlay() && GetGameTimeSinceCreation() > 2.f;
	if (FPressureItemRules::ShouldInspect(OldLevel, NewLevel, bSettled))
	{
		PlayInspect(FPressureItemRules::InspectHand(Item)); // restarts if one is already playing
	}
}

UStaticMeshComponent* APressureCharacter::DeviceFor(EPressureItem Item) const
{
	switch (Item)
	{
	case EPressureItem::Grapple: return GrappleDevice;
	default:                     return nullptr;
	}
}

void APressureCharacter::RefreshItemMeshes()
{
	ShownMeshLevels.SetNum(static_cast<int32>(EPressureItem::Count));
	for (int32 i = 0; i < static_cast<int32>(EPressureItem::Count); ++i)
	{
		const EPressureItem Item = static_cast<EPressureItem>(i);
		UStaticMeshComponent* Device = DeviceFor(Item);
		if (!Device)
		{
			continue;
		}
		// Load only when the level actually changed (looking down just toggles visibility).
		const int32 Level = GetItemLevel(Item);
		if (ShownMeshLevels[i] != Level)
		{
			const FString Path = FPressureItemRules::MeshPath(Item, Level);
			UStaticMesh* ItemMesh = nullptr;
			if (!Path.IsEmpty() && FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))
			{
				ItemMesh = LoadObject<UStaticMesh>(nullptr, *Path);
			}
			Device->SetStaticMesh(ItemMesh);
			ShownMeshLevels[i] = Level;
		}
		Device->SetHiddenInGame(!bArmsShown || Device->GetStaticMesh() == nullptr);
	}
}

void APressureCharacter::PlayInspect(EPressureHand Hand)
{
	UAnimSequenceBase* Clip = Hand == EPressureHand::Left ? LoadedInspectLeft.Get() : LoadedInspectRight.Get();
	UWorld* World = GetWorld();
	if (!Clip || !World)
	{
		UE_LOG(LogPressure, Warning, TEXT("Inspect: clip for the %s hand is missing"), Hand == EPressureHand::Left ? TEXT("left") : TEXT("right"));
		return;
	}
	PlayArmClip(Clip, 1.f, false);
}

void APressureCharacter::PlayMantleArms()
{
	const UPressureMovementComponent* Move = GetPressureMovement();
	if (!SeesFirstPerson() || !LoadedMantleFirstPerson || !Move)
	{
		return;
	}
	const float Rate = FPressureItemRules::MantleArmRate(LoadedMantleFirstPerson->GetPlayLength(), Move->GetMantleClimbDuration(), MantleAnimRecoveryTime);
	if (PlayArmClip(LoadedMantleFirstPerson, Rate, false))
	{
		bMantleClip = true;
	}
}

bool APressureCharacter::PlayArmClip(UAnimSequenceBase* Clip, float Rate, bool bIsAttack)
{
	UWorld* World = GetWorld();
	if (!Clip || !World)
	{
		return false;
	}
	// Hold the camera on the body mesh for the whole clip: it stops following the head bone (the clip's
	// idle pose would jump it) but still gets the smoothed crouch/slide view drop, like the arms do.
	UCameraComponent* Camera = GetFirstPersonCameraComponent();
	if (InspectEndTime <= 0.f && !bCameraReturnPending)
	{
		Camera->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform);
	}
	bCameraReturnPending = false;
	bMantleClip = false; // PlayMantleArms sets it again for its own clip
	GetFirstPersonMesh()->PlayAnimation(Clip, false);
	GetFirstPersonMesh()->SetPlayRate(Rate);
	bAttacking = bIsAttack;
	InspectEndTime = World->GetTimeSeconds() + Clip->GetPlayLength() / Rate;
	CameraReturnAlpha = 1.f;
	return true;
}

void APressureCharacter::StopInspect()
{
	if (InspectEndTime <= 0.f)
	{
		return;
	}
	bAttacking = false;
	bMantleClip = false;
	InspectEndTime = -1.f;
	GetFirstPersonMesh()->SetPlayRate(1.f);
	GetFirstPersonMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	// Switching back doesn't re-evaluate the pose this frame, so the head bone still holds the clip's
	// last pose. Keep the camera held one more tick and re-attach once the anim blueprint has run.
	bCameraReturnPending = true;
}

void APressureCharacter::ReturnCameraToHead()
{
	bCameraReturnPending = false;
	UCameraComponent* Camera = GetFirstPersonCameraComponent();
	const FVector HeldWorld = Camera->GetComponentLocation();
	Camera->AttachToComponent(GetFirstPersonMesh(), FAttachmentTransformRules::KeepRelativeTransform, TEXT("head"));
	Camera->SetRelativeTransform(CameraRestRelative);
	CameraReturnFrom = Camera->GetComponentTransform().InverseTransformPosition(HeldWorld); // offset in camera space
	CameraReturnAlpha = 0.f;
	Camera->AddLocalOffset(CameraReturnFrom);
}

void APressureCharacter::TickItems(float DeltaSeconds)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (bCameraReturnPending)
	{
		ReturnCameraToHead();
	}
	SyncLoadout();
	if (InspectEndTime > 0.f)
	{
		// Firing the grapple, dashing or mantling cancels the inspect; you're never locked out.
		const UPressureMovementComponent* Move = GetPressureMovement();
		const bool bTimeUp = World && World->GetTimeSeconds() >= InspectEndTime;
		if (FPressureItemRules::ShouldStopArmClip(bMantleClip, bAttacking, Move && Move->IsMantling(), Move && Move->IsGrappling(), Move && Move->IsDashing(), bTimeUp))
		{
			StopInspect();
		}
	}

	// Ease the camera back onto the head bone after an inspect (ease-out).
	if (CameraReturnAlpha < 1.f)
	{
		const float Step = InspectCameraReturnTime > 0.f ? DeltaSeconds / InspectCameraReturnTime : 1.f;
		CameraReturnAlpha = FMath::Min(1.f, CameraReturnAlpha + Step);
		const float Eased = 1.f - FMath::Square(1.f - CameraReturnAlpha);
		UCameraComponent* Camera = GetFirstPersonCameraComponent();
		Camera->SetRelativeTransform(CameraRestRelative);
		Camera->AddLocalOffset(CameraReturnFrom * (1.f - Eased));
	}

	const float Pitch = GetControlRotation().Pitch;
	const bool bShow = !bThirdPerson && FPressureItemRules::ShouldShowArms(InspectEndTime > 0.f, Pitch, ArmsLookDownPitch);
	if (bShow != bArmsShown)
	{
		bArmsShown = bShow;
		Cast<UPressureViewArms>(GetFirstPersonMesh())->SetFullBody(bShow); // arms-only otherwise (see Arsenal)
		RefreshItemMeshes(); // visibility only, unless the level changed
	}
}

void APressureCharacter::PressureUpgrade(int32 Item)
{
	if (Item >= 0 && Item < static_cast<int32>(EPressureItem::Count))
	{
		const EPressureItem Which = static_cast<EPressureItem>(Item);
		ServerDebugSetItemLevel(Which, FPressureItemRules::NextDebugLevel(GetItemLevel(Which)));
	}
}
