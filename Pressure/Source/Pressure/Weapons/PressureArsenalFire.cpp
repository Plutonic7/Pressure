// PRESSURE - the arm arsenal: switching, firing (server side hits), coin, axe, charges.
// UPressureArsenalComponent: shooting on the client and the server's hit checks.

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
#include "Weapons/PressureCoin.h"
#include "Weapons/PressureCoinActor.h"
#include "Weapons/PressureSniper.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Weapons/PressureProjectile.h"
#include "Weapons/PressureMelee.h"
#include "Weapons/PressureArsenalShared.h"


namespace
{
	constexpr float SwingRadius = 45.f;

	constexpr float NailGap = 0.06f;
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
	if (W == EPressureWeapon::Coin)
	{
		ServerThrowCoin(Aim);
		return;
	}
	if (W == EPressureWeapon::Melee && ServerPunchCoin(Origin, Aim))
	{
		return; // the punch went into the coin
	}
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
	APressureCoin* CoinHit = nullptr;
	for (int32 Pellet = 0; Pellet < Spec.Pellets; ++Pellet)
	{
		// The super shotgun's two barrels throw a fixed flat oval with a little jitter; other spread weapons scatter in a cone.
		const FVector Aim = W == EPressureWeapon::SuperShotgun
			? Random.VRandCone(FPressureSuperShotgunRules::PelletDir(Dir, Pellet), FMath::DegreesToRadians(FPressureSuperShotgunRules::JitterDeg))
			: SpreadDeg > 0.f ? Random.VRandCone(Dir, FMath::DegreesToRadians(SpreadDeg)) : Dir;
		FVector End = Origin + Aim * Spec.Range;
		FHitResult Wall;
		const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params);
		// A coin in the air, anyone's, bends a single-shot gun's bullet: it goes no further along this line.
		CoinHit = FPressureCoinRules::ShootsCoins(W) ? APressureCoin::FirstAlong(GetWorld(), Origin, Aim, bWall ? Wall.Distance : Spec.Range, ShooterLag()) : nullptr;
		if (CoinHit)
		{
			End = CoinHit->GetActorLocation();
		}
		else if (bWall)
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
				CoinHit = nullptr; // stopped by someone in front of the coin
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
	if (CoinHit)
	{
		ServerRicochet(CoinHit, W, Spec.DamageScale * (W == EPressureWeapon::SniperRifle ? FPressureSniperRules::DamageScale(bServerScopeUp, SniperHeld) : 1.f), Rank);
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
