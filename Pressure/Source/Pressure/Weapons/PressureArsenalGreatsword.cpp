// PRESSURE - the greatsword's string on UPressureArsenalComponent: two swings (after Vendetta's Palatine Fang), then a
// dash with a stab (2026-12-21), and Onslaught. The whirlwind (alt fire) is in PressureArsenalWhirlwind.cpp.
// Numbers: Weapons/PressureGreatsword.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "TimerManager.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureTarget.h"

using G = FPressureGreatswordRules;

int32 UPressureArsenalComponent::GetOnslaught() const
{
	return GetWorld() && Switch.Weapon == EPressureWeapon::Greatsword && GetWorld()->GetTimeSeconds() < OnslaughtUntil ? OnslaughtStacks : 0;
}

void UPressureArsenalComponent::ServerAddOnslaught()
{
	OnslaughtStacks = FMath::Min(GetOnslaught() + 1, G::OnslaughtMax);
	OnslaughtUntil = GetWorld()->GetTimeSeconds() + G::OnslaughtTime;
	ClientOnslaught(OnslaughtStacks);
}

void UPressureArsenalComponent::ClientOnslaught_Implementation(uint8 Stacks)
{
	OnslaughtStacks = Stacks;
	OnslaughtUntil = GetWorld()->GetTimeSeconds() + G::OnslaughtTime;
}

void UPressureArsenalComponent::ServerSwordAttack(const FVector& Aim, int32 Step)
{
	APressureCharacter* Owner = Character();
	SwordAttackStep = Step;
	SwordAttackSpeed = G::AttackSpeed(GetOnslaught());
	SwordAttackStart = GetWorld()->GetTimeSeconds();
	SwordCut.Reset();
	bSwordActive = false;
	GetWorld()->GetTimerManager().SetTimer(SwordTimer, this, &UPressureArsenalComponent::ServerSwordTick, G::IsStab(Step) ? RushTick : 0.025f, true);
}

float UPressureArsenalComponent::RushRoom(const FVector& Dir, float Max, FHitResult& Wall) const
{
	// Only the level is a wall: enemies end a rush in its own tick.
	const FVector From = GetOwner()->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureRushWall), false, GetOwner());
	for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	return GetWorld()->LineTraceSingleByChannel(Wall, From, From + Dir * Max, ECC_Visibility, Params) ? FMath::Max(0.f, Wall.Distance - 60.f) : Max;
}

AActor* UPressureArsenalComponent::EnemyAhead(const FVector& Dir, float Distance, float Radius) const
{
	const FVector From = GetOwner()->GetActorLocation();
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, From, From + Dir * Distance, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(PressureRush), false, GetOwner()));
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() && PressureCombat::IsEnemy(Character(), Hit.GetActor()) && PressureCombat::IsAlive(Hit.GetActor()))
		{
			return Hit.GetActor();
		}
	}
	return nullptr;
}

void UPressureArsenalComponent::ServerStabTick(float T)
{
	APressureCharacter* Owner = Character();
	const FVector Here = Owner->GetActorLocation();
	if (!bSwordActive)
	{
		bSwordActive = true;
		const FVector Aim = Owner->GetBaseAimRotation().Vector();
		StabDir = Aim.Z < 0.f && Owner->GetPressureMovement()->IsMovingOnGround() ? G::WhirlwindDir(Aim, Owner->GetActorForwardVector()) : Aim;
		StabFrom = Here;
		FHitResult Wall;
		StabLength = RushRoom(StabDir, G::StabRange, Wall);
		if (Wall.bBlockingHit) { MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, EPressureWeapon::Greatsword); }
	}
	const float Speed = G::StabRange / G::StabTime * SwordAttackSpeed;
	const float Gone = FVector::DotProduct(Here - StabFrom, StabDir);
	if (SwordCut.IsEmpty())
	{
		AActor* Victim = EnemyAhead(StabDir, FMath::Clamp(StabLength - Gone, 0.f, Speed * RushTick) + G::StabStopShort, G::StabRadius);
		if (Victim && PressureCombat::CanSee(GetWorld(), Owner->GetPawnViewLocation(), Victim))
		{
			SwordCut.Add(Victim);
			const FVector Body = UPressureMovementComponent::MeatHookPoint(Victim);
			StabLength = FMath::Min<float>(StabLength, Gone + FMath::Max(0.0, FVector::DotProduct(Body - Here, StabDir) - G::StabStopShort));
			FPressureStrike Strike;
			Strike.Victim = Victim;
			Strike.Attack = EPressureWeapon::Greatsword;
			Strike.SourceRank = Owner->GetCombo()->GetRank();
			Strike.Point = Body;
			Strike.Dir = StabDir;
			Strike.DamageScale = G::Attack(G::StabMove).DamageScale;
			Owner->GetCombo()->ServerStrike(Strike);
			ServerAddOnslaught();
		}
	}
	const float Left = StabLength - Gone;
	if (Left > 5.f && T < G::Attack(G::StabMove).Startup + G::StabTime + 0.15f)
	{
		// Re-sent every tick so friction and gravity do not cut the dash short.
		Owner->ServerLaunch(StabDir * FMath::Min(Speed, Left / RushTick), 0.1f);
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(SwordTimer);
	// Stop in them; a miss keeps some speed. (A zero launch is ignored by the engine.)
	Owner->ServerLaunch((SwordCut.IsEmpty() ? G::Flat(StabDir) * G::StabExitSpeed : FVector::ZeroVector) + FVector::UpVector);
}

void UPressureArsenalComponent::ServerSwordTick()
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	if (!Owner || Owner->IsDead() || Current != EPressureWeapon::Greatsword)
	{
		World->GetTimerManager().ClearTimer(SwordTimer);
		return;
	}
	const G::FAttack& Attack = G::Attack(SwordAttackStep);
	const float T = (World->GetTimeSeconds() - SwordAttackStart) * SwordAttackSpeed;
	if (T < Attack.Startup)
	{
		return;
	}
	if (G::IsStab(SwordAttackStep))
	{
		ServerStabTick(T);
		return;
	}
	const FVector Eye = Owner->GetPawnViewLocation();
	const FRotator Aim = Owner->GetBaseAimRotation(); // now, not at the click: the blade follows your turn
	if (!bSwordActive)
	{
		bSwordActive = true;
		WallStrike(Eye, Aim.Vector(), Attack.Reach, EPressureWeapon::Greatsword);
	}
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Eye, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Attack.Reach), FCollisionQueryParams(SCENE_QUERY_STAT(PressureSword), false, Owner));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || SwordCut.Contains(Victim) || !PressureCombat::IsEnemy(Owner, Victim) || !PressureCombat::IsAlive(Victim))
		{
			continue;
		}
		const FVector Body = UPressureMovementComponent::MeatHookPoint(Victim);
		if (!G::InArc(Aim.UnrotateVector(Body - Eye)) || !PressureCombat::CanSee(World, Eye, Victim))
		{
			continue;
		}
		const bool bFirst = SwordCut.IsEmpty();
		SwordCut.Add(Victim);
		FPressureStrike Strike;
		Strike.Victim = Victim;
		Strike.Attack = EPressureWeapon::Greatsword;
		Strike.SourceRank = Owner->GetCombo()->GetRank();
		Strike.Point = Body;
		Strike.Dir = (Body - Eye).GetSafeNormal();
		Strike.DamageScale = Attack.DamageScale;
		Strike.bCountHit = bFirst; // one attack is one hit, however many it cuts
		Owner->GetCombo()->ServerStrike(Strike);
		if (bFirst)
		{
			ServerAddOnslaught();
		}
	}
	if (T >= Attack.Startup + Attack.Active)
	{
		World->GetTimerManager().ClearTimer(SwordTimer);
	}
}
