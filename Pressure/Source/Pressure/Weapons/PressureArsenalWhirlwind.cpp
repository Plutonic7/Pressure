// PRESSURE - the greatsword's whirlwind (alt fire, after Vendetta's Whirlwind Dash; 2026-12-21): UPressureArsenalComponent
// methods. The stab and push off are in PressureArsenalGreatsword.cpp. Numbers: Weapons/PressureGreatsword.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PressureCharacter.h"
#include "PressureTracer.h"
#include "TimerManager.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureTarget.h"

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
		if (Scale <= 0.f)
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
	Owner->StartAbilityCamera(G::WhirlwindTime + 0.3f);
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
	WhirlwindCut.Reset();

	const FVector Origin = Owner->GetActorLocation();
	FVector End = Origin + RushDir * G::WhirlwindDistance;
	// Only the level stops the rush: enemies and dummies are cut through, not a wall.
	FCollisionQueryParams WallParams(SCENE_QUERY_STAT(PressureWhirlwindWall), false, Owner);
	for (TActorIterator<APressureTarget> It(World); It; ++It) { WallParams.AddIgnoredActor(*It); }
	for (TActorIterator<APressureCharacter> It(World); It; ++It) { WallParams.AddIgnoredActor(*It); }
	FHitResult Wall;
	if (World->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, WallParams))
	{
		MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, EPressureWeapon::Greatsword);
		End = Wall.ImpactPoint - RushDir * 60.f;
	}
	const float Distance = FMath::Max(0.f, FVector::DotProduct(End - Origin, RushDir));
	End = Origin + RushDir * Distance;

	WhirlwindFrom = Origin;
	WhirlwindDirection = RushDir;
	WhirlwindStart = Now;

	MulticastGreatswordMove(G::WhirlwindMove);

	// The slash, drawn as a ring around where the rush ends (chest height). Not tracers: those start at the blade, and from
	// your own view twelve of them fanned across the whole screen (seen in play, 2026-12-21).
	MulticastWhirlwindRing(FVector_NetQuantize(End + FVector(0.f, 0.f, 40.f)));

	const float Speed = Distance / G::WhirlwindTime;
	if (Distance > 1.f)
	{
		// Keep your own Z; the tick refreshes the flat speed so ground friction does not cut the rush short.
		FVector LaunchVel = RushDir * Speed;
		LaunchVel.Z = Owner->GetVelocity().Z;
		Owner->ServerLaunch(LaunchVel, G::WhirlwindTime + 0.05f);
	}

	// Cut anyone already in reach before the first tick (e.g. against a wall with nowhere to rush).
	CutWhirlwind(Owner, World, WhirlwindFrom, Origin, RushDir, WhirlwindCut);

	World->GetTimerManager().SetTimer(WhirlwindTimer, FTimerDelegate::CreateWeakLambda(this,
		[this, Speed, Distance]
		{
			APressureCharacter* Who = Character();
			UWorld* W = GetWorld();
			if (!Who || !W || Who->IsDead() || Current != EPressureWeapon::Greatsword)
			{
				if (W) { W->GetTimerManager().ClearTimer(WhirlwindTimer); }
				if (Who && !Who->IsDead() && Distance > 1.f)
				{
					const float Z = Who->GetVelocity().Z;
					Who->ServerLaunch(FVector(0.f, 0.f, FMath::Abs(Z) > 1.f ? Z : 1.f)); // a zero launch is ignored by the engine
				}
				return;
			}
			const float T = W->GetTimeSeconds() - WhirlwindStart;
			CutWhirlwind(Who, W, WhirlwindFrom, Who->GetActorLocation(), WhirlwindDirection, WhirlwindCut);
			if (T >= G::WhirlwindTime)
			{
				W->GetTimerManager().ClearTimer(WhirlwindTimer);
				if (Distance > 1.f)
				{
					const float Z = Who->GetVelocity().Z;
					Who->ServerLaunch(FVector(0.f, 0.f, FMath::Abs(Z) > 1.f ? Z : 1.f)); // a zero launch is ignored by the engine
				}
				return;
			}
			if (Distance > 1.f)
			{
				FVector Hold = WhirlwindDirection * Speed;
				Hold.Z = Who->GetVelocity().Z;
				Who->ServerLaunch(Hold, FMath::Max(0.05f, G::WhirlwindTime - T + 0.05f));
			}
		}), 0.05f, true);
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
		APressureTracer::Spawn(World, From, To, Red, 5.f, G::WhirlwindTime + 0.2f);
	}
}
