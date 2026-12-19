// PRESSURE - the menu's look (2026-12-17 redesign): a survival-horror inventory screen. Near-black glass panels, thin pale
// frames, square corners, muted grey text and one warm gold highlight for whatever is selected.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "Sound/SlateSound.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"

namespace PressureMenuStyle
{
	// Linear values: Slate shows them in sRGB, so they read much lighter than the numbers suggest.
	inline const FLinearColor Accent(0.78f, 0.55f, 0.22f);         // the selection gold: frames, active tabs, values
	inline const FLinearColor AccentDark(0.05f, 0.035f, 0.012f);   // pressed, and the fill behind a selected cell
	inline const FLinearColor Danger(0.85f, 0.22f, 0.17f);         // the one red: QUIT GAME
	inline const FLinearColor TextMain(0.85f, 0.85f, 0.82f);
	inline const FLinearColor TextDim(0.3f, 0.31f, 0.31f);
	inline const FLinearColor Backdrop(0.f, 0.f, 0.f, 0.74f);      // over the blurred, paused game
	inline const FLinearColor Panel(0.006f, 0.007f, 0.008f, 0.9f);
	inline const FLinearColor CellFill(0.012f, 0.013f, 0.015f, 0.92f);
	inline const FLinearColor CellHover(0.03f, 0.032f, 0.035f, 0.96f);
	inline const FLinearColor Edge(1.f, 1.f, 1.f, 0.16f);
	inline const FLinearColor EdgeBright(1.f, 1.f, 1.f, 0.42f);

	/**
	 *  A flat box with square corners and an optional thin outline. RoundedBox with FixedRadius 0 is what
	 *  gives the hard edge: the brush's default rounding (HalfHeightRadius) would make a pill.
	 */
	inline FSlateBrush Box(const FLinearColor& Fill, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.f,
		const FVector2D& Size = FVector2D(16.f, 16.f))
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.TintColor = FSlateColor(Fill);
		B.ImageSize = Size;
		B.OutlineSettings.CornerRadii = FVector4(0.f, 0.f, 0.f, 0.f);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		B.OutlineSettings.Color = FSlateColor(Outline);
		B.OutlineSettings.Width = OutlineWidth;
		return B;
	}

	/** Quiet menu sounds (2026-12-11): a soft tick on hover, a firmer click on press. Empty if the asset is missing. */
	inline FSlateSound UiSound(bool bClick)
	{
		FSlateSound Sound;
		Sound.SetResourceObject(LoadObject<USoundBase>(nullptr, bClick ? TEXT("/Game/Pressure/Audio/S_UiClick") : TEXT("/Game/Pressure/Audio/S_UiHover")));
		return Sound;
	}

	inline FButtonStyle WithSounds(FButtonStyle S)
	{
		return S.SetHoveredSound(UiSound(false)).SetPressedSound(UiSound(true)).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
	}

	/** A framed button: dark glass with a faint frame, the gold frame on hover. bActive = the selected sub-tab. */
	inline FButtonStyle Button(bool bActive = false)
	{
		FButtonStyle S;
		S.SetNormal(bActive ? Box(AccentDark, Accent, 1.f) : Box(Panel, Edge, 1.f))
			.SetHovered(Box(bActive ? AccentDark : CellHover, Accent, 1.f))
			.SetPressed(Box(AccentDark, Accent, 1.f))
			.SetDisabled(Box(FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(1.f, 1.f, 1.f, 0.06f), 1.f));
		return WithSounds(S);
	}

	/** A line in a command list: no frame at rest, a dim band with a gold frame under the cursor. */
	inline FButtonStyle ListButton()
	{
		FButtonStyle S;
		S.SetNormal(Box(FLinearColor::Transparent))
			.SetHovered(Box(FLinearColor(1.f, 1.f, 1.f, 0.06f), Accent, 1.f))
			.SetPressed(Box(AccentDark, Accent, 1.f))
			.SetDisabled(Box(FLinearColor::Transparent));
		return WithSounds(S);
	}

	/** An inventory cell: dark glass, a thin frame, brighter on hover. bSelected = the gold frame and a warm fill. */
	inline FButtonStyle CellButton(bool bSelected)
	{
		FButtonStyle S;
		S.SetNormal(bSelected ? Box(AccentDark, Accent, 2.f) : Box(CellFill, Edge, 1.f))
			.SetHovered(bSelected ? Box(AccentDark, Accent, 2.f) : Box(CellHover, EdgeBright, 1.f))
			.SetPressed(Box(AccentDark, Accent, 2.f))
			.SetDisabled(Box(FLinearColor(0.02f, 0.022f, 0.025f, 0.8f), FLinearColor(1.f, 1.f, 1.f, 0.06f), 1.f));
		return WithSounds(S);
	}

	/** A top-level tab: just its words; the underline beneath it marks the open one. */
	inline FButtonStyle TabButton()
	{
		FButtonStyle S;
		S.SetNormal(Box(FLinearColor::Transparent))
			.SetHovered(Box(FLinearColor(1.f, 1.f, 1.f, 0.05f)))
			.SetPressed(Box(FLinearColor(1.f, 1.f, 1.f, 0.1f)))
			.SetDisabled(Box(FLinearColor::Transparent));
		return WithSounds(S);
	}
}
