// PRESSURE - the sniper rifle (2026-12-20): hold the alt-fire button to raise the scope; a shot lowers it again (2026-12-21). A shot from a raised scope goes dead
// straight and hits hard; a shot from the hip wanders and hits like any other gun. Pure rules, unit-tested (Tests/PressureSniperTest.cpp).

#pragma once

#include "CoreMinimal.h"

struct FPressureSniperRules
{
	/** Seconds to raise the scope fully. */
	static constexpr float ScopeInTime = 0.08f;           // 0.22 before 2026-12-21 (Quinn): fast enough to quickscope
	/** Degrees of view through the raised scope (about 4x on a 90 degree view). */
	static constexpr float ScopedFOV = 22.f;
	/** Cone half angle of a shot from the hip; a fully raised scope has none. */
	static constexpr float HipSpreadDeg = 4.f;
	/** Of a normal hit's damage: from a fully raised scope, and from the hip. */
	static constexpr float ScopedDamage = 2.5f;
	static constexpr float HipDamage = 1.f;
	/** The server hears of the scope one trip late, so it counts it as raised this much early. */
	static constexpr float ServerSlack = 0.05f;           // below ScopeInTime, or a shot on the same instant would count as scoped
	/** From this far raised the scope's own view takes over: the gun and hands hide behind the lens. */
	static constexpr float LensAlpha = 0.85f;

	/** How far the scope is raised (0 = at the hip, 1 = fully raised) after holding it this long. */
	static float ScopeAlpha(float SecondsHeld)
	{
		return FMath::Clamp(SecondsHeld / ScopeInTime, 0.f, 1.f);
	}

	/** The view's FOV, from your usual FOV to ScopedFOV as the scope rises. */
	static float FOV(float BaseFOV, float Alpha)
	{
		return FMath::Lerp(BaseFOV, ScopedFOV, FMath::Clamp(Alpha, 0.f, 1.f));
	}

	/** Look sensitivity at this FOV, as a share of the usual one, so the world moves under the reticle as fast as at the hip. */
	static float LookScale(float BaseFOV, float CurrentFOV)
	{
		const float Base = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(BaseFOV, 1.f, 170.f)) * 0.5f);
		const float Now = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(CurrentFOV, 1.f, 170.f)) * 0.5f);
		return FMath::Min(1.f, Now / Base);
	}

	/** Your own "scoped sensitivity" setting on top of LookScale, coming in as the scope rises. */
	static float ScopedSensitivity(float Setting, float Alpha)
	{
		return FMath::Lerp(1.f, Setting, FMath::Clamp(Alpha, 0.f, 1.f));
	}

	/** Cone half angle of a shot at this much raised. */
	static float SpreadDeg(float Alpha)
	{
		return FMath::Lerp(HipSpreadDeg, 0.f, FMath::Clamp(Alpha, 0.f, 1.f));
	}

	/** True once the server has seen the scope up long enough (allowing ServerSlack for the trip). */
	static bool IsFullyScoped(bool bScoped, float ServerSecondsHeld)
	{
		return bScoped && ServerSecondsHeld + ServerSlack >= ScopeInTime;
	}

	/** Of a normal hit's damage, judged by the server. */
	static float DamageScale(bool bScoped, float ServerSecondsHeld)
	{
		return IsFullyScoped(bScoped, ServerSecondsHeld) ? ScopedDamage : HipDamage;
	}

	/** The spread the server shoots with: none from a full scope, the hip cone otherwise. */
	static float ServerSpreadDeg(bool bScoped, float ServerSecondsHeld)
	{
		return IsFullyScoped(bScoped, ServerSecondsHeld) ? 0.f : HipSpreadDeg;
	}
};
