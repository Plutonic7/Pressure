// PRESSURE - the greatsword's moves on UPressureArsenalComponent (split out 2026-12-21): the stab (the third attack of its
// string; the two slashes before it are ordinary swings, ServerSwing) and the super jump after the dash. The whirlwind (alt fire) is in
// PressureArsenalWhirlwind.cpp. Numbers: Weapons/PressureGreatsword.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "TimerManager.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureTarget.h"

using G = FPressureGreatswordRules;

// Carries you Distance along Velocity at its speed: a launch on the ground lands at once and friction eats it, so it is
// re-sent every 0.05 s, slowing on the last step so you end where you should (found in play on 2026-12-21: a stab at a
// dummy 7 m away, timed instead of measured, stopped 2.6 m short). bFlat keeps your own Z (a dash slid along the floor).
// bStop: stand still at the end (the stab in someone); otherwise the caller takes over (the miss's drain).
void UPressureArsenalComponent::HoldDash(const FVector& Velocity, float Distance, bool bFlat, bool bStop)
{
	UWorld* World = GetWorld();
	APressureCharacter* Owner = Character();
	if (!World || !Owner || Distance <= 0.f || Velocity.IsNearlyZero())
	{
		return;
	}
	CarryDir = Velocity;
	CarryFrom = Owner->GetActorLocation();
	CarryDistance = Distance;
	CarryStart = World->GetTimeSeconds();
	CarryDrain = 2.f * Distance / Velocity.Size() + 0.2f; // give up after twice the time it should take
	bCarryFlat = bFlat;
	bCarryStop = bStop;
	World->GetTimerManager().SetTimer(DashCarryTimer, FTimerDelegate::CreateWeakLambda(this, [this]
		{
			APressureCharacter* Who = Character();
			if (!Who || Who->IsDead())
			{
				GetWorld()->GetTimerManager().ClearTimer(DashCarryTimer);
				return;
			}
			const FVector Unit = CarryDir.GetSafeNormal();
			const float Left = CarryDistance - FVector::DotProduct(Who->GetActorLocation() - CarryFrom, Unit);
			if (Left <= 5.f || GetWorld()->GetTimeSeconds() - CarryStart >= CarryDrain)
			{
				GetWorld()->GetTimerManager().ClearTimer(DashCarryTimer);
				if (bCarryStop)
				{
					const float Z = bCarryFlat ? Who->GetVelocity().Z : 0.f;
					Who->ServerLaunch(FVector(0.f, 0.f, FMath::Abs(Z) > 1.f ? Z : 1.f)); // a zero launch is ignored by the engine
				}
				return;
			}
			FVector Hold = Unit * FMath::Min(CarryDir.Size(), Left / 0.05f); // the last step lands on the spot
			if (bCarryFlat) { Hold.Z = Who->GetVelocity().Z; }
			Who->ServerLaunch(Hold, 0.15f);
		}), 0.05f, true);
}

void UPressureArsenalComponent::ServerDash(const FVector& Origin, const FVector& Dir, EPressureWeapon W)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}
	// Clear anything left over from a previous stab or miss.
	FTimerManager& Timers = World->GetTimerManager();
	Timers.ClearTimer(DashTimer);
	Timers.ClearTimer(DashStuckTimer);
	Timers.ClearTimer(DashCarryTimer);

	// The dash goes the way you look (pitch included). On the ground a stab aimed down slides along the floor instead of
	// into it; the blade still sweeps along the aim.
	const bool bSlide = Dir.Z < 0.f && Owner->GetCharacterMovement()->IsMovingOnGround() && !G::Flat(Dir).IsNearlyZero();
	const FVector MoveDir = bSlide ? G::Flat(Dir) : Dir;
	// It stops short of a wall.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureDash), false, GetOwner());
	FVector End = Origin + MoveDir * G::StabRange;
	FHitResult Wall;
	// Only the level stops the dash: enemies, dummies and their bodies are not walls.
	FCollisionQueryParams WallParams = Params;
	for (TActorIterator<APressureTarget> It(World); It; ++It) { WallParams.AddIgnoredActor(*It); }
	for (TActorIterator<APressureCharacter> It(World); It; ++It) { WallParams.AddIgnoredActor(*It); }
	if (World->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, WallParams))
	{
		MulticastWallHit(Wall.ImpactPoint, Wall.ImpactNormal, W);
		End = Origin + MoveDir * FMath::Max(0.f, Wall.Distance - 60.f);
	}
	const float Distance = FMath::Max(0.f, FVector::Dist(Origin, End));

	// A point, not a cut: only the first living enemy along the path is stabbed.
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Origin, Origin + Dir * Distance, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(G::StabRadius), Params);
	AActor* Victim = nullptr;
	FHitResult StabHit;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Candidate = Hit.GetActor();
		if (Candidate && PressureCombat::IsEnemy(Owner, Candidate) && PressureCombat::IsAlive(Candidate))
		{
			Victim = Candidate;
			StabHit = Hit;
			break;
		}
	}
	if (Victim)
	{
		FPressureStrike Strike;
		Strike.Victim = Victim;
		Strike.Attack = W;
		Strike.SourceRank = Owner->GetCombo()->GetRank();
		Strike.Point = StabHit.ImpactPoint.IsZero() ? Victim->GetActorLocation() : FVector(StabHit.ImpactPoint);
		Strike.Dir = Dir;
		Strike.bCountHit = true;
		Owner->GetCombo()->ServerStrike(Strike);

		// Stop StabStopShort before their centre (along the way you move) and hold there, blade in them; no tearing on, no drain.
		const float Along = FVector::DotProduct(Victim->GetActorLocation() - Origin, MoveDir);
		const float StopAt = FMath::Clamp(Along - G::StabStopShort, 0.f, Distance);
		const float Speed = G::StabRange / G::StabTime;
		const float TimeToHit = StopAt > 10.f ? StopAt / Speed : 0.f;
		const float Now = World->GetTimeSeconds();
		if (TimeToHit > 0.f)
		{
			Owner->ServerLaunch(MoveDir * Speed, TimeToHit + 0.15f);
			HoldDash(MoveDir * Speed, StopAt, bSlide, true); // carries you there and stops you, blade in them
			Timers.SetTimer(DashTimer, FTimerDelegate::CreateWeakLambda(this, [this]
				{
					APressureCharacter* Me = Character();
					if (!Me || Me->IsDead() || !GetWorld())
					{
						return;
					}
					ServerSuperJumpUntil = GetWorld()->GetTimeSeconds() + G::SuperJumpWindow + 0.3f;
					ClientSuperJumpWindow(G::SuperJumpWindow); // press jump now for the super jump
				}), TimeToHit, false);
		}
		else
		{
			ServerSuperJumpUntil = Now + G::SuperJumpWindow + 0.3f;
			ClientSuperJumpWindow(G::SuperJumpWindow);
		}
		MulticastTracers(W, { FVector_NetQuantize(Origin + MoveDir * FMath::Clamp(Along, 0.f, Distance)) });
		return;
	}

	if (Distance < 100.f)
	{
		return; // nowhere to go
	}
	// Miss: fly the full distance, then drain the speed away and open the super jump window.
	const float Speed = Distance / G::StabTime;
	const float Drain = FMath::Min(G::DrainTime, 3.f * G::DrainMaxDistance / Speed); // v = Speed * (1 - t/Drain)^2 travels Speed * Drain / 3
	Owner->ServerLaunch(MoveDir * Speed, G::StabTime + Drain + 0.15f);
	HoldDash(MoveDir * Speed, Distance, bSlide, false); // the drain below takes over at StabTime
	Timers.SetTimer(DashTimer, FTimerDelegate::CreateWeakLambda(this,
		[this, MoveDir, Speed, Drain]
		{
			if (!Character() || !GetWorld())
			{
				return;
			}
			ServerSuperJumpUntil = GetWorld()->GetTimeSeconds() + G::SuperJumpWindow + 0.3f;
			CarryDir = MoveDir; // the drain (below) uses CarryDir as a direction, replacing the hold
			CarrySpeed = Speed;
			CarryDrain = Drain;
			CarryStart = GetWorld()->GetTimeSeconds();
			ClientSuperJumpWindow(G::SuperJumpWindow); // press jump now for the super jump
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
		}), G::StabTime, false);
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
	Me->ServerLaunch(Flat + FVector::UpVector * G::SuperJumpSpeed);
}
