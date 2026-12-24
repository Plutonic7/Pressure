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

namespace
{
	constexpr float SwingRadius = 45.f;
	constexpr float CoinHover = FPressureArsenalRules::CoinAirTime; // the coin is shootable for exactly its flight
	constexpr float CoinLagAllowance = 0.2f;
	constexpr float NailGap = 0.06f;
	constexpr float ShotCoinSpeed = 9000.f;

	// Placeholder block per weapon (cm: length, width, height), so you can tell them apart until the art exists.
	const FVector BlockSizes[] = { {44, 4, 14}, {34, 7, 7}, {30, 14, 9}, {38, 18, 10}, {30, 12, 16}, {48, 14, 14}, {60, 8, 6},
		{20, 2, 5}, {16, 10, 10}, {32, 12, 12}, {28, 4, 22}, {8, 8, 2}, {70, 3, 10}, {40, 2, 4}, {10, 10, 10}, {30, 12, 14},
		{36, 14, 16}, {56, 8, 12}, {50, 18, 18}, {40, 4, 18}, {26, 12, 9}, {7, 7, 7}, {110, 6, 14}, {20, 8, 20}, {100, 10, 20}, {52, 10, 16}, {30, 14, 14} };
	static_assert(UE_ARRAY_COUNT(BlockSizes) == static_cast<int32>(EPressureWeapon::Count), "one block per attack");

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
		APressureCameraManager::ShakePawn(Shooter, FPressureShakeRules::FireTrauma(W), FPressureShakeRules::HeldCap(W));
		Shooter->AddFOVPunch(FPressureShakeRules::FirePunch(W)); // heavy shots punch the view out for a moment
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

void UPressureArsenalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APressureCharacter* Owner = Character();
	if (!Owner)
	{
		return;
	}
	if (bScopeUp && (Switch.Weapon != EPressureWeapon::SniperRifle || Owner->IsDead()))
	{
		SetScope(false); // switched away or died: the scope comes down
	}
	UpdateGauntlets();
	// The camera normally picks up control rotation after skeletal animation. Use this frame's aim for the view attachments too.
	UCameraComponent* ViewCamera = Owner->GetFirstPersonCameraComponent();
	if (Owner->SeesFirstPerson() && ViewCamera->bUsePawnControlRotation)
	{
		ViewCamera->SetWorldRotation(Owner->GetViewRotation());
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Owner->HasAuthority() && Now >= RegenAt)
	{
		if (RegenAt > 0.f)
		{
			Charges.AddToAll();
			SendCharges();
		}
		RegenAt = Now + FPressureArsenalRules::ChargeRegenTime;
	}
	if (Now < HitStopUntil) { FireSwingStart += DeltaTime; } // a landed hit freezes the swing for a moment
	if (MuzzleLight && MuzzleLight->IsVisible())
	{
		const float FlashAge = (Now - MuzzleFlashStart) / FPressureShakeRules::MuzzleFlashTime;
		const UPressureGameUserSettings* FlashSettings = UPressureGameUserSettings::Get();
		if (FlashAge >= 1.f) { MuzzleLight->SetVisibility(false); }
		else { MuzzleLight->SetIntensity(9000.f * MuzzleStrength * (1.f - FlashAge) * (FlashSettings && FlashSettings->bReduceMotion ? 0.3f : 1.f)); } // Reduce motion: dimmer flashes
	}
	// V: how far out the punch is. The held weapon dips aside for it.
	const float Punch = Owner->IsDead() ? 0.f : FPressureMeleeRules::Reach(Now - MeleeStart);
	if (ViewBlock && Switch.Weapon < EPressureWeapon::Count)
	{
		const FPressureGrip Grip = FPressureArsenalRules::Grip(Switch.Weapon);
		const FVector Full = BlockScale;
		const float Alpha = GetSwitchAlpha();
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		const bool bCalm = Settings && Settings->bReduceMotion;
		const FVector ViewFull = Full * FPressureArsenalRules::ViewScale(Switch.Weapon);
		const FVector ViewSize = bCalm ? ViewFull * Alpha : ViewFull;
		// This weapon's own pullout (or, with Reduce motion, the old quick grow); other players see the grow.
		const FPressureArsenalRules::FPulloutPose Pose = FPressureArsenalRules::PulloutPose(Switch.Weapon, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f));
		// ...and the motion of the last shot (a flail for the whip, a thrust for the greatsword, a small kick for guns).
		float SwingAlpha = (Now - FireSwingStart) / FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant);
		if (bWhirling && Switch.Weapon == EPressureWeapon::Greatsword && FireVariant == FPressureGreatswordRules::WhirlwindMove)
		{
			SwingAlpha = FPressureGreatswordRules::WhirlwindPoseAlpha(SwingAlpha); // keep turning while it lasts
		}
		FPressureArsenalRules::FPulloutPose Swing = FPressureArsenalRules::FireSwingPose(Switch.Weapon, SwingAlpha, FireVariant);
		const bool bFists = Switch.Weapon == EPressureWeapon::Gauntlets; // one on each hand
		if (bFists)
		{
			const float Charge = GetGauntletCharge();
			Swing.Offset += FVector(-14.f, 4.f, -3.f) * Charge; // drawn back for the ram
			Swing.Rotation = FPressureArsenalRules::GauntletTurn(Swing.Offset);
			SetGauntletGlow(Charge);
		}
		// A left-handed weapon sits on the left and its motion is mirrored.
		const int32 Hand = FPressureArsenalRules::Hand(Switch.Weapon);
		const float Side = Hand < 0 ? -1.f : 1.f;
		const int32 PunchHand = Hand < 0 ? 1 : 0; // the hand the weapon is not in; a two-handed weapon lets go with the left
		const FPressureArsenalRules::FPulloutPose Held = FPressureArsenalRules::HeldPose(Switch.Weapon);
		// Melee swings are blown up, anime style: the weapon travels far and fast.
		const float Big = Switch.Weapon == EPressureWeapon::ChainWhip ? 0.25f : Switch.Weapon == EPressureWeapon::Axe ? 1.6f : Switch.Weapon == EPressureWeapon::Greatsword ? 1.3f : 1.f;
		// F inspect: cosmetic, on every screen; ends at once on a shot or a switch (CancelInspect).
		const float InspectAge = (Now - InspectStart) / FPressureArsenalRules::InspectTime;
		const FPressureArsenalRules::FInspectPose Insp = InspectWeapon == Switch.Weapon && !Owner->IsDead() && InspectAge >= 0.f && InspectAge < 1.f
			? FPressureArsenalRules::InspectPose(Switch.Weapon, InspectAge) : FPressureArsenalRules::FInspectPose();
		// A melee swing that struck a wall rebounds: the weapon kicks back toward you and its tip comes up, then settles.
		const float WallAge = (Now - WallKickStart) / 0.28f;
		const float Kick = WallAge >= 0.f && WallAge < 1.f ? FMath::Sin(WallAge * PI) * (1.f - WallAge) * 2.f : 0.f;
		// Sway, bob and the landing dip (2026-12-17): your own weapon only, screen-space (not mirrored for the left hand).
		FVector FeelOffset = FVector::ZeroVector;
		FRotator FeelTurn = FRotator::ZeroRotator;
		if (Owner->IsLocallyControlled())
		{
			const FRotator Look = Owner->GetControlRotation();
			const FRotator Rate = bFeelStarted && DeltaTime > 0.f ? (Look - LastLook).GetNormalized() * (1.f / DeltaTime) : FRotator::ZeroRotator;
			LastLook = Look;
			bFeelStarted = true;
			const UPressureMovementComponent* Move = Owner->GetPressureMovement();
			const bool bFalling = Move->IsFalling();
			float Landed = 0.f;
			if (bFalling)
			{
				FallSpeed = FMath::Max(0.f, -Owner->GetVelocity().Z);
			}
			else if (bWasFalling)
			{
				Landed = FallSpeed;
				APressureCameraManager::ShakePawn(Owner, FPressureShakeRules::LandTrauma(FallSpeed)); // only a long drop shakes
			}
			bWasFalling = bFalling;
			Feel.Step(DeltaTime, Rate, Owner->GetVelocity().Size2D(), Move->IsMovingOnGround() && !Move->IsSliding(), Landed);
			if (!bCalm)
			{
				FeelOffset = Feel.Offset();
				FeelTurn = Feel.Rotation();
			}
		}
		const float Stow = bCalm ? 0.f : 0.3f * Punch;
		const FVector Moved = Held.Offset + (bCalm ? FVector::ZeroVector : Pose.Offset + Swing.Offset * Big) + FVector(-4.f, 12.f, -34.f) * Stow + Insp.Offset + FVector(-12.f, 0.f, 2.f) * Kick;
		ViewBlock->SetRelativeLocation(FVector(55.f, Hand == 0 ? 12.f : 24.f * Side, Hand == 0 ? -21.f : -15.f) + FVector(Moved.X, Moved.Y * Side, Moved.Z) + FeelOffset);
		const FRotator InView = FRotator(Held.Rotation.Pitch - 28.f * Stow, Held.Rotation.Yaw * Side, Held.Rotation.Roll * Side)
			+ (bCalm ? FRotator::ZeroRotator : FRotator(Pose.Rotation.Pitch + Swing.Rotation.Pitch * Big, (Pose.Rotation.Yaw + Swing.Rotation.Yaw * Big) * Side, (Pose.Rotation.Roll + Swing.Rotation.Roll * Big) * Side))
			+ FRotator(Insp.Rotation.Pitch, Insp.Rotation.Yaw * Side, Insp.Rotation.Roll * Side) + FRotator(14.f * Kick, 0.f, 0.f);
		ViewBlock->SetRelativeRotation(InView + FeelTurn);
		if (const float Tilt = FPressureArsenalRules::HeldTilt(Switch.Weapon); Tilt != 0.f) // lean the blade out over the edge of the screen
		{
			ViewBlock->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Tilt * Side)) * ViewBlock->GetRelativeRotation().Quaternion());
		}
		// Held by its handle: the weapon sits so its grip, not its origin, is where the hand rests in view, so the fist stays on
		// screen and the weapon hangs from it.
		if (Switch.Weapon != EPressureWeapon::ChainWhip) // the kusarigama keeps its own tuned framing
		{
			ViewBlock->AddRelativeLocation(-ViewBlock->GetRelativeRotation().RotateVector(Grip.Point * ViewSize));
		}
		// The left gauntlet: the right one's place mirrored, with its own part of each move. V punches with it.
		FVector LeftMotion = FVector::ZeroVector;
		if (bFists && LeftView)
		{
			FRotator LeftTurn = FRotator::ZeroRotator;
			if (!bCalm)
			{
				const FPressureArsenalRules::FPulloutPose Part = FPressureArsenalRules::FireSwingPose(Switch.Weapon, SwingAlpha, FPressureArsenalRules::GauntletLeftPart(FireVariant));
				LeftMotion = Pose.Offset + Part.Offset;
				const FRotator Turn = FPressureArsenalRules::GauntletTurn(Part.Offset);
				LeftTurn = FRotator(Pose.Rotation.Pitch + Turn.Pitch, -Pose.Rotation.Yaw - Turn.Yaw, -Pose.Rotation.Roll);
			}
			const FVector Rest = FVector(55.f + LeftMotion.X, -24.f - LeftMotion.Y, -15.f + LeftMotion.Z - 20.f * Insp.Lift) + FeelOffset;
			const FVector Fist = FMath::Lerp(Rest, FPressureMeleeRules::ViewStrike(-1.f), Punch);
			LeftView->SetRelativeLocation(Fist);
			LeftView->SetRelativeRotation(LeftTurn + FeelTurn + FPressureArsenalRules::GauntletTurn(Fist - Rest));
			LeftView->SetRelativeScale3D(ViewSize);
		}
		// The coin lies flat on the curled index finger (the model's face is its Y axis, so it is rolled flat). A click flicks it
		// up, tumbling, and it drops back onto the finger: only the coin moves, the hand stays where it rests. Shot out of the air,
		// it is gone until it would have landed.
		const bool bCoin = Switch.Weapon == EPressureWeapon::Coin;
		const bool bCoinAir = bCoin && Now < CoinTossEnd;
		const bool bCoinHidden = bCoinAir && bCoinGone;
		const FPressureArsenalRules::FPulloutPose Toss = FPressureArsenalRules::CoinToss(bCoinAir ? 1.f - (CoinTossEnd - Now) / CoinHover : 0.f, Side);
		const FQuat CoinFlat = FRotator(0.f, 0.f, 90.f).Quaternion();
		const float ThumbLift = bCoinAir ? FPressureArsenalRules::CoinThumbLift(CoinHover - (CoinTossEnd - Now)) : 0.f; // the thumb that flicked it
		// F inspect: where the free hand takes hold of the weapon as it comes in (none: it stays down, or tosses the kusarigama's ball).
		const FPressureGrip FreeGrip = FPressureArsenalRules::InspectGrip(Switch.Weapon);
		const bool bFreeGrip = Hand != 0 && Insp.Hand > 0.01f && FreeGrip.HalfDepth > 0.f;
		FVector CoinHand = FVector::ZeroVector; // view: where the fist sits under the coin, beside the camera
		if (bCoin)
		{
			CoinHand = ViewBlock->GetRelativeLocation();
			ViewBlock->AddRelativeLocation(Toss.Offset);
			ViewBlock->SetRelativeRotation(ViewBlock->GetRelativeRotation().Quaternion() * Toss.Rotation.Quaternion() * CoinFlat);
		}
		// Others see the same weapon in the hand, pointing where the player aims, with the arm posed to hold it.
		const FQuat Aim = Owner->GetBaseAimRotation().Quaternion();
		// Blades swap the first-person framing for how a blade is really held (FPressureArsenalRules::BodyHold); the pullout,
		// swing and inspect motion stay, turned in the aim, then the hold.
		const FRotator BladeHold = FPressureArsenalRules::BodyHold(Switch.Weapon);
		const FRotator BodyInView = BladeHold.IsZero() ? InView : InView - FRotator(Held.Rotation.Pitch, Held.Rotation.Yaw * Side, Held.Rotation.Roll * Side);
		// A blade keeps its guard as the player looks up or down: only a third of the aim pitch turns it, where a gun follows the aim.
		const FRotator AimFull = Owner->GetBaseAimRotation();
		const float BladePitchShare = BladeHold.IsZero() ? 1.f : 0.3f;
		const FQuat BodyAim = BladeHold.IsZero() ? Aim : FRotator(FRotator::NormalizeAxis(AimFull.Pitch) * BladePitchShare, AimFull.Yaw, 0.f).Quaternion();
		BodyBlock->SetWorldRotation(BodyAim * BodyInView.Quaternion() * FRotator(BladeHold.Pitch, BladeHold.Yaw * Side, BladeHold.Roll * Side).Quaternion());
		// Set the scale before placing either hand, including during the draw.
		ViewBlock->SetRelativeScale3D(ViewSize);
		BodyBlock->SetWorldScale3D((Switch.Weapon == EPressureWeapon::ChainWhip ? FVector::OneVector : Full) * (bCoin ? 1.25f : 1.f) /* the coin 2.5x its old 0.5, as in your own view (2026-12-19) */ * Alpha);
		const bool bOnArm = Switch.Weapon == EPressureWeapon::RocketArm || Switch.Weapon == EPressureWeapon::FlameArm;
		float SpinDegrees = 0.f;
		const bool bSpinning = GetWhirlwindSpin(SpinDegrees) && !Owner->IsDead();
		const FQuat SpinFacing = FRotator(0.f, AimFull.Yaw + SpinDegrees, 0.f).Quaternion();
		FVector LeftFist = FVector::ZeroVector; // the left gauntlet, when the pair is worn
		FVector BodyFist = FVector::ZeroVector; // where the body's holding fist closes (zero: an arm-mounted weapon, no reach)
		if (!bOnArm)
		{
			USkeletalMeshComponent* Mesh = Owner->GetMesh();
			const FName ShoulderBone = Hand < 0 ? TEXT("upperarm_l") : TEXT("upperarm_r");
			if (Mesh->GetBoneIndex(ShoulderBone) != INDEX_NONE)
			{
				// The weapon is placed first, from the holding shoulder along the aim, and the hands are then locked to it (2026-12-18), so
				// the grip does not slide as the player looks around. It comes up from the hip pocket through the pullout; swings move it.
				const FRotator AimRot = Owner->GetBaseAimRotation();
				const float Pitch = FMath::Clamp(FRotator::NormalizeAxis(AimRot.Pitch), -60.f, 60.f);
				const FQuat Lean = FRotator(Pitch * FMath::Min(0.85f, BladePitchShare), AimRot.Yaw, 0.f).Quaternion();
				const FQuat Facing = FRotator(0.f, AimRot.Yaw, 0.f).Quaternion();
				const FVector Shoulder = Mesh->GetBoneLocation(ShoulderBone);
				const FVector HoldAt = FPressureArsenalRules::BodyHoldAt(Switch.Weapon);
				const FVector Motion = bCalm ? FVector::ZeroVector : (Pose.Offset + Swing.Offset * Big) * 0.5f + FVector(0.f, 0.f, 12.f * Insp.Lift);
				const FVector Held3P = Shoulder + Lean.RotateVector(FVector(HoldAt.X + Motion.X, (HoldAt.Y + Motion.Y) * Side, HoldAt.Z + Motion.Z));
				const FVector Pocket = Shoulder + Facing.RotateVector(FVector(4.f, 6.f * Side, -52.f));
				BodyFist = FMath::Lerp(Pocket, Held3P, FMath::SmoothStep(0.25f, 1.f, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f)));
				BodyBlock->SetWorldLocation(BodyFist - BodyBlock->GetComponentTransform().TransformVector(Grip.Point));
				if (bFists)
				{
					// Each cuff lies along its forearm (last frame's elbow), so the fist and the arm stay one line.
					auto Along = [&](const TCHAR* Elbow, const FVector& Fist)
					{
						const FVector Arm = Mesh->GetBoneIndex(Elbow) != INDEX_NONE ? (Fist - Mesh->GetBoneLocation(Elbow)).GetSafeNormal() : FVector::ZeroVector;
						return Arm.IsNearlyZero() ? Aim : FRotationMatrix::MakeFromXZ(Arm, FVector::UpVector).ToQuat();
					};
					BodyBlock->SetWorldRotation(Along(TEXT("lowerarm_r"), BodyFist));
					if (LeftBody && Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
					{
						const FVector LeftShoulder = Mesh->GetBoneLocation(TEXT("upperarm_l"));
						const FVector LeftHold = FMath::Lerp(FVector(HoldAt.X + LeftMotion.X * 0.5f, -HoldAt.Y - LeftMotion.Y * 0.5f, HoldAt.Z + LeftMotion.Z * 0.5f), FPressureMeleeRules::BodyStrike(-1.f), Punch);
						const FVector LeftPocket = LeftShoulder + Facing.RotateVector(FVector(4.f, -6.f, -52.f));
						LeftFist = FMath::Lerp(LeftPocket, LeftShoulder + Lean.RotateVector(LeftHold), FMath::SmoothStep(0.25f, 1.f, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f)));
						LeftBody->SetWorldLocationAndRotation(LeftFist, Along(TEXT("lowerarm_l"), LeftFist));
						LeftBody->SetWorldScale3D(Full * Alpha);
					}
				}
				if (bSpinning) // the whirlwind: held out level in both hands, turning with the body, the blade trailing behind the turn
				{
					BodyFist = Shoulder + SpinFacing.RotateVector(FVector(42.f, -20.f, -12.f));
					BodyBlock->SetWorldRotation(SpinFacing * FRotator(2.f, -35.f, 90.f).Quaternion());
					BodyBlock->SetWorldLocation(BodyFist - BodyBlock->GetComponentTransform().TransformVector(Grip.Point));
					// The trail: two arcs, off the blade's tip and its middle, in equal steps round the turn so it is as round at 30 fps as at 200.
					constexpr float TrailStep = 24.f;
					const FVector Here = Owner->GetActorLocation();
					const FTransform Blade = BodyBlock->GetComponentTransform();
					const float Length = BodyBlock->GetStaticMesh() ? BodyBlock->GetStaticMesh()->GetBoundingBox().Max.X : 100.f;
					const float First = TrailDegrees;
					while (GetNetMode() != NM_DedicatedServer && TrailDegrees + TrailStep <= SpinDegrees)
					{
						for (const float Along : { 1.f, 0.6f })
						{
							const FVector Out = Blade.TransformPosition(FVector(Length * Along, 0.f, 0.f)) - Here;
							auto At = [&](float Degrees)
							{
								return FMath::Lerp(TrailFrom, Here, (Degrees - First) / (SpinDegrees - First)) + FRotator(0.f, Degrees - SpinDegrees, 0.f).RotateVector(Out);
							};
							APressureTracer::Spawn(GetWorld(), At(TrailDegrees), At(TrailDegrees + TrailStep), FLinearColor(1.f, 0.12f, 0.08f), Along == 1.f ? 7.f : 3.f, 0.22f);
						}
						TrailDegrees += TrailStep;
					}
					if (TrailDegrees > First) { TrailFrom = FMath::Lerp(TrailFrom, Here, (TrailDegrees - First) / (SpinDegrees - First)); }
				}
				if (bCoin) // on the finger, above the fist, and tossed from there
				{
					BodyBlock->SetWorldLocation(BodyFist + Aim.RotateVector(FVector(0.f, 0.f, FPressureArsenalRules::CoinSeat) + Toss.Offset * 1.5f));
					BodyBlock->SetWorldRotation(Aim * InView.Quaternion() * Toss.Rotation.Quaternion() * CoinFlat);
				}
			}
		}
		if (BodyModule) { BodyModule->SetWorldRotation(Aim * InView.Quaternion()); }
		if (UPressureBodyMesh* BodyMesh = Cast<UPressureBodyMesh>(Owner->GetMesh()))
		{
			BodyMesh->HoldHand = Owner->IsDead() ? UPressureBodyMesh::NoHold : bFists ? 0 : Hand;
			BodyMesh->AimPitch = FRotator::NormalizeAxis(Owner->GetBaseAimRotation().Pitch);
			// Blades are held up at the shoulder (vom Tag); the upright sickle lower, so the chain hand on its coil stays at the chest.
			const float HoldLift = Switch.Weapon == EPressureWeapon::ChainWhip ? -25.f : FPressureArsenalRules::BodyHold(Switch.Weapon).IsZero() ? 0.f : 15.f;
			BodyMesh->Lift = 25.f * Insp.Lift + HoldLift;
			BodyMesh->Draw = FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f); // same clock as the first-person pullout
			BodyMesh->OffReach = Insp.Hand;
			BodyMesh->Release();
			if (bOnArm && !Owner->IsDead()) { BodyMesh->SleeveAxis[1] = BodyBlock->GetForwardVector(); }
			// The hands are locked to the weapon (placed above from the shoulder), turned to its handle; the elbows bend down and out
			// in the aim, so neither the grip nor the arm moves as the player looks around.
			const FRotator AimNow = Owner->GetBaseAimRotation();
			const FQuat Elbows = bSpinning ? SpinFacing : FRotator(FMath::Clamp(FRotator::NormalizeAxis(AimNow.Pitch), -60.f, 60.f) * 0.85f, AimNow.Yaw, 0.f).Quaternion();
			if (!BodyFist.IsZero() && !Owner->IsDead())
			{
				const int32 HoldSide = Hand < 0 ? 0 : 1;
				if (bFists)
				{
					BodyMesh->SleeveAxis[1] = BodyBlock->GetForwardVector();
					if (LeftBody && !LeftFist.IsZero())
					{
						BodyMesh->SleeveAxis[0] = LeftBody->GetForwardVector();
						BodyMesh->Reach(0, LeftFist);
						BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
					}
				}
				BodyMesh->ReachGrip(HoldSide, bCoin ? FTransform(Aim, BodyFist) : BodyBlock->GetComponentTransform(), Grip);
				BodyMesh->SetFlick(HoldSide, bCoin, ThumbLift);
				BodyMesh->SetPole(HoldSide, Elbows.RotateVector(FVector(-0.3f, HoldSide == 1 ? 0.9f : -0.9f, -1.f)));
				// Two hands stay on through an inspect too; the kusarigama's left hand leaves its coil to toss the ball.
				if (Hand == 0 || (Switch.Weapon == EPressureWeapon::ChainWhip && Insp.Hand <= 0.01f))
				{
					BodyMesh->ReachGrip(0, BodyBlock->GetComponentTransform(), FPressureArsenalRules::SupportGrip(Switch.Weapon));
					BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
				}
				else if (Switch.Weapon == EPressureWeapon::ChainWhip && Insp.Hand > 0.01f && Owner->GetMesh()->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
				{
					// The ball toss others see: the left hand palm up in front of the chest, opening and closing on the ball.
					const FQuat Yaw = FRotator(0.f, AimNow.Yaw, 0.f).Quaternion();
					const FVector At = Owner->GetMesh()->GetBoneLocation(TEXT("upperarm_l")) + Yaw.RotateVector(FPressureArsenalRules::KusaBodyBallHand() + FVector(0.f, 0.f, Insp.HandOffset.Z));
					BodyMesh->ReachGrip(0, FTransform(Yaw, At), FPressureArsenalRules::KusaBallHand(), Insp.Hand);
					BodyMesh->SetCurl(0, FPressureArsenalRules::KusaBallCurl(Insp.HandClosed));
					BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
				}
				else if (bFreeGrip)
				{
					BodyMesh->ReachGrip(1 - HoldSide, BodyBlock->GetComponentTransform(), FreeGrip, Insp.Hand);
					BodyMesh->SetPole(1 - HoldSide, Elbows.RotateVector(FVector(-0.3f, HoldSide == 1 ? -0.9f : 0.9f, -1.f)));
				}
			}
			else if (bOnArm && bFreeGrip && !Owner->IsDead())
			{
				BodyMesh->ReachGrip(0, BodyBlock->GetComponentTransform(), FreeGrip, Insp.Hand);
				BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
			}
			const FName Shoulder = PunchHand == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r");
			if (Punch > 0.f && !bFists && Owner->GetMesh()->GetBoneIndex(Shoulder) != INDEX_NONE)
			{
				// From the weapon's support grip, or from wherever the animation has the free hand (the grip's blend), out along the aim.
				const FVector Strike = Owner->GetMesh()->GetBoneLocation(Shoulder) + Elbows.RotateVector(FPressureMeleeRules::BodyStrike(-Side));
				const FVector From = BodyBlock->GetComponentTransform().TransformPosition(FPressureArsenalRules::SupportGrip(Switch.Weapon).Point);
				BodyMesh->ReachGrip(PunchHand, FTransform(Elbows, Hand == 0 ? FMath::Lerp(From, Strike, Punch) : Strike), FPressureMeleeRules::Fist(-Side), Hand == 0 ? 1.f : Punch);
				BodyMesh->SetCurl(PunchHand, FPressureMeleeRules::FistCurl);
				BodyMesh->SetPole(PunchHand, Elbows.RotateVector(FVector(-0.3f, -0.9f * Side, -1.f)));
			}
		}
		// The free hand (left, or right for the left-handed knives) and the kusarigama ball.
		if (InspectHand && InspectBall && BodyBall)
		{
			const FVector HandAt = FMath::Lerp(FVector(30.f, -40.f, -70.f), FPressureArsenalRules::InspectHandRest() + Insp.HandOffset, Insp.Hand);
			InspectHand->SetRelativeLocationAndRotation(FVector(HandAt.X, HandAt.Y * Side, HandAt.Z), FRotator(10.f, 30.f * Side, 0.f)); // forearm trailing back, fist toward the weapon
			InspectHand->SetRelativeScale3D(FVector(1.f, Side, 1.f) * 0.28f); // a glove at the size it is drawn with; mirrored for a right hand
			InspectHand->SetHiddenInGame(!Owner->SeesFirstPerson() || Insp.Hand <= 0.01f);
			const bool bBall = Insp.Ball >= 0.f && Insp.Hand > 0.01f;
			InspectBall->SetRelativeLocation(FVector(HandAt.X, HandAt.Y * Side, HandAt.Z + Insp.Ball - FPressureArsenalRules::InspectBallSeat)); // in the fist at rest, thrown up out of it and caught
			InspectBall->SetHiddenInGame(!Owner->SeesFirstPerson() || !bBall);
			const FName FreeHand = Side < 0.f ? TEXT("hand_r") : TEXT("hand_l");
			if (bBall && Owner->GetMesh()->GetBoneIndex(FreeHand) != INDEX_NONE)
			{
				// On the palm (the ball hand's grip point, above), tossed from there.
				const FQuat Yaw = FRotator(0.f, Owner->GetBaseAimRotation().Yaw, 0.f).Quaternion();
				const FVector Palm = Owner->GetMesh()->GetBoneLocation(TEXT("upperarm_l")) + Yaw.RotateVector(FPressureArsenalRules::KusaBodyBallHand() + FVector(0.f, 0.f, Insp.HandOffset.Z));
				BodyBall->SetWorldLocation(Palm + FVector(0.f, 0.f, 1.6f * (Insp.Ball - FPressureArsenalRules::InspectBallSeat)));
			}
			BodyBall->SetHiddenInGame(!bBall);
		}
		// Mantling in your own view: both hands are on the ledge, so the weapon is put away until the clip ends.
		ViewBlock->SetHiddenInGame(Owner->IsDead() || !Owner->SeesFirstPerson() || bCoinHidden || Owner->IsMantleArmsPlaying());
		if (LeftView && LeftBody)
		{
			LeftView->SetHiddenInGame(!bFists || ViewBlock->bHiddenInGame);
			LeftBody->SetHiddenInGame(!bFists || Owner->IsBodyMantling());
		}
		BodyBlock->SetHiddenInGame(bCoinHidden || Owner->IsBodyMantling()); // the body mantles with both hands too, on every screen
		if (UPressureViewArms* Arms = Cast<UPressureViewArms>(Owner->GetFirstPersonMesh()))
		{
			Arms->Release();
			const bool bView = !ViewBlock->bHiddenInGame || bCoinHidden; // a shot coin is gone, not the hand
			Arms->SetHolding(bView);
			if (bView)
			{
				const int32 Hold = Hand < 0 ? 0 : 1;
				const FTransform& BlockToWorld = ViewBlock->GetComponentTransform();
				const FTransform& Camera = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
				Arms->FollowCamera(Camera);
				Arms->SetPole(1, Camera.GetRotation().RotateVector(FVector(-0.2f, 0.7f, -1.f)));
				Arms->SetPole(0, Camera.GetRotation().RotateVector(FVector(-0.2f, -0.7f, -1.f)));
				// Behind the gauntlets, not below them, or the arm hangs in the bottom of the open cuff.
				Arms->ViewShoulder = bFists ? FVector(9.f, 24.f, -14.f) : GetDefault<UPressureViewArms>()->ViewShoulder;
				if (bFists)
				{
					Arms->SleeveAxis[1] = ViewBlock->GetForwardVector();
					Arms->SleeveAxis[0] = LeftView->GetForwardVector();
					Arms->Reach(1, BlockToWorld.TransformPosition(FVector(13, 0, 0))); // well in, so the arm is straight in the cuff
					Arms->Reach(0, LeftView->GetComponentTransform().TransformPosition(FVector(13, 0, 0)));
				}
				else if (bOnArm)
				{
					Arms->SleeveAxis[1] = ViewBlock->GetForwardVector();
					Arms->Reach(1, BlockToWorld.TransformPosition(FVector(13, 0, 0)));
				}
				else
				{
					const FTransform CoinRest(Camera.GetRotation(), Camera.TransformPosition(CoinHand - FVector(0, 0, FPressureArsenalRules::CoinSeat * Arms->HandScale)));
					Arms->ReachGrip(Hold, bCoin ? CoinRest : BlockToWorld, Grip);
					Arms->SetFlick(Hold, bCoin, ThumbLift);
				}
				if (Hand == 0 || (Switch.Weapon == EPressureWeapon::ChainWhip && InspectHand->bHiddenInGame))
				{
					Arms->ReachGrip(0, BlockToWorld, FPressureArsenalRules::SupportGrip(Switch.Weapon));
				}
				else if (bFreeGrip) { Arms->ReachGrip(1 - Hold, BlockToWorld, FreeGrip, Insp.Hand); }
				else if (!InspectHand->bHiddenInGame) // the kusarigama's ball toss: palm up under the ball, opening and closing on it
				{
					Arms->ReachGrip(1 - Hold, FTransform(Camera.GetRotation(), InspectHand->GetComponentLocation()), FPressureArsenalRules::KusaBallHand(), Insp.Hand);
					Arms->SetCurl(1 - Hold, FPressureArsenalRules::KusaBallCurl(Insp.HandClosed));
				}
				if (Punch > 0.f && !bFists)
				{
					const FVector From = Hand == 0 ? BlockToWorld.TransformPosition(FPressureArsenalRules::SupportGrip(Switch.Weapon).Point) : Camera.TransformPosition(FPressureMeleeRules::ViewRest(-Side));
					const FVector Strike = Camera.TransformPosition(FPressureMeleeRules::ViewStrike(-Side));
					Arms->ReachGrip(PunchHand, FTransform(Camera.GetRotation(), FMath::Lerp(From, Strike, Punch)), FPressureMeleeRules::Fist(-Side));
					Arms->SetCurl(PunchHand, FPressureMeleeRules::FistCurl);
				}
			}
		}
		const float SwingAge = Now - FireSwingStart;
		const bool bBladeWeapon = Switch.Weapon == EPressureWeapon::Greatsword || Switch.Weapon == EPressureWeapon::Axe || Switch.Weapon == EPressureWeapon::TrickCleaver;
		// The greatsword trails only its two swings: on the stab's straight thrust the ribbon filled the screen, and in the
		// whirlwind you watch from behind (seen in play, 2026-12-21).
		const bool bTrailMove = Switch.Weapon != EPressureWeapon::Greatsword || FireVariant < FPressureGreatswordRules::StabMove;
		if (bBladeWeapon && bTrailMove && Owner->SeesFirstPerson() && SwingAge >= 0.f && SwingAge < FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant))
		{
			SampleBlade(ViewBlock, Switch.Weapon, Now);
		}
	}
	for (int32 i = BladeTrail.Num() - 1; i >= 0; --i)
	{
		if (Now - BladeTrail[i].Time > 0.5f) { BladeTrail.RemoveAt(0, i + 1); break; }
	}
	// The kusarigama: on a click the sickle flies out along your aim (up to 5 m, or the first wall) on its chain and comes back. Your hand keeps the handle.
	if (SickleView && ChainView)
	{
		using R = FPressureArsenalRules;
		const float A = (Now - FireSwingStart) / R::FireSwingTime(EPressureWeapon::ChainWhip, FireVariant);
		// F inspect: the tossed "ball" is the weapon's own sickle head, still on its chain, not a stand-in sphere.
		const float InspAge = (Now - InspectStart) / R::InspectTime;
		const bool bInsp = Switch.Weapon == EPressureWeapon::ChainWhip && InspectWeapon == Switch.Weapon && Owner->SeesFirstPerson() && !Owner->IsDead()
			&& InspAge >= 0.f && InspAge < 1.f && InspectBall && !InspectBall->bHiddenInGame;
		const bool bThrow = bInsp || (Switch.Weapon == EPressureWeapon::ChainWhip && Owner->SeesFirstPerson() && !Owner->IsDead() && A >= 0.f && A < 1.f);
		// At rest in your own view the kusarigama is held like the real weapon (2026-12-17): the sickle upright in the right fist, its
		// blade on top pointing forward, and the chain running from the butt of the handle down to the left hand held low, the weight
		// hanging under it. The full model's coil sits beside the blade, so this pose is put together from the separate handle,
		// sickle head, chain links and ball the throw uses. A click goes straight into the throw.
		const bool bRest = Switch.Weapon == EPressureWeapon::ChainWhip && Owner->SeesFirstPerson() && !Owner->IsDead() && !bThrow
			&& !(InspectWeapon == Switch.Weapon && InspAge >= 0.f && InspAge < 1.f);
		const bool bHandleOnly = bThrow || bRest;
		if (bHandleOnly != bKusaThrown)
		{
			bKusaThrown = bHandleOnly;
			if (UStaticMesh* Mesh = bHandleOnly ? HandleMesh.Get() : FullKusaMesh.Get(); Mesh && (bHandleOnly || Switch.Weapon == EPressureWeapon::ChainWhip)) { ViewBlock->SetStaticMesh(Mesh); }
		}
		if (bRest != bKusaRestLook) // the sickle glows gold only in flight
		{
			bKusaRestLook = bRest;
			if (bRest) { SickleView->EmptyOverrideMaterials(); }
			else if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Weapons/Materials/MI_Weapon_GoldGlow")))
			{
				for (int32 i = 0; i < SickleView->GetNumMaterials(); ++i) { SickleView->SetMaterial(i, Glow); }
			}
		}
		SickleView->SetHiddenInGame(!((bThrow && !bInsp) || bRest)); // an inspect tosses the black ball, not the sickle
		ChainView->SetHiddenInGame(!bHandleOnly);
		ChainGold->SetHiddenInGame(!bHandleOnly);
		if (bRest)
		{
			// The view block was framed for the whole model; keep its sway, pullout and kick (its offset from that framing) and
			// stand it up from there: handle near upright, the sickle's blade forward and turned a little in so its curve shows.
			const FVector Base = FVector(55.f, 20.f, -18.f); // where the framing above puts the kusarigama at rest
			const FVector Fist = R::KusaRestFist() + (ViewBlock->GetRelativeLocation() - Base);
			const FQuat Q = ViewBlock->GetRelativeRotation().Quaternion() * R::KusaRestTurn().Quaternion();
			const FVector S = ViewBlock->GetRelativeScale3D();
			const FVector Origin = Fist - Q.RotateVector(R::Grip(EPressureWeapon::ChainWhip).Point * S);
			ViewBlock->SetRelativeLocationAndRotation(Origin, Q);
			SickleView->SetRelativeLocationAndRotation(Origin + Q.RotateVector(R::KusaSickleSeat() * S), Q);
			SickleView->SetRelativeScale3D(S);
			// The chain: from the pommel, sagging, to the left fist; then hanging straight down to the ball.
			const FVector Pommel = Origin + Q.RotateVector(R::KusaPommel() * S);
			const FVector Left = R::KusaRestChainHand() + (Fist - R::KusaRestFist()) * 0.5f; // the left hand follows the sway at half strength
			const FVector Ball = Left - FVector(0.f, 0.f, R::KusaRestHang);
			TArray<FTransform> Chain, Gold;
			int32 N = 0;
			auto Run = [&](const FVector& From, const FVector& To, float Sag)
			{
				const float Len = (To - From).Size() + (Sag > 0.f ? 2.667f * Sag * Sag / FMath::Max((To - From).Size(), 1.f) : 0.f);
				const int32 Links = FMath::Clamp(FMath::CeilToInt(Len / (4.f * S.X)), 1, 60);
				auto On = [&](float T) { return FMath::Lerp(From, To, T) - FVector::UpVector * Sag * 4.f * T * (1.f - T); };
				for (int32 i = 0; i < Links; ++i, ++N)
				{
					const float T = (i + 0.5f) / Links;
					const FVector Along = (On(T + 0.5f / Links) - On(T - 0.5f / Links)).GetSafeNormal();
					(N % 4 == 3 ? Gold : Chain).Add(FTransform(FRotationMatrix::MakeFromX(Along).ToQuat() * FQuat(FVector::XAxisVector, (N % 2) * HALF_PI), On(T), S));
				}
			};
			Run(Pommel, Left, 5.f);
			Run(Left, Ball + FVector(0.f, 0.f, 6.f * S.Z), 0.f);
			ChainView->ClearInstances();
			ChainView->AddInstances(Chain, false);
			ChainGold->ClearInstances();
			ChainGold->AddInstances(Gold, false);
			if (InspectBall)
			{
				InspectBall->SetRelativeLocation(Ball);
				InspectBall->SetHiddenInGame(false);
			}
			if (UPressureViewArms* Arms = Cast<UPressureViewArms>(Owner->GetFirstPersonMesh()))
			{
				const FTransform CamToWorld = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
				Arms->ReachGrip(1, ViewBlock->GetComponentTransform(), R::Grip(EPressureWeapon::ChainWhip));
				if (Punch <= 0.f) { Arms->ReachGrip(0, CamToWorld, {Left, {1, 0, 0}, {0, 0, -1}, 1.f, 1.f}); }
			}
		}
		if (bThrow)
		{
			const float Out = FMath::SmoothStep(0.f, 1.f, A / 0.45f);
			const float Back = FMath::SmoothStep(0.f, 1.f, (A - 0.55f) / 0.45f);
			const float E = A < 0.5f ? Out : 1.f - Back;
			// The chain comes off the coil the left hand holds (the model's own coil of links): a throw pulls links off it, never all of them.
			const FTransform BlockToWorld = ViewBlock->GetComponentTransform(), CamToWorld = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
			auto ToCam = [&](const FVector& P) { return CamToWorld.InverseTransformPosition(BlockToWorld.TransformPosition(P)); };
			const int32 Coiled = bInsp ? 12 : R::KusaCoil - FMath::RoundToInt(8.f * E);
			const FVector Hand = ToCam(R::KusaCoilLink(Coiled - 1));
			const FVector Bulge = (FireVariant == 0 ? FVector(0.f, 70.f, 0.f) : FireVariant == 1 ? FVector(0.f, -70.f, 0.f) : FVector(0.f, 0.f, 70.f)) * FMath::Sin(E * PI);
			const FVector Pos = bInsp ? InspectBall->GetRelativeLocation() : Hand + FVector(FMath::Max(60.f, ThrowDist) * E, 0.f, 0.f) + Bulge;
			SickleView->SetRelativeLocationAndRotation(Pos, FRotator(0.f, 0.f, A * 720.f));
			SickleView->SetRelativeScale3D(FVector(1.f)); // a constant size (never grows with distance), big enough to follow across 5 m
			// The chain is a row of links from your hand to the sickle, each turned a quarter-turn from the last.
			const FVector Reach = Pos - Hand;
			const float Length = Reach.Size();
			const float Sag = bInsp ? 45.f : 0.f; // an inspect lets the chain hang loose
			const float Arc = Length + (Length > 1.f ? 2.667f * Sag * Sag / Length : 0.f);
			const int32 Links = FMath::Clamp(FMath::CeilToInt(Arc / 5.f), 1, 160);
			auto OnChain = [&](float T) { return Hand + Reach * T - FVector::UpVector * Sag * 4.f * T * (1.f - T); };
			TArray<FTransform> Chain, Gold; // black links, with a gold one every fourth
			Chain.Reserve(Links);
			for (int32 i = 0; i < Links; ++i)
			{
				const float T = (i + 0.5f) / Links;
				const FVector Along = (OnChain(T + 0.5f / Links) - OnChain(T - 0.5f / Links)).GetSafeNormal();
				(i % 4 == 3 ? Gold : Chain).Add(FTransform(FRotationMatrix::MakeFromX(Along).ToQuat() * FQuat(FVector::XAxisVector, (i % 2) * HALF_PI), OnChain(T), FVector(1.5f)));
			}
			TArray<FVector> Pts; // the links from the pommel to the coil, and the ones still coiled
			for (int32 i = 0; i < R::KusaConnector; ++i) { Pts.Add(FMath::Lerp(R::KusaPommel(), R::KusaCoilLink(0), (i + 0.5f) / float(R::KusaConnector))); }
			for (int32 k = 0; k < Coiled; ++k) { Pts.Add(R::KusaCoilLink(k)); }
			for (int32 i = 0; i < Pts.Num(); ++i)
			{
				const FVector Tangent = (Pts[FMath::Min(i + 1, Pts.Num() - 1)] - Pts[FMath::Max(i - 1, 0)]).GetSafeNormal();
				const FQuat Local = FRotationMatrix::MakeFromX(Tangent).ToQuat() * FQuat(FVector::XAxisVector, (i % 2) * HALF_PI);
				(i % 4 == 3 ? Gold : Chain).Add(FTransform(CamToWorld.GetRotation().Inverse() * BlockToWorld.GetRotation() * Local, ToCam(Pts[i]), BlockToWorld.GetScale3D()));
			}
			ChainView->ClearInstances();
			ChainView->AddInstances(Chain, false);
			ChainGold->ClearInstances();
			ChainGold->AddInstances(Gold, false);
			if (!bInsp) { SampleBlade(SickleView, EPressureWeapon::ChainWhip, Now); }
		}
	}
	UpdateViewKick();
	UpdateBeam(); // after the view attachments moved, so the bolt leaves the gun where it is drawn this frame
	if (!Owner->IsLocallyControlled() || Owner->IsDead())
	{
		return;
	}

	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(Switch.Weapon);
	if (Switch.bChargeUpPending)
	{
		if (Now >= ChargeUpEnd)
		{
			Switch.bChargeUpPending = false;
			Shoot(Switch.Weapon);
		}
		return;
	}
	if (Switch.Weapon == EPressureWeapon::Grapple || Switch.Weapon == EPressureWeapon::ChainHook || Switch.Weapon == EPressureWeapon::Gauntlets)
	{
		bTriggerHeld = false; // the grapple, chain hook and gauntlets fire from FirePressed only
		return;
	}
	// No slashing in the middle of a spin.
	if (!bTriggerHeld || !Switch.CanFire(Now) || (Switch.Weapon == EPressureWeapon::Greatsword && (bWhirlHeld || bWhirling)))
	{
		return; // a click during the switch still fires when it's done
	}
	if (Spec.bPerPress)
	{
		bTriggerHeld = false;
	}
	if (Now < NextShot[static_cast<int32>(Switch.Weapon)] || !Owner->GetCombo()->CanUse(Switch.Weapon)
		|| (Spec.MaxCharges > 0 && Charges.Get(Switch.Weapon) <= 0))
	{
		return;
	}
	if (Spec.ChargeUpTime > 0.f)
	{
		Switch.bChargeUpPending = true;
		ChargeUpEnd = Now + Spec.ChargeUpTime;
		return;
	}
	Shoot(Switch.Weapon);
}

void UPressureArsenalComponent::Shoot(EPressureWeapon W)
{
	APressureCharacter* Owner = Character();
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	CancelInspect();
	NextShot[static_cast<int32>(W)] = GetWorld()->GetTimeSeconds() + IntervalFor(W);
	Owner->GetPressureMovement()->ClearHoming(); // using a weapon ends the dash homing
	if (W == EPressureWeapon::ChainWhip)
	{
		WhipStep = FPressureArsenalRules::NextWhipStep(WhipStep, GetWorld()->GetTimeSeconds() - WhipStepTime);
		WhipStepTime = GetWorld()->GetTimeSeconds();
		if (WhipStep == 2) { NextShot[static_cast<int32>(W)] = WhipStepTime + FPressureArsenalRules::WhipFinisherCooldown; } // the backhand ends the string
	}
	if (W == EPressureWeapon::Greatsword)
	{
		SwordStep = FPressureGreatswordRules::NextStep(SwordStep, GetWorld()->GetTimeSeconds() - SwordEnd);
		SwordEnd = GetWorld()->GetTimeSeconds() + SwordCycle(SwordStep);
		NextShot[static_cast<int32>(W)] = SwordEnd;
	}
	if (W == EPressureWeapon::HandCannon) { StartViewKick(); }
	if (Spec.Mode == EPressureFireMode::Harpoon)
	{
		Owner->GetHarpoon()->Throw();
		return;
	}
	if (Spec.Mode == EPressureFireMode::Coin)
	{
		CoinEnd = GetWorld()->GetTimeSeconds() + CoinHover; // doing nothing catches it again
		CoinTossEnd = CoinEnd;
		bCoinGone = false;
	}
	ServerFire(Owner->GetControlRotation().Vector(), W, FMath::Rand());
	if (W == EPressureWeapon::SniperRifle)
	{
		SetScope(false); // the shot drops the scope; sent after it, so the server still judges it scoped
	}
}

// ---------------------------------------------------------------- server

void UPressureArsenalComponent::ServerFire_Implementation(FVector_NetQuantizeNormal Dir, EPressureWeapon W, int32 Seed)
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || W >= EPressureWeapon::Count || (W != Current && W != EPressureWeapon::Melee) || (W == EPressureWeapon::Melee && bWhirling)
		|| !Owner->GetCombo()->CanUse(W))
	{
		return;
	}
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	if (Spec.Mode == EPressureFireMode::Coin)
	{
		// Flicking costs nothing yet: the charge goes when you shoot it.
		if (FPressureArsenalRules::TakeShot(ServerNextShot[static_cast<int32>(W)], GetWorld()->GetTimeSeconds(), Spec.Interval))
		{
			ServerCoinEnd = GetWorld()->GetTimeSeconds() + CoinHover + CoinLagAllowance;
			MulticastFired(W); // the flick: other screens toss the coin too
		}
		return;
	}
	// The backhand finisher is never refused for a fast click: the client already spent the string step on it.
	const bool bFinisher = W == EPressureWeapon::ChainWhip
		&& FPressureArsenalRules::NextWhipStep(ServerWhipStep, GetWorld()->GetTimeSeconds() - ServerWhipTime) == 2;
	if (Spec.Mode == EPressureFireMode::Harpoon || Spec.Mode == EPressureFireMode::None || W == EPressureWeapon::Gauntlets // its own calls
		|| (Spec.Mode == EPressureFireMode::Axe && OutAxe.IsValid())
		|| !(bFinisher || FPressureArsenalRules::TakeShot(ServerNextShot[static_cast<int32>(W)], GetWorld()->GetTimeSeconds(), IntervalFor(W)))
		|| !Charges.TrySpend(W))
	{
		return;
	}
	SendCharges();
	Owner->GetPressureMovement()->ClearHoming();
	if (W == EPressureWeapon::ChainWhip)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		ServerWhipStep = FPressureArsenalRules::NextWhipStep(ServerWhipStep, Now - ServerWhipTime);
		ServerWhipTime = Now;
		if (ServerWhipStep == 2) { ServerNextShot[static_cast<int32>(W)] = Now + FPressureArsenalRules::WhipFinisherCooldown; }
	}
	if (W == EPressureWeapon::Greatsword)
	{
		// TakeShot added the plain interval; this attack's own length replaces it.
		const float Now = GetWorld()->GetTimeSeconds();
		ServerSwordStep = FPressureGreatswordRules::NextStep(ServerSwordStep, Now - ServerSwordEnd);
		ServerNextShot[static_cast<int32>(W)] += SwordCycle(ServerSwordStep) - IntervalFor(W);
		ServerSwordEnd = ServerNextShot[static_cast<int32>(W)];
	}
	MulticastFired(W);
	const FVector Origin = Owner->GetPawnViewLocation();
	const FVector Aim = FVector(Dir).GetSafeNormal();
	if (W == EPressureWeapon::BoneDie)
	{
		// Thrown, not shot: the die rolls, lands and judges the swap itself (PressureBoneDieActor).
		FActorSpawnParameters Params;
		Params.Owner = Owner;
		Params.Instigator = Owner;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APressureBoneDie* Die = GetWorld()->SpawnActor<APressureBoneDie>(Origin + Aim * 40.f, FRotator::ZeroRotator, Params))
		{
			Die->Throw(Owner, Aim, Seed);
		}
		return;
	}
	if (W == EPressureWeapon::Greatsword)
	{
		ServerSwordAttack(Aim, ServerSwordStep);
		return;
	}
	switch (Spec.Mode)
	{
	case EPressureFireMode::Hitscan:
		ServerHitscan(Origin, Aim, W, Seed);
		break;
	case EPressureFireMode::Beam:
		ServerBeam(Origin, Aim, W);
		break;
	case EPressureFireMode::Projectile:
		Launch(W, Origin, Aim, Spec.ProjectileSpeed);
		break;
	case EPressureFireMode::Axe:
		OutAxe = Launch(W, Origin, Aim, Spec.ProjectileSpeed);
		break;
	case EPressureFireMode::Burst:
		NailsLeft = Spec.Pellets;
		NailVolley = Owner->GetCombo()->ServerNewVolley(Spec.Pellets);
		NailRank = Owner->GetCombo()->GetRank();
		NailRandom.Initialize(Seed);
		GetWorld()->GetTimerManager().SetTimer(NailTimer, this, &UPressureArsenalComponent::ServerNail, NailGap, true, 0.f);
		break;
	default:
		ServerSwing(Origin, Aim, W, W == EPressureWeapon::ChainWhip && ServerWhipStep == 2 ? 2.f // the backhand hits twice as hard
			: W == EPressureWeapon::TrickCleaver && bCleaverLong ? FPressureArsenalRules::CleaverLongDamage : 1.f);
		break;
	}
}

void UPressureArsenalComponent::ServerNail()
{
	APressureCharacter* Owner = Character();
	if (NailsLeft <= 0 || !Owner || Owner->IsDead())
	{
		GetWorld()->GetTimerManager().ClearTimer(NailTimer);
		return;
	}
	--NailsLeft;
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(EPressureWeapon::Nailgun);
	const FVector Aim = NailRandom.VRandCone(Owner->GetBaseAimRotation().Vector(), FMath::DegreesToRadians(Spec.SpreadDeg));
	if (APressureProjectile* Nail = Launch(EPressureWeapon::Nailgun, Owner->GetPawnViewLocation(), Aim, Spec.ProjectileSpeed))
	{
		Nail->SetVolley(NailVolley, NailRank, 1.f);
	}
}

APressureProjectile* UPressureArsenalComponent::Launch(EPressureWeapon W, const FVector& Origin, const FVector& Dir, float Speed)
{
	APressureProjectile* Shot = GetWorld()->SpawnActor<APressureProjectile>(Origin, Dir.Rotation());
	if (Shot)
	{
		Shot->Init(W, Character(), Speed, Character()->GetCombo()->GetRank());
	}
	return Shot;
}

void UPressureArsenalComponent::ServerHitscan(const FVector& Origin, const FVector& Dir, EPressureWeapon W, int32 Seed)
{
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	APressureCharacter* Owner = Character();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureShot), false, GetOwner());
	FRandomStream Random(Seed);

	// Shooting your own rocket or thrown sword out of the air sends it where you're aiming: a trick.
	for (TActorIterator<APressureProjectile> It(GetWorld()); It; ++It)
	{
		It->TryTrickShot(Owner, Origin, Dir, Spec.Range);
	}
	Owner->GetHarpoon()->TryTrickShot(Origin, Dir, Spec.Range);
	// Your own bone die, shot in the air, rerolls once.
	for (TActorIterator<APressureBoneDie> It(GetWorld()); It; ++It)
	{
		It->TryReroll(Owner, Origin, Dir, Spec.Range);
	}
	// The sniper: straight from a raised scope, a wandering cone from the hip (judged here, by the server's view of the scope).
	const float SniperHeld = GetWorld()->GetTimeSeconds() - ServerScopeUpAt;
	float SpreadDeg = W == EPressureWeapon::SniperRifle ? FPressureSniperRules::ServerSpreadDeg(bServerScopeUp, SniperHeld) : Spec.SpreadDeg;
	if (W == EPressureWeapon::HandCannon) // as the Deagle: how you are moving decides how straight it goes
	{
		SpreadDeg = FPressureHandCannonRules::SpreadDeg(Owner->GetVelocity().Size2D(), Owner->GetCharacterMovement()->IsFalling());
	}

	// Pellets are added up per victim, so one trigger pull is one hit.
	struct FTally { AActor* Victim; int32 Pellets; FHitResult Hit; FVector Dir; };
	TArray<FTally, TInlineAllocator<4>> Tallies;
	TArray<FVector_NetQuantize> TracerEnds, HolePoints;
	TArray<FVector_NetQuantizeNormal> HoleNormals;
	for (int32 Pellet = 0; Pellet < Spec.Pellets; ++Pellet)
	{
		// The super shotgun's two barrels throw a fixed flat oval with a little jitter; other spread weapons scatter in a cone.
		const FVector Aim = W == EPressureWeapon::SuperShotgun
			? Random.VRandCone(FPressureSuperShotgunRules::PelletDir(Dir, Pellet), FMath::DegreesToRadians(FPressureSuperShotgunRules::JitterDeg))
			: SpreadDeg > 0.f ? Random.VRandCone(Dir, FMath::DegreesToRadians(SpreadDeg)) : Dir;
		FVector End = Origin + Aim * Spec.Range;
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params))
		{
			End = Wall.ImpactPoint;
			if (!Cast<APawn>(Wall.GetActor())) // a bullet that struck the level leaves a hole
			{
				HolePoints.Add(Wall.ImpactPoint);
				HoleNormals.Add(Wall.ImpactNormal);
			}
		}
		TracerEnds.Add(End);
		TArray<FHitResult> Hits; // object query: every pawn along the line, nearest first
		GetWorld()->LineTraceMultiByObjectType(Hits, Origin, End, FCollisionObjectQueryParams(ECC_Pawn), Params);
		TArray<AActor*, TInlineAllocator<4>> Seen;
		for (const FHitResult& Hit : Hits)
		{
			AActor* Victim = Hit.GetActor();
			if (!Victim || Seen.Contains(Victim) || !PressureCombat::IsEnemy(Owner, Victim) || !PressureCombat::IsAlive(Victim))
			{
				continue;
			}
			Seen.Add(Victim);
			FTally* Tally = Tallies.FindByPredicate([Victim](const FTally& T) { return T.Victim == Victim; });
			if (!Tally)
			{
				Tally = &Tallies.Add_GetRef({ Victim, 0, Hit, Aim });
			}
			++Tally->Pellets;
			if (!Spec.bPierces)
			{
				break;
			}
		}
	}
	MulticastTracers(W, TracerEnds);
	if (HolePoints.Num() > 0) { MulticastBulletHoles(HolePoints, HoleNormals); }
	const int32 Rank = Owner->GetCombo()->GetRank(); // all victims take the rank the shot was made at
	for (int32 i = 0; i < Tallies.Num(); ++i)
	{
		FPressureStrike Strike;
		Strike.Victim = Tallies[i].Victim;
		Strike.Attack = W;
		Strike.SourceRank = Rank;
		Strike.Point = Tallies[i].Hit.ImpactPoint;
		Strike.Dir = Tallies[i].Dir;
		Strike.bCountHit = i == 0;
		Strike.Landed = FMath::Max(1, Tallies[i].Pellets);
		Strike.Volley = FPressureRules::Volley(Tallies[i].Pellets, Spec.Pellets, Rank);
		Strike.DamageScale = Spec.DamageScale;
		if (W == EPressureWeapon::SniperRifle)
		{
			Strike.DamageScale *= FPressureSniperRules::DamageScale(bServerScopeUp, SniperHeld);
		}
		if (W == EPressureWeapon::SawedOff)
		{
			// Brutal at point blank, little past a few metres (FPressureSawedOffRules::DamageScale).
			Strike.DamageScale *= FPressureSawedOffRules::DamageScale(FVector::Dist(Origin, Tallies[i].Hit.ImpactPoint));
		}
		Owner->GetCombo()->ServerStrike(Strike);
	}
	if (W == EPressureWeapon::SawedOff)
	{
		// The kick shoves you back along your aim; aim at the floor to jump with it.
		Owner->ServerLaunch(FPressureSawedOffRules::Recoil(Owner->GetVelocity(), Dir));
	}
}

void UPressureArsenalComponent::ServerBeam(const FVector& Origin, const FVector& Dir, EPressureWeapon W)
{
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	APressureCharacter* Owner = Character();
	FVector End;
	FHitResult Hit, Wall;
	const bool bTouching = TraceBeam(Origin, Dir, End, Hit, W, &Wall);
	MulticastTracers(W, { FVector_NetQuantize(End) });
	// No bullet holes: twenty a second would paper the wall.
	if (bTouching && Hit.GetActor())
	{
		AActor* Victim = Hit.GetActor();
		FPressureStrike Strike;
		Strike.Victim = Victim;
		Strike.Attack = W;
		Strike.SourceRank = Owner->GetCombo()->GetRank();
		Strike.Point = Hit.ImpactPoint;
		Strike.Dir = Dir;
		Strike.DamageScale = Spec.DamageScale;
		// Damage every tick; a combo hit at most every BeamHitEvery (Quinn 2026-12-16), so a held beam can't flood the meter.
		Strike.bCountHit = FPressureArsenalRules::BeamCountsHit(ServerBeamCounted, GetWorld()->GetTimeSeconds());
		// Skate: a counted freeze ray hit while you slide on ice at speed, once per slide.
		if (const UPressureMovementComponent* Move = Owner->GetPressureMovement(); W == EPressureWeapon::FreezeRay && Strike.bCountHit && Move
			&& FPressureIceRules::IsSkate(Move->IsSliding() && Move->IsOnIce(), Move->Velocity.Size2D(), Move->GetSlideCount(), LastSkateSlide))
		{
			Strike.Bonus = EPressureTrick::Skate;
			LastSkateSlide = Move->GetSlideCount();
		}
		// The freeze ray chills whoever it hits, players and dummies alike. Before the damage, so a tick that kills leaves
		// no Chill behind on the body (death clears it).
		if (W == EPressureWeapon::FreezeRay)
		{
			if (UPressureChillComponent* Chill = Victim->FindComponentByClass<UPressureChillComponent>()) { Chill->ServerHit(); }
		}
		Owner->GetCombo()->ServerStrike(Strike);
		return;
	}
	// A freeze ray tick that hit nobody and ended on a floor leaves ice there (Weapons/PressureIce.h). Ice may form under a
	// teammate the beam passes through, never on a player or a dummy.
	AActor* Surface = Wall.GetActor();
	if (W == EPressureWeapon::FreezeRay && Wall.bBlockingHit && !Cast<APawn>(Surface)
		&& !(Surface && Surface->FindComponentByClass<UPressureChillComponent>()))
	{
		if (UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld()))
		{
			const UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
			Ice->ServerPaint(Owner, FVector(Wall.ImpactPoint), Wall.ImpactNormal, Move ? Move->GetWalkableFloorZ() : 0.71f);
		}
	}
}

void UPressureArsenalComponent::ServerSwing(const FVector& Origin, const FVector& Dir, EPressureWeapon W, float DamageScale, bool bFlip)
{
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	APressureCharacter* Owner = Character();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureSwing), false, GetOwner());
	TArray<FHitResult> Hits;
	// The kusarigama's strings: the third swing is thicker (3.3x the radius, 10% more than before); the others keep the base
	// radius. Every step reaches the same front edge, so the base range never depends on which strike it is (Quinn 2026-12-13).
	float Radius = DamageScale > 1.f ? SwingRadius * 3.3f : SwingRadius;
	float Reach = Spec.Range + (SwingRadius * 3.3f - Radius);
	if (W == EPressureWeapon::TrickCleaver)
	{
		// The cleaver's reach is its form's; the long form sweeps a wider arc.
		Radius = bCleaverLong ? SwingRadius * 2.f : SwingRadius;
		Reach = FPressureArsenalRules::CleaverReach(bCleaverLong);
	}
	if (W == EPressureWeapon::Melee) { Reach = Spec.Range - Radius; } // a punch: its front edge ends at its range
	WallStrike(Origin, Dir, Reach, W);
	GetWorld()->SweepMultiByObjectType(Hits, Origin, Origin + Dir * Reach, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius), Params);
	const int32 Rank = Owner->GetCombo()->GetRank();
	TArray<AActor*, TInlineAllocator<4>> Seen;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		if (Victim && !Seen.Contains(Victim) && PressureCombat::IsEnemy(Owner, Victim) && PressureCombat::IsAlive(Victim)
			&& PressureCombat::CanSee(GetWorld(), Origin, Victim))
		{
			Seen.Add(Victim);
			FPressureStrike Strike;
			Strike.Victim = Victim;
			Strike.Attack = W;
			Strike.SourceRank = Rank;
			Strike.Point = Hit.ImpactPoint.IsZero() ? Victim->GetActorLocation() : FVector(Hit.ImpactPoint);
			Strike.DamageScale = DamageScale;
			if (W == EPressureWeapon::Melee) { Strike.FlatDamage = FPressureMeleeRules::Damage; }
			Strike.Dir = Dir;
			Strike.bCountHit = Seen.Num() == 1;
			if (bFlip) { Strike.Bonus = EPressureTrick::Transform; } // a transform that lands: trick points, halving with repeats
			Owner->GetCombo()->ServerStrike(Strike);
			if (W == EPressureWeapon::Melee && Seen.Num() == 1) { MulticastMeleeLanded(Strike.Point); }
		}
	}
}

// ---------------------------------------------------------------- the trick cleaver's alt fire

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

void UPressureArsenalComponent::MulticastCleaverFlip_Implementation(bool bLong)
{
	bCleaverLong = bLong;
	CancelInspect();
	if (UWorld* World = GetWorld())
	{
		FireSwingStart = World->GetTimeSeconds();
		FireVariant = FPressureArsenalRules::CleaverFlip;
		if (GetNetMode() != NM_DedicatedServer)
		{
			// A ratchet clack: the blade locking into its new place.
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Heavy")))
			{
				UGameplayStatics::PlaySoundAtLocation(this, Sound, GetOwner()->GetActorLocation(), 0.7f, bLong ? 0.8f : 1.3f);
			}
		}
	}
	if (Switch.Weapon == EPressureWeapon::TrickCleaver) { ShowCleaverForm(); }
}

void UPressureArsenalComponent::MulticastGreatswordMove_Implementation(uint8 Move)
{
	CancelInspect();
	if (UWorld* World = GetWorld())
	{
		FireSwingStart = World->GetTimeSeconds();
		FireVariant = Move;
		bWhirling = Move == FPressureGreatswordRules::WhirlwindMove;
		if (bWhirling)
		{
			WhirlSpinStart = FireSwingStart;
			WhirlSpinStop = FPressureGreatswordRules::WhirlwindMaxTime + 0.2f; // MulticastWhirlwindEnd says when it really stops
			TrailDegrees = -FPressureGreatswordRules::SpinWindBack;
			TrailFrom = GetOwner()->GetActorLocation();
		}
	}
}

void UPressureArsenalComponent::ShowCleaverForm()
{
	if (!ViewBlock || !BodyBlock)
	{
		return;
	}
	// The long form is its own rough model (ArtSource/Weapons/TrickCleaver/Parts/TrickCleaverLong); without it, a longer block.
	const TCHAR* Path = bCleaverLong ? TEXT("/Game/Pressure/Arsenal/TrickCleaverLong/SM_TrickCleaverLong_Rough") : TEXT("/Game/Pressure/Arsenal/TrickCleaver/SM_TrickCleaver_Rough");
	UStaticMesh* Rough = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, Path) : nullptr;
	if (Rough)
	{
		ViewBlock->SetStaticMesh(Rough);
		BodyBlock->SetStaticMesh(Rough);
		BlockScale = FVector::OneVector;
	}
	else
	{
		const FVector Size = BlockSizes[static_cast<int32>(EPressureWeapon::TrickCleaver)];
		BlockScale = (bCleaverLong ? FVector(Size.X * 2.f, Size.Y, Size.Z) : Size) / 100.f;
	}
}

void UPressureArsenalComponent::WallStrike(const FVector& Origin, const FVector& Dir, float Reach, EPressureWeapon W)
{
	// Only the level counts: pawns and dummies are not walls.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWallStrike), false, GetOwner());
	for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, Origin + Dir * Reach, ECC_Visibility, Params))
	{
		MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, W);
	}
}

void UPressureArsenalComponent::MulticastWallHit_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, EPressureWeapon W)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	WallKickStart = World->GetTimeSeconds();
	APressureCameraManager::ShakePawn(GetOwner(), FPressureShakeRules::ContactTrauma);
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Heavy")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(Point), 0.7f, W == EPressureWeapon::Melee ? 1.7f : 1.25f); // a dull thud
	}
	if (W == EPressureWeapon::Melee || W == EPressureWeapon::Gauntlets) { return; } // a fist leaves no cut
	// A slash cut that stays for 15 s, fading out over the last second, rolled to a random diagonal.
	MarkWall(World, TEXT("/Game/Pressure/Effects/M_WallDent"), FVector(6.f, 45.f, 45.f), FVector(Point), FVector(Normal));
}

void UPressureArsenalComponent::MarkWall(UWorld* World, const TCHAR* MaterialPath, const FVector& Size, const FVector& Point, const FVector& Normal)
{
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath))
	{
		const FQuat Facing = FRotationMatrix::MakeFromX(-Normal).ToQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(FMath::FRandRange(-60.f, 60.f)));
		if (UDecalComponent* Mark = UGameplayStatics::SpawnDecalAtLocation(World, Material, Size, Point, Facing.Rotator(), 0.f))
		{
			Mark->SetFadeOut(14.f, 1.f, true);
		}
	}
}

void UPressureArsenalComponent::MulticastBulletHoles_Implementation(const TArray<FVector_NetQuantize>& Points, const TArray<FVector_NetQuantizeNormal>& Normals)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (int32 i = 0; i < Points.Num() && i < Normals.Num(); ++i)
	{
		MarkWall(World, TEXT("/Game/Pressure/Effects/M_BulletHole"), FVector(4.f, 4.5f, 4.5f), FVector(Points[i]) + FVector(Normals[i]) * 0.2f, FVector(Normals[i]));
		// Sparks off the wall (2026-12-17): a few short streaks, for the first few holes of a blast.
		for (int32 k = 0; i < 6 && k < 3; ++k)
		{
			const FVector Out = (FVector(Normals[i]) + FMath::VRand() * 0.7f).GetSafeNormal();
			APressureTracer::Spawn(World, FVector(Points[i]), FVector(Points[i]) + Out * FMath::FRandRange(12.f, 30.f), FLinearColor(1.f, 0.7f, 0.3f), 1.5f, 0.08f);
		}
	}
}

void UPressureArsenalComponent::ServerShootCoin_Implementation(FVector_NetQuantizeNormal Dir)
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || GetWorld()->GetTimeSeconds() > ServerCoinEnd || !Charges.TrySpend(EPressureWeapon::Coin))
	{
		return;
	}
	ServerCoinEnd = 0.f;
	SendCharges();
	MulticastCoinGone();
	const FVector Aim = FVector(Dir).GetSafeNormal();
	const FVector Origin = Owner->GetPawnViewLocation();
	if (APressureProjectile* Coin = Launch(EPressureWeapon::Coin, Origin, Aim, ShotCoinSpeed))
	{
		Coin->SetVolley(0, Owner->GetCombo()->GetRank(), 1.f); // on its own, at full damage
		Coin->SetHomingTarget(PressureCombat::AimedEnemy(Owner, Origin, Aim, 40.f, 6000.f));
	}
}

// ---------------------------------------------------------------- hits

void UPressureArsenalComponent::ServerDealt(AActor* Victim, float Damage, const FVector& Point, const FVector& Dir)
{
	const bool bKill = !PressureCombat::IsAlive(Victim);
	Charges.AddDamage(Damage);
	if (bKill)
	{
		Charges.OnKill(Character()->GetCombo()->GetRank() >= 4, Switch.Weapon == EPressureWeapon::AssaultRifle);
	}
	SendCharges();
	MulticastBlood(Point, Dir, Damage, bKill); // along the shot: blood leaves out the back, like CS2 (Quinn 2026-12-12)
	ClientHit(bKill);
}

void UPressureArsenalComponent::MulticastBlood_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, float Damage, bool bKill)
{
	// Start past the body so the drops don't splat on the victim itself.
	APressureBlood::Spray(GetWorld(), Point + Normal * 50.f, Normal, FMath::Max(Damage, 10.f), bKill);
}

void UPressureArsenalComponent::FlashMuzzle(EPressureWeapon W)
{
	const FLinearColor Colour = FPressureShakeRules::MuzzleFlash(W);
	APressureCharacter* Owner = Character();
	if (Colour.A <= 0.f || !Owner || GetNetMode() == NM_DedicatedServer || !GetWorld())
	{
		return;
	}
	UStaticMeshComponent* Block = Owner->SeesFirstPerson() ? ViewBlock.Get() : BodyBlock.Get();
	if (!Block)
	{
		return;
	}
	if (!MuzzleLight)
	{
		MuzzleLight = NewObject<UPointLightComponent>(Owner, TEXT("MuzzleLight"));
		MuzzleLight->SetIntensityUnits(ELightUnits::Unitless);
		MuzzleLight->SetCastShadows(false);
		MuzzleLight->SetAttenuationRadius(450.f);
		MuzzleLight->RegisterComponent();
	}
	if (MuzzleLight->GetAttachParent() != Block)
	{
		MuzzleLight->AttachToComponent(Block, FAttachmentTransformRules::KeepRelativeTransform);
	}
	// Just past the front of the model (its +X end), in the model's own space.
	const FBox Box = Block->GetStaticMesh() ? Block->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-50.f), FVector(50.f));
	MuzzleLight->SetRelativeLocation(FVector(Box.Max.X + 4.f, Box.GetCenter().Y, Box.GetCenter().Z));
	MuzzleLight->SetLightColor(Colour);
	MuzzleStrength = Colour.A;
	MuzzleFlashStart = GetWorld()->GetTimeSeconds();
	MuzzleLight->SetVisibility(true);
}

void UPressureArsenalComponent::ClientHit_Implementation(bool bKill)
{
	const APressureCharacter* Owner = Character();
	const APlayerController* PC = Owner ? Cast<APlayerController>(Owner->GetController()) : nullptr;
	HitStopUntil = GetWorld()->GetTimeSeconds() + FPressureArsenalRules::HitStopSeconds(Switch.Weapon, Switch.Weapon == EPressureWeapon::TrickCleaver && bCleaverLong ? FPressureArsenalRules::CleaverLong : 0);
	if (FPressureArsenalRules::Spec(Switch.Weapon).Mode == EPressureFireMode::Melee)
	{
		APressureCameraManager::ShakePawn(Owner, FPressureShakeRules::ContactTrauma); // a melee hit thuds into your view
	}
	if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr)
	{
		HUD->ShowHitMarker(bKill);
	}
}

void UPressureArsenalComponent::SampleBlade(const UStaticMeshComponent* Mesh, EPressureWeapon W, float Now)
{
	const APressureCharacter* Owner = Character();
	const UStaticMesh* Asset = Mesh ? Mesh->GetStaticMesh() : nullptr;
	if (!Owner || !Owner->GetFirstPersonCameraComponent() || !Asset)
	{
		return;
	}
	if (TrailWeapon != W) { BladeTrail.Reset(); TrailWeapon = W; }
	// The blade runs along the mesh's longest axis; the tip is the end farther from the pivot (the hand). The ribbon covers the outer part of it.
	const FBoxSphereBounds B = Asset->GetBounds();
	const FVector E = B.BoxExtent;
	const FVector Axis = E.X >= E.Y && E.X >= E.Z ? FVector::XAxisVector : E.Y >= E.Z ? FVector::YAxisVector : FVector::ZAxisVector;
	const float Len = FMath::Max3(E.X, E.Y, E.Z);
	FVector LocalTip = B.Origin + Axis * Len;
	FVector LocalOther = B.Origin - Axis * Len;
	if (LocalOther.SizeSquared() > LocalTip.SizeSquared()) { Swap(LocalTip, LocalOther); }
	// The greatsword's blade is so long that half of it swept a wall of colour over the view: only its outer quarter trails.
	const float Cover = W == EPressureWeapon::ChainWhip || W == EPressureWeapon::Axe ? 0.2f : W == EPressureWeapon::Greatsword ? 0.25f : 0.5f;
	const FTransform ToCamera = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
	const FTransform World = Mesh->GetComponentTransform();
	const FVector Tip = ToCamera.InverseTransformPosition(World.TransformPosition(LocalTip));
	const FVector Base = ToCamera.InverseTransformPosition(World.TransformPosition(FMath::Lerp(LocalTip, LocalOther, Cover)));
	BladeTrail.Add({ Base, Tip, Now });
}

void UPressureArsenalComponent::MulticastBlast_Implementation(FVector_NetQuantize At, float Radius, EPressureWeapon W)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	APressureCameraManager::ShakeNear(World, FVector(At), Radius);
	// A flash: streaks thrown out from the centre, half the blast's radius long (the reactor orb's are cyan).
	const FLinearColor Colour = W == EPressureWeapon::ReactorOrb ? FLinearColor(0.3f, 0.95f, 1.f) : FLinearColor(1.f, 0.5f, 0.1f);
	for (int32 i = 0; i < 12; ++i)
	{
		APressureTracer::Spawn(World, FVector(At), FVector(At) + FMath::VRand() * Radius * FMath::FRandRange(0.35f, 0.6f), Colour, 6.f, 0.18f);
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Blast")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(At), 1.f, W == EPressureWeapon::ReactorOrb ? 0.45f : 0.7f); // a low boom
	}
}
