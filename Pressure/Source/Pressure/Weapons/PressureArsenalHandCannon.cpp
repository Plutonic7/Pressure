// PRESSURE - the hand cannon's kick of your own view (UPressureArsenalComponent). Numbers: Weapons/PressureHandCannon.h.

#include "Weapons/PressureArsenalComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "Weapons/PressureHandCannon.h"

using H = FPressureHandCannonRules;

void UPressureArsenalComponent::StartViewKick()
{
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (GetWorld() && !(Settings && Settings->bReduceMotion))
	{
		ViewKickStart = GetWorld()->GetTimeSeconds();
		ViewKickSide = FMath::RandBool() ? 1.f : -1.f;
	}
}

// Turns the aim itself, as CS:GO's punch does, by the change since last frame, so what the kick adds it also takes back
// and your own mouse movement is left alone. The shot has already left when it starts.
void UPressureArsenalComponent::UpdateViewKick()
{
	const APressureCharacter* Owner = Character();
	APlayerController* PC = Owner ? Cast<APlayerController>(Owner->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || !GetWorld())
	{
		return;
	}
	const float Kick = Owner->IsDead() ? 0.f : H::Kick(GetWorld()->GetTimeSeconds() - ViewKickStart);
	const float Change = Kick - ViewKick;
	ViewKick = Kick;
	if (Change != 0.f && !Owner->IsDead())
	{
		FRotator Aim = PC->GetControlRotation();
		Aim.Pitch += Change * H::KickDeg;
		Aim.Yaw += Change * H::KickSideDeg * ViewKickSide;
		PC->SetControlRotation(Aim);
	}
}
