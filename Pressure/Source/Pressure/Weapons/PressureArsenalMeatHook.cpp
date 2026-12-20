// PRESSURE - the meat hook (the chain hook's alt fire since 2026-12-20; it was the super shotgun's): right click picks the enemy nearest the crosshair, the owner starts the pull
// at once and the server checks it. The pull itself is in PressureMovementMeatHook.cpp, the rules in PressureMeatHook.h.

#include "PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PressureCharacter.h"
#include "PressureHUD.h"
#include "PressureMovementComponent.h"
#include "Weapons/PressureMeatHook.h"

AActor* UPressureArsenalComponent::FindMeatHookTarget() const
{
	const APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead())
	{
		return nullptr;
	}
	return PressureCombat::AimedEnemy(Owner, Owner->GetPawnViewLocation(), Owner->GetControlRotation().Vector(),
		FPressureMeatHookRules::LockDegrees, FPressureMeatHookRules::Range);
}

void UPressureArsenalComponent::FireMeatHook()
{
	APressureCharacter* Owner = Character();
	UPressureMovementComponent* Move = Owner ? Owner->GetPressureMovement() : nullptr;
	if (!Move || Owner->IsStaggered() || Move->IsMeatHooked() || Move->GetMeatHookCooldownRemaining() > 0.f)
	{
		return;
	}
	AActor* Target = FindMeatHookTarget();
	if (!Target)
	{
		// Say why nothing happened, as the grapple does: otherwise a miss looks like a broken key.
		const APlayerController* PC = Cast<APlayerController>(Owner->GetController());
		if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr)
		{
			HUD->ShowNotice(TEXT("NOTHING TO HOOK"));
		}
		return;
	}
	CancelInspect();
	Move->StartMeatHook(Target); // predicted: the pull starts on this move, not a round trip later
	ServerMeatHook(Target);
}

void UPressureArsenalComponent::ServerMeatHook_Implementation(AActor* Target)
{
	APressureCharacter* Owner = Character();
	UPressureMovementComponent* Move = Owner ? Owner->GetPressureMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	if (Move->IsMeatHooked() && Move->GetMeatHookTarget() == Target)
	{
		return; // a listen server's own player: already started on the click
	}
	const FVector Eye = Owner->GetPawnViewLocation();
	// The owner saw the target a moment ago, so a little extra reach and cooldown slack covers latency.
	const bool bAllowed = Target && !Owner->IsDead() && !Owner->IsStaggered() && Current == EPressureWeapon::ChainHook
		&& Move->GetMeatHookCooldownRemaining() <= FPressureMeatHookRules::ServerCooldownSlack
		&& PressureCombat::IsEnemy(Owner, Target) && PressureCombat::IsAlive(Target)
		&& FVector::Dist(Eye, UPressureMovementComponent::MeatHookPoint(Target)) <= FPressureMeatHookRules::Range * 1.15f
		&& PressureCombat::CanSee(GetWorld(), Eye, Target);
	if (!bAllowed)
	{
		if (Owner->IsLocallyControlled())
		{
			Move->RefuseMeatHook(Target);
		}
		else
		{
			ClientMeatHookRefused(Target);
		}
		return;
	}
	Move->StartMeatHook(Target);
}

void UPressureArsenalComponent::ClientMeatHookRefused_Implementation(AActor* Target)
{
	if (const APressureCharacter* Owner = Character())
	{
		Owner->GetPressureMovement()->RefuseMeatHook(Target);
	}
}
