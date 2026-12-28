// PRESSURE - the arm arsenal: switching, firing (server side hits), coin, axe, charges.
// UPressureArsenalComponent: what everyone sees and hears: impacts, marks, blood, flashes, blasts.

#include "PressureArsenalComponent.h"
#include "PressureAirPuff.h"
#include "Combat/PressureHitFeel.h"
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

using PressureArsenalShared::BlockSizes;

namespace
{
	constexpr float ShotCoinSpeed = 9000.f;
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

void UPressureArsenalComponent::ServerDealt(const FPressureStrike& Strike, float Damage, bool bShatter)
{
	AActor* Victim = Strike.Victim;
	const bool bHeavy = FPressureHitFeelRules::IsHeavy(Strike.Attack, Strike.DamageScale);
	const bool bKill = !PressureCombat::IsAlive(Victim);
	Charges.AddDamage(Damage);
	if (bKill)
	{
		Charges.OnKill(Character()->GetCombo()->GetRank() >= 4, Switch.Weapon == EPressureWeapon::AssaultRifle);
	}
	SendCharges();
	MulticastBlood(Strike.Point, Strike.Dir, Damage, bKill, Victim, bHeavy); // along the shot: blood leaves out the back, like CS2 (Quinn 2026-12-12)
	if (bShatter) { MulticastShatter(Strike.Point); }
	ClientHit(Strike.Attack, bHeavy, bKill, bShatter);
}

void UPressureArsenalComponent::MulticastBlood_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, float Damage, bool bKill, AActor* Victim, bool bHeavy)
{
	if (APressureCharacter* Body = Cast<APressureCharacter>(Victim))
	{
		Body->Flinch(Normal, bHeavy);
		APressureCameraManager::PushPawn(Body, Normal, FPressureShakeRules::PushDegrees(FPressureShakeRules::HurtTrauma(Damage))); // hit yourself: your view goes with the blow
	}
	else if (APressureTarget* Dummy = Cast<APressureTarget>(Victim)) { Dummy->Flinch(Normal, bHeavy); }
	// Start past the body so the drops don't splat on the victim itself.
	APressureBlood::Spray(GetWorld(), Point + Normal * 50.f, Normal, FMath::Max(Damage, 10.f), bKill);
}

void UPressureArsenalComponent::MulticastShatter_Implementation(FVector_NetQuantize At)
{
	UWorld* World = GetWorld();
	if (!World || GetNetMode() == NM_DedicatedServer) { return; }
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	APressureAirPuff::Spawn(World, At, Settings && Settings->bReduceMotion, 1.f, 0.35f);
	for (int32 i = 0; i < 16; ++i) // shards
	{
		const FVector Out = FMath::VRand();
		APressureTracer::Spawn(World, At + Out * 25.f, At + Out * FMath::FRandRange(110.f, 230.f), FLinearColor(0.55f, 0.85f, 1.f), FMath::FRandRange(3.f, 8.f), 0.35f);
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Shatter")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(At), 1.f, FMath::FRandRange(0.95f, 1.05f));
	}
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

void UPressureArsenalComponent::ClientHit_Implementation(EPressureWeapon W, bool bHeavy, bool bKill, bool bShatter)
{
	const APressureCharacter* Owner = Character();
	const APlayerController* PC = Owner ? Cast<APlayerController>(Owner->GetController()) : nullptr;
	if (W == Switch.Weapon) // not when a stake lands after you have drawn something else
	{
		HitStopUntil = GetWorld()->GetTimeSeconds() + FPressureHitFeelRules::HitPause(Switch.Weapon, Switch.Weapon == EPressureWeapon::TrickCleaver && bCleaverLong ? FPressureArsenalRules::CleaverLong : 0, bKill, bShatter);
	}
	if (FPressureArsenalRules::Spec(W).Mode == EPressureFireMode::Melee)
	{
		// A melee hit thuds into your view, harder for a heavier weapon, and knocks it the way the blade went. Three bodies in one swing: hardly more than one.
		const float Thud = FPressureHitFeelRules::ContactTrauma(W);
		APressureCameraManager::ShakePawn(Owner, Thud, Thud * 1.3f);
		APressureCameraManager::KickPawn(Owner, FPressureHitFeelRules::Kick(W, FireVariant));
	}
	if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr)
	{
		HUD->ShowHitMarker(bKill, bHeavy, Owner->GetCombo()->GetRank());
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
	// The greatsword's blade is so long that half of it swept a wall of colour over the view: only its outer tenth trails.
	const float Cover = W == EPressureWeapon::ChainWhip || W == EPressureWeapon::Axe ? 0.2f : W == EPressureWeapon::Greatsword ? 0.1f : 0.5f;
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
