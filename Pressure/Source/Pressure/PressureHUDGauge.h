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

	/** Snap a hit to its highest step. Hold the previous step through one point of drain.
	 *  Previous = INDEX_NONE on join or respawn. Only a finishing hit can show step 10. */
	inline int32 CrackFrame(float Pressure, int32 Previous = INDEX_NONE)
	{
		if (FPressureGauge::IsFull(Pressure)) { return 10; }
		const int32 Step = FMath::Clamp(FMath::FloorToInt(Pressure / 10.f), 0, 9);
		return Previous > Step && Previous < 10 && Pressure >= Previous * 10.f - 1.f ? Previous : Step;
	}

	/** Fraction of the viewport reached by the fracture front since impact. */
	inline float Spread(float Age, bool bReduced)
	{
		return bReduced ? 1.f : FMath::Clamp(Age / 0.31f, 0.f, 1.f);
	}
}
