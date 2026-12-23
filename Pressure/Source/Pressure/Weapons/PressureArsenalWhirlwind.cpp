// PRESSURE - the greatsword's whirlwind (alt fire, after Vendetta's Whirlwind Dash; 2026-12-21): UPressureArsenalComponent
// methods. A flat rush, then you spin where you steer until you let go or the time is up, cutting everyone you pass once. The
// body and sword turn with it (UpdateBodyPose, TickComponent). The string is in PressureArsenalGreatsword.cpp.
// Numbers: Weapons/PressureGreatsword.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureTracer.h"
#include "TimerManager.h"
#include "Weapons/PressureGreatsword.h"

using G = FPressureGreatswordRules;

// Cut every living enemy within G::WhirlwindRadius of [From, To] that this whirlwind has not already hit.
static void CutWhirlwind(APressureCharacter* Who, UWorld* World, const FVector& From, const FVector& To,
	const FVector& RushDir, TArray<TWeakObjectPtr<AActor>>& Cut)
{
	// A sphere around the midpoint large enough to enclose the whole swept capsule catches every candidate in one query.
	const FVector Mid = (From + To) * 0.5f;
	const float HalfLen = FVector::Dist(From, To) * 0.5f;
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureWhirlwind), false, Who);
	World->OverlapMultiByObjectType(Overlaps, Mid, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(HalfLen + G::WhirlwindRadius), Params);
	UPressureComboComponent* Combo = Who->GetCombo();
	const int32 Rank = Combo ? Combo->GetRank() : 0;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Cut.Contains(TWeakObjectPtr<AActor>(Victim))
			|| !PressureCombat::IsEnemy(Who, Victim) || !PressureCombat::IsAlive(Victim))
		{
			continue;
		}
		const FVector VictimLoc = Victim->GetActorLocation();
		const float Dist = FMath::PointDistToSegment(VictimLoc, From, To);
		const float Scale = G::WhirlwindDamageScale(Dist);
		if (Scale <= 0.f || !PressureCombat::CanSee(World, Who->GetPawnViewLocation(), Victim)) // not through a wall
		{
			continue;
		}
		const bool bFirst = Cut.Num() == 0; // only the first victim counts as a sequence hit
		Cut.Add(Victim);
		const FVector Nearest = FMath::ClosestPointOnSegment(VictimLoc, From, To);
		FVector OutDir = G::Flat(VictimLoc - Nearest);
		if (OutDir.IsNearlyZero())
		{
			OutDir = RushDir;
		}
		if (Combo)
		{
			FPressureStrike Strike;
			Strike.Victim = Victim;
			Strike.Attack = EPressureWeapon::Greatsword;
			Strike.SourceRank = Rank;
			Strike.Point = VictimLoc;
			Strike.Dir = OutDir;
			Strike.DamageScale = Scale;
			Strike.bCountHit = bFirst;
			Combo->ServerStrike(Strike);
		}
		// Dummies (APressureTarget) are cut but cannot be moved.
		if (APressureCharacter* VictimChar = Cast<APressureCharacter>(Victim))
		{
			VictimChar->ServerLaunch(G::WhirlwindKnockVelocity(VictimLoc, From, To));
		}
	}
}

float UPressureArsenalComponent::GetWhirlwindCooldown() const
{
	if (!GetWorld() || G::WhirlwindCooldown <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp((NextWhirlwind - GetWorld()->GetTimeSeconds()) / G::WhirlwindCooldown, 0.f, 1.f);
}

bool UPressureArsenalComponent::GetWhirlwindSpin(float& OutDegrees) const
{
	const float Since = GetWorld() ? GetWorld()->GetTimeSeconds() - WhirlSpinStart : 100.f;
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	OutDegrees = Settings && Settings->bReduceMotion ? 0.f : G::WhirlwindSpin(Since, WhirlSpinStop);
	return Switch.Weapon == EPressureWeapon::Greatsword && Since < WhirlSpinStop + G::SpinFinishTime;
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
	CancelInspect();
	// You see yourself spin from behind while it lasts, as Vendetta's camera pulls out for hers (Quinn 2026-12-21).
	bWhirlHeld = true;
	Owner->StartAbilityCamera(G::WhirlwindMaxTime + G::SpinFinishTime + 0.3f);
	ServerWhirlwind(Owner->GetControlRotation().Vector());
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
	World->GetTimerManager().ClearTimer(WhirlwindTimer);
	World->GetTimerManager().ClearTimer(SwordTimer); // it cuts a swing or a stab short
	WhirlwindCut.Reset();

	const FVector Origin = Owner->GetActorLocation();
	FHitResult Wall;
	const float Distance = RushRoom(RushDir, G::WhirlwindDistance, Wall); // only the level stops the rush: enemies are cut through
	if (Wall.bBlockingHit) { MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, EPressureWeapon::Greatsword); }

	WhirlwindFrom = Origin;
	WhirlwindDirection = RushDir;
	WhirlwindStart = Now;

	MulticastGreatswordMove(G::WhirlwindMove);

	WhirlwindSpeed = Distance > 1.f ? Distance / G::WhirlwindTime : 0.f;
	bWhirlRushing = Distance > 1.f;
	NextWhirlwindRing = G::WhirlwindTime;
	if (bWhirlRushing)
	{
		// Keep your own Z; the tick refreshes the flat speed so ground friction does not cut the rush short.
		FVector LaunchVel = RushDir * WhirlwindSpeed;
		LaunchVel.Z = Owner->GetVelocity().Z;
		Owner->ServerLaunch(LaunchVel, G::WhirlwindTime + 0.05f);
	}

	// Cut anyone already in reach before the first tick (e.g. against a wall with nowhere to rush).
	CutWhirlwind(Owner, World, Origin, Origin, RushDir, WhirlwindCut);

	// The rush, then you spin where you steer until you let go (ServerStopWhirlwind) or the time is up. The slash is drawn
	// as a ring, not tracers: those start at the blade, and from your own view twelve of them fanned across the whole
	// screen (seen in play, 2026-12-21).
	World->GetTimerManager().SetTimer(WhirlwindTimer, FTimerDelegate::CreateWeakLambda(this, [this]
		{
			APressureCharacter* Who = Character();
			UWorld* W = GetWorld();
			const float T = W ? W->GetTimeSeconds() - WhirlwindStart : 0.f;
			if (!Who || !W || Who->IsDead() || Current != EPressureWeapon::Greatsword || G::IsWhirlwindOver(T, true))
			{
				EndWhirlwind();
				return;
			}
			const FVector Here = Who->GetActorLocation();
			CutWhirlwind(Who, W, WhirlwindFrom, Here, WhirlwindDirection, WhirlwindCut);
			WhirlwindFrom = Here; // each step cuts around the ground covered since the last
			if (T >= NextWhirlwindRing)
			{
				NextWhirlwindRing += G::WhirlwindRingEvery;
				MulticastWhirlwindRing(FVector_NetQuantize(Here + FVector(0.f, 0.f, 40.f)));
			}
			if (bWhirlRushing && T >= G::WhirlwindTime)
			{
				StopWhirlwindRush();
			}
			else if (bWhirlRushing)
			{
				FVector Hold = WhirlwindDirection * WhirlwindSpeed;
				Hold.Z = Who->GetVelocity().Z;
				Who->ServerLaunch(Hold, FMath::Max(0.05f, G::WhirlwindTime - T + 0.05f));
			}
		}), 0.05f, true);
}

void UPressureArsenalComponent::StopWhirlwindRush()
{
	APressureCharacter* Who = Character();
	if (bWhirlRushing && Who && !Who->IsDead())
	{
		const float Z = Who->GetVelocity().Z;
		Who->ServerLaunch(FVector(0.f, 0.f, FMath::Abs(Z) > 1.f ? Z : 1.f)); // a zero launch is ignored by the engine
	}
	bWhirlRushing = false;
}

void UPressureArsenalComponent::EndWhirlwind()
{
	UWorld* World = GetWorld();
	if (!World || !World->GetTimerManager().IsTimerActive(WhirlwindTimer))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(WhirlwindTimer);
	StopWhirlwindRush();
	ServerNextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = World->GetTimeSeconds() + G::SpinFinishTime;
	const APressureCharacter* Who = Character();
	if (Who && NextWhirlwindRing <= G::WhirlwindTime) // let go before the first ring: still show the slash
	{
		MulticastWhirlwindRing(FVector_NetQuantize(Who->GetActorLocation() + FVector(0.f, 0.f, 40.f)));
	}
	MulticastWhirlwindEnd();
}

void UPressureArsenalComponent::ServerStopWhirlwind_Implementation()
{
	EndWhirlwind();
}

void UPressureArsenalComponent::MulticastWhirlwindEnd_Implementation()
{
	bWhirling = false;
	const UWorld* World = GetWorld();
	WhirlSpinStop = FMath::Min(WhirlSpinStop, World->GetTimeSeconds() - WhirlSpinStart); // the body comes round out of its spin
	if (FireVariant == G::WhirlwindMove)
	{
		// Jump to the end of the motion, so the blade comes back to rest.
		FireSwingStart = World->GetTimeSeconds() - 0.85f * FPressureArsenalRules::FireSwingTime(EPressureWeapon::Greatsword, G::WhirlwindMove);
	}
	APressureCharacter* Owner = Character();
	if (Owner && Owner->IsLocallyControlled())
	{
		bWhirlHeld = false;
		Owner->EndAbilityCameraIn(G::SpinFinishTime + 0.15f);
		NextShot[static_cast<int32>(EPressureWeapon::Greatsword)] = World->GetTimeSeconds() + G::SpinFinishTime; // swing once you face forward
	}
}

void UPressureArsenalComponent::MulticastWhirlwindRing_Implementation(FVector_NetQuantize Center)
{
	UWorld* World = GetWorld();
	if (!World || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	constexpr int32 Segments = 20;
	const FLinearColor Red(1.f, 0.25f, 0.2f); // the greatsword's slash colour (MulticastTracers)
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A = UE_TWO_PI * i / Segments, B = UE_TWO_PI * (i + 1) / Segments;
		const FVector From = FVector(Center) + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * G::WhirlwindRadius;
		const FVector To = FVector(Center) + FVector(FMath::Cos(B), FMath::Sin(B), 0.f) * G::WhirlwindRadius;
		APressureTracer::Spawn(World, From, To, Red, 5.f, G::WhirlwindRingEvery + 0.2f);
	}
}
