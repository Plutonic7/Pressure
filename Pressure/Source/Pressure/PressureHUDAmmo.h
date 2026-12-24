// PRESSURE - the ammo display by the crosshair: charges left, or the unlimited mark, and how ready the next shot is.
// Pure rules and geometry, shared by the HUD (PressureHUDAmmo.cpp) and the settings preview; tests in PressureHUDAmmoTest.cpp.

#pragma once

#include "CoreMinimal.h"
#include "UI/PressureCrosshairShape.h"
#include "Weapons/PressureArsenal.h"

namespace PressureHUDAmmo
{
	/** Seconds between shots from which the wait is worth an arc. Faster weapons would only make it flicker. */
	constexpr float LongWait = 0.75f;
	/** Seconds the full arc takes to fade once the next shot is ready. */
	constexpr float GlintTime = 0.25f;

	/** What to draw for the weapon in hand. */
	struct FView
	{
		int32 Left = 0;
		int32 Max = 0;
		bool bUnlimited = true;
		bool bEmpty = false;
		bool bArc = false;  // the next shot is not ready
		float Fill = 0.f;   // how much of the arc is full, 0..1

		/** "1/1", or nothing for an unlimited weapon. */
		FString Label() const { return bUnlimited ? FString() : FString::Printf(TEXT("%d/%d"), Left, Max); }
	};

	/** Charges: how many are left (ignored for an unlimited weapon). Ready: 0 just fired, 1 cooled down. */
	inline FView Of(const FPressureWeaponSpec& Spec, int32 Charges, float Ready)
	{
		FView View;
		View.Max = FMath::Max(0, Spec.MaxCharges);
		View.bUnlimited = View.Max == 0;
		View.Left = FMath::Clamp(Charges, 0, View.Max);
		View.bEmpty = !View.bUnlimited && View.Left == 0;
		// Empty: cooling down would not make it fire, so the arc stays, with nothing in it, until a charge comes back.
		View.bArc = View.bEmpty || (Spec.Interval >= LongWait && Ready < 1.f);
		View.Fill = View.bArc && !View.bEmpty ? FMath::Clamp(Ready, 0.f, 1.f) : 0.f;
		return View;
	}

	/** Remembers when the held weapon last became ready, for the short glint. */
	struct FGlint
	{
		EPressureWeapon Weapon = EPressureWeapon::Count;
		bool bWaiting = false;
		float ReadyAt = -10.f;
	};

	inline FGlint Advance(FGlint G, EPressureWeapon Held, bool bWaiting, float Now)
	{
		if (G.Weapon != Held)
		{
			G = FGlint();
			G.Weapon = Held;
		}
		else if (G.bWaiting && !bWaiting)
		{
			G.ReadyAt = Now;
		}
		G.bWaiting = bWaiting;
		return G;
	}

	/** 1 the moment it is ready, 0 after GlintTime. Always 0 with Reduce motion. */
	inline float GlintAlpha(const FGlint& G, float Now, bool bReduceMotion)
	{
		return bReduceMotion || G.bWaiting ? 0.f : FMath::Clamp(1.f - (Now - G.ReadyAt) / GlintTime, 0.f, 1.f);
	}

	/** The arc lies in the upper right quarter, between the crosshair's lines: nothing else on the HUD uses it. Canvas degrees (Y is down). */
	constexpr float ArcStart = -20.f;
	constexpr float ArcEnd = -70.f;

	/** The point Alpha (0..1) of the way along the arc. */
	inline FVector2D OnArc(const FVector2D& Center, float Radius, float Alpha)
	{
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(ArcStart, ArcEnd, Alpha));
		return Center + Radius * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
	}

	/** Sizes in screen pixels, relative to the crosshair's centre. */
	struct FLayout
	{
		float Radius = 0.f;                      // the arc's middle line
		float Thick = 0.f;
		FVector2D Corner = FVector2D::ZeroVector; // bottom left of the count or the unlimited mark

		/** Scale: the HUD's (1 at 1080p). Shape: the crosshair as drawn, which only scales by whole pixels. */
		static FLayout Make(const FPressureCrosshairShape& Shape, float Scale)
		{
			FLayout Out;
			Out.Thick = FMath::Max(2.f, FMath::RoundToFloat(3.f * Scale));
			const float Half = Out.Thick * 0.5f + 1.f; // with its dark edge
			constexpr float Air = 3.f;                 // the crosshair's 1 px outline and a gap
			// Outside the circle; for the other styles, far enough out that the arc's ends clear the lines either side, however long they are.
			const float Clear = Shape.bCircle ? Shape.Radius + Shape.Thick * 0.5f + Air
				: (FMath::CeilToFloat(Shape.Thick * 0.5f) + Air) / FMath::Sin(FMath::DegreesToRadians(FMath::Abs(ArcStart)));
			Out.Radius = FMath::Max(32.f * Scale, Clear + Half);
			Out.Corner = OnArc(FVector2D::ZeroVector, Out.Radius + Half + 4.f * Scale, 0.5f);
			return Out;
		}
	};

	/** The unlimited mark: a figure eight on its side, Width across, its lower left at Corner. A closed line. */
	inline TArray<FVector2D> UnlimitedMark(const FVector2D& Corner, float Width)
	{
		constexpr int32 Points = 24;
		const float Half = Width * 0.5f;
		const FVector2D Middle = Corner + FVector2D(Half, -Half * 0.5f);
		TArray<FVector2D> Out;
		Out.Reserve(Points);
		for (int32 i = 0; i < Points; ++i)
		{
			const float A = 2.f * UE_PI * i / Points;
			const float K = Half / (1.f + FMath::Square(FMath::Sin(A)));
			Out.Add(Middle + FVector2D(K * FMath::Cos(A), 1.35f * K * FMath::Sin(A) * FMath::Cos(A)));
		}
		return Out;
	}
	constexpr float MarkWidth = 18.f;
}
