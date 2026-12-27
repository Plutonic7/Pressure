// PRESSURE - the arm arsenal: switching, firing (server side hits), coin, axe, charges.
// Constants and helpers shared by the PressureArsenal*.cpp files.
#pragma once

#include "Weapons/PressureArsenal.h"

namespace PressureArsenalShared
{
	inline constexpr float CoinHover = FPressureArsenalRules::CoinAirTime; // the coin is shootable for exactly its flight
	inline constexpr float CoinLagAllowance = 0.2f;

	// Placeholder block per weapon (cm: length, width, height), so you can tell them apart until the art exists.
	inline const FVector BlockSizes[] = { {44, 4, 14}, {34, 7, 7}, {30, 14, 9}, {38, 18, 10}, {30, 12, 16}, {48, 14, 14}, {60, 8, 6},
		{20, 2, 5}, {16, 10, 10}, {32, 12, 12}, {28, 4, 22}, {8, 8, 2}, {70, 3, 10}, {40, 2, 4}, {10, 10, 10}, {30, 12, 14},
		{36, 14, 16}, {56, 8, 12}, {50, 18, 18}, {40, 4, 18}, {26, 12, 9}, {7, 7, 7}, {110, 6, 14}, {20, 8, 20}, {100, 10, 20}, {52, 10, 16}, {30, 14, 14} };
	static_assert(UE_ARRAY_COUNT(BlockSizes) == static_cast<int32>(EPressureWeapon::Count), "one block per attack");
}
