// PRESSURE - the arm arsenal: switching, firing (server side hits), shoto, parry, coin, axe, charges.

#include "PressureArsenalComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Combat/PressureComboComponent.h"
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
#include "PressureTracer.h"
#include "Components/PointLightComponent.h"
#include "TimerManager.h"
#include "Weapons/PressureArsenalSockets.h"
#include "Weapons/PressureBlood.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureMeatHook.h"
#include "Weapons/PressureSawedOff.h"
#include "Weapons/PressureBoneDieActor.h"
#include "Weapons/PressureSniper.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Weapons/PressureProjectile.h"

namespace
{
	constexpr float SwingRadius = 45.f;
	constexpr float ShotoTandemWindow = 3.f; // seconds after a parry that the Shoto still counts
	constexpr float CoinHover = FPressureArsenalRules::CoinAirTime; // the coin is shootable for exactly its flight
	constexpr float CoinLagAllowance = 0.2f;
	constexpr float NailGap = 0.06f;
	constexpr float ShotCoinSpeed = 9000.f;
	constexpr float SmackRange = 450.f;
	constexpr float ParryReach = 250.f;   // server: extra distance allowed for lag
	constexpr float PerfectAllowance = 0.25f;
	constexpr float DashTime = 0.4f;      // the greatsword dash
	constexpr float SuperJumpWindow = 1.4f;   // open from the end of the freeze
	constexpr float SuperJumpSpeed = 1500.f;
	constexpr float DashDrainTime = 0.6f;     // how fast the speed drains after the freeze
	constexpr float DashPastTarget = 800.f;   // never end further than 8 m past the target
	constexpr float DashRadius = 90.f;
	constexpr float DashStuckTime = 0.15f;  // the blade sticks in the first enemy

	// Placeholder block per weapon (cm: length, width, height), so you can tell them apart until the art exists.
	const FVector BlockSizes[] = { {44, 4, 14}, {34, 7, 7}, {30, 14, 9}, {38, 18, 10}, {30, 12, 16}, {48, 14, 14}, {60, 8, 6},
		{20, 2, 5}, {16, 10, 10}, {32, 12, 12}, {28, 4, 22}, {8, 8, 2}, {70, 3, 10}, {40, 2, 4}, {10, 10, 10}, {30, 12, 14},
		{36, 14, 16}, {56, 8, 12}, {50, 18, 18}, {40, 4, 18}, {26, 12, 9}, {7, 7, 7}, {110, 6, 14}, {20, 8, 20} };
	static_assert(UE_ARRAY_COUNT(BlockSizes) == static_cast<int32>(EPressureWeapon::Count), "one block per attack");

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
	// The Shoto's own blade, drawn only while V cuts: swung across the view in step with the green slash on the HUD.
	ShotoView = MakeBlock(Owner->GetFirstPersonCameraComponent(), NAME_None);
	ShotoView->SetOnlyOwnerSee(true);
	ShotoView->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	ShotoView->SetHiddenInGame(true);
	{
		UStaticMesh* Katana = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/Shoto/SM_Shoto_Rough"));
		ShotoView->SetStaticMesh(Katana ? Katana : Cube);
		ShotoScale = Katana ? FVector(0.55f) : FVector(0.7f, 0.03f, 0.04f);
	}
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
	// Every character carries the Shoto on the back, handle over the right shoulder, point to the left hip. Others see it; you don't.
	if (UStaticMesh* Katana = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/Shoto/SM_Shoto_Rough")))
	{
		UStaticMeshComponent* Sheathed = NewObject<UStaticMeshComponent>(Owner);
		Sheathed->SetStaticMesh(Katana);
		Sheathed->SetCollisionProfileName(TEXT("NoCollision"));
		Sheathed->SetCastShadow(false);
		Sheathed->SetOwnerNoSee(true);
		Sheathed->SetupAttachment(Owner->GetRootComponent());
		Sheathed->RegisterComponent();
		if (UStaticMesh* Case = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/ShotoSheath/SM_ShotoSheath_Rough")))
		{
			BackSheath = NewObject<UStaticMeshComponent>(Owner);
			BackSheath->SetStaticMesh(Case);
			BackSheath->SetCollisionProfileName(TEXT("NoCollision"));
			BackSheath->SetCastShadow(false);
			BackSheath->SetOwnerNoSee(true);
			BackSheath->SetupAttachment(Owner->GetRootComponent());
			BackSheath->RegisterComponent();
		}
		BackSword = Sheathed; // pinned to the spine once the skeleton has a pose (see TickComponent)
	}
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
	// The sawed-off has no model yet (2026-12-20): it shows the super shotgun's, the nearest double barrel.
	const FString ModelName = Switch.Weapon == EPressureWeapon::SawedOff ? FString(TEXT("SuperShotgun")) : Name;
	const FString RoughPath = Switch.Weapon == EPressureWeapon::Grapple ? FString(TEXT("/Game/Pressure/Weapons/Grapple/SM_Grapple_L1"))
		: FString::Printf(TEXT("/Game/Pressure/Arsenal/%s/SM_%s_Rough"), *ModelName, *ModelName);
	UStaticMesh* Rough = FPackageName::DoesPackageExist(RoughPath) ? LoadObject<UStaticMesh>(nullptr, *RoughPath) : nullptr;
	UStaticMesh* Shape = Rough ? Rough : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	BlockScale = Rough ? (Switch.Weapon == EPressureWeapon::ChainWhip ? FVector(0.605f) : FVector::OneVector) : BlockSizes[static_cast<int32>(Switch.Weapon)] / 100.f;
	ViewBlock->SetStaticMesh(Shape);
	BodyBlock->SetStaticMesh(Shape);
	if (Switch.Weapon == EPressureWeapon::TrickCleaver) { ShowCleaverForm(); }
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
	CancelInspect(); // any shot, the Shoto included, ends an inspect on every screen
	if (W == EPressureWeapon::Shoto)
	{
		// V draws its own blade; it must not set off the held weapon's swing. Others see the body draw it from the back.
		if (APressureCharacter* Drawer = Character()) { Drawer->PlayShotoDraw(); }
		BodyDrawStart = GetWorld() ? GetWorld()->GetTimeSeconds() : -10.f;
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
	// Your own shot kicks your view (a held weapon only up to its cap, so holding the trigger never builds a huge shake).
	if (APressureCharacter* Shooter = Character(); Shooter && Shooter->IsLocallyControlled())
	{
		APressureCameraManager::ShakePawn(Shooter, FPressureShakeRules::FireTrauma(W), FPressureShakeRules::HeldCap(W));
		Shooter->AddFOVPunch(FPressureShakeRules::FirePunch(W)); // heavy shots punch the view out for a moment
	}
	FlashMuzzle(W);
	{
		struct FFireSound { const TCHAR* Name; float Pitch; };
		static const FFireSound Sounds[] = { {TEXT("S_Shot"), 1.15f}, {TEXT("S_Shot"), 0.75f}, {TEXT("S_Blast"), 1.f}, {TEXT("S_Blast"), 0.75f}, {TEXT("S_Shot"), 1.5f}, {TEXT("S_Blast"), 0.6f},
			{TEXT("S_Rail"), 1.f}, {TEXT("S_Throw"), 1.2f}, {TEXT("S_Whip"), 1.f}, {TEXT("S_Flame"), 1.f}, {TEXT("S_Throw"), 0.7f}, {TEXT("S_Throw"), 1.6f}, {TEXT("S_Heavy"), 1.f},
			{nullptr, 1.f}, {nullptr, 1.f}, {nullptr, 1.f}, // Shoto (ParrySwipe), Grapple, LightningGun (Beam below)
			{TEXT("S_Blast"), 1.35f}, {TEXT("S_Rail"), 1.6f}, {TEXT("S_Rail"), 0.55f}, {TEXT("S_Whip"), 0.7f}, // grenade thump, stake crack, orb roar, cleaver
			{TEXT("S_Blast"), 0.9f}, // sawed-off: a deep, flat blast
			{TEXT("S_Throw"), 1.4f}, {TEXT("S_Shot"), 0.55f}, // bone die: a light toss; sniper: a deep crack
			{nullptr, 1.f} }; // chain hook: its component plays the throw
		static_assert(UE_ARRAY_COUNT(Sounds) == static_cast<int32>(EPressureWeapon::Count), "one fire sound per weapon (null = none)");
		// The lightning gun ticks 20 times a second: a high, quiet crackle at most every BeamSoundGap, not a sound per tick.
		static const FFireSound Beam = { TEXT("S_Flame"), 2.2f };
		constexpr float BeamSoundGap = 0.2f;
		const int32 I = static_cast<int32>(W);
		const bool bBeam = W == EPressureWeapon::LightningGun;
		const FFireSound* Fire = bBeam ? &Beam : I < UE_ARRAY_COUNT(Sounds) && Sounds[I].Name ? &Sounds[I] : nullptr;
		const APressureCharacter* Shooter = Character();
		if (bBeam && FireSwingStart - LastBeamSound < BeamSoundGap)
		{
			Fire = nullptr;
		}
		if (Fire && Shooter && GetWorld() && GetNetMode() != NM_DedicatedServer) // the Shoto has its own (ParrySwipe)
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
	else if (W == EPressureWeapon::Greatsword)
	{
		Colour = FLinearColor(1.f, 0.25f, 0.2f); // the dash leaves a red slash behind
		Thickness = 14.f;
		Life = 0.3f;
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
	else if (W == EPressureWeapon::LightningGun)
	{
		// The beam is one continuous line held by UpdateBeam (Quinn 2026-12-16): each tick only moves its far end.
		if (Ends.Num() > 0)
		{
			const bool bFresh = GetWorld()->GetTimeSeconds() - BeamSeenAt > 0.15f;
			BeamTarget = FVector(Ends[0]);
			if (bFresh) { BeamEnd = BeamTarget; } // a new beam starts where it lands, not swept in from the last one
			BeamSeenAt = GetWorld()->GetTimeSeconds();
		}
		return;
	}
	for (const FVector_NetQuantize& End : Ends)
	{
		APressureTracer::Spawn(GetWorld(), Block->GetComponentLocation(), FVector(End), Colour, Thickness, Life);
	}
}

void UPressureArsenalComponent::UpdateBeam(float DeltaTime)
{
	UWorld* World = GetWorld();
	const APressureCharacter* Owner = Character();
	if (!World || !Owner || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	// Ticks come every 0.05 s; a little slack for network jitter before the beam counts as let go.
	constexpr float HoldSlack = 0.12f;
	const UStaticMeshComponent* Block = Owner->IsLocallyControlled() ? ViewBlock.Get() : BodyBlock.Get();
	const bool bOn = Block && !Owner->IsDead() && Switch.Weapon == EPressureWeapon::LightningGun && Now - BeamSeenAt < HoldSlack;
	if (!bOn)
	{
		if (BeamGlow) { BeamGlow->SetVisibility(false); }
		if (BeamCore) { BeamCore->SetVisibility(false); }
		return;
	}
	auto Make = [this](TObjectPtr<UStaticMeshComponent>& Mesh, TObjectPtr<UMaterialInstanceDynamic>& Paint, const FLinearColor& Colour)
	{
		if (Mesh) { return; }
		Mesh = NewObject<UStaticMeshComponent>(GetOwner());
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionProfileName(TEXT("NoCollision"));
		Mesh->SetCastShadow(false);
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Paint = APressureTracer::Paint(Mesh, Colour);
	};
	Make(BeamGlow, BeamGlowPaint, FLinearColor(0.15f, 0.55f, 1.f));
	Make(BeamCore, BeamCorePaint, FLinearColor(0.75f, 0.95f, 1.f));
	// The far end eases toward the latest tick so it sweeps smoothly as you turn; the near end is glued to the weapon.
	BeamEnd = FMath::VInterpTo(BeamEnd, BeamTarget, DeltaTime, 30.f);
	const FVector Start = Block->GetComponentLocation();
	const FVector Along = BeamEnd - Start;
	const float Length = Along.Size();
	const float Flicker = 0.85f + 0.15f * FMath::Sin(Now * 90.f) * FMath::Sin(Now * 37.f); // an electric shimmer, no two frames alike
	auto Place = [&](UStaticMeshComponent* Mesh, UMaterialInstanceDynamic* Paint, float Width, float Opacity)
	{
		Mesh->SetVisibility(Length > 10.f);
		Mesh->SetWorldLocationAndRotation(Start + Along * 0.5f, Along.Rotation());
		Mesh->SetWorldScale3D(FVector(Length / 100.f, Width * Flicker / 100.f, Width * Flicker / 100.f));
		if (Paint) { Paint->SetScalarParameterValue(TEXT("Opacity"), Opacity * Flicker); }
	};
	Place(BeamGlow, BeamGlowPaint, 7.f, 0.45f);
	Place(BeamCore, BeamCorePaint, 1.8f, 1.f);
}

void UPressureArsenalComponent::MulticastParried_Implementation(bool bPerfect, int32 Chain, FVector_NetQuantize Where)
{
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, bPerfect ? TEXT("/Game/Pressure/Audio/S_PerfectParry") : TEXT("/Game/Pressure/Audio/S_Parry"));
	const APressureCharacter* Owner = Character();
	if (!Sound || !Owner || !GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Pitch = bPerfect ? FPressureRules::ParryChainPitch(Chain) : 1.f;
	if (Owner->IsLocallyControlled())
	{
		UGameplayStatics::PlaySound2D(this, Sound, 1.f, Pitch);
		PerfectCueAt = bPerfect ? GetWorld()->GetTimeSeconds() : PerfectCueAt;
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(Where), 0.8f, Pitch);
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

float UPressureArsenalComponent::GetShotoArmed() const
{
	if (!GetWorld())
	{
		return 0.f;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float AfterParry = 1.f - (Now - OwnerParryTime) / ShotoTandemWindow;
	return FMath::Clamp(CoinEnd > Now ? 1.f : AfterParry, 0.f, 1.f);
}

float UPressureArsenalComponent::GetCooldownLeft(EPressureWeapon W) const
{
	if (!GetWorld() || W >= EPressureWeapon::Count || IntervalFor(W) <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp((NextShot[static_cast<int32>(W)] - GetWorld()->GetTimeSeconds()) / IntervalFor(W), 0.f, 1.f);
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

void UPressureArsenalComponent::ServerRestore()
{
	Charges.RefillAll();
	FMemory::Memzero(ServerNextShot);
	SendCharges();
}

void UPressureArsenalComponent::OwnerRestore()
{
	FMemory::Memzero(NextShot);
}

// ---------------------------------------------------------------- owner: trigger and V

void UPressureArsenalComponent::FirePressed()
{
	if (GetCoinHover() > 0.f)
	{
		CoinEnd = 0.f; // your own coin is never locked
		bCoinGone = true;
		ServerCoinChoose(false, Character()->GetControlRotation().Vector());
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
	bTriggerHeld = true;
	const APressureCharacter* Owner = Character();
	APlayerController* PC = Cast<APlayerController>(Owner->GetController());
	APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr;
	if (!HUD)
	{
		return;
	}
	// A cooling weapon is also unlit, so say which it is before calling it locked.
	if (FPressureRules::IsIntermediate(Switch.Weapon) && GetCooldownLeft(Switch.Weapon) > 0.f)
	{
		HUD->ShowNotice(TEXT("COOLING DOWN"));
	}
	else if (!Owner->GetCombo()->CanUse(Switch.Weapon))
	{
		HUD->ShowNotice(TEXT("LOCKED  Ãƒâ€šÃ‚Â·  USE A LIT WEAPON"));
	}
	else if (FPressureArsenalRules::Spec(Switch.Weapon).MaxCharges > 0 && Charges.Get(Switch.Weapon) <= 0)
	{
		HUD->ShowNotice(TEXT("EMPTY"));
	}
}

APressureProjectile* UPressureArsenalComponent::FindParryable(float& OutSeconds) const
{
	const APressureCharacter* Owner = Character();
	APressureProjectile* Best = nullptr;
	OutSeconds = FPressureRules::ParryPrompt;
	for (TActorIterator<APressureProjectile> It(GetWorld()); It; ++It)
	{
		if (It->CanBeParriedBy(Owner))
		{
			const float Seconds = It->SecondsToHit(Owner);
			if (Seconds < OutSeconds)
			{
				OutSeconds = Seconds;
				Best = *It;
			}
		}
	}
	return Best;
}

APressureProjectile* UPressureArsenalComponent::FindSmackable() const
{
	const APressureCharacter* Owner = Character();
	for (TActorIterator<APressureProjectile> It(GetWorld()); It; ++It)
	{
		if (It->CanBeSmackedBy(Owner) && FVector::Dist(It->GetActorLocation(), Owner->GetActorLocation()) <= SmackRange)
		{
			return *It;
		}
	}
	return nullptr;
}

void UPressureArsenalComponent::ParrySwipe() const
{
	ShotoSwipeStart = GetWorld() ? GetWorld()->GetTimeSeconds() : -10.f;
	const APressureCharacter* Owner = Character();
	if (Owner && Owner->IsLocallyControlled())
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Shing"))) { UGameplayStatics::PlaySound2D(this, Sound, 0.9f); }
	}
}

void UPressureArsenalComponent::ShotoPressed()
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead())
	{
		return;
	}
	CancelInspect();
	const FVector Aim = Owner->GetControlRotation().Vector();
	float Seconds = 0.f;
	if (APressureProjectile* Shot = FindParryable(Seconds))
	{
		OwnerParryTime = GetWorld()->GetTimeSeconds();
		ParrySwipe();
		ServerParry(Shot, Seconds);
	}
	else if (APressureProjectile* Axe = FindSmackable())
	{
		OwnerParryTime = GetWorld()->GetTimeSeconds();
		ParrySwipe();
		ServerSmack(Axe, Aim);
	}
	else if (GetCoinHover() > 0.f)
	{
		OwnerParryTime = GetWorld()->GetTimeSeconds();
		CoinEnd = 0.f;
		bCoinGone = true;
		ParrySwipe();
		ServerCoinChoose(true, Aim);
	}
	else
	{
		const int32 I = static_cast<int32>(EPressureWeapon::Shoto);
		if (GetShotoArmed() <= 0.f) // locked until a parry, smack or coin
		{
			const APlayerController* LockPC = Cast<APlayerController>(Owner->GetController());
			if (APressureHUD* HUD = LockPC ? LockPC->GetHUD<APressureHUD>() : nullptr) { HUD->ShowNotice(TEXT("SHOTO LOCKED: PARRY OR USE IT WITH OTHER WEAPONS")); }
			return;
		}
		if (GetWorld()->GetTimeSeconds() < NextShot[I])
		{
			return;
		}
		ParrySwipe();
		if (!Owner->GetCombo()->CanUse(EPressureWeapon::Shoto))
		{
			const APlayerController* PC = Cast<APlayerController>(Owner->GetController());
			if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr)
			{
				HUD->ShowNotice(TEXT("SHOTO NOT LIT"));
			}
			return;
		}
		NextShot[I] = GetWorld()->GetTimeSeconds() + FPressureArsenalRules::Spec(EPressureWeapon::Shoto).Interval;
		ServerFire(Aim, EPressureWeapon::Shoto, 0);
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
	UpdateBeam(DeltaTime);
	if (bScopeUp && (Switch.Weapon != EPressureWeapon::SniperRifle || Owner->IsDead()))
	{
		SetScope(false); // switched away or died: the scope comes down
	}
	// The camera normally picks up control rotation after skeletal animation. Use this frame's aim for the view attachments too.
	UCameraComponent* ViewCamera = Owner->GetFirstPersonCameraComponent();
	if (Owner->SeesFirstPerson() && ViewCamera->bUsePawnControlRotation)
	{
		ViewCamera->SetWorldRotation(Owner->GetViewRotation());
	}
	if (BackSword && !bBackPinned)
	{
		USkeletalMeshComponent* Body = Owner->GetMesh();
		const FName Bone = Body->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE ? FName(TEXT("spine_02")) : FName(TEXT("spine_05"));
		if (Body->GetNumComponentSpaceTransforms() > 4 && Body->GetBoneIndex(Bone) != INDEX_NONE)
		{
			// Genji's short blade: flat across the lower back, handle out past the right hip, point toward the left hip (the user wants this side, whatever the reference render shows).
			const FTransform Frame = Owner->GetActorTransform();
			BackSword->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, Bone);
			BackSword->SetWorldLocationAndRotation(Frame.TransformPosition(FVector(-35.f, 28.f, 8.f)),
				Frame.TransformRotation(FRotationMatrix::MakeFromX(FVector(0.f, -1.f, -0.15f)).ToQuat()));
			BackSword->SetWorldScale3D(FVector(1.f));
			BackRelative = BackSword->GetRelativeTransform();
			if (BackSheath)
			{
				BackSheath->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, Bone);
				BackSheath->SetWorldTransform(BackSword->GetComponentTransform());
			}
			bBackPinned = true;
		}
	}
	// The left hand takes the Shoto from the right hip. Stow the regular weapon while the draw clip owns both arms.
	bool bDrawing = false, bInHand = false;
	if (BackSword && bBackPinned && BodyDrawStart > 0.f)
	{
		using R = FPressureArsenalRules;
		const float t = GetWorld()->GetTimeSeconds() - BodyDrawStart;
		const float Total = R::ShotoDrawTime + R::ShotoSwipeTime + R::ShotoSheatheTime;
		if (t >= Total)
		{
			BackSword->SetRelativeTransform(BackRelative);
			BodyDrawStart = -10.f;
		}
		else
		{
			bDrawing = true;
			// Times match the A_ShotoDraw keys: hand on the handle 0.10, raised 0.20, cut ends 0.33, sheathing 0.40, home 0.47 (of 0.50).
			const float k = Total / 0.5f;
			const float T = t / k;
			const FVector Home = FVector(0.f, -1.f, -0.15f).GetSafeNormal(), Raised = FVector(0.9f, 0.4f, 0.25f).GetSafeNormal(), CutEnd = FVector(0.9f, -0.5f, 0.f).GetSafeNormal();
			FVector Dir = Home;
			if (T < 0.2f)        { Dir = FMath::Lerp(Home, Raised, FMath::SmoothStep(0.1f, 0.2f, T)); }
			else if (T < 0.333f) { Dir = FMath::Lerp(Raised, CutEnd, FMath::SmoothStep(0.2f, 0.333f, T)); }
			else if (T < 0.4f)   { Dir = CutEnd; }
			else                 { Dir = FMath::Lerp(CutEnd, Home, FMath::SmoothStep(0.4f, 0.467f, T)); }
			const float InHand = FMath::SmoothStep(0.1f, 0.15f, T) * (1.f - FMath::SmoothStep(0.42f, 0.467f, T));
			USkeletalMeshComponent* Body = Owner->GetMesh();
			const FTransform Frame = Owner->GetActorTransform();
			const FTransform Rest = BackRelative * BackSword->GetAttachParent()->GetSocketTransform(BackSword->GetAttachSocketName());
			const int32 Wrist = Body->GetBoneIndex(TEXT("hand_l"));
			bInHand = T >= 0.1f && T <= 0.467f && Wrist != INDEX_NONE;
			if (bInHand)
			{
				// Read the clip, not last frame's solved hand, so the sword cannot feed its own motion back into the arm.
				const FTransform Hand = FAnimationRuntime::GetComponentSpaceTransform(Body->GetSkeletalMeshAsset()->GetRefSkeleton(), Body->GetBoneSpaceTransforms(), Wrist);
				const FVector Drawn = Body->GetComponentTransform().TransformPosition(Hand.GetLocation()) + Frame.TransformVectorNoScale(Dir) * 9.f;
				BackSword->SetWorldLocationAndRotation(FMath::Lerp(Rest.GetLocation(), Drawn, InHand),
					FQuat::Slerp(Rest.GetRotation(), Frame.GetRotation() * FRotationMatrix::MakeFromX(Dir).ToQuat(), InHand));
			}
			else { BackSword->SetRelativeTransform(BackRelative); }
		}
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
	// The Shoto is its own weapon: your held weapon drops away, the blade is drawn from the hip, cuts, and goes back in the hip,
	// then the weapon returns. The HUD's green slash starts at the cut (DrawTime after the press).
	float Stow = 0.f; // 1 = the held weapon is put away
	if (ShotoView)
	{
		using R = FPressureArsenalRules;
		const float t = ShotoFreeze >= 0.f ? ShotoFreeze : Now - ShotoSwipeStart;
		const float Total = R::ShotoDrawTime + R::ShotoSwipeTime + R::ShotoSheatheTime;
		const bool bShow = Owner->SeesFirstPerson() && !Owner->IsDead() && t >= 0.f && t <= Total;
		ShotoView->SetHiddenInGame(!bShow);
		if (bShow)
		{
			const FVector PocketLoc(38.f, 34.f, -60.f);   // the right hip
			const FRotator PocketRot(-65.f, 40.f, 40.f);
			const FVector OffLoc(30.f, -55.f, -78.f);      // the left hand starts below and left, out of view
			const FRotator OffRot(-50.f, -25.f, 20.f);
			const FVector StartLoc(48.f, 24.f, -26.f);
			const FRotator StartRot(-35.f, 150.f, 20.f);   // reverse grip: the blade points back along the forearm
			const FVector EndLoc(48.f, -18.f, -4.f);
			const FRotator EndRot(40.f, 215.f, 20.f);
			FVector Loc;
			FRotator Rot;
			if (t < R::ShotoDrawTime)
			{
				// Reach across to the right hip, then pull the blade out to the start of the cut.
				const float P = t / R::ShotoDrawTime;
				const float U = FMath::SmoothStep(0.f, 1.f, P < 0.5f ? P * 2.f : (P - 0.5f) * 2.f);
				Loc = P < 0.5f ? FMath::Lerp(OffLoc, PocketLoc, U) : FMath::Lerp(PocketLoc, StartLoc, U);
				Rot = P < 0.5f ? FMath::Lerp(OffRot, PocketRot, U) : FMath::Lerp(PocketRot, StartRot, U);
				Stow = FMath::SmoothStep(0.f, 1.f, P * 1.6f);
			}
			else if (t < R::ShotoDrawTime + R::ShotoSwipeTime)
			{
				const float T = (t - R::ShotoDrawTime) / R::ShotoSwipeTime;
				const float E = 1.f - FMath::Square(1.f - FMath::Min(T * 2.2f, 1.f)); // the same easing as the HUD's slash
				Loc = FVector(StartLoc.X, FMath::Lerp(StartLoc.Y, EndLoc.Y, E), FMath::Lerp(StartLoc.Z, EndLoc.Z, E) + 10.f * FMath::Sin(E * PI));
				Rot = FRotator(FMath::Lerp(StartRot.Pitch, EndRot.Pitch, E), FMath::Lerp(StartRot.Yaw, EndRot.Yaw, E), StartRot.Roll);
				Stow = 1.f;
			}
			else
			{
				// Back to the right hip, blade in, hand away to the left; the held weapon comes back up.
				const float P = (t - R::ShotoDrawTime - R::ShotoSwipeTime) / R::ShotoSheatheTime;
				const float U = FMath::SmoothStep(0.f, 1.f, P < 0.5f ? P * 2.f : (P - 0.5f) * 2.f);
				Loc = P < 0.5f ? FMath::Lerp(EndLoc, PocketLoc, U) : FMath::Lerp(PocketLoc, OffLoc, U);
				Rot = P < 0.5f ? FMath::Lerp(EndRot, PocketRot, U) : FMath::Lerp(PocketRot, OffRot, U);
				Stow = 1.f - FMath::SmoothStep(0.f, 1.f, (P - 0.3f) / 0.7f);
			}
			ShotoView->SetRelativeLocationAndRotation(Loc, Rot);
			ShotoView->SetRelativeScale3D(ShotoScale);
			if (t >= R::ShotoDrawTime && t < R::ShotoDrawTime + R::ShotoSwipeTime) { SampleBlade(ShotoView, EPressureWeapon::Shoto, Now); }
		}
	}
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
		const FPressureArsenalRules::FPulloutPose Swing = FPressureArsenalRules::FireSwingPose(Switch.Weapon, (Now - FireSwingStart) / FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant), FireVariant);
		// A left-handed weapon sits on the left and its motion is mirrored.
		const int32 Hand = FPressureArsenalRules::Hand(Switch.Weapon);
		const float Side = Hand < 0 ? -1.f : 1.f;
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
			BodyMesh->HoldHand = Owner->IsDead() || bDrawing ? UPressureBodyMesh::NoHold : Hand;
			BodyMesh->AimPitch = FRotator::NormalizeAxis(Owner->GetBaseAimRotation().Pitch);
			// Blades are held up at the shoulder (vom Tag); the upright sickle lower, so the chain hand on its coil stays at the chest.
			const float HoldLift = Switch.Weapon == EPressureWeapon::ChainWhip ? -25.f : FPressureArsenalRules::BodyHold(Switch.Weapon).IsZero() ? 0.f : 15.f;
			BodyMesh->Lift = 25.f * Insp.Lift + HoldLift;
			BodyMesh->Draw = FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f); // same clock as the first-person pullout
			BodyMesh->OffReach = Insp.Hand;
			BodyMesh->Release();
			if (bOnArm && !bDrawing && !Owner->IsDead()) { BodyMesh->SleeveAxis = BodyBlock->GetForwardVector(); }
			// The hands are locked to the weapon (placed above from the shoulder), turned to its handle; the elbows bend down and out
			// in the aim, so neither the grip nor the arm moves as the player looks around.
			const FRotator AimNow = Owner->GetBaseAimRotation();
			const FQuat Elbows = FRotator(FMath::Clamp(FRotator::NormalizeAxis(AimNow.Pitch), -60.f, 60.f) * 0.85f, AimNow.Yaw, 0.f).Quaternion();
			if (bInHand && !Owner->IsDead())
			{
				FPressureGrip Blade = FPressureArsenalRules::Grip(EPressureWeapon::Shoto);
				// The body clip cuts forward. The view animation holds the same blade in reverse.
				Blade.Across = -FVector::ForwardVector;
				Blade.Fwd = FVector(0, 1, 0.25);
				BodyMesh->ReachGrip(0, BackSword->GetComponentTransform(), Blade);
			}
			else if (!bDrawing && !BodyFist.IsZero() && !Owner->IsDead())
			{
				const int32 HoldSide = Hand < 0 ? 0 : 1;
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
			else if (bOnArm && bFreeGrip && !bDrawing && !Owner->IsDead())
			{
				BodyMesh->ReachGrip(0, BodyBlock->GetComponentTransform(), FreeGrip, Insp.Hand);
				BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
			}
		}
		// The free hand (left, or right for the left-handed knives) and the kusarigama ball.
		if (InspectHand && InspectBall && BodyBall)
		{
			const FVector HandAt = FMath::Lerp(FVector(30.f, -40.f, -70.f), FPressureArsenalRules::InspectHandRest() + Insp.HandOffset, Insp.Hand);
			InspectHand->SetRelativeLocationAndRotation(FVector(HandAt.X, HandAt.Y * Side, HandAt.Z), FRotator(10.f, 30.f * Side, 0.f)); // forearm trailing back, fist toward the weapon
			InspectHand->SetRelativeScale3D(FVector(1.f, Side, 1.f) * 0.28f); // the Shoto glove at the size it is drawn with; mirrored for a right hand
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
		BodyBlock->SetHiddenInGame(bCoinHidden || bDrawing || Owner->IsBodyMantling()); // the body mantles with both hands too, on every screen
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
				if (bOnArm)
				{
					Arms->SleeveAxis = ViewBlock->GetForwardVector();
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
				if (!ShotoView->bHiddenInGame)
				{
					Arms->ReachGrip(0, ShotoView->GetComponentTransform(), FPressureArsenalRules::Grip(EPressureWeapon::Shoto));
				}
			}
		}
		const float SwingAge = Now - FireSwingStart;
		const bool bBladeWeapon = Switch.Weapon == EPressureWeapon::Greatsword || Switch.Weapon == EPressureWeapon::Axe || Switch.Weapon == EPressureWeapon::TrickCleaver;
		if (bBladeWeapon && Owner->IsLocallyControlled() && SwingAge >= 0.f && SwingAge < FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant))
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
				if (ShotoView->bHiddenInGame) { Arms->ReachGrip(0, CamToWorld, {Left, {1, 0, 0}, {0, 0, -1}, 1.f, 1.f}); }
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
	if (Switch.Weapon == EPressureWeapon::Grapple || Switch.Weapon == EPressureWeapon::ChainHook)
	{
		bTriggerHeld = false; // the grapple and chain hook fire from FirePressed only
		return;
	}
	if (!bTriggerHeld || !Switch.CanFire(Now))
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
}

// ---------------------------------------------------------------- server

void UPressureArsenalComponent::ServerFire_Implementation(FVector_NetQuantizeNormal Dir, EPressureWeapon W, int32 Seed)
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || W >= EPressureWeapon::Count || (W != Current && W != EPressureWeapon::Shoto)
		|| !Owner->GetCombo()->CanUse(W))
	{
		return;
	}
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	if (Spec.Mode == EPressureFireMode::Coin)
	{
		// Flicking costs nothing yet: the charge goes when you shoot or parry it.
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
	if (Spec.Mode == EPressureFireMode::Harpoon || Spec.Mode == EPressureFireMode::None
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
	case EPressureFireMode::Dash:
		ServerDash(Origin, Aim, W);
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
		Shot->SetLitAtFire(Character()->GetCombo()->IsLitNow(W));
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
	const float SpreadDeg = W == EPressureWeapon::SniperRifle ? FPressureSniperRules::ServerSpreadDeg(bServerScopeUp, SniperHeld) : Spec.SpreadDeg;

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
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureBeam), false, GetOwner());
	FVector End = Origin + Dir * Spec.Range;
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params))
	{
		End = Wall.ImpactPoint;
	}
	MulticastTracers(W, { FVector_NetQuantize(End) });
	// The beam stops at the first enemy (it never pierces). No bullet holes: twenty a second would paper the wall.
	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Origin, End, FCollisionObjectQueryParams(ECC_Pawn), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		if (!Victim || !PressureCombat::IsEnemy(Owner, Victim) || !PressureCombat::IsAlive(Victim))
		{
			continue;
		}
		FPressureStrike Strike;
		Strike.Victim = Victim;
		Strike.Attack = W;
		Strike.SourceRank = Owner->GetCombo()->GetRank();
		Strike.Point = Hit.ImpactPoint;
		Strike.Dir = Dir;
		Strike.DamageScale = Spec.DamageScale;
		// Damage every tick; a combo hit at most every BeamHitEvery (Quinn 2026-12-16), so a held beam can't flood the meter.
		Strike.bCountHit = FPressureArsenalRules::BeamCountsHit(ServerBeamCounted, GetWorld()->GetTimeSeconds());
		Owner->GetCombo()->ServerStrike(Strike);
		break;
	}
}

void UPressureArsenalComponent::ServerSwing(const FVector& Origin, const FVector& Dir, EPressureWeapon W, float DamageScale, bool bFlip)
{
	// The Shoto only hurts and scores in tandem: with a coin in the air, or just after a parry. Alone it does nothing.
	const float Now = GetWorld()->GetTimeSeconds();
	if (W == EPressureWeapon::Shoto && Now > ServerCoinEnd && Now - ServerParryTime > ShotoTandemWindow)
	{
		return;
	}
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
			Strike.Dir = Dir;
			Strike.bCountHit = Seen.Num() == 1;
			if (bFlip) { Strike.Bonus = EPressureTrick::Transform; } // a transform that lands: trick points, halving with repeats
			Owner->GetCombo()->ServerStrike(Strike);
		}
	}
}

// ---------------------------------------------------------------- the trick cleaver's alt fire

void UPressureArsenalComponent::FireReleased()
{
	bTriggerHeld = false;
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
	// The flip is an attack in the new form, if the weapon may be used right now (a lit weapon mid-combo).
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
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(Point), 0.7f, W == EPressureWeapon::Shoto ? 1.7f : 1.25f); // a dull thud
	}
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

void UPressureArsenalComponent::ServerDash(const FVector& Origin, const FVector& Dir, EPressureWeapon W)
{
	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(W);
	APressureCharacter* Owner = Character();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureDash), false, GetOwner());
	// The dash stops short of a wall.
	FVector End = Origin + Dir * Spec.Range;
	FHitResult Wall;
	// Only the level stops the dash: enemies, dummies and their bodies are cut through, not a wall.
	FCollisionQueryParams WallParams = Params;
	for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { WallParams.AddIgnoredActor(*It); }
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { WallParams.AddIgnoredActor(*It); }
	if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, WallParams))
	{
		MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, W);
		End = Wall.ImpactPoint - Dir * 60.f;
	}
	const float Distance = FMath::Max(0.f, FVector::Dist(Origin, End));
	// Everyone on the way is cut.
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Origin, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(DashRadius), Params);
	const int32 Rank = Owner->GetCombo()->GetRank();
	TArray<AActor*, TInlineAllocator<4>> Seen;
	float FirstHitAt = -1.f; // how far along the dash the first enemy is: the blade sticks there
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		if (Victim && !Seen.Contains(Victim) && PressureCombat::IsEnemy(Owner, Victim) && PressureCombat::IsAlive(Victim))
		{
			Seen.Add(Victim);
			if (FirstHitAt < 0.f) { FirstHitAt = Hit.Distance; }
			FPressureStrike Strike;
			Strike.Victim = Victim;
			Strike.Attack = W;
			Strike.SourceRank = Rank;
			Strike.Point = Hit.ImpactPoint.IsZero() ? Victim->GetActorLocation() : FVector(Hit.ImpactPoint);
			Strike.Dir = Dir;
			Strike.bCountHit = Seen.Num() == 1;
			Owner->GetCombo()->ServerStrike(Strike);
		}
	}
	if (Distance < 100.f)
	{
		return; // nowhere to go
	}
	// Fly there fast; the blade sticks in the first enemy for a moment; then you tear on and the speed drains away at once,
	// so you end no more than DashPastTarget from them, with the super jump open the whole time.
	const float Speed = Distance / DashTime;
	const bool bStuck = FirstHitAt >= 0.f && FirstHitAt < Distance - 50.f;
	const float TimeToHit = bStuck ? FMath::Max(FirstHitAt, 40.f) / Speed : DashTime;
	const float PhaseEnd = bStuck ? TimeToHit + DashStuckTime : DashTime; // when the draining starts
	const float Drain = FMath::Min(DashDrainTime, 3.f * DashPastTarget / Speed); // v = Speed * (1 - t/Drain)^2 travels Speed * Drain / 3
	Owner->ServerLaunch(Dir * Speed, PhaseEnd + Drain + 0.15f); // through them, not into them
	UWorld* World = GetWorld();
	if (bStuck)
	{
		World->GetTimerManager().SetTimer(DashStuckTimer, FTimerDelegate::CreateWeakLambda(this, [this]
			{ if (APressureCharacter* Me = Character()) { Me->ServerLaunch(FVector(0.f, 0.f, 1.f)); /* a zero launch is ignored by the engine */ } }), TimeToHit, false);
	}
	World->GetTimerManager().SetTimer(DashTimer, FTimerDelegate::CreateWeakLambda(this,
		[this, Dir, Speed, Drain]
		{
			if (!Character())
			{
				return;
			}
			ServerSuperJumpUntil = GetWorld()->GetTimeSeconds() + SuperJumpWindow + 0.3f;
			CarryDir = Dir;
			CarrySpeed = Speed;
			CarryDrain = Drain;
			CarryStart = GetWorld()->GetTimeSeconds();
			ClientSuperJumpWindow(SuperJumpWindow); // press jump now for the super jump
			GetWorld()->GetTimerManager().SetTimer(DashCarryTimer, FTimerDelegate::CreateWeakLambda(this, [this]
				{
					APressureCharacter* Who = Character();
					const float T = GetWorld()->GetTimeSeconds() - CarryStart;
					if (!Who || Who->IsDead() || T >= CarryDrain)
					{
						GetWorld()->GetTimerManager().ClearTimer(DashCarryTimer);
						return;
					}
					FVector Hold = CarryDir * CarrySpeed * FMath::Square(1.f - T / CarryDrain);
					Hold.Z = Who->GetVelocity().Z; // gravity and jumps stay yours
					Who->ServerLaunch(Hold);
				}), 0.05f, true);
		}), PhaseEnd, false);
	MulticastTracers(W, { FVector_NetQuantize(End) });
}

float UPressureArsenalComponent::GetSuperJumpLeft() const
{
	return GetWorld() ? FMath::Max(0.f, SuperJumpUntil - GetWorld()->GetTimeSeconds()) : 0.f;
}

bool UPressureArsenalComponent::TrySuperJump()
{
	if (GetSuperJumpLeft() <= 0.f)
	{
		return false;
	}
	SuperJumpUntil = 0.f;
	if (APressureCharacter* Jumper = Character()) { Jumper->GetPressureMovement()->ArmHoming(); } // the next dash homes
	ServerSuperJump();
	return true;
}

void UPressureArsenalComponent::ClientSuperJumpWindow_Implementation(float Seconds)
{
	SuperJumpUntil = GetWorld()->GetTimeSeconds() + Seconds;
}

void UPressureArsenalComponent::ServerSuperJump_Implementation()
{
	APressureCharacter* Me = Character();
	if (!Me || Me->IsDead() || GetWorld()->GetTimeSeconds() > ServerSuperJumpUntil)
	{
		return;
	}
	ServerSuperJumpUntil = 0.f;
	Me->GetPressureMovement()->ArmHoming();
	GetWorld()->GetTimerManager().ClearTimer(DashCarryTimer); // the jump ends the carry
	// Mostly straight up, keeping some of the dash's forward speed.
	const FVector Flat = Me->GetVelocity() * FVector(0.4f, 0.4f, 0.f);
	Me->ServerLaunch(Flat + FVector::UpVector * SuperJumpSpeed);
}

void UPressureArsenalComponent::ServerParry_Implementation(APressureProjectile* Shot, float SeenSeconds)
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || !Shot || !Shot->CanBeParriedBy(Owner)
		|| FVector::Dist(Shot->GetActorLocation(), Owner->GetActorLocation()) > Shot->GetSpeed() * FPressureRules::ParryPrompt + ParryReach)
	{
		return;
	}
	// Judged from what you saw, checked against where the server has it.
	const bool bPerfect = SeenSeconds <= FPressureRules::PerfectParry && Shot->SecondsToHit(Owner) <= FPressureRules::PerfectParry + PerfectAllowance;
	const float Now = GetWorld()->GetTimeSeconds();
	ParryChain = FPressureRules::NextParryChain(bPerfect, ParryChain, Now - LastPerfectTime);
	if (bPerfect)
	{
		LastPerfectTime = Now;
	}
	ServerParryTime = Now;
	MulticastParried(bPerfect, FMath::Max(ParryChain, 0), Shot->GetActorLocation());
	Shot->Reflect(Owner, bPerfect, Owner->GetCombo()->GetRank());
	Owner->GetCombo()->ServerParried();
}

void UPressureArsenalComponent::ServerSmack_Implementation(APressureProjectile* Axe, FVector_NetQuantizeNormal Dir)
{
	APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || !Axe || !Axe->CanBeSmackedBy(Owner)
		|| FVector::Dist(Axe->GetActorLocation(), Owner->GetActorLocation()) > SmackRange + ParryReach)
	{
		return;
	}
	const FVector Aim = FVector(Dir).GetSafeNormal();
	Axe->Smack(Aim, PressureCombat::AimedEnemy(Owner, Owner->GetPawnViewLocation(), Aim, 30.f, 6000.f), Owner->GetCombo()->GetRank());
}

void UPressureArsenalComponent::ServerCoinChoose_Implementation(bool bParry, FVector_NetQuantizeNormal Dir)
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
	AActor* Target = PressureCombat::AimedEnemy(Owner, Origin, Aim, 40.f, 6000.f);
	const int32 Volley = Owner->GetCombo()->ServerNewVolley(bParry ? 2 : 1);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Aim).GetSafeNormal();
	for (int32 i = 0; i < (bParry ? 2 : 1); ++i)
	{
		const FVector Out = bParry ? (Aim + Side * (i == 0 ? 0.12f : -0.12f)).GetSafeNormal() : Aim;
		const float Speed = bParry ? FPressureArsenalRules::Spec(EPressureWeapon::Coin).ProjectileSpeed : ShotCoinSpeed;
		if (APressureProjectile* Coin = Launch(EPressureWeapon::Coin, Origin, Out, Speed))
		{
			Coin->SetVolley(Volley, Owner->GetCombo()->GetRank(), bParry ? 0.6f : 1.f);
			Coin->SetHomingTarget(Target);
		}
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
	if (FPressureArsenalRules::Spec(Switch.Weapon).Mode == EPressureFireMode::Melee || Switch.Weapon == EPressureWeapon::Greatsword)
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
	const float Cover = W == EPressureWeapon::ChainWhip || W == EPressureWeapon::Axe ? 0.2f : 0.5f;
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
