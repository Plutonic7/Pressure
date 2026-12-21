// PRESSURE - in-game HUD drawn with the canvas (no widget assets needed).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Combat/PressureRules.h"
#include "PressureHUDCombo.h"
#include "PressureHUDGauge.h"
#include "PressureHUD.generated.h"

class APressureCharacter;
class APressureMapZone;
class APressureObjectiveMarker;
class APressureProjectile;
class APressureTarget;
class UPressureGameUserSettings;
class USceneCaptureComponent2D;
class UTexture2D;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;

/**
 *  ULTRAKILL-style layout at 1080p, scaled with screen height (1280x720 to 4K):
 *
 *   top right      combo meter: a steel letter in broken glass, its heat the charge and time left; title, feed of hits
 *   top centre     the enemy in front of you: name and pressure
 *   bottom left    seven weapon slots, pressure valve, dash charges, grapple, Shoto
 *   centre         crosshair with hit marker, parry prompt lower left
 *   top left       speedometer and FPS, small, both toggled in Settings > Gameplay (testing aids)
 *   screen edges   red flash when you take damage, pulsing when your pressure is critical
 *
 *  Maps with objective markers or zones (the old reactor match) also get the objective strip,
 *  waypoints, minimap and zone banners; maps without them don't draw any of it.
 *  APressureShipHUD (the ship hub) reuses the protected panels.
 */
UCLASS()
class PRESSURE_API APressureHUD : public AHUD
{
	GENERATED_BODY()

public:
	APressureHUD();
	virtual void DrawHUD() override;

	/** Flashes the hit marker. Call when one of your attacks damages something; bKill for the killing blow. */
	void ShowHitMarker(bool bKill = false);
	/** One green swipe across the view: you pressed the parry. */
	/** Play a sound under /Game/Pressure/Audio, e.g. "Combat/S_Kill". */
	void PlayCombatSound(const TCHAR* Name, float Volume = 1.f);
	/** A line in the combo feed; the same label again ticks its counter. */
	void AddFeed(const FString& Label, int32 Count, bool bTrick);
	/** The one MOMENTUM feed line: updates its number in place; bEnded locks it as the final score. */
	void SetMomentum(int32 Past, bool bEnded);
	/** A short line under the crosshair, e.g. why a key did nothing. */
	void ShowNotice(const FString& InText);
	/** The storage locker's contents (opens and closes with E at the locker). */
	void ToggleStorage() { bStorageOpen = !bStorageOpen; }

	/** World width the minimap shows across (cm). */
	UPROPERTY(EditAnywhere, Category="Pressure|Minimap")
	float MinimapWorldSize = 6000.f;

	/** Size of the minimap on a 1080p screen (pixels). */
	UPROPERTY(EditAnywhere, Category="Pressure|Minimap")
	float MinimapScreenSize = 240.f;

	/** How high above you the minimap camera sits (cm). */
	UPROPERTY(EditAnywhere, Category="Pressure|Minimap")
	float MinimapCameraHeight = 1200.f;

protected:
	virtual void BeginPlay() override;
	/** False on the ship hub: no minimap, objectives or teammates there. */
	virtual bool IsMatchHUD() const { return true; }

	/** Per-frame setup and combo/style update. False = nothing can be drawn. */
	bool BeginFrame();

	// ---- panels shared with the ship
	/** The player's crosshair, plus the hit marker. */
	void DrawCrosshair(const FVector2D& Center, const UPressureGameUserSettings& Settings);
	/** Grapple-in-range brackets around the crosshair. */
	void DrawMovementInfo(const FVector2D& Center);
	/** The bottom-left status block (weapon, pressure, dash, grapple) and the damage flash. */
	void DrawVitals();
	/** Speedometer and FPS, if turned on. */
	void DrawReadouts(const UPressureGameUserSettings& Settings);
	/** The combo meter. bAlwaysShow: draw it even with no combo yet (at the training dummy). */
	void DrawComboMeter(const FVector2D& Center, bool bAlwaysShow);
	/** Parry prompt, enemy bar, homing brackets, warnings, weapon choice. */
	void DrawCombatOverlay(const FVector2D& Center);
	void DrawPrompts(const FVector2D& Center);
	/** YOU DIED at full pressure, unless this death has a weapon choice. Call it last in DrawHUD, so it sits in front of every other element. */
	void DrawGaugeTitle();
	// Folded into DrawVitals / DrawComboMeter; kept so APressureShipHUD compiles until the ship hub is removed.
	void DrawHeatReserve() {}
	void DrawAbilityStrip() {}
	void DrawWeaponCard() {}

	// ---- drawing helpers
	/** Text at a real pixel size. Align: 0 left, 1 centre, 2 right. bTitle: the heavy display face. */
	void Text(const FString& InText, float X, float Y, float Size, const FLinearColor& Color, int32 Align = 0, bool bTitle = false);
	FVector2D Measure(const FString& InText, float Size, bool bTitle = false) const;
	void Diamond(const FVector2D& C, float R, const FLinearColor& Fill, const FLinearColor& Edge);
	/** A dark plate with a hard accent bar down its left edge. */
	void Panel(float X, float Y, float W, float H, const FLinearColor& Fill, const FLinearColor& Accent);
	float S(float V) const { return V * UIScale; }

	float UIScale = 1.f;
	float Time = 0.f;

private:
	// ---- match-only panels (maps with objective markers)
	bool HasObjectives() const { return Markers.Num() > 0; }
	void DrawNameplates();
	void DrawObjectiveStrip();
	void DrawBanner();
	void DrawMinimap();
	void DrawWaypoints();
	void DrawStorage(const FVector2D& Center);

	// ---- combat, hits, damage
	void DrawHitMarker(const FVector2D& Center);
	void DrawBladeTrail(const FVector2D& Center);
	void DrawDamageFlash(float Pressure);
	void DrawHomingBrackets(const APressureCharacter& Me);
	void DrawDashHoming(const APressureCharacter& Me);
	void DrawEnemyBar(const APressureCharacter& Me);
	void DrawPickChoice(const FVector2D& Center);
	void UpdateCombat(float DeltaTime);

	// ---- data
	void RefreshMapActors();
	void UpdateZone();
	void ShowBanner(const FString& Title, const FString& Subtitle, const FLinearColor& Color, float Duration = 2.6f);

	// ---- more drawing helpers
	/** Text drawn around its anchor at a scale (for pops), with a hard offset shadow. */
	void BigText(const FString& InText, float X, float Y, float Size, const FLinearColor& Color, int32 Align, float Scale, float ShadowOffset, bool bSolid = false);
	void Arc(const FVector2D& Center, float Radius, float StartDeg, float EndDeg, const FLinearColor& Color, float Thickness);
	void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color, bool bAdditive = false);
	void Quad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& Color, bool bAdditive = false);
	/** Convex (or star-shaped around the first point) polygon, filled as a fan. */
	void Poly(const TArray<FVector2D>& Points, const FLinearColor& Color, bool bAdditive = false);
	void Outline(const TArray<FVector2D>& Points, const FLinearColor& Color, float Thickness);
	/** A parallelogram leaning right by Slant pixels. */
	void Slanted(float X, float Y, float W, float H, float Slant, const FLinearColor& Color, bool bAdditive = false);
	/** A horizontal bar filled with diagonal stripes. */
	void StripedBar(float X, float Y, float W, float H, float Fill, const FLinearColor& A, const FLinearColor& B, float Scroll);
	/** Soft additive glow around a rectangle. */
	void Glow(float X, float Y, float W, float H, const FLinearColor& Color, float Spread);
	/** A hollow rectangle with square corners. */
	void Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness);

	// UV layout and crack arrival times come from ArtSource/UI/gauge/export.cjs.
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GaugePanel;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GaugeEdge;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GaugeGlass;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GaugePanes;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GaugeTitle;
	FVector2D GaugeOrigin() const;
	void DrawGaugeGlass();
	/** A weapon choice is waiting. */
	bool IsPickPending() const;
	/** YOU DIED is up. A death with a weapon choice never shows it. */
	bool IsTitleUp() const;
	/** Held until respawn: PicksPending drops to 0 half a second before that, and the title must not pop up then. */
	bool bPickThisDeath = false;
	void DrawGaugeFace(float Pressure, float Dash, int32 MaxDash, float Grapple, float Shoto);
	void GaugeSprite(float X, float Y, float W, float H, float U, float V, float UW, float VH, float Degrees, FLinearColor Ink = FLinearColor::White);
	void GaugeLabel(const FString& Label, float X, float Y, float Size, float Width, float Degrees, FLinearColor Ink = FLinearColor::White);

	// Combo meter art, from ArtSource/UI/combo/export.cjs. Layout and motion are in PressureHUDCombo.h.
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ComboWords;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ComboParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> ComboPanels; // the broken glass, one per rank
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ComboGlass;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ComboFace;   // the rank's letter
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ComboBroken; // the one it replaces
	void LoadComboArt();
	/** Starts the breakthrough (or the fall) when the rank is not the one the meter last showed. */
	void NoteRank(int32 Rank);
	PressureHUDCombo::FChange ComboChange;
	TArray<PressureHUDCombo::FChip> ComboChips;   // the old letter's pieces, cut once per change
	TArray<PressureHUDCombo::FShard> ComboShards; // the glass hanging around the current letter
	bool bComboShown = false;  // drawn last frame, so there is an old letter to break
	int32 ShownPanel = -1;     // the glass ComboGlass holds
	float ShownCharge = 0.f;   // the rank's charge as drawn: new points pour in
	float BrokenFill = 0.f, BrokenBar = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> EdgeArt; // six edge brush strokes (T_HudEdge0..5): none at D, one more per step of rank, six at S
	float EdgeShown[6] = {};
	float VitalsSplat = 0.f;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> HudPaint; // painted A-Z for the rank words (T_HudPaint)
	/** Draws a word from the painted alphabet. Top is the top of the glyph cell, H its height. */
	void DrawPainted(const FString& InText, float Left, float Top, float H, const FLinearColor& Color, float ShadowOffset);
	FString ComboReward; // the gold reward line, drawn below the crosshair
	int32 BrushLevel = -1; // >= 0: Text, BigText and Measure use that brush weight (the rank words); -1 = the normal font
	float HomingFade = 0.f;                  // the dash-homing brackets fade in and out
	TWeakObjectPtr<AActor> HomingLast;       // who they were on, so they can fade away
	float VitalsShakeStart = -10.f;
	float VitalsShakeAmp = 0.f;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> MinimapCapture;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> MinimapTarget;

	TArray<TWeakObjectPtr<APressureMapZone>> Zones;
	TArray<TWeakObjectPtr<APressureObjectiveMarker>> Markers;
	TWeakObjectPtr<APressureMapZone> CurrentZone;
	double LastMapRefresh = -100.0;

	// Actors gathered once per frame in BeginFrame, so the draw passes don't each sweep the whole level.
	TArray<APressureCharacter*> FrameCharacters;
	TArray<APressureTarget*> FrameTargets;
	TArray<APressureProjectile*> FrameProjectiles;
	/** Sight results for this frame: every draw pass uses the same eye point. */
	TMap<const AActor*, bool> SightCache;
	void GatherFrameActors();
	/** With the chain hook in hand: the meat hook's lock marker on the enemy right click would hook, or its recharge bar, and the throw's recharge. */
	void DrawMeatHookInfo(const APressureCharacter& Me, const class UPressureMovementComponent& Move, const FVector2D& Center);
	/** The sniper's scope lens over the whole view once it is raised (PressureHUDScope.cpp). True if drawn: then no crosshair. */
	bool DrawScope(const FVector2D& Center);
	/** The face showing on each thrown bone die, above it (PressureHUDScope.cpp). */
	void DrawDiceFaces();
	bool SightCached(const AActor* Who, const FVector& Eye);

	// Banner
	FString BannerTitle, BannerSubtitle;
	FLinearColor BannerColor = FLinearColor::White;
	float BannerTime = 0.f, BannerDuration = 0.f;
	int32 LastPhase = 1;
	bool bWasTransforming = false;

	// Combo meter (the combo itself lives on the character)
	struct FFeedLine
	{
		FString Name;
		int32 Count = 0;
		float Time = 0.f;   // HUD Time of the last bump
		bool bTrick = false;
		float OutTime = 0.f; // HUD Time it fell off the bottom (FeedOut only)
	};
	TArray<FFeedLine> Feed; // newest first
	TArray<FFeedLine> FeedOut; // rows sliding off the bottom, fading
	bool bFeedEnded = false;
	bool bWasInCombo = false;
	float FeedEndTime = 0.f;
	int32 ShownRank = 0;
	TArray<TWeakObjectPtr<APressureProjectile>> CuedShots; // incoming shots already beeped for
	float NextCueTime = 0.f;
	TWeakObjectPtr<const AActor> EnemyShown;
	float EnemyTrail = 0.f; // lags behind their pressure after a hit
	float EnemyLastPressure = 0.f;
	float EnemyHoldUntil = 0.f;

	// Hits and pressure
	float HitMarkerTime = -10.f;
	float ShownLeft = 1.f; // the combo time bar as drawn: smoothed so it drains evenly
	bool bHitMarkerKill = false;
	float LastPressure = -1.f;
	float PressureTrail = -1.f;  // lags behind the gauge after a hit (the bright chunk on the bar is what was just added)
	float DamageFlashTime = -10.f;
	float BeatPhase = 0.f;
	float HighFor = 0.f;
	TWeakObjectPtr<const APressureCharacter> GaugeOwner;
	float NeedlePressure = 0.f;
	float NeedleStart = 0.f;
	float NeedleTime = -1.f;
	PressureHUDGauge::FGlass Glass;
	float PreviousGlass = 0.f;
	float GaugeStepTime = 0.f;
	float VentTime = -10.f;

	FString Notice;
	float NoticeEnd = 0.f;
	bool bStorageOpen = false;
	float SmoothedFPS = 0.f;
};
