// PRESSURE - the greatsword's whirlwind (alt fire, after Vendetta's Whirlwind Dash; 2026-12-21): UPressureArsenalComponent
// methods. A flat rush that ends when you let go, at its full distance, at a wall or at the
// first enemy in the way, then a slash all round. The body and sword spin with it (UpdateBodyPose, TickComponent).
// The string is in PressureArsenalGreatsword.cpp. Numbers: Weapons/PressureGreatsword.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureMovementComponent.h"
#include "PressureTracer.h"
#include "TimerManager.h"
#include "Weapons/PressureGreatsword.h"

using G = FPressureGreatswordRules;

float UPressureArsenalComponent::GetWhirlwindCooldown() const
{
	return GetWorld() ? FMath::Clamp((NextWhirlwind - GetWorld()->GetTimeSeconds()) / G::WhirlwindCooldown, 0.f, 1.f) : 0.f;
}

void UPressureArsenalComponent::FireWhirlwind()
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	if (!Owner || !World || Owner->IsDead())
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (Now < NextWhirlwind)
	{
		return;
	}
	NextWhirlwind = Now + G::WhirlwindCooldown;
	// It cuts a swing short. ClientWhirlwindEnded sets the real wait when the slash comes.
	NextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = Now + G::WhirlwindStartup + G::WhirlwindTime + G::WhirlwindRecovery;
	CancelInspect();
	// You see yourself spin from behind while it lasts, as Vendetta's camera pulls out for hers (Quinn 2026-12-21).
	Owner->StartAbilityCamera(G::WhirlwindStartup + G::WhirlwindTime + G::SpinFinishTime + 0.3f);
	bWhirlwindHeld = true;
	ServerWhirlwind(Owner->GetControlRotation().Vector());
}

void UPressureArsenalComponent::ServerStopWhirlwind_Implementation()
{
	bWhirlwindReleased = true; // the next tick slashes
}

bool UPressureArsenalComponent::GetWhirlwindSpin(float& OutDegrees) const
{
	const float Since = GetWorld() ? GetWorld()->GetTimeSeconds() - WhirlSpinStart : 100.f;
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	OutDegrees = Settings && Settings->bReduceMotion ? 0.f : G::WhirlwindSpin(Since, WhirlSpinStop);
	return Switch.Weapon == EPressureWeapon::Greatsword && Since < WhirlSpinStop + G::SpinFinishTime;
}

void UPressureArsenalComponent::ClientWhirlwindEnded_Implementation()
{
	bWhirlwindHeld = false;
	if (APressureCharacter* Owner = Character()) { Owner->EndAbilityCameraIn(G::SpinFinishTime + 0.15f); }
	NextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = GetWorld()->GetTimeSeconds() + G::WhirlwindRecovery;
}

void UPressureArsenalComponent::ServerWhirlwind_Implementation(FVector_NetQuantizeNormal Dir)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	if (!Owner || !World || Owner->IsDead() || Current != EPressureWeapon::Greatsword
		|| !Owner->GetCombo() || !Owner->GetCombo()->CanUse(EPressureWeapon::Greatsword))
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	// A little early is fine (latency); spamming it is not.
	if (Now < ServerNextWhirlwind - 0.2f)
	{
		return;
	}
	const FVector RushDir = G::WhirlwindDir(FVector(Dir), Owner->GetActorForwardVector());
	if (RushDir.IsNearlyZero())
	{
		return;
	}
	ServerNextWhirlwind = Now + G::WhirlwindCooldown;
	ServerNextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = Now + G::WhirlwindStartup + G::WhirlwindTime + G::WhirlwindRecovery;
	World->GetTimerManager().ClearTimer(SwordTimer);
	WhirlwindFrom = Owner->GetActorLocation();
	WhirlwindDirection = RushDir;
	WhirlwindStart = Now;
	bWhirlwindReleased = false;
	FHitResult Wall;
	WhirlwindLength = RushRoom(RushDir, G::WhirlwindDistance, Wall);

	MulticastGreatswordMove(G::WhirlwindMove);
	World->GetTimerManager().SetTimer(WhirlwindTimer, this, &UPressureArsenalComponent::ServerWhirlwindTick, RushTick, true, G::WhirlwindStartup);
}

void UPressureArsenalComponent::ServerWhirlwindTick()
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	if (!Owner || Owner->IsDead() || Current != EPressureWeapon::Greatsword)
	{
		World->GetTimerManager().ClearTimer(WhirlwindTimer);
		if (Owner && !Owner->IsDead())
		{
			Owner->ServerLaunch(FVector(0.f, 0.f, 1.f)); // stop; a zero launch is ignored by the engine
		}
		return;
	}
	constexpr float Speed = G::WhirlwindDistance / G::WhirlwindTime;
	const FVector Here = Owner->GetActorLocation();
	const float Left = WhirlwindLength - FVector::DotProduct(Here - WhirlwindFrom, WhirlwindDirection);

	// The first enemy you would touch before the next tick ends the rush.
	AActor* Impact = EnemyAhead(WhirlwindDirection, FMath::Clamp(Left, 0.f, Speed * RushTick) + G::BodyRadius, G::BodyRadius);
	const float Elapsed = World->GetTimeSeconds() - WhirlwindStart - G::WhirlwindStartup;
	if (!Impact && !bWhirlwindReleased && Left > 5.f && Elapsed < G::WhirlwindTime + 0.1f)
	{
		// Flat, with no gravity; re-sent every tick so ground friction does not cut the rush short.
		Owner->ServerLaunch(WhirlwindDirection * FMath::Min(Speed, Left / RushTick), 0.1f);
		return;
	}
	World->GetTimerManager().ClearTimer(WhirlwindTimer);
	Owner->ServerLaunch(FVector(0.f, 0.f, 1.f));
	ServerWhirlwindSlash(Impact);
}

void UPressureArsenalComponent::ServerWhirlwindSlash(AActor* Impact)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	const FVector Centre = Owner->GetActorLocation();
	ServerNextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = World->GetTimeSeconds() + G::WhirlwindRecovery;
	ClientWhirlwindEnded();
	// Drawn as a ring at chest height. Not tracers: those start at the blade, and from your own view twelve of them fanned
	// across the whole screen (seen in play, 2026-12-21).
	MulticastWhirlwindRing(FVector_NetQuantize(Centre + FVector(0.f, 0.f, 40.f)));

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Centre, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(FVector2f(G::WhirlwindRadius, G::WhirlwindHalfHeight).Size()), FCollisionQueryParams(SCENE_QUERY_STAT(PressureWhirlwind), false, Owner));
	const int32 Rank = Owner->GetCombo()->GetRank();
	TArray<AActor*, TInlineAllocator<8>> Cut;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Cut.Contains(Victim) || !PressureCombat::IsEnemy(Owner, Victim) || !PressureCombat::IsAlive(Victim))
		{
			continue;
		}
		const FVector Body = UPressureMovementComponent::MeatHookPoint(Victim);
		const FVector Offset = Body - Centre;
		const float Falloff = G::WhirlwindFalloff(Offset);
		if (Falloff <= 0.f || !PressureCombat::CanSee(World, Owner->GetPawnViewLocation(), Victim))
		{
			continue;
		}
		const FVector Knock = G::WhirlwindKnockVelocity(Offset, WhirlwindDirection, Victim == Impact);
		FPressureStrike Strike;
		Strike.Victim = Victim;
		Strike.Attack = EPressureWeapon::Greatsword;
		Strike.SourceRank = Rank;
		Strike.Point = Body;
		Strike.Dir = G::Flat(Knock);
		Strike.DamageScale = G::WhirlwindDamage * Falloff;
		Strike.bCountHit = Cut.IsEmpty(); // only the first victim counts as a sequence hit
		Cut.Add(Victim);
		Owner->GetCombo()->ServerStrike(Strike);
		// Dummies (APressureTarget) are cut but cannot be moved.
		if (APressureCharacter* Player = Cast<APressureCharacter>(Victim))
		{
			Player->ServerLaunch(Knock);
		}
	}
	if (!Cut.IsEmpty())
	{
		ServerAddOnslaught();
	}
}

void UPressureArsenalComponent::MulticastWhirlwindRing_Implementation(FVector_NetQuantize Center)
{
	UWorld* World = GetWorld();
	if (!World || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	WhirlSpinStop = World->GetTimeSeconds() - WhirlSpinStart; // the body comes round out of its spin
	constexpr int32 Segments = 28;
	const FLinearColor Red(1.f, 0.25f, 0.2f);
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A = UE_TWO_PI * i / Segments, B = UE_TWO_PI * (i + 1) / Segments;
		const FVector From = FVector(Center) + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * G::WhirlwindRadius;
		const FVector To = FVector(Center) + FVector(FMath::Cos(B), FMath::Sin(B), 0.f) * G::WhirlwindRadius;
		APressureTracer::Spawn(World, From, To, Red, 5.f, 0.35f);
	}
}
