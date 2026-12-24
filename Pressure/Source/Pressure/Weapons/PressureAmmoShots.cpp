// PRESSURE - "PressureWeaponShots 10": photographs the ammo display by the crosshair (PressureHUDAmmo.h) in each of its states, with
// the numbers behind each picture in the log ("WEAPONSHOTS ammo"), then quits. Run it at 16:9 and 21:9. Host only, for testing.
#include "PressureCharacter.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "PressureGameUserSettings.h"
#include "PressureMovementComponent.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureChainHookComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPressureAmmoShots, Display, All);

void APressureCharacter::PressureAmmoShots()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!PC || !Settings || !HasAuthority())
	{
		return;
	}
	int32 ViewX = 0, ViewY = 0;
	PC->GetViewportSize(ViewX, ViewY);
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("WeaponShots"));
	const FString Suffix = FString::Printf(TEXT("_%dx%d.png"), ViewX, ViewY);
	auto At = [this](float Seconds, TFunction<void()> Step)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, MoveTemp(Step)), Seconds, false);
	};
	auto Shot = [this, Folder, Suffix](const TCHAR* Name)
	{
		const EPressureWeapon W = Arsenal->GetCurrent();
		UE_LOG(LogPressureAmmoShots, Display, TEXT("WEAPONSHOTS ammo %s: %s, charges %d/%d, cooldown left %.2f, grapple %.1f s, chain hook ready %.2f, meat hook %.1f s, scope %.2f, dead %d"), Name,
			FPressureArsenalRules::Spec(W).Name, Arsenal->GetCharges().Get(W), FPressureArsenalRules::Spec(W).MaxCharges, Arsenal->GetCooldownLeft(W),
			GetPressureMovement()->GetGrappleCooldownRemaining(), GetChainHook()->GetReadyAlpha(), GetPressureMovement()->GetMeatHookCooldownRemaining(), Arsenal->GetScopeAlpha(), IsDead());
		FScreenshotRequest::RequestScreenshot(Folder / (FString(TEXT("ammo_")) + Name + Suffix), true, false); // with the HUD
	};
	auto Click = [this]
	{
		Arsenal->FirePressed();
		FTimerHandle Release;
		GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(this, [this] { Arsenal->FireReleased(); }), 0.15f, false);
	};
	auto Pitch = [this, PC](float Degrees) { PC->SetControlRotation(FRotator(Degrees, GetControlRotation().Yaw, 0.f)); };
	auto Crosshair = [Settings](EPressureCrosshairStyle Style, float Length, float Thickness, float Gap)
	{
		Settings->CrosshairStyle = static_cast<int32>(Style);
		Settings->CrosshairSize = Length;
		Settings->CrosshairThickness = Thickness;
		Settings->CrosshairGap = Gap;
	};
	// Put back at the end: nothing here is saved.
	const int32 OldStyle = Settings->CrosshairStyle;
	const float OldLength = Settings->CrosshairSize, OldThickness = Settings->CrosshairThickness, OldGap = Settings->CrosshairGap;
	const bool bOldShow = Settings->bShowAmmo;

	At(1.5f, [this, Settings]
	{
		Settings->bShowAmmo = true;
		const EPressureWeapon Kit[FPressureArsenalRules::NumSlots] = { EPressureWeapon::AssaultRifle, EPressureWeapon::RocketArm, EPressureWeapon::Railcannon, EPressureWeapon::ChainHook,
			EPressureWeapon::Grapple, EPressureWeapon::SniperRifle, EPressureWeapon::LightningGun };
		Arsenal->ServerSetSlots(Kit);
		Arsenal->RequestSlot(0);
	});
	// Unlimited: held, firing, and over the brightest and darkest views.
	At(2.6f, [Shot, Pitch] { Pitch(0.f); Shot(TEXT("rifle_held")); });
	At(2.8f, [this] { Arsenal->FirePressed(); });
	At(3.2f, [Shot] { Shot(TEXT("rifle_firing")); });
	At(3.5f, [this] { Arsenal->FireReleased(); });
	At(3.8f, [Pitch] { Pitch(75.f); });
	At(4.f, [Shot] { Shot(TEXT("rifle_looking_up")); });
	At(4.2f, [Pitch] { Pitch(-75.f); });
	At(4.4f, [Shot] { Shot(TEXT("rifle_looking_down")); });
	// A long cooldown: a third gone, then the crosshair at its largest, then the glint.
	At(4.6f, [this, Pitch] { Pitch(10.f); Arsenal->RequestSlot(1); });
	At(5.6f, [Click] { Click(); });
	At(6.3f, [Shot] { Shot(TEXT("rocket_cooling")); });
	At(6.6f, [Crosshair] { Crosshair(EPressureCrosshairStyle::Cross, 40.f, 10.f, 30.f); });
	At(6.7f, [Shot] { Shot(TEXT("rocket_big_cross")); });
	At(6.9f, [Crosshair] { Crosshair(EPressureCrosshairStyle::Circle, 40.f, 10.f, 30.f); });
	At(7.f, [Shot] { Shot(TEXT("rocket_big_circle")); });
	At(7.2f, [Crosshair, OldStyle, OldLength, OldThickness, OldGap] { Crosshair(static_cast<EPressureCrosshairStyle>(OldStyle), OldLength, OldThickness, OldGap); });
	At(7.72f, [Shot] { Shot(TEXT("rocket_ready_glint")); });
	// Limited: one charge, none, and one back.
	At(8.f, [this] { Arsenal->RequestSlot(2); });
	At(9.2f, [Shot] { Shot(TEXT("railcannon_1")); });
	At(9.4f, [Click] { Click(); });
	At(10.4f, [Shot] { Shot(TEXT("railcannon_0")); });
	At(10.6f, [Pitch] { Pitch(75.f); });
	At(10.8f, [Shot] { Shot(TEXT("railcannon_0_looking_up")); });
	At(11.f, [this, Pitch] { Pitch(0.f); Arsenal->FirePressed(); Arsenal->FireReleased(); }); // an empty click
	At(18.8f, [Shot] { Shot(TEXT("railcannon_back")); });
	// The hooks: the chain hook keeps its own bars, the grapple uses the arc.
	At(19.f, [this] { Arsenal->RequestSlot(3); });
	At(20.f, [Pitch, Click] { Pitch(0.f); Click(); });
	At(23.f, [Shot] { Shot(TEXT("chainhook_recharging")); });
	At(23.2f, [this, Pitch] { Arsenal->RequestSlot(4); Pitch(-30.f); });
	At(24.f, [Shot] { Shot(TEXT("grapple_in_range")); });
	At(24.2f, [this] { Arsenal->FirePressed(); });
	At(24.5f, [this]
	{
		Arsenal->FireReleased();
		if (GetPressureMovement()->IsGrappling()) { Arsenal->FirePressed(); Arsenal->FireReleased(); } // toggle mode: the second click lets go
	});
	At(26.5f, [Shot] { Shot(TEXT("grapple_recharging")); });
	// Hidden: through the scope, switched off, and dead.
	At(26.7f, [this, Pitch] { Arsenal->RequestSlot(5); Pitch(0.f); });
	At(27.7f, [Shot] { Shot(TEXT("sniper_hip")); });
	At(27.9f, [this] { Arsenal->AltFirePressed(); });
	At(28.7f, [Shot] { Shot(TEXT("sniper_scoped")); });
	At(28.9f, [this, Settings] { Arsenal->AltFireReleased(); Arsenal->RequestSlot(6); Settings->bShowAmmo = false; });
	At(29.8f, [Shot] { Shot(TEXT("setting_off")); });
	At(30.f, [Settings] { Settings->bShowAmmo = true; });
	At(30.3f, [this] { PressureDamage(1000.f); });
	At(30.8f, [Shot] { Shot(TEXT("dead")); });
	At(31.3f, [PC, Settings, bOldShow] { Settings->bShowAmmo = bOldShow; UE_LOG(LogPressureAmmoShots, Display, TEXT("WEAPONSHOTS done")); PC->ConsoleCommand(TEXT("quit")); });
}
