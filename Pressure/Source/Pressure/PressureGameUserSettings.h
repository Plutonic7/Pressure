// PRESSURE - player settings (saved to Saved/Config/<Platform>/GameUserSettings.ini).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "Weapons/PressureLoadout.h"
#include "PressureGameUserSettings.generated.h"

class APlayerController;

/** One rebindable action and the keyboard/mouse key bound to it. */
USTRUCT()
struct FPressureKeyBinding
{
	GENERATED_BODY()

	UPROPERTY(Config) FName Action;
	UPROPERTY(Config) FKey Key;
};

/** Crosshair shapes drawn by APressureHUD. */
UENUM()
enum class EPressureCrosshairStyle : uint8
{
	Cross,
	Dot,
	CrossAndDot,
	Circle,
	TShape,
};

/**
 *  Every option in the settings menu. Video settings (resolution, window mode, vsync, frame
 *  limit, quality) come from UGameUserSettings; everything else is added here.
 *
 *  Registered in DefaultEngine.ini via [/Script/Engine.Engine] GameUserSettingsClassName.
 *  Menu rows find the float/bool/int properties below by name, so a new setting is one
 *  UPROPERTY here plus one row in UPressureMenuWidget.
 */
UCLASS(config=GameUserSettings, configdonotcheckdefaults)
class PRESSURE_API UPressureGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UPressureGameUserSettings();

	static UPressureGameUserSettings* Get();

	// Rebindable action names (also the labels' keys in the menu).
	static const FName ActionMoveForward;
	static const FName ActionMoveBackward;
	static const FName ActionMoveLeft;
	static const FName ActionMoveRight;
	static const FName ActionJump;
	static const FName ActionSlide;
	static const FName ActionDash;
	static const FName ActionGrapple;
	static const FName ActionAttack;
	static const FName ActionMelee;
	static const FName ActionWeapon1;
	static const FName ActionWeapon2;
	static const FName ActionWeapon3;
	static const FName ActionWeapon4;
	static const FName ActionWeapon5;
	static const FName ActionWeapon6;
	static const FName ActionWeapon7;
	static const FName ActionWeaponNext;
	static const FName ActionWeaponPrev;
	static const FName ActionAltFire; // the trick cleaver's transform (2026-12-16); last, so old saves keep their order

	/** Default key for an action (used for "Reset to defaults" and missing entries). */
	static FKey GetDefaultKey(FName Action);
	/** All rebindable actions in menu order. */
	static const TArray<FName>& GetRebindableActions();

	FKey GetKey(FName Action) const;
	void SetKey(FName Action, FKey Key);

	/** Pushes the non-video settings to a local player right away (FOV, volume, key bindings). */
	void ApplyGameplaySettings(APlayerController* PC);

	/** Resets only PRESSURE's own settings (gameplay, controls, crosshair, audio). */
	void ResetPressureSettings();

	virtual void SetToDefaults() override;

	// ---- Gameplay
	UPROPERTY(Config) float FieldOfView;
	UPROPERTY(Config) bool bHoldToBunnyHop;
	UPROPERTY(Config) bool bToggleSlide;
	UPROPERTY(Config) bool bToggleGrapple; // true: press to fire and press again to let go; false: held, let go on release
	UPROPERTY(Config) bool bCameraTilt;
	UPROPERTY(Config) bool bShowSpeedometer;
	UPROPERTY(Config) bool bShowFPS;
	UPROPERTY(Config) bool bReduceMotion; // calmer combo HUD: no shake, shatter, letter build or flashing
	UPROPERTY(Config) float ScreenShake;  // 0..1: how hard the camera shakes for shots, hits and blasts (Reduce motion caps it at a quarter)
	UPROPERTY(Config) float ZoomEffects;  // 0..1: how much speed, dashes and heavy shots move the field of view (Reduce motion caps it at a quarter)
	UPROPERTY(Config) bool bRumble;       // controller rumble, following the screen shake
	/** The screen-shake scale actually used: the slider, capped by Reduce motion. */
	float GetZoomScale() const { return FMath::Clamp(ZoomEffects, 0.f, 1.f) * (bReduceMotion ? 0.25f : 1.f); }
	float GetShakeScale() const { return FMath::Clamp(ScreenShake, 0.f, 1.f) * (bReduceMotion ? 0.25f : 1.f); }

	// ---- Loadout (2026-12-11): seven weapons in slot order (FPressureLoadoutRules::Choices). Empty = the default; 4 = a save from before slots 5-7.
	// Not touched by ResetPressureSettings: it is a pick, not a setting.
	UPROPERTY(Config) TArray<EPressureWeapon> Loadout;
	/** The saved loadout, sanitized (a broken or missing save gives the default). */
	void GetLoadout(EPressureWeapon (&Out)[FPressureLoadoutRules::LoadoutSize]) const;
	/** Sanitizes, stores and saves to disk. */
	void SetLoadout(const EPressureWeapon (&In)[FPressureLoadoutRules::LoadoutSize]);

	// ---- Controls
	UPROPERTY(Config) float MouseSensitivity;
	UPROPERTY(Config) float ControllerSensitivity;
	/** Through a raised scope, times the sensitivity above (which is already slowed to match the zoom). */
	UPROPERTY(Config) float ScopedMouseSensitivity;
	UPROPERTY(Config) float ScopedControllerSensitivity;
	UPROPERTY(Config) bool bInvertLookY;
	UPROPERTY(Config) TArray<FPressureKeyBinding> KeyBindings;

	// ---- Crosshair
	UPROPERTY(Config) int32 CrosshairStyle;      // EPressureCrosshairStyle
	UPROPERTY(Config) int32 CrosshairColorIndex; // index into GetCrosshairColors()
	UPROPERTY(Config) float CrosshairSize;
	UPROPERTY(Config) float CrosshairThickness;
	UPROPERTY(Config) float CrosshairGap;
	UPROPERTY(Config) float CrosshairOpacity;
	UPROPERTY(Config) bool bCrosshairOutline;
	UPROPERTY(Config) bool bShowHitMarker;

	// ---- Audio
	UPROPERTY(Config) float MasterVolume;

	static const TArray<TPair<FString, FLinearColor>>& GetCrosshairColors();
	FLinearColor GetCrosshairColor() const;
};
