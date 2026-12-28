// PRESSURE - player settings.

#include "PressureGameUserSettings.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "PressureCharacter.h"
#include "PressurePlayerController.h"

const FName UPressureGameUserSettings::ActionMoveForward(TEXT("MoveForward"));
const FName UPressureGameUserSettings::ActionMoveBackward(TEXT("MoveBackward"));
const FName UPressureGameUserSettings::ActionMoveLeft(TEXT("MoveLeft"));
const FName UPressureGameUserSettings::ActionMoveRight(TEXT("MoveRight"));
const FName UPressureGameUserSettings::ActionJump(TEXT("Jump"));
const FName UPressureGameUserSettings::ActionSlide(TEXT("Slide"));
const FName UPressureGameUserSettings::ActionDash(TEXT("Dash"));
const FName UPressureGameUserSettings::ActionGrapple(TEXT("Grapple"));
const FName UPressureGameUserSettings::ActionAttack(TEXT("Attack"));
const FName UPressureGameUserSettings::ActionMelee(TEXT("Melee"));
const FName UPressureGameUserSettings::ActionWeapon1(TEXT("Weapon1"));
const FName UPressureGameUserSettings::ActionWeapon2(TEXT("Weapon2"));
const FName UPressureGameUserSettings::ActionWeapon3(TEXT("Weapon3"));
const FName UPressureGameUserSettings::ActionWeapon4(TEXT("Weapon4"));
const FName UPressureGameUserSettings::ActionWeapon5(TEXT("Weapon5"));
const FName UPressureGameUserSettings::ActionWeapon6(TEXT("Weapon6"));
const FName UPressureGameUserSettings::ActionWeapon7(TEXT("Weapon7"));
const FName UPressureGameUserSettings::ActionWeaponNext(TEXT("WeaponNext"));
const FName UPressureGameUserSettings::ActionWeaponPrev(TEXT("WeaponPrev"));
const FName UPressureGameUserSettings::ActionAltFire(TEXT("AltFire"));

UPressureGameUserSettings::UPressureGameUserSettings()
{
	ResetPressureSettings();
}

UPressureGameUserSettings* UPressureGameUserSettings::Get()
{
	return GEngine ? Cast<UPressureGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UPressureGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	ResetPressureSettings();
}

void UPressureGameUserSettings::ResetPressureSettings()
{
	FieldOfView = 120.f;
	bHoldToBunnyHop = true;
	bToggleSlide = false;
	bToggleGrapple = true;
	bCameraTilt = true;
	bShowSpeedometer = true;
	bShowFPS = false;
	bReduceMotion = false;
	ScreenShake = 1.f;
	ZoomEffects = 1.f;
	bRumble = true;

	MouseSensitivity = 1.f;
	ControllerSensitivity = 1.f;
	ScopedMouseSensitivity = 1.f;
	ScopedControllerSensitivity = 1.f;
	bInvertLookY = false;
	KeyBindings.Reset();
	for (const FName& Action : GetRebindableActions())
	{
		KeyBindings.Add({Action, GetDefaultKey(Action)});
	}

	CrosshairStyle = static_cast<int32>(EPressureCrosshairStyle::Cross);
	CrosshairColorIndex = 0;
	CrosshairSize = 6.f;
	CrosshairThickness = 2.f;
	CrosshairGap = 3.f;
	CrosshairOpacity = 1.f;
	bCrosshairOutline = true;
	bShowHitMarker = true;

	MasterVolume = 0.75f;
}

const TArray<FName>& UPressureGameUserSettings::GetRebindableActions()
{
	static const TArray<FName> Actions = {
		ActionMoveForward, ActionMoveBackward, ActionMoveLeft, ActionMoveRight, ActionJump, ActionSlide, ActionDash, ActionAttack, ActionMelee, 
		ActionWeapon1, ActionWeapon2, ActionWeapon3, ActionWeapon4, ActionWeapon5, ActionWeapon6, ActionWeapon7, ActionWeaponNext, ActionWeaponPrev, ActionAltFire };
	return Actions;
}

FKey UPressureGameUserSettings::GetDefaultKey(FName Action)
{
	if (Action == ActionMoveForward)  return EKeys::W;
	if (Action == ActionMoveBackward) return EKeys::S;
	if (Action == ActionMoveLeft)     return EKeys::A;
	if (Action == ActionMoveRight)    return EKeys::D;
	if (Action == ActionJump)         return EKeys::SpaceBar;
	if (Action == ActionSlide)        return EKeys::LeftControl;
	if (Action == ActionDash)         return EKeys::LeftShift;
	if (Action == ActionGrapple)      return EKeys::Q; // Titanfall's tactical-ability key
	if (Action == ActionAttack)       return EKeys::LeftMouseButton;
	if (Action == ActionMelee)        return EKeys::V;
	if (Action == ActionWeapon1) return EKeys::One;
	if (Action == ActionWeapon2) return EKeys::Two;
	if (Action == ActionWeapon3) return EKeys::Three;
	if (Action == ActionWeapon4) return EKeys::Four;
	if (Action == ActionWeapon5) return EKeys::Five;
	if (Action == ActionWeapon6) return EKeys::Six;
	if (Action == ActionWeapon7) return EKeys::Seven;
	if (Action == ActionWeaponNext) return EKeys::MouseScrollUp;
	if (Action == ActionWeaponPrev) return EKeys::MouseScrollDown;
	if (Action == ActionAltFire)    return EKeys::RightMouseButton;
	return EKeys::Invalid;
}

FKey UPressureGameUserSettings::GetKey(FName Action) const
{
	for (const FPressureKeyBinding& Binding : KeyBindings)
	{
		if (Binding.Action == Action && Binding.Key.IsValid())
		{
			return Binding.Key;
		}
	}
	return GetDefaultKey(Action);
}

void UPressureGameUserSettings::SetKey(FName Action, FKey Key)
{
	for (FPressureKeyBinding& Binding : KeyBindings)
	{
		if (Binding.Action == Action)
		{
			Binding.Key = Key;
			return;
		}
	}
	KeyBindings.Add({Action, Key});
}

const TArray<TPair<FString, FLinearColor>>& UPressureGameUserSettings::GetCrosshairColors()
{
	static const TArray<TPair<FString, FLinearColor>> Colors = {
		{TEXT("White"),   FLinearColor::White},
		{TEXT("Green"),   FLinearColor(0.1f, 1.f, 0.2f)},
		{TEXT("Yellow"),  FLinearColor(1.f, 0.9f, 0.1f)},
		{TEXT("Cyan"),    FLinearColor(0.1f, 0.9f, 1.f)},
		{TEXT("Magenta"), FLinearColor(1.f, 0.2f, 0.9f)},
		{TEXT("Red"),     FLinearColor(1.f, 0.15f, 0.1f)},
	};
	return Colors;
}

FLinearColor UPressureGameUserSettings::GetCrosshairColor() const
{
	const auto& Colors = GetCrosshairColors();
	FLinearColor Color = Colors.IsValidIndex(CrosshairColorIndex) ? Colors[CrosshairColorIndex].Value : FLinearColor::White;
	Color.A = CrosshairOpacity;
	return Color;
}

void UPressureGameUserSettings::ApplyGameplaySettings(APlayerController* PC)
{
	if (GEngine)
	{
		if (FAudioDeviceHandle AudioDevice = GEngine->GetMainAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(MasterVolume);
		}
	}

	if (APressurePlayerController* PressurePC = Cast<APressurePlayerController>(PC))
	{
		PressurePC->RebuildKeyBindings();
	}
	if (PC)
	{
		if (APressureCharacter* Character = Cast<APressureCharacter>(PC->GetPawn()))
		{
			Character->ApplyUserSettings();
		}
	}
}

void UPressureGameUserSettings::GetLoadout(EPressureWeapon (&Out)[FPressureLoadoutRules::LoadoutSize]) const
{
	FPressureLoadoutRules::FromArray(Loadout, Out);
}

void UPressureGameUserSettings::SetLoadout(const EPressureWeapon (&In)[FPressureLoadoutRules::LoadoutSize])
{
	EPressureWeapon Clean[FPressureLoadoutRules::LoadoutSize];
	FPressureLoadoutRules::FromArray(TArray<EPressureWeapon>(In, FPressureLoadoutRules::LoadoutSize), Clean);
	Loadout = TArray<EPressureWeapon>(Clean, FPressureLoadoutRules::LoadoutSize);
	SaveSettings();
}
