// PRESSURE - V, the basic melee attack (rules in PressureMelee.h). The owner shows the punch on the press; the server decides
// what it hits (UPressureArsenalComponent::ServerSwing) and everyone else sees it through MulticastFired.

#include "Weapons/PressureArsenalComponent.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "PressureCameraManager.h"
#include "PressureCharacter.h"
#include "PressureShake.h"
#include "Sound/SoundBase.h"
#include "Weapons/PressureMelee.h"

void UPressureArsenalComponent::MeleePressed()
{
	APressureCharacter* Owner = Character();
	// The whirlwind has both hands on the sword, a mantle has them on the ledge.
	if (!Owner || !GetWorld() || Owner->IsDead() || bWhirling || Owner->IsMantleArmsPlaying())
	{
		return;
	}
	const int32 I = static_cast<int32>(EPressureWeapon::Melee);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextShot[I])
	{
		return;
	}
	NextShot[I] = Now + FPressureArsenalRules::Spec(EPressureWeapon::Melee).Interval;
	CancelInspect();
	ShowMelee();
	ServerFire(Owner->GetControlRotation().Vector(), EPressureWeapon::Melee, 0);
}

void UPressureArsenalComponent::ShowMelee()
{
	const APressureCharacter* Owner = Character();
	if (!Owner || !GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	MeleeStart = GetWorld()->GetTimeSeconds();
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Throw")))
	{
		constexpr float Pitch = 0.85f;
		if (Owner->IsLocallyControlled()) { UGameplayStatics::PlaySound2D(this, Sound, 0.7f, Pitch); }
		else { UGameplayStatics::PlaySoundAtLocation(this, Sound, Owner->GetActorLocation(), 0.6f, Pitch); }
	}
}

void UPressureArsenalComponent::MulticastMeleeLanded_Implementation(FVector_NetQuantize Point)
{
	if (!GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	APressureCameraManager::ShakePawn(GetOwner(), FPressureShakeRules::ContactTrauma);
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Heavy")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FVector(Point), 0.8f, 1.5f);
	}
}

float UPressureArsenalComponent::GetMeleeReady() const
{
	const float Interval = FPressureArsenalRules::Spec(EPressureWeapon::Melee).Interval;
	return GetWorld() ? 1.f - FMath::Clamp((NextShot[static_cast<int32>(EPressureWeapon::Melee)] - GetWorld()->GetTimeSeconds()) / Interval, 0.f, 1.f) : 1.f;
}
