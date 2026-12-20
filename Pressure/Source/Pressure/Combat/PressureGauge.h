// PRESSURE - the pressure gauge that replaced health (Quinn 2026-12-19). Pure rules, unit-tested (Tests/PressureGaugeTest.cpp).
// 0% is safe. Damage fills the gauge, quiet time drains it, and at 100% you explode.

#pragma once

#include "CoreMinimal.h"

struct FPressureGauge
{
	static constexpr float Full = 100.f;
	/** This much damage fills an empty gauge: the old health total, so every weapon hits as hard as it did. */
	static constexpr float DamageToFill = 350.f;
	/** At or above this the gauge shows as critical. */
	static constexpr float Critical = 75.f;

	/** The gauge drains once you have gone this long without dealing or taking damage (Plan.md section 4)... */
	static constexpr float DrainDelay = 4.f;
	/** ...by this many points per second. */
	static constexpr float DrainPerSecond = 10.f;

	/** Exploding adds this much pressure to everyone within BurstRadius (Quinn 2026-12-19). It never sets anyone else off. */
	static constexpr float BurstPressure = 10.f;
	static constexpr float BurstRadius = 500.f;

	static float FromDamage(float Damage) { return Damage / DamageToFill * Full; }
	static float ToDamage(float Pressure) { return Pressure / Full * DamageToFill; }

	/** The most a hit that may not finish you can fill: one point of damage short of the top. */
	static float Held() { return Full - FromDamage(1.f); }

	/** The small margin absorbs rounding: a finishing hit is worked out in damage and added in percent. */
	static bool IsFull(float Pressure) { return Pressure >= Full - 0.01f; }

	/** How much of a hit lands: up to the top if it may finish, otherwise up to Held. */
	static float Landed(float Pressure, float Damage, bool bMayFinish)
	{
		return FMath::Clamp(ToDamage((bMayFinish ? Full : Held()) - Pressure), 0.f, FMath::Max(0.f, Damage));
	}

	/** The gauge after this much damage. */
	static float Raise(float Pressure, float Damage) { return FMath::Clamp(Pressure + FromDamage(Damage), 0.f, Full); }

	/** The gauge after someone nearby exploded. */
	static float AfterBurst(float Pressure) { return FMath::Max(Pressure, FMath::Min(Pressure + BurstPressure, Held())); }

	/** The gauge after DeltaTime, when the last damage dealt or taken was QuietFor seconds ago. */
	static float Drain(float Pressure, float QuietFor, float DeltaTime)
	{
		return QuietFor < DrainDelay ? Pressure : FMath::Max(0.f, Pressure - DrainPerSecond * DeltaTime);
	}

	/** The number on screen. 100 only ever means the explosion, and 0 only an empty gauge. */
	static int32 Shown(float Pressure) { return IsFull(Pressure) ? 100 : FMath::Clamp(FMath::CeilToInt(Pressure), 0, 99); }
};
