// PRESSURE - the Gauntlets (2026-12-23): UPressureArsenalComponent methods. The owner times the charge and picks the attack;
// the server checks both, decides every hit and does all the launching. Numbers: Weapons/PressureGauntlets.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PressureCameraManager.h"
#include "PressureCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PressureHUD.h"
#include "PressureMovementComponent.h"
#include "PressureTracer.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Weapons/PressureGauntlets.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureTarget.h"

using GR = FPressureGauntletRules;
using EMove = FPressureGauntletRules::EMove;

namespace
{
	constexpr float GauntletTick = 0.03f;
	const FLinearColor GauntletEmber(1.f, 0.42f, 0.08f);

	void ThrowVictim(AActor* Victim, const FVector& Velocity)
	{
		if (!PressureCombat::IsAlive(Victim)) { return; } // the hit may have been their last
		if (APressureCharacter* Who = Cast<APressureCharacter>(Victim)) { Who->ServerLaunch(Velocity); }
		else if (APressureTarget* Dummy = Cast<APressureTarget>(Victim)) { Dummy->ServerKnock(Velocity); }
	}

	void PlayGauntletSound(const UObject* World, const TCHAR* Name, const FVector& At, float Volume, float Pitch)
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/Weapons/")) + Name)))
		{
			UGameplayStatics::PlaySoundAtLocation(World, Sound, At, Volume, Pitch);
		}
	}
}

// ---------------------------------------------------------------- owner

bool UPressureArsenalComponent::CanUseGauntlets() const
{
	const APressureCharacter* Owner = Character();
	return Owner && GetWorld() && !Owner->IsDead() && !Owner->IsStaggered() && !Owner->GetPressureMovement()->IsMantling()
		&& Owner->GetCombo() && Owner->GetCombo()->CanUse(EPressureWeapon::Gauntlets);
}

void UPressureArsenalComponent::GauntletPressed()
{
	if (!CanUseGauntlets()) { return; }
	CancelInspect();
	// A click during the switch or the last shove counts from when they are over.
	bGauntletHeld = true;
	bGauntletQueued = false;
	GauntletHoldStart = FMath::Max3<float>(GetWorld()->GetTimeSeconds(), Switch.StartTime + FPressureArsenalRules::SwitchTime, NextGauntlet[static_cast<int32>(EMove::Shove)]);
	ServerGauntletHold(true);
}

void UPressureArsenalComponent::GauntletReleased()
{
	if (!bGauntletHeld) { return; }
	bGauntletHeld = false;
	if (GetWorld()->GetTimeSeconds() < GauntletHoldStart)
	{
		bGauntletQueued = true; // UpdateGauntlets throws it as soon as it can
		return;
	}
	GauntletPush(GetWorld()->GetTimeSeconds() - GauntletHoldStart);
}

void UPressureArsenalComponent::GauntletPush(float Held)
{
	APressureCharacter* Owner = Character();
	if (!CanUseGauntlets()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const EMove Move = GR::PushMove(Held, Now >= NextGauntlet[static_cast<int32>(EMove::Ram)]);
	NextGauntlet[static_cast<int32>(EMove::Shove)] = Now + GR::Cooldown(EMove::Shove);
	NextShot[static_cast<int32>(EPressureWeapon::Gauntlets)] = Now + GR::Cooldown(EMove::Shove); // the HUD's
	if (Move == EMove::Ram)
	{
		NextGauntlet[static_cast<int32>(EMove::Ram)] = Now + GR::Cooldown(EMove::Ram);
		Owner->GetPressureMovement()->BeginRam();
	}
	Owner->GetPressureMovement()->ClearHoming();
	ServerGauntletPush(Owner->GetControlRotation().Vector(), Move == EMove::Ram, GR::Charge(Held));
}

void UPressureArsenalComponent::GauntletAlt()
{
	APressureCharacter* Owner = Character();
	if (!CanUseGauntlets() || !Switch.CanFire(GetWorld()->GetTimeSeconds())) { return; }
	DropGauntletCharge();
	const FVector Aim = Owner->GetControlRotation().Vector();
	const int32 Move = static_cast<int32>(GR::AltMove(Aim));
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextGauntlet[Move]) // and never the other move instead
	{
		const APlayerController* PC = Cast<APlayerController>(Owner->GetController());
		if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr) { HUD->ShowNotice(TEXT("COOLING DOWN")); }
		return;
	}
	NextGauntlet[Move] = Now + GR::Cooldown(static_cast<EMove>(Move));
	CancelInspect();
	Owner->GetPressureMovement()->ClearHoming();
	ServerGauntletAlt(Aim);
}

void UPressureArsenalComponent::DropGauntletCharge()
{
	const APressureCharacter* Owner = Character();
	const bool bTell = bGauntletHeld || bGauntletQueued;
	bGauntletHeld = false;
	bGauntletQueued = false;
	if (bTell && Owner && Owner->IsLocallyControlled()) { ServerGauntletHold(false); }
}

void UPressureArsenalComponent::UpdateGauntlets()
{
	if (!bGauntletHeld && !bGauntletQueued) { return; }
	if (Switch.Weapon != EPressureWeapon::Gauntlets || !CanUseGauntlets())
	{
		DropGauntletCharge(); // switched away, died, staggered or climbing: nothing is thrown and nothing is kept
	}
	else if (bGauntletQueued && GetWorld()->GetTimeSeconds() >= GauntletHoldStart)
	{
		bGauntletQueued = false;
		GauntletPush(0.f);
	}
}

float UPressureArsenalComponent::GetGauntletCharge() const
{
	const APressureCharacter* Owner = Character();
	if (!GetWorld() || Switch.Weapon != EPressureWeapon::Gauntlets || !Owner || Owner->IsDead()) { return 0.f; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Owner->IsLocallyControlled())
	{
		return bGauntletHeld && Now >= NextGauntlet[static_cast<int32>(EMove::Ram)] ? GR::Charge(Now - GauntletHoldStart) : 0.f;
	}
	return bGauntletCharging ? GR::Charge(Now - GauntletHoldStart) : 0.f;
}

float UPressureArsenalComponent::GetGauntletCooldown(int32 Move) const
{
	const float Left = GetWorld() ? NextGauntlet[Move] - GetWorld()->GetTimeSeconds() : 0.f;
	return FMath::Clamp(Left / GR::Cooldown(static_cast<EMove>(Move)), 0.f, 1.f);
}

void UPressureArsenalComponent::OnRep_GauntletCharging()
{
	if (GetWorld()) { GauntletHoldStart = GetWorld()->GetTimeSeconds(); } // other screens draw the fist back from here
}

// ---------------------------------------------------------------- server

bool UPressureArsenalComponent::TakeGauntlet(int32 Move)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < ServerNextGauntlet[Move] - GR::ServerSlack) { return false; }
	ServerNextGauntlet[Move] = FMath::Max(ServerNextGauntlet[Move], Now) + GR::Cooldown(static_cast<EMove>(Move)); // the slack is not gained each time
	return true;
}

void UPressureArsenalComponent::ServerGauntletHold_Implementation(bool bHold)
{
	const bool bUse = bHold && Current == EPressureWeapon::Gauntlets && CanUseGauntlets();
	ServerGauntletHoldStart = bUse ? GetWorld()->GetTimeSeconds() : -1.f;
	bGauntletCharging = bUse && GetWorld()->GetTimeSeconds() >= ServerNextGauntlet[static_cast<int32>(EMove::Ram)] - GR::ServerSlack; // nothing to show while only a shove can come
	if (!Character()->IsLocallyControlled()) { OnRep_GauntletCharging(); } // a host's own screen
}

void UPressureArsenalComponent::ServerGauntletPush_Implementation(FVector_NetQuantizeNormal Dir, bool bRam, float Charge)
{
	const float Held = ServerGauntletHoldStart >= 0.f ? GetWorld()->GetTimeSeconds() - ServerGauntletHoldStart : 0.f;
	ServerGauntletHoldStart = -1.f;
	bGauntletCharging = false;
	const FVector Aim = FVector(Dir).GetSafeNormal();
	if (Current != EPressureWeapon::Gauntlets || !CanUseGauntlets() || Aim.IsNearlyZero() || !TakeGauntlet(static_cast<int32>(EMove::Shove))) { return; }
	APressureCharacter* Owner = Character();
	Owner->GetPressureMovement()->ClearHoming();
	if (bRam && Held + GR::ChargeSlack >= GR::TapTime && TakeGauntlet(static_cast<int32>(EMove::Ram)))
	{
		StartGauntletMove(static_cast<int32>(EMove::Ram), Aim, GR::ServerCharge(Charge, Held));
		return;
	}
	bGauntletLeft = !bGauntletLeft; // the shoves take turns
	MulticastGauntletMove(bGauntletLeft ? FPressureArsenalRules::GauntletLeftShove : static_cast<uint8>(EMove::Shove));
	const FVector Eye = Owner->GetPawnViewLocation();
	const FVector Out = FPressureGreatswordRules::WhirlwindDir(Aim, Owner->GetActorForwardVector());
	bool bFirst = true;
	for (AActor* Victim : GauntletFront(Aim.Rotation(), GR::ShoveReach))
	{
		GauntletStrike(Victim, GR::ShoveDamage, Out, bFirst);
		ThrowVictim(Victim, Out * GR::ShoveOut + FVector::UpVector * GR::ShoveUp);
		bFirst = false;
	}
	if (bFirst) { WallStrike(Eye, Aim, GR::ShoveReach * 0.6f, EPressureWeapon::Melee); } // a miss into a wall thuds, as a punch does
}

void UPressureArsenalComponent::ServerGauntletAlt_Implementation(FVector_NetQuantizeNormal Dir)
{
	ServerGauntletHoldStart = -1.f;
	bGauntletCharging = false;
	const FVector Aim = FVector(Dir).GetSafeNormal();
	if (Current != EPressureWeapon::Gauntlets || !CanUseGauntlets() || Aim.IsNearlyZero()) { return; }
	const EMove Move = GR::AltMove(Aim); // worked out here from the same look, so the owner cannot name another
	if (!TakeGauntlet(static_cast<int32>(Move))) { return; }
	APressureCharacter* Owner = Character();
	Owner->GetPressureMovement()->ClearHoming();
	if (Move == EMove::Slam)
	{
		StartGauntletMove(static_cast<int32>(EMove::Slam), GR::SlamDir(Aim), 0.f);
		return;
	}
	const bool bCutShort = GetWorld()->GetTimerManager().IsTimerActive(GauntletTimer);
	EndGauntletMove(); // it cuts a ram or a dive short
	MulticastGauntletMove(static_cast<uint8>(EMove::Uppercut));
	const float Lift = GR::UppercutLift(-Owner->GetPressureMovement()->GetGravityZ());
	// In front of you whatever your pitch: looking at the sky still lifts the one at your chest.
	bool bFirst = true;
	for (AActor* Victim : GauntletFront(FRotator(0.f, Aim.Rotation().Yaw, 0.f), GR::UppercutReach))
	{
		GauntletStrike(Victim, GR::UppercutDamage, FVector::UpVector, bFirst);
		ThrowVictim(Victim, FVector::UpVector * Lift);
		bFirst = false;
	}
	// Your own speed carries into it, a ram's or a dive's does not: nothing would slow you in the air.
	const FVector Keep = bCutShort ? Owner->GetVelocity().GetClampedToMaxSize2D(GR::RamExitSpeed) : Owner->GetVelocity();
	Owner->ServerLaunch(FVector(Keep.X, Keep.Y, Lift), 0.3f);
}

TArray<AActor*> UPressureArsenalComponent::GauntletFront(const FRotator& Aim, float Reach) const
{
	TArray<AActor*> Out;
	const APressureCharacter* Owner = Character();
	const FVector Eye = Owner->GetPawnViewLocation();
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Eye, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Reach), FCollisionQueryParams(SCENE_QUERY_STAT(PressureGauntlets), false, Owner));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (Victim && !Out.Contains(Victim) && PressureCombat::IsEnemy(Owner, Victim) && PressureCombat::IsAlive(Victim)
			&& FPressureGreatswordRules::InArc(Aim.UnrotateVector(UPressureMovementComponent::MeatHookPoint(Victim) - Eye))
			&& PressureCombat::CanSee(GetWorld(), Eye, Victim))
		{
			Out.Add(Victim);
		}
	}
	return Out;
}

void UPressureArsenalComponent::GauntletStrike(AActor* Victim, float Scale, const FVector& Dir, bool bCountHit)
{
	FPressureStrike Strike;
	Strike.Victim = Victim;
	Strike.Attack = EPressureWeapon::Gauntlets;
	Strike.SourceRank = Character()->GetCombo()->GetRank();
	Strike.Point = UPressureMovementComponent::MeatHookPoint(Victim);
	Strike.Dir = Dir;
	Strike.DamageScale = Scale;
	Strike.bCountHit = bCountHit;
	Character()->GetCombo()->ServerStrike(Strike);
	if (bCountHit) { MulticastGauntletToll(Strike.Point, Scale); }
}

void UPressureArsenalComponent::StartGauntletMove(int32 Move, const FVector& Dir, float Charge)
{
	APressureCharacter* Owner = Character();
	EndGauntletMove();
	GauntletMove = Move;
	GauntletDir = Dir;
	GauntletFrom = Owner->GetActorLocation();
	GauntletStart = GetWorld()->GetTimeSeconds();
	GauntletCharge = Charge;
	bGauntletHit = false;
	MulticastGauntletMove(static_cast<uint8>(Move));
	if (Move == static_cast<int32>(EMove::Ram))
	{
		if (Dir.Z < 0.f && Owner->GetPressureMovement()->IsMovingOnGround()) { GauntletDir = FPressureGreatswordRules::WhirlwindDir(Dir, Owner->GetActorForwardVector()); }
		FHitResult Wall;
		GauntletLength = RushRoom(GauntletDir, GR::RamDistance(Charge), Wall);
		Owner->GetPressureMovement()->BeginRam();
	}
	else
	{
		GauntletTop = GauntletFrom.Z;
		bGauntletAirborne = Owner->GetPressureMovement()->IsFalling();
		bGauntletHop = !bGauntletAirborne;
		bGauntletLanded = false;
		Owner->LandedDelegate.AddUniqueDynamic(this, &UPressureArsenalComponent::OnGauntletLanded);
		if (bGauntletHop)
		{
			const FVector Keep = Owner->GetVelocity();
			Owner->ServerLaunch(FVector(Keep.X, Keep.Y, GR::SlamHopSpeed));
		}
	}
	GetWorld()->GetTimerManager().SetTimer(GauntletTimer, this, &UPressureArsenalComponent::ServerGauntletTick, GauntletTick, true, 0.f);
}

void UPressureArsenalComponent::EndGauntletMove()
{
	GetWorld()->GetTimerManager().ClearTimer(GauntletTimer);
	if (APressureCharacter* Owner = Character()) { Owner->LandedDelegate.RemoveDynamic(this, &UPressureArsenalComponent::OnGauntletLanded); }
}

void UPressureArsenalComponent::OnGauntletLanded(const FHitResult& Hit)
{
	bGauntletLanded = true; // the shockwave waits for the next tick: this is the middle of a move
}

void UPressureArsenalComponent::ServerGauntletTick()
{
	APressureCharacter* Owner = Character();
	// Switching away, a stagger, a climb or death ends a ram or a dive.
	if (Current != EPressureWeapon::Gauntlets || !CanUseGauntlets())
	{
		EndGauntletMove();
		// Without this the last launch's speed would carry you on. Not if something else has already thrown you another way.
		if (!Owner->IsDead() && !Owner->GetPressureMovement()->IsMantling() && FVector::DotProduct(Owner->GetVelocity(), GauntletDir) > GR::RamExitSpeed)
		{
			Owner->ServerLaunch(FPressureGreatswordRules::Flat(GauntletDir) * GR::RamExitSpeed + FVector::UpVector, 0.f, true);
		}
		return;
	}
	const float T = GetWorld()->GetTimeSeconds() - GauntletStart;
	if (GauntletMove == static_cast<int32>(EMove::Ram)) { ServerRamTick(T); }
	else { ServerSlamTick(T); }
}

void UPressureArsenalComponent::ServerRamTick(float T)
{
	APressureCharacter* Owner = Character();
	const FVector Here = Owner->GetActorLocation();
	const float Gone = FVector::DotProduct(Here - GauntletFrom, GauntletDir);
	if (!bGauntletHit)
	{
		// Jumped: the wall found at the start may be low enough to clear, so let the level itself block you.
		if (Owner->GetPressureMovement()->HasRamJumped()) { GauntletLength = GR::RamDistance(GauntletCharge); }
		AActor* Victim = EnemyAhead(GauntletDir, FMath::Clamp(GauntletLength - Gone, 0.f, GR::RamSpeed * GauntletTick) + GR::RamStopShort, GR::RamRadius, true);
		if (Victim && PressureCombat::CanSee(GetWorld(), Owner->GetPawnViewLocation(), Victim))
		{
			bGauntletHit = true;
			const FVector Body = UPressureMovementComponent::MeatHookPoint(Victim);
			GauntletLength = FMath::Min<float>(GauntletLength, Gone + FMath::Max(0.0, FVector::DotProduct(Body - Here, GauntletDir) - GR::RamStopShort));
			const FVector Out = FPressureGreatswordRules::WhirlwindDir(GauntletDir, Owner->GetActorForwardVector());
			GauntletStrike(Victim, GR::RamDamage(GauntletCharge), GauntletDir, true);
			ThrowVictim(Victim, Out * GR::RamOut + FVector::UpVector * GR::RamUp);
			WatchForWall(Victim, Out);
		}
	}
	const float Left = GauntletLength - Gone;
	if (Left > 5.f && T < GR::RamDistance(GauntletCharge) / GR::RamSpeed + 0.3f) // some room for a joined player's delay
	{
		// Re-sent every tick so friction and gravity do not cut it short.
		Owner->ServerLaunch(GauntletDir * FMath::Min(GR::RamSpeed, Left / GauntletTick), 0.1f, !bGauntletHit);
		return;
	}
	EndGauntletMove();
	// Stop at them, jump and all; a miss keeps some speed and the jump. (A zero launch is ignored by the engine.)
	Owner->ServerLaunch((bGauntletHit ? FVector::ZeroVector : FPressureGreatswordRules::Flat(GauntletDir) * GR::RamExitSpeed) + FVector::UpVector, 0.f, !bGauntletHit);
}

void UPressureArsenalComponent::ServerSlamTick(float T)
{
	APressureCharacter* Owner = Character();
	const FVector Here = Owner->GetActorLocation();
	const bool bGround = Owner->GetPressureMovement()->IsMovingOnGround();
	bGauntletAirborne |= !bGround;
	GauntletTop = FMath::Max<float>(GauntletTop, Here.Z);
	if (bGauntletAirborne && (bGauntletLanded || bGround))
	{
		EndGauntletMove();
		Owner->ServerLaunch(FVector::UpVector); // stop there, not sliding out of your own shockwave
		GauntletShockwave(FMath::Max<float>(0.f, GauntletTop - Here.Z));
		return;
	}
	if (T >= GR::SlamMaxTime) // off the map, or onto something that never counts as ground
	{
		EndGauntletMove();
		return;
	}
	// From the ground, hop first; every launch is re-sent so nothing slows the dive.
	if (bGauntletAirborne && (!bGauntletHop || T >= GR::SlamHopTime)) { Owner->ServerLaunch(GauntletDir * GR::SlamSpeed, 0.1f); }
}

void UPressureArsenalComponent::GauntletShockwave(float Fall)
{
	APressureCharacter* Owner = Character();
	const float Radius = GR::SlamRadius(Fall);
	const FVector Feet = Owner->GetActorLocation() - FVector(0.f, 0.f, Owner->GetSimpleCollisionHalfHeight());
	MulticastGauntletSlam(Feet, Radius);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Feet, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Radius + GR::SlamHalfHeight), FCollisionQueryParams(SCENE_QUERY_STAT(PressureGauntletSlam), false, Owner));
	const FVector Eye = Feet + FVector(0.f, 0.f, 60.f);
	TArray<AActor*> Seen;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Seen.Contains(Victim) || !PressureCombat::IsEnemy(Owner, Victim) || !PressureCombat::IsAlive(Victim)) { continue; }
		FVector Base, Extent;
		Victim->GetActorBounds(true, Base, Extent);
		const float Share = GR::SlamFalloff(FVector::Dist2D(Victim->GetActorLocation(), Feet), Radius);
		if (Share <= 0.f || FMath::Abs(Base.Z - Extent.Z - Feet.Z) > GR::SlamHalfHeight || !PressureCombat::CanSee(GetWorld(), Eye, Victim)) { continue; }
		Seen.Add(Victim);
		const FVector Out = FPressureGreatswordRules::Flat(Victim->GetActorLocation() - Feet);
		GauntletStrike(Victim, GR::SlamDamage(Fall) * Share, Out.IsNearlyZero() ? FVector::UpVector : Out, Seen.Num() == 1);
		ThrowVictim(Victim, FVector::UpVector * GR::SlamPop);
	}
}

void UPressureArsenalComponent::WatchForWall(AActor* Victim, const FVector& Dir)
{
	if (!PressureCombat::IsAlive(Victim)) { return; }
	const FVector From = UPressureMovementComponent::MeatHookPoint(Victim);
	const float Start = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(WallTimer, FTimerDelegate::CreateWeakLambda(this, [this, From, Dir, Start, Who = TWeakObjectPtr<AActor>(Victim)]
	{
		UWorld* World = GetWorld();
		const FVector Body = Who.IsValid() ? UPressureMovementComponent::MeatHookPoint(Who.Get()) : From;
		// Dead (the ram may have done it), gone too far or too long: no second strike.
		if (!Who.IsValid() || !PressureCombat::IsAlive(Who.Get()) || !Character() || Character()->IsDead()
			|| FVector::Dist2D(Body, From) > GR::WallWithin || World->GetTimeSeconds() - Start > GR::WallTime)
		{
			World->GetTimerManager().ClearTimer(WallTimer);
			return;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureGauntletWall), false, GetOwner());
		for (TActorIterator<APressureTarget> It(World); It; ++It) { Params.AddIgnoredActor(*It); }
		for (TActorIterator<APressureCharacter> It(World); It; ++It) { Params.AddIgnoredActor(*It); }
		FHitResult Wall;
		if (World->LineTraceSingleByChannel(Wall, Body, Body + Dir * GR::WallReach, ECC_Visibility, Params) && FMath::Abs(Wall.ImpactNormal.Z) < 0.7f)
		{
			MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, EPressureWeapon::Gauntlets);
			GauntletStrike(Who.Get(), GR::WallDamage, Dir, false);
			GetWorld()->GetTimerManager().ClearTimer(WallTimer); // once; last, because it destroys this lambda and what it holds
		}
	}), GauntletTick, true, 0.f);
}

// ---------------------------------------------------------------- every machine: look and sound

void UPressureArsenalComponent::MulticastGauntletMove_Implementation(uint8 Move)
{
	CancelInspect();
	if (!GetWorld()) { return; }
	FireSwingStart = GetWorld()->GetTimeSeconds();
	FireVariant = Move;
	if (GetNetMode() == NM_DedicatedServer) { return; }
	const float Pitch = Move == static_cast<uint8>(EMove::Ram) ? 0.55f : Move == static_cast<uint8>(EMove::Uppercut) ? 0.7f : Move == static_cast<uint8>(EMove::Slam) ? 0.5f : 0.9f;
	PlayGauntletSound(this, TEXT("S_Throw"), GetOwner()->GetActorLocation(), 0.8f, Pitch); // the swish
}

void UPressureArsenalComponent::MulticastGauntletToll_Implementation(FVector_NetQuantize Point, float Weight)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	// shortcut: S_Heavy pitched down stands in for the bell toll until it has its own sound.
	PlayGauntletSound(this, TEXT("S_Heavy"), FVector(Point), 0.9f, FMath::GetMappedRangeValueClamped(FVector2D(0.5f, 2.5f), FVector2D(0.85f, 0.5f), Weight));
}

void UPressureArsenalComponent::MulticastGauntletSlam_Implementation(FVector_NetQuantize At, float Radius)
{
	UWorld* World = GetWorld();
	if (!World || GetNetMode() == NM_DedicatedServer) { return; }
	APressureCameraManager::ShakeNear(World, FVector(At), Radius);
	PlayGauntletSound(this, TEXT("S_Blast"), FVector(At), 0.9f, 0.55f);
	// The ring is as wide as the hit really is.
	constexpr int32 Segments = 24;
	const FVector Centre = FVector(At) + FVector(0.f, 0.f, 12.f);
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A = UE_TWO_PI * i / Segments, B = UE_TWO_PI * (i + 1) / Segments;
		const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
		APressureTracer::Spawn(World, Centre + Out * Radius, Centre + FVector(FMath::Cos(B), FMath::Sin(B), 0.f) * Radius, GauntletEmber, 7.f, 0.35f);
		if (i % 2 == 0) { APressureTracer::Spawn(World, Centre + Out * Radius * 0.35f, Centre + Out * Radius * 0.8f, GauntletEmber, 4.f, 0.2f); }
	}
}

void UPressureArsenalComponent::ShowGauntletPair()
{
	const bool bPair = Switch.Weapon == EPressureWeapon::Gauntlets;
	GauntletGlow.Reset();
	if (!LeftView || !LeftBody) { return; }
	ViewBlock->EmptyOverrideMaterials(); // the glow below was only for the fists
	BodyBlock->EmptyOverrideMaterials();
	LeftView->SetHiddenInGame(!bPair);
	LeftBody->SetHiddenInGame(!bPair);
	if (!bPair) { return; }
	const TCHAR* Path = TEXT("/Game/Pressure/Arsenal/GauntletsLeft/SM_GauntletsLeft_Rough");
	UStaticMesh* Left = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, Path) : ViewBlock->GetStaticMesh().Get(); // until the art is in, the right one's block
	LeftView->EmptyOverrideMaterials();
	LeftBody->EmptyOverrideMaterials();
	LeftView->SetStaticMesh(Left);
	LeftBody->SetStaticMesh(Left);
	// The cracks burn brighter as the push charges.
	for (UStaticMeshComponent* Mesh : { ViewBlock.Get(), BodyBlock.Get(), LeftView.Get(), LeftBody.Get() })
	{
		const int32 Slot = Mesh->GetMaterialIndex(TEXT("ember"));
		if (UMaterialInstanceDynamic* Glow = Slot != INDEX_NONE ? Mesh->CreateDynamicMaterialInstance(Slot) : nullptr) { GauntletGlow.Add(Glow); }
	}
}

void UPressureArsenalComponent::SetGauntletGlow(float Charge)
{
	constexpr float Rest = 2.35f; // MI_Weapon_GauntletsEmber's (Scripts/import_weapon_blockouts.py)
	for (UMaterialInstanceDynamic* Glow : GauntletGlow)
	{
		if (Glow) { Glow->SetScalarParameterValue(TEXT("GlowStrength"), Rest * (1.f + 2.f * Charge)); }
	}
}
