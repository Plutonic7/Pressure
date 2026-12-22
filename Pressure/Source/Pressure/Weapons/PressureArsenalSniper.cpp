// PRESSURE - the sniper rifle's scope (2026-12-20): UPressureArsenalComponent methods. Rules in PressureSniper.h; the zoom is applied
// in APressureCharacter::Tick, the lens overlay in APressureHUD::DrawScope, and the scoped shot is judged in ServerHitscan.
#include "Weapons/PressureArsenalComponent.h"
#include "Engine/World.h"
#include "PressureCharacter.h"
#include "Weapons/PressureSniper.h"

void UPressureArsenalComponent::AltFireReleased()
{
	// The greatsword's whirlwind stops when you let go.
	if (bWhirlHeld)
	{
		bWhirlHeld = false;
		if (APressureCharacter* Owner = Character()) { Owner->EndAbilityCameraIn(FPressureGreatswordRules::SpinFinishTime + 0.15f); }
		ServerStopWhirlwind();
	}
	if (bScopeUp)
	{
		SetScope(false);
	}
}

float UPressureArsenalComponent::GetScopeAlpha() const
{
	const UWorld* World = GetWorld();
	if (!bScopeUp || !World || Switch.Weapon != EPressureWeapon::SniperRifle)
	{
		return 0.f;
	}
	return FPressureSniperRules::ScopeAlpha(World->GetTimeSeconds() - ScopeUpAt);
}

void UPressureArsenalComponent::SetScope(bool bUp)
{
	const UWorld* World = GetWorld();
	if (!World || bScopeUp == bUp)
	{
		return;
	}
	if (bUp)
	{
		CancelInspect();
	}
	bScopeUp = bUp;
	ScopeUpAt = World->GetTimeSeconds();
	ServerSetScope(bUp);
}

void UPressureArsenalComponent::ServerSetScope_Implementation(bool bUp)
{
	bServerScopeUp = bUp && Current == EPressureWeapon::SniperRifle;
	ServerScopeUpAt = GetWorld()->GetTimeSeconds();
}
