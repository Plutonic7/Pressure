// PRESSURE - the arm arsenal: switching, firing (server side hits), coin, axe, charges.

#include "PressureArsenalComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Weapons/PressureIceSubsystem.h"
#include "Weapons/PressureIce.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/PressureLoadout.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Weapons/PressureTarget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "PressureBodyMesh.h"
#include "PressureViewArms.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "PressureGameUserSettings.h"
#include "PressureHUD.h"
#include "PressureCameraManager.h"
#include "PressureShake.h"
#include "Weapons/PressureHandCannon.h"
#include "PressureTracer.h"
#include "Components/PointLightComponent.h"
#include "TimerManager.h"
#include "Weapons/PressureArsenalSockets.h"
#include "Weapons/PressureBlood.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureMeatHook.h"
#include "Weapons/PressureSawedOff.h"
#include "Weapons/PressureBoneDieActor.h"
#include "Weapons/PressureSniper.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Weapons/PressureProjectile.h"
#include "Weapons/PressureMelee.h"
#include "Weapons/PressureArsenalShared.h"

using PressureArsenalShared::CoinHover;
using PressureArsenalShared::BlockSizes;

namespace
{
	/** The held beams: the lightning gun and the freeze ray. */
	bool IsBeamWeapon(EPressureWeapon W) { return W < EPressureWeapon::Count && FPressureArsenalRules::Spec(W).Mode == EPressureFireMode::Beam; }

	FString AssetPath(EPressureWeapon W, const TCHAR* Prefix, const TCHAR* Suffix)
	{
		const FString Name = StaticEnum<EPressureWeapon>()->GetNameStringByValue(static_cast<int64>(W));
		return FString::Printf(TEXT("/Game/Pressure/Arsenal/%s/%s%s%s"), *Name, Prefix, *Name, Suffix);
	}
}

UPressureArsenalComponent::UPressureArsenalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	RepSlots = { EPressureWeapon::AssaultRifle, EPressureWeapon::Shotgun, EPressureWeapon::Knives,
		EPressureWeapon::Count, EPressureWeapon::Count, EPressureWeapon::Count };
}

APressureCharacter* UPressureArsenalComponent::Character() const
{
	return Cast<APressureCharacter>(GetOwner());
}

void UPressureArsenalComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPressureArsenalComponent, Current, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UPressureArsenalComponent, RepCharges, COND_OwnerOnly);
	DOREPLIFETIME(UPressureArsenalComponent, RepSlots);
	DOREPLIFETIME_CONDITION(UPressureArsenalComponent, bGauntletCharging, COND_SkipOwner);
}

EPressureWeapon UPressureArsenalComponent::GetSlot(int32 Index) const
{
	return RepSlots.IsValidIndex(Index) ? RepSlots[Index] : EPressureWeapon::Count;
}

void UPressureArsenalComponent::GetSlots(EPressureWeapon (&Out)[FPressureArsenalRules::NumSlots]) const
{
	for (int32 i = 0; i < FPressureArsenalRules::NumSlots; ++i)
	{
		Out[i] = GetSlot(i);
	}
}

void UPressureArsenalComponent::ServerSetSlots(const EPressureWeapon (&In)[FPressureArsenalRules::NumSlots])
{
	RepSlots = TArray<EPressureWeapon>(In, FPressureArsenalRules::NumSlots);
	OnRep_Slots();
}

void UPressureArsenalComponent::OnRep_Slots()
{
	// Lost the weapon on your arm (a new loadout, a swap or a drop): back to slot 1. Kept weapons stay on.
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	GetSlots(Slots);
	const EPressureWeapon Keep = Slots[FPressureLoadoutRules::KeepOrFirst(Slots, Switch.Weapon)];
	if (Keep != Switch.Weapon)
	{
		Equip(Keep);
		if (GetOwner()->HasAuthority())
		{
			Current = Switch.Weapon;
		}
	}
}

void UPressureArsenalComponent::BeginPlay()
{
	Super::BeginPlay();
	APressureCharacter* Owner = Character();
	if (!Owner)
	{
		return;
	}
	if (Owner->HasAuthority())
	{
		SendCharges();
	}
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto MakeBlock = [&](USceneComponent* Parent, FName Socket)
	{
		UStaticMeshComponent* Block = NewObject<UStaticMeshComponent>(Owner);
		Block->SetStaticMesh(Cube);
		Block->SetCollisionProfileName(TEXT("NoCollision"));
		Block->SetCastShadow(false);
		Block->SetupAttachment(Parent, Socket);
		Block->RegisterComponent();
		return Block;
	};
	USkeletalMeshComponent* Body = Owner->GetMesh();
	// Place weapons after movement and before either mesh finalizes this frame's grip.
	AddTickPrerequisiteComponent(Owner->GetCharacterMovement());
	Body->AddTickPrerequisiteComponent(this);
	Owner->GetFirstPersonMesh()->AddTickPrerequisiteComponent(this);
	const FName Arm = PressureSockets::OrBone(Body, PressureSockets::ArmModule, TEXT("lowerarm_r"));
	ViewBlock = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
	ViewBlock->SetOnlyOwnerSee(true);
	ViewBlock->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	// The gauntlets are a pair: the left one, hidden with any other weapon.
	LeftView = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
	LeftView->SetOnlyOwnerSee(true);
	LeftView->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	LeftView->SetHiddenInGame(true);
	LeftBody = MakeBlock(Body, NAME_None);
	LeftBody->SetOwnerNoSee(true);
	LeftBody->SetHiddenInGame(true);
	LeftBody->SetUsingAbsoluteLocation(true);
	LeftBody->SetUsingAbsoluteRotation(true);
	// F inspect: a target for the free hand and, for the kusarigama, a ball it tosses.
	InspectHand = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
	InspectHand->SetOnlyOwnerSee(true);
	InspectHand->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	InspectHand->SetHiddenInGame(true);
	InspectHand->SetVisibility(false); // a marker: the mannequin's own hand is reached to it
	// The very ball on the kusarigama's chain (same mesh, same black and gold materials), at the size it is held.
	UStaticMesh* BallMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/KusaBall/SM_KusaBall_Rough"));
	InspectBall = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
	InspectBall->SetOnlyOwnerSee(true);
	InspectBall->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	InspectBall->SetHiddenInGame(true);
	InspectBall->SetStaticMesh(BallMesh);
	InspectBall->EmptyOverrideMaterials();
	InspectBall->SetRelativeScale3D(FVector(0.605f));
	BodyBall = MakeBlock(Body, NAME_None);
	BodyBall->SetOwnerNoSee(true);
	BodyBall->SetHiddenInGame(true);
	BodyBall->SetStaticMesh(BallMesh);
	BodyBall->EmptyOverrideMaterials();
	BodyBall->SetUsingAbsoluteLocation(true);
	BodyBall->SetWorldScale3D(FVector(0.605f));

	// The kusarigama's throw: the sickle (its own mesh) and a chain to it, both hidden until the weapon is used.
	{
		SickleView = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
		SickleView->SetOnlyOwnerSee(true);
		SickleView->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		SickleView->SetHiddenInGame(true);
		if (UStaticMesh* Sickle = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/KusaSickle/SM_KusaSickle_Rough")))
		{
			SickleView->SetStaticMesh(Sickle);
			// In the air it glows gold, so it stays easy to see at the end of its 5 m.
			if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Weapons/Materials/MI_Weapon_GoldGlow")))
			{
				for (int32 i = 0; i < SickleView->GetNumMaterials(); ++i) { SickleView->SetMaterial(i, Glow); }
			}
		}
		auto MakeChain = [&](const TCHAR* Mesh)
		{
			UInstancedStaticMeshComponent* Links = NewObject<UInstancedStaticMeshComponent>(Owner);
			Links->SetCollisionProfileName(TEXT("NoCollision"));
			Links->SetCastShadow(false);
			Links->SetupAttachment(Owner->GetFirstPersonCameraComponent());
			Links->RegisterComponent();
			Links->SetOnlyOwnerSee(true);
			Links->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
			Links->SetHiddenInGame(true);
			Links->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh));
			return Links;
		};
		ChainView = MakeChain(TEXT("/Game/Pressure/Arsenal/KusaLink/SM_KusaLink_Rough"));
		ChainGold = MakeChain(TEXT("/Game/Pressure/Arsenal/KusaLinkGold/SM_KusaLinkGold_Rough"));
		HandleMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/KusaHandle/SM_KusaHandle_Rough"));
		FullKusaMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/ChainWhip/SM_ChainWhip_Rough"));
	}
	BodyBlock = MakeBlock(Body, Arm);
	BodyBlock->SetOwnerNoSee(true);
	BodyModule = NewObject<USkeletalMeshComponent>(Owner);
	BodyModule->SetCollisionProfileName(TEXT("NoCollision"));
	BodyModule->SetOwnerNoSee(true);
	BodyModule->SetupAttachment(Body, Arm);
	BodyModule->RegisterComponent();
	Switch.StartTime = GetWorld()->GetTimeSeconds(); // the pullout plays on spawn and respawn too
	ShowWeapon();
}

void UPressureArsenalComponent::SetOwnerSeesBody(bool bSee)
{
	if (BodyBlock) { BodyBlock->SetOwnerNoSee(!bSee); }
	if (LeftBody) { LeftBody->SetOwnerNoSee(!bSee); }
	if (BodyModule) { BodyModule->SetOwnerNoSee(!bSee); }
	if (BodyBall) { BodyBall->SetOwnerNoSee(!bSee); }
}

void UPressureArsenalComponent::ShowWeapon()
{
	if (!BodyModule || Switch.Weapon >= EPressureWeapon::Count)
	{
		return;
	}
	const FString MeshPath = AssetPath(Switch.Weapon, TEXT("SK_"), TEXT(""));
	USkeletalMesh* Module = FPackageName::DoesPackageExist(MeshPath) ? LoadObject<USkeletalMesh>(nullptr, *MeshPath) : nullptr;
	BodyModule->SetSkeletalMesh(Module);
	BodyBlock->SetVisibility(!Module);
	// Other players see it in the matching hand.
	{
		USkeletalMeshComponent* Mesh = Character()->GetMesh();
		// Arm-mounted weapons sit on the forearm; everything else is gripped in the hand (user, 2026-12-12).
		const bool bLeft = FPressureArsenalRules::Hand(Switch.Weapon) < 0;
		const bool bOnArm = Switch.Weapon == EPressureWeapon::RocketArm || Switch.Weapon == EPressureWeapon::FlameArm;
		const FName HandBone = bOnArm ? (bLeft ? PressureSockets::OrBone(Mesh, TEXT("arm_module_l"), TEXT("lowerarm_l")) : PressureSockets::OrBone(Mesh, PressureSockets::ArmModule, TEXT("lowerarm_r")))
			: FName(bLeft ? TEXT("hand_l") : TEXT("hand_r"));
		BodyBlock->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, bOnArm ? HandBone : NAME_None); // a held weapon is placed each tick and the hands locked to it, so it hangs off the body, not the hand
		BodyModule->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandBone);
		BodyBlock->SetUsingAbsoluteRotation(true); // turned each tick to point where the player aims, like the one in their view
		BodyModule->SetUsingAbsoluteRotation(true);
	}
	// The held placeholder: the rough Blender model if it is imported, otherwise a scaled cube.
	const FString Name = StaticEnum<EPressureWeapon>()->GetNameStringByValue(static_cast<int64>(Switch.Weapon));
	const FString RoughPath = Switch.Weapon == EPressureWeapon::Grapple ? FString(TEXT("/Game/Pressure/Weapons/Grapple/SM_Grapple_L1"))
		: FString::Printf(TEXT("/Game/Pressure/Arsenal/%s/SM_%s_Rough"), *Name, *Name);
	UStaticMesh* Rough = FPackageName::DoesPackageExist(RoughPath) ? LoadObject<UStaticMesh>(nullptr, *RoughPath) : nullptr;
	UStaticMesh* Shape = Rough ? Rough : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	BlockScale = Rough ? (Switch.Weapon == EPressureWeapon::ChainWhip ? FVector(0.605f) : FVector::OneVector) : BlockSizes[static_cast<int32>(Switch.Weapon)] / 100.f;
	ViewBlock->SetStaticMesh(Shape);
	BodyBlock->SetStaticMesh(Shape);
	if (Switch.Weapon == EPressureWeapon::TrickCleaver) { ShowCleaverForm(); }
	ShowGauntletPair();
	const FString Deploy = AssetPath(Switch.Weapon, TEXT("A_"), TEXT("_Deploy"));
	if (UAnimSequenceBase* Clip = Module && FPackageName::DoesPackageExist(Deploy) ? LoadObject<UAnimSequenceBase>(nullptr, *Deploy) : nullptr)
	{
		BodyModule->PlayAnimation(Clip, false);
		BodyModule->SetPlayRate(Clip->GetPlayLength() / FPressureArsenalRules::SwitchTime);
	}
}

float UPressureArsenalComponent::GetSwingSpeedScale() const
{
	const UWorld* World = GetWorld();
	if (!World) { return 1.f; }
	if (Switch.Weapon == EPressureWeapon::Greatsword) { return 1.f; } // no slowdown while you swing it
	const float Alpha = (World->GetTimeSeconds() - FireSwingStart) / FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant);
	return FPressureArsenalRules::SwingSpeedScale(Switch.Weapon, Alpha, FireVariant);
}

void UPressureArsenalComponent::InspectPressed()
{
	const APressureCharacter* Owner = Character();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (!Owner || Owner->IsDead() || Switch.Weapon >= EPressureWeapon::Count || GetSwitchAlpha() < 1.f || Now - InspectStart < FPressureArsenalRules::InspectTime)
	{
		return;
	}
	InspectStart = Now; // starts here at once; everyone else hears it from the server
	InspectWeapon = Switch.Weapon;
	ServerInspect();
}

void UPressureArsenalComponent::ServerInspect_Implementation()
{
	MulticastInspect();
}

void UPressureArsenalComponent::MulticastInspect_Implementation()
{
	const APressureCharacter* Owner = Character();
	if (Owner && !Owner->IsLocallyControlled() && GetWorld())
	{
		InspectStart = GetWorld()->GetTimeSeconds();
		InspectWeapon = Switch.Weapon;
	}
}

void UPressureArsenalComponent::MulticastCoinGone_Implementation()
{
	if (!(Character() && Character()->IsLocallyControlled())) { bCoinGone = true; } // the owner hid its own on the click
}

void UPressureArsenalComponent::MulticastFired_Implementation(EPressureWeapon W)
{
	CancelInspect(); // any shot, a punch included, ends an inspect on every screen
	if (W == EPressureWeapon::Melee)
	{
		// V is its own hand: it must not set off the held weapon's swing. The owner showed its punch on the press.
		if (!(Character() && Character()->IsLocallyControlled())) { ShowMelee(); }
		return;
	}
	FireSwingStart = GetWorld() ? GetWorld()->GetTimeSeconds() : -10.f;
	if (W == EPressureWeapon::Coin && !(Character() && Character()->IsLocallyControlled()))
	{
		CoinTossEnd = FireSwingStart + CoinHover; // the owner started its own toss on the click
		bCoinGone = false;
	}
	if (W == EPressureWeapon::ChainWhip)
	{
		const APressureCharacter* Thrower = Character();
		if (Thrower && Thrower->IsLocallyControlled() && Thrower->GetFirstPersonCameraComponent() && GetWorld())
		{
			const FVector Eye = Thrower->GetFirstPersonCameraComponent()->GetComponentLocation();
			const float Range = FPressureArsenalRules::Spec(W).Range;
			FHitResult Wall;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureKusaThrow), false, Thrower);
			ThrowDist = GetWorld()->LineTraceSingleByChannel(Wall, Eye, Eye + Thrower->GetFirstPersonCameraComponent()->GetForwardVector() * Range, ECC_Visibility, Params) ? Wall.Distance : Range;
		}
		FireVariant = FPressureArsenalRules::NextWhipStep(FireVariant, FireSwingStart - LastWhipFire);
		LastWhipFire = FireSwingStart;
	}
	else if (W == EPressureWeapon::TrickCleaver)
	{
		FireVariant = bCleaverLong ? FPressureArsenalRules::CleaverLong : FPressureArsenalRules::CleaverShort;
	}
	else if (W == EPressureWeapon::Greatsword)
	{
		// The string: slash, backslash, stab (the whirlwind sets its own motion, MulticastGreatswordMove).
		SwordMoveStep = FPressureGreatswordRules::NextStep(SwordMoveStep, FireSwingStart - SwordMoveEnd);
		SwordMoveEnd = FireSwingStart + SwordCycle(SwordMoveStep);
		FireVariant = SwordMoveStep;
	}
	// Your own shot kicks your view (a held weapon only up to its cap, so holding the trigger never builds a huge shake).
	if (APressureCharacter* Shooter = Character(); Shooter && Shooter->IsLocallyControlled())
	{
		APressureCameraManager::ShakePawn(Shooter, FPressureShakeRules::FireTrauma(W), FPressureShakeRules::HeldCap(W), FPressureShakeRules::FireShake);
		const FPressureShakeRules::FFireKick Kick = FPressureShakeRules::FireKick(W);
		APressureCameraManager::KickPawn(Shooter, FRotator(Kick.Up, Kick.Up * FMath::FRandRange(-0.35f, 0.35f), 0.f), Kick.Back, Kick.Settle);
		Shooter->AddFOVPunch(FPressureShakeRules::FirePunch(W), FPressureShakeRules::PunchSettleFor(W)); // heavy shots punch the view out for a moment
	}
	FlashMuzzle(W);
	{
		struct FFireSound { const TCHAR* Name; float Pitch; };
		static const FFireSound Sounds[] = { {TEXT("S_Shot"), 1.15f}, {TEXT("S_Shot"), 0.65f}, {TEXT("S_Blast"), 1.f}, {TEXT("S_Blast"), 0.75f}, {TEXT("S_Shot"), 1.5f}, {TEXT("S_Blast"), 0.6f},
			{TEXT("S_Rail"), 1.f}, {TEXT("S_Throw"), 1.2f}, {TEXT("S_Whip"), 1.f}, {TEXT("S_Flame"), 1.f}, {TEXT("S_Throw"), 0.7f}, {TEXT("S_Throw"), 1.6f}, {TEXT("S_Heavy"), 1.f},
			{nullptr, 1.f}, {nullptr, 1.f}, {nullptr, 1.f}, // Melee (ShowMelee), Grapple, LightningGun (Beam below)
			{TEXT("S_Blast"), 1.35f}, {TEXT("S_Rail"), 1.6f}, {TEXT("S_Rail"), 0.55f}, {TEXT("S_Whip"), 0.7f}, // grenade thump, stake crack, orb roar, cleaver
			{TEXT("S_Blast"), 0.9f}, // sawed-off: a deep, flat blast
			{TEXT("S_Throw"), 1.4f}, {TEXT("S_Shot"), 0.55f}, // bone die: a light toss; sniper: a deep crack
			{nullptr, 1.f}, // chain hook: its component plays the throw
			{TEXT("S_Shot"), 0.9f}, // machine gun: a heavier rifle report
			{nullptr, 1.f}, // freeze ray (Beam below)
			{nullptr, 1.f} }; // gauntlets: each move has its own (MulticastGauntletMove)
		static_assert(UE_ARRAY_COUNT(Sounds) == static_cast<int32>(EPressureWeapon::Count), "one fire sound per weapon (null = none)");
		// The beams tick 20 times a second: a quiet sound at most every BeamSoundGap, not one per tick. The lightning gun
		// crackles high; the freeze ray hisses lower, like coolant venting.
		static const FFireSound Beam = { TEXT("S_Flame"), 2.2f };
		static const FFireSound FrostBeam = { TEXT("S_Flame"), 1.35f };
		constexpr float BeamSoundGap = 0.2f;
		const int32 I = static_cast<int32>(W);
		const bool bBeam = IsBeamWeapon(W);
		const FFireSound* Fire = bBeam ? (W == EPressureWeapon::FreezeRay ? &FrostBeam : &Beam) : I < UE_ARRAY_COUNT(Sounds) && Sounds[I].Name ? &Sounds[I] : nullptr;
		const APressureCharacter* Shooter = Character();
		if (bBeam && FireSwingStart - LastBeamSound < BeamSoundGap)
		{
			Fire = nullptr;
		}
		if (Fire && Shooter && GetWorld() && GetNetMode() != NM_DedicatedServer)
		{
			if (bBeam) { LastBeamSound = FireSwingStart; }
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/Weapons/")) + Fire->Name)))
			{
				const float Volume = bBeam ? 0.6f : 1.f;
				if (Shooter->IsLocallyControlled()) { UGameplayStatics::PlaySound2D(this, Sound, 0.9f * Volume, Fire->Pitch); }
				else { UGameplayStatics::PlaySoundAtLocation(this, Sound, Shooter->GetActorLocation(), 0.8f * Volume, Fire->Pitch); }
			}
		}
	}
	const FString Path = AssetPath(W, TEXT("A_"), TEXT("_Fire"));
	if (BodyModule && BodyModule->GetSkeletalMeshAsset() && FPackageName::DoesPackageExist(Path))
	{
		if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *Path))
		{
			BodyModule->PlayAnimation(Clip, false);
		}
	}
}

void UPressureArsenalComponent::MulticastTracers_Implementation(EPressureWeapon W, const TArray<FVector_NetQuantize>& Ends)
{
	const APressureCharacter* Owner = Character();
	if (!Owner || !GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// From the weapon in your hand, or in theirs.
	const UStaticMeshComponent* Block = Owner->IsLocallyControlled() ? ViewBlock.Get() : BodyBlock.Get();
	if (!Block)
	{
		return;
	}
	FLinearColor Colour(1.f, 0.78f, 0.4f);
	float Thickness = 1.4f;
	float Life = 0.12f;
	if (W == EPressureWeapon::Railcannon)
	{
		Colour = FLinearColor(0.12f, 0.4f, 1.f); // blue, 3x as thick (+200%) (Quinn 2026-12-13)
		Thickness = 9.f;
		Life = 1.45f; // lingers almost 3x as long as the 0.49 s before (Declan 2026-12-19)
	}
	else if (W == EPressureWeapon::Shotgun || W == EPressureWeapon::SuperShotgun)
	{
		Thickness = 0.8f;
		Life = 0.08f;
	}
	else if (W == EPressureWeapon::FlameArm)
	{
		Colour = FLinearColor(1.f, 0.42f, 0.05f); // flames: short fat orange streaks, so you can see it firing with nobody in reach
		Thickness = 5.f;
		Life = 0.18f;
	}
	else if (W == EPressureWeapon::AssaultRifle)
	{
		Thickness = 1.f; // thin, quick streaks: it fires 9 a second
		Life = 0.07f;
	}
	else if (IsBeamWeapon(W))
	{
		// The beam is drawn every frame by UpdateBeam: for other players' beams a tick only says it is still on.
		BeamSeenAt = GetWorld()->GetTimeSeconds();
		return;
	}
	for (const FVector_NetQuantize& End : Ends)
	{
		APressureTracer::Spawn(GetWorld(), Block->GetComponentLocation(), FVector(End), Colour, Thickness, Life);
	}
}

float UPressureArsenalComponent::GetSwitchAlpha() const
{
	return GetWorld() ? FMath::Clamp((GetWorld()->GetTimeSeconds() - Switch.StartTime) / FPressureArsenalRules::SwitchTime, 0.f, 1.f) : 1.f;
}

float UPressureArsenalComponent::GetCoinHover() const
{
	return GetWorld() ? FMath::Max(0.f, CoinEnd - GetWorld()->GetTimeSeconds()) : 0.f;
}

float UPressureArsenalComponent::GetCooldownLeft(EPressureWeapon W) const
{
	if (!GetWorld() || W >= EPressureWeapon::Count || IntervalFor(W) <= 0.f)
	{
		return 0.f;
	}
	const float Left = NextShot[static_cast<int32>(W)] - GetWorld()->GetTimeSeconds();
	// The greatsword's waits differ: each attack of its string has its own.
	const float Span = W == EPressureWeapon::Greatsword ? FMath::Max(SwordCycle(SwordStep), Left) : IntervalFor(W);
	return FMath::Clamp(Left / Span, 0.f, 1.f);
}

float UPressureArsenalComponent::SwordCycle(int32 Step) const
{
	return FPressureGreatswordRules::Attack(Step).Cycle();
}

float UPressureArsenalComponent::IntervalFor(EPressureWeapon W) const
{
	return W == EPressureWeapon::TrickCleaver ? FPressureArsenalRules::CleaverInterval(bCleaverLong) : FPressureArsenalRules::Spec(W).Interval;
}

// ---------------------------------------------------------------- switching

void UPressureArsenalComponent::Equip(EPressureWeapon W)
{
	if (W >= EPressureWeapon::Count)
	{
		return;
	}
	CoinEnd = 0.f; // switching catches the coin
	CoinTossEnd = 0.f;
	bCoinGone = false;
	CancelInspect();
	DropGauntletCharge();
	ServerGauntletHoldStart = -1.f;
	if (GetOwner()->HasAuthority()) { bGauntletCharging = false; }
	Switch.Start(W, GetWorld()->GetTimeSeconds());
	ShowWeapon();
}

void UPressureArsenalComponent::RequestSlot(int32 Index)
{
	const EPressureWeapon W = GetSlot(Index);
	if (W >= EPressureWeapon::Count || W == Switch.Weapon)
	{
		return;
	}
	Equip(W);
	if (GetOwner()->HasAuthority())
	{
		Current = W;
		ServerCoinEnd = 0.f;
	}
	else
	{
		ServerSetWeapon(W);
	}
}

void UPressureArsenalComponent::RequestCycle(int32 Dir)
{
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	GetSlots(Slots);
	// Steps through every carried weapon that is ready (no lock since 2026-12-11).
	const int32 From = FMath::Max(0, RepSlots.IndexOfByKey(Switch.Weapon));
	RequestSlot(FPressureArsenalRules::CycleSlot(Slots, From, Dir, ReadyMask()));
}

void UPressureArsenalComponent::ServerSetWeapon_Implementation(EPressureWeapon W)
{
	if (W < EPressureWeapon::Count && RepSlots.Contains(W))
	{
		Current = W;
		ServerCoinEnd = 0.f;
		OnRep_Current();
	}
}

void UPressureArsenalComponent::OnRep_Current()
{
	if (Current != Switch.Weapon)
	{
		Equip(Current);
	}
}

// ---------------------------------------------------------------- charges

void UPressureArsenalComponent::SendCharges()
{
	RepCharges.SetNum(static_cast<int32>(EPressureWeapon::Count));
	for (int32 i = 0; i < RepCharges.Num(); ++i)
	{
		RepCharges[i] = static_cast<uint8>(Charges.Get(static_cast<EPressureWeapon>(i)));
	}
}

void UPressureArsenalComponent::OnRep_Charges()
{
	for (int32 i = 0; i < RepCharges.Num() && i < static_cast<int32>(EPressureWeapon::Count); ++i)
	{
		Charges.Set(static_cast<EPressureWeapon>(i), RepCharges[i]);
	}
}

uint32 UPressureArsenalComponent::ReadyMask() const
{
	uint32 Mask = 0;
	const float Now = GetWorld()->GetTimeSeconds();
	for (const EPressureWeapon W : RepSlots)
	{
		if (W >= EPressureWeapon::Count)
		{
			continue;
		}
		const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
		const bool bEmpty = Spec.MaxCharges > 0 && Charges.Get(W) <= 0;
		const bool bCooling = Spec.Interval >= 2.f && ServerNextShot[static_cast<int32>(W)] - Now > 0.5f;
		const bool bAway = (W == EPressureWeapon::Greatsword && Character()->GetHarpoon()->GetReadyAlpha() < 1.f)
			|| (W == EPressureWeapon::Axe && OutAxe.IsValid());
		if (!bEmpty && !bCooling && !bAway)
		{
			Mask |= 1u << static_cast<int32>(W);
		}
	}
	return Mask;
}

// ---------------------------------------------------------------- owner: trigger and V

void UPressureArsenalComponent::FirePressed()
{
	if (GetCoinHover() > 0.f)
	{
		CoinEnd = 0.f; // your own coin is never locked
		bCoinGone = true;
		ServerShootCoin(Character()->GetControlRotation().Vector());
		return;
	}
	// The grapple (a weapon since 2026-12-20): the click fires the hook, or lets go if it is in. The movement component
	// does the rest, as the Q key used to. It never goes through Shoot, so the trigger is not held for it.
	if (Switch.Weapon == EPressureWeapon::Grapple)
	{
		APressureCharacter* Owner = Character();
		if (Owner && !Owner->IsDead() && GetWorld() && Switch.CanFire(GetWorld()->GetTimeSeconds()))
		{
			CancelInspect();
			Owner->GrapplePressed();
		}
		return;
	}
	// The chain hook (2026-12-20): the click throws it (UPressureChainHookComponent); it never goes through Shoot either.
	if (Switch.Weapon == EPressureWeapon::ChainHook)
	{
		APressureCharacter* Owner = Character();
		if (Owner && !Owner->IsDead() && GetWorld() && Switch.CanFire(GetWorld()->GetTimeSeconds()))
		{
			CancelInspect();
			Owner->GetChainHook()->Throw();
		}
		return;
	}
	// The Gauntlets (2026-12-23): the push goes when you let go (PressureArsenalGauntlets.cpp), never through Shoot.
	if (Switch.Weapon == EPressureWeapon::Gauntlets)
	{
		GauntletPressed();
		return;
	}
	bTriggerHeld = true;
	const APressureCharacter* Owner = Character();
	APlayerController* PC = Cast<APlayerController>(Owner->GetController());
	APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr;
	if (!HUD)
	{
		return;
	}
	// Say why the weapon cannot fire.
	if (FPressureRules::IsIntermediate(Switch.Weapon) && !IsBeamWeapon(Switch.Weapon) && GetCooldownLeft(Switch.Weapon) > 0.f) // a held beam only has a fire rate
	{
		HUD->ShowNotice(TEXT("COOLING DOWN"));
	}
	else if (!Owner->GetCombo()->CanUse(Switch.Weapon))
	{
		HUD->ShowNotice(TEXT("LOCKED"));
	}
	else if (FPressureArsenalRules::Spec(Switch.Weapon).MaxCharges > 0 && Charges.Get(Switch.Weapon) <= 0)
	{
		HUD->ShowNotice(TEXT("EMPTY"));
	}
}

void UPressureArsenalComponent::FireReleased()
{
	bTriggerHeld = false;
	GauntletReleased();
	if (Switch.Weapon == EPressureWeapon::Grapple)
	{
		if (APressureCharacter* Owner = Character())
		{
			Owner->GrappleReleased(); // hold mode: letting go of the button lets go of the rope
		}
	}
}

void UPressureArsenalComponent::AltFirePressed()
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	// The sniper rifle raises its scope while the button is held (PressureArsenalSniper.cpp).
	if (Owner && World && !Owner->IsDead() && Switch.Weapon == EPressureWeapon::SniperRifle)
	{
		SetScope(true);
		return;
	}
	// The greatsword's alt fire is the whirlwind (2026-12-21, PressureArsenalWhirlwind.cpp).
	if (Owner && World && !Owner->IsDead() && Switch.Weapon == EPressureWeapon::Greatsword)
	{
		if (Switch.CanFire(World->GetTimeSeconds()))
		{
			FireWhirlwind();
		}
		return;
	}
	// The Gauntlets: an uppercut, or a ground pound looking down.
	if (Switch.Weapon == EPressureWeapon::Gauntlets)
	{
		GauntletAlt();
		return;
	}
	// The chain hook's alt fire is the meat hook (PressureArsenalMeatHook.cpp); it was the super shotgun's until 2026-12-20.
	if (Owner && World && !Owner->IsDead() && Switch.Weapon == EPressureWeapon::ChainHook)
	{
		if (Switch.CanFire(World->GetTimeSeconds()))
		{
			FireMeatHook();
		}
		return;
	}
	// The shotgun ejects a core (2026-12-17).
	if (Owner && World && !Owner->IsDead() && Switch.Weapon == EPressureWeapon::Shotgun && Switch.CanFire(World->GetTimeSeconds()))
	{
		if (World->GetTimeSeconds() >= NextCore)
		{
			CancelInspect();
			NextCore = World->GetTimeSeconds() + FPressureArsenalRules::CoreCooldown;
			ServerCoreEject(Owner->GetControlRotation().Vector());
		}
		return;
	}
	if (!Owner || !World || Owner->IsDead() || Switch.Weapon != EPressureWeapon::TrickCleaver || !Switch.CanFire(World->GetTimeSeconds())
		|| World->GetTimeSeconds() < NextCleaverFlip)
	{
		return;
	}
	CancelInspect();
	const float Now = World->GetTimeSeconds();
	NextCleaverFlip = Now + FPressureArsenalRules::CleaverTransformCooldown;
	// The flip is a swing: the normal attack waits for it to finish.
	NextShot[static_cast<int32>(EPressureWeapon::TrickCleaver)] = FMath::Max(NextShot[static_cast<int32>(EPressureWeapon::TrickCleaver)], Now + FPressureArsenalRules::FireSwingTime(EPressureWeapon::TrickCleaver, FPressureArsenalRules::CleaverFlip));
	ServerCleaverFlip(Owner->GetControlRotation().Vector());
}

void UPressureArsenalComponent::ServerCleaverFlip_Implementation(FVector_NetQuantizeNormal Dir)
{
	APressureCharacter* Owner = Character();
	const float Now = GetWorld()->GetTimeSeconds();
	// A little early is fine (latency); spamming it is not.
	if (!Owner || Owner->IsDead() || Current != EPressureWeapon::TrickCleaver || Now < ServerNextCleaverFlip - 0.2f)
	{
		return;
	}
	ServerNextCleaverFlip = Now + FPressureArsenalRules::CleaverTransformCooldown;
	MulticastCleaverFlip(!bCleaverLong);
	// The flip is an attack in the new form, if the weapon may be used right now.
	if (Owner->GetCombo()->CanUse(EPressureWeapon::TrickCleaver))
	{
		ServerSwing(Owner->GetPawnViewLocation(), FVector(Dir).GetSafeNormal(), EPressureWeapon::TrickCleaver,
			bCleaverLong ? FPressureArsenalRules::CleaverLongDamage : 1.f, true);
	}
}

void UPressureArsenalComponent::ServerCoreEject_Implementation(FVector_NetQuantizeNormal Dir)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	// A little early is fine (latency); spamming it is not.
	if (!Owner || !World || Owner->IsDead() || Current != EPressureWeapon::Shotgun || World->GetTimeSeconds() < ServerNextCore - 0.2f)
	{
		return;
	}
	ServerNextCore = World->GetTimeSeconds() + FPressureArsenalRules::CoreCooldown;
	const FVector Aim = FVector(Dir).GetSafeNormal();
	const FVector Lob = (Aim + FVector::UpVector * FPressureArsenalRules::CoreLift).GetSafeNormal(); // lobbed, so it arcs
	if (APressureProjectile* Core = Launch(EPressureWeapon::Shotgun, Owner->GetPawnViewLocation() + Aim * 40.f, Lob, FPressureArsenalRules::CoreSpeed))
	{
		Core->SetCore();
	}
	MulticastFired(EPressureWeapon::Shotgun); // the shotgun's kick and sound
}
