// PRESSURE - the HUD palette, shared by the HUD source files.
// Mostly white, red and orange on near-black, with hard edges. Cool colours (cyan) are kept for
// movement resources (dash charges, grapple) so they read apart from the pressure gauge at a glance.

#pragma once

#include "CoreMinimal.h"

namespace PressureHUDStyle
{
	// ---- base
	inline const FLinearColor HudPanelBg(0.004f, 0.003f, 0.003f, 0.72f);
	inline const FLinearColor HudEdge(0.9f, 0.12f, 0.06f, 0.7f);
	inline const FLinearColor HudEdgeDim(0.9f, 0.2f, 0.1f, 0.25f);
	inline const FLinearColor HudLabel(0.62f, 0.58f, 0.55f, 0.95f);
	inline const FLinearColor HudWhite(0.97f, 0.95f, 0.92f, 1.f);
	inline const FLinearColor HudDim(1.f, 1.f, 1.f, 0.10f);
	inline const FLinearColor HudShadow(0.f, 0.f, 0.f, 0.85f);

	// ---- accents
	inline const FLinearColor HudRed(0.85f, 0.04f, 0.03f, 1.f);
	inline const FLinearColor HudBlood(0.55f, 0.01f, 0.01f, 1.f);
	inline const FLinearColor HudHeatOrange(1.f, 0.45f, 0.05f, 1.f);
	inline const FLinearColor HudHeatPink(1.f, 0.12f, 0.2f, 1.f);
	inline const FLinearColor HudGold(1.f, 0.72f, 0.18f, 1.f);
	inline const FLinearColor HudHostile(1.f, 0.2f, 0.16f, 1.f);
	inline const FLinearColor HudCyan(0.35f, 0.85f, 1.f, 1.f);
	inline const FLinearColor HudParryGreen(0.2f, 1.f, 0.4f, 1.f);
	inline const FLinearColor HudReserve(0.3f, 0.65f, 1.f, 1.f);
	inline const FLinearColor HudPurple(0.72f, 0.35f, 1.f, 1.f);

	// ---- match teams (only drawn on maps with objectives)
	inline const FLinearColor HudWest(0.3f, 0.75f, 1.f, 1.f);
	inline const FLinearColor HudEast(1.f, 0.24f, 0.2f, 1.f);

	inline FLinearColor HudWithAlpha(FLinearColor C, float A) { C.A = A; return C; }

	/** Style meter accent per rank (2026-12-12 brushstroke redesign): ash, crimson, violet, magenta, gold-yellow. Gold is kept for rewards. */
	inline FLinearColor HudRankColor(int32 Rank)
	{
		static const FLinearColor Colors[] = {
			FLinearColor(0.7f, 0.68f, 0.66f),   // D ash
			FLinearColor(0.95f, 0.1f, 0.08f),   // C crimson
			FLinearColor(0.72f, 0.35f, 1.f),    // B violet
			FLinearColor(1.f, 0.15f, 0.75f),    // A magenta
			FLinearColor(1.f, 0.78f, 0.1f),     // S gold-yellow (the user's mockup)
			FLinearColor(0.95f, 0.06f, 0.05f), // SS
			FLinearColor(0.8f, 0.0f, 0.08f),   // SSS
			FLinearColor(1.f, 0.95f, 0.9f) };  // OVERPRESSURE
		return Colors[FMath::Clamp(Rank, 0, static_cast<int32>(UE_ARRAY_COUNT(Colors)) - 1)];
	}
}
