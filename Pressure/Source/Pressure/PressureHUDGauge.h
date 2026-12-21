// PRESSURE - presentation rules shared by the canvas and gauge tests.
#pragma once

#include "Combat/PressureGauge.h"
#include "Weapons/PressureLoadout.h"

namespace PressureHUDGauge
{
	enum class ESlot : uint8 { Empty, Locked, Filled, Selected };

	/** Slots 5 and 6 are earned. Slot 7 is the pickup slot. A real weapon always wins. */
	inline ESlot Slot(int32 Index, EPressureWeapon Weapon, EPressureWeapon Held)
	{
		if (Weapon < EPressureWeapon::Count)
		{
			return Weapon == Held ? ESlot::Selected : ESlot::Filled;
		}
		return Index >= FPressureLoadoutRules::LoadoutSize && Index < FPressureArsenalRules::NumSlots - 1
			? ESlot::Locked : ESlot::Empty;
	}

	/** The safety warning takes precedence over the drain indicator, as in the prototype. */
	inline const TCHAR* State(float Pressure, bool bDraining)
	{
		if (FPressureGauge::IsFull(Pressure)) { return TEXT("BURST"); }
		if (Pressure >= 90.f) { return TEXT("CRITICAL"); }
		if (bDraining && Pressure > 0.f) { return TEXT("VENTING"); }
		if (Pressure >= FPressureGauge::Critical) { return TEXT("HIGH"); }
		return Pressure >= 50.f ? TEXT("WARM") : TEXT("STABLE");
	}

	/** Highest ten-point mark reached on a hit. Only a finishing hit can show step 10. */
	inline int32 CrackFrame(float Pressure)
	{
		return FPressureGauge::IsFull(Pressure) ? 10 : FMath::Clamp(FMath::FloorToInt(Pressure / 10.f), 0, 9);
	}

	struct FGlass
	{
		float Pressure = -1.f;
		float Value = 0.f;
		float PeakPressure = 0.f;
		float PeakValue = 0.f;
		float VentFrom = 0.f;
		float VentRemaining = 0.f;
	};

	/** Sample a hit or pull the existing tips back in proportion to pressure since the last hit.
	 * Pass an empty state on join or pawn replacement. Rapid vents use the same distance in 200 ms. */
	inline FGlass Advance(FGlass Glass, float Pressure, float DeltaTime, bool bReduced)
	{
		if (Glass.Pressure < 0.f || (FPressureGauge::IsFull(Glass.Pressure) && !FPressureGauge::IsFull(Pressure)))
		{
			Glass = FGlass{};
		}
		if (Pressure > Glass.Pressure)
		{
			Glass.PeakPressure = Pressure;
			Glass.PeakValue = FMath::Max(Glass.Value, 10.f * CrackFrame(Pressure));
			Glass.VentRemaining = 0.f;
		}
		else if (Glass.Pressure - Pressure > FMath::Max(1.f, FPressureGauge::DrainPerSecond * DeltaTime * 1.5f))
		{
			Glass.VentFrom = Glass.Value;
			Glass.VentRemaining = .2f;
		}
		Glass.Pressure = Pressure;
		const float Target = Glass.PeakPressure > 0.f ? Glass.PeakValue * (Pressure / Glass.PeakPressure) : 0.f;
		Glass.VentRemaining = bReduced ? 0.f : FMath::Max(0.f, Glass.VentRemaining - DeltaTime);
		Glass.Value = FMath::Lerp(Target, Glass.VentFrom, Glass.VentRemaining / .2f);
		return Glass;
	}

	/** A short title settle from the instant the dial breaks. */
	inline float TitleProgress(float Age, bool bReduced)
	{
		return bReduced ? 1.f : FMath::Clamp(Age / 0.12f, 0.f, 1.f);
	}

	/** The death title is the cracked-glass YOU DIED from the HUD prototype (round5/gauge.js death()).
	 * It lands at 106.5% and settles to full size with a cubic ease-out over 200 ms. */
	inline float TitleScale(float Age, bool bReduced)
	{
		return bReduced ? 1.f : 1.f + .065f * FMath::Pow(1.f - FMath::Clamp(Age / .2f, 0.f, 1.f), 3.f);
	}

	/** White flash over the title's glass at impact: 68%, fading linearly over 120 ms. */
	inline float TitleFlash(float Age, bool bReduced)
	{
		return bReduced || Age < 0.f || Age >= .12f ? 0.f : .68f * (1.f - Age / .12f);
	}

	/** Cycles per second. Integrate the rate to preserve phase across pressure changes. */
	inline float BeatRate(float Pressure)
	{
		if (Pressure < FPressureGauge::Critical || FPressureGauge::IsFull(Pressure)) { return 0.f; }
		return 1.f + .6f * (Pressure - FPressureGauge::Critical) / (FPressureGauge::Full - FPressureGauge::Critical);
	}

	/** Edge opacity at this phase in cycles. Ease in over 240 ms and four pressure
	 * points above critical. Reduced motion holds the midpoint of the same range. */
	inline float Pulse(float Pressure, float Phase, float HighFor, bool bReduced)
	{
		if (BeatRate(Pressure) == 0.f) { return 0.f; }
		const float Excess = Pressure - FPressureGauge::Critical;
		const float Peak = (.205f + .073f * FMath::Min(Excess / 4.f, 1.f) +
			.089f * Excess / (FPressureGauge::Full - FPressureGauge::Critical)) * FMath::Clamp(HighFor / .24f, 0.f, 1.f);
		const float Wave = bReduced ? .5f : .5f - .5f * FMath::Cos(2.f * PI * Phase);
		return Peak * (.22f + .78f * Wave);
	}

	/** Preserve the original 0.8 hit strength multiplied by the outer band's half alpha. */
	inline float HitFlash(float Age)
	{
		return Age >= 0.f && Age < .45f ? .4f * (1.f - Age / .45f) : 0.f;
	}

	/** Tint and title share their easing. A new life clears both immediately. */
	inline float DeathOpacity(float Pressure, float Age, bool bReduced)
	{
		return FPressureGauge::IsFull(Pressure) ? 1.f - FMath::Pow(1.f - TitleProgress(Age, bReduced), 3.f) : 0.f;
	}
}
