// PRESSURE - the meat hook (the chain hook's alt fire since 2026-12-20), in the movement component so it is predicted and replayed with every move.
// The numbers and decisions are in Weapons/PressureMeatHook.h.

#include "PressureMovementComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "PressureCharacter.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureTarget.h"

namespace
{
	/** Static and moving geometry: what snaps the chain (bodies don't). */
	const FCollisionObjectQueryParams HookBlockers(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
}

FVector UPressureMovementComponent::MeatHookPoint(const AActor* Target)
{
	if (!Target)
	{
		return FVector::ZeroVector;
	}
	// Training targets stand on their origin; characters are centred on theirs.
	return Cast<APressureTarget>(Target) ? Target->GetActorLocation() + FVector(0.f, 0.f, 100.f) : Target->GetActorLocation();
}

void UPressureMovementComponent::StartMeatHook(AActor* Target)
{
	if (!Target || !CharacterOwner)
	{
		return;
	}
	RefusedHook.Reset();
	Hook.Target = Target;
	Hook.Held = 0.f;
	Hook.bJumpHeld = CharacterOwner->bPressedJump;
	LastHookEnd = EMeatHookEnd::None;
	ReleaseGrapple();   // one rope at a time
	ReleaseMonkeyBar(); // the hook pulls you off a bar
}

void UPressureMovementComponent::RefuseMeatHook(AActor* Target)
{
	RefusedHook = Target;
	if (Hook.Target.Get() == Target)
	{
		Hook.Target.Reset();
		LastHookEnd = EMeatHookEnd::TargetLost;
	}
}

void UPressureMovementComponent::EndMeatHook(EMeatHookEnd Why)
{
	if (!Hook.Target.IsValid())
	{
		return;
	}
	Hook.Target.Reset();
	Hook.Held = 0.f;
	Hook.CooldownRemaining = FPressureMeatHookRules::Cooldown;
	LastHookEnd = Why;
}

void UPressureMovementComponent::UpdateMeatHook(float DeltaSeconds)
{
	Hook.CooldownRemaining = FMath::Max(0.f, Hook.CooldownRemaining - DeltaSeconds);
	AActor* Target = Hook.Target.Get();
	if (!Target || !CharacterOwner || !UpdatedComponent)
	{
		Hook.Target.Reset(); // the target left the game
		return;
	}
	if (RefusedHook.IsValid() && RefusedHook.Get() == Target)
	{
		Hook.Target.Reset(); // a replayed move from before the server said no
		return;
	}
	Hook.Held += DeltaSeconds;

	// A jump only counts if it was pressed after the hook latched (holding jump to bunny hop shouldn't snap it at once).
	const bool bJump = CharacterOwner->bPressedJump && !Hook.bJumpHeld;
	Hook.bJumpHeld = Hook.bJumpHeld && CharacterOwner->bPressedJump;

	const APressureCharacter* Me = Cast<APressureCharacter>(CharacterOwner);
	const bool bHolding = Me && Me->GetArsenal() && Me->GetArsenal()->GetCurrent() == EPressureWeapon::ChainHook;
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector ToTarget = MeatHookPoint(Target) - Location;
	const float Distance = ToTarget.Size();
	FHitResult Blocked;
	const bool bClear = !GetWorld()->LineTraceSingleByObjectType(Blocked, Location, Location + ToTarget * FMath::Max(0.f, 1.f - 40.f / FMath::Max(Distance, 1.f)),
		HookBlockers, FCollisionQueryParams(SCENE_QUERY_STAT(PressureMeatHook), false, CharacterOwner));

	const EMeatHookEnd End = FPressureMeatHookRules::Release(PressureCombat::IsAlive(Target), bHolding, bJump, Distance, bClear, Hook.Held);
	if (End != EMeatHookEnd::None)
	{
		// Your speed is kept whichever way it ends; a jump has already added its height this tick.
		EndMeatHook(End);
		return;
	}

	// The haul: off the ground or a wall (friction would fight it), then toward the middle of their body. Air strafing
	// still works on top, so you can swing round them.
	if (!IsFalling())
	{
		SetMovementMode(MOVE_Falling);
	}
	Velocity = FPressureMeatHookRules::PullVelocity(Velocity, ToTarget, DeltaSeconds);
}
