// PRESSURE - screen shake (2026-12-16). Pure rules, unit-tested (Tests/PressureShakeTest.cpp).
//
// Trauma-based: events add trauma (0..1), it drains at a steady rate, and the view shakes by trauma squared, so small
// kicks are subtle and big blasts are violent. The motion is smooth noise, not random jitter. Only the view moves:
// aim follows the control rotation, so a shake never throws a shot off.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/PressureArsenal.h"

struct FPressureShakeRules
{
	static constexpr float MaxPitch = 2.5f;     // degrees at full trauma
	static constexpr float MaxYaw = 2.5f;
	static constexpr float MaxRoll = 3.5f;
	static constexpr float MaxOffset = 4.f;     // cm the eye moves at full trauma
	static constexpr float DecayPerSecond = 1.5f;
	static constexpr float Frequency = 18.f;    // noise samples per second

	/** How much one shot of this weapon kicks your own view. Melee weapons shake on contact instead (ContactTrauma). */
	static float FireTrauma(EPressureWeapon W)
	{
		static const float Kicks[] = {
			0.05f, // AssaultRifle: 9 a second, so each is small
			0.4f,  // HandCannon: a big bang for each slow shot
			0.22f, // Shotgun
			0.4f,  // SuperShotgun
			0.1f,  // Nailgun
			0.3f,  // RocketArm
			0.5f,  // Railcannon
			0.f,   // Knives
			0.f,   // ChainWhip
			0.04f, // FlameArm
			0.f,   // Axe
			0.f,   // Coin
			0.f,   // Greatsword: the shake comes when it lands
			0.f,   // Melee: the shake comes when it lands
			0.f,   // Grapple
			0.015f,// LightningGun: per tick, 20 a second; HeldCap keeps it from building
			0.2f,  // GrenadeLauncher
			0.35f, // StakeGun
			0.45f, // ReactorOrb
			0.f,   // TrickCleaver
			0.38f, // SawedOff: nearly the super shotgun's kick from one hand
			0.f,   // BoneDie: a toss
			0.42f, // SniperRifle: one big kick per bolt
			0.f,   // ChainHook: a throw
			0.05f, // MachineGun: per round, 12.5 a second; HeldCap keeps it from building
			0.01f, // FreezeRay: per tick, a steady hiss rather than a kick
			0.f,   // Gauntlets: the shake comes when they land
		};
		static_assert(UE_ARRAY_COUNT(Kicks) == static_cast<int32>(EPressureWeapon::Count), "one kick per weapon");
		return W < EPressureWeapon::Count ? Kicks[static_cast<int32>(W)] : 0.f;
	}
	/** A held weapon's kicks never stack its shake past this, however long you hold the trigger. */
	static float HeldCap(EPressureWeapon W) { return W == EPressureWeapon::LightningGun ? 0.2f : W == EPressureWeapon::FreezeRay ? 0.1f : W == EPressureWeapon::AssaultRifle ? 0.3f : W == EPressureWeapon::MachineGun ? 0.35f : 1.f; }
	/** A melee hit landing (or striking a wall). */
	static constexpr float ContactTrauma = 0.12f;
	/** A blast Distance from you: full at the centre, nothing past three times its radius. */
	static float ExplosionTrauma(float Distance, float Radius)
	{
		const float Reach = FMath::Max(Radius * 3.f, 1.f);
		const float Near = FMath::Clamp(1.f - Distance / Reach, 0.f, 1.f);
		return 0.6f * Near * Near;
	}
	/** Taking Damage: a 30 HP hit is about a third. */
	static float HurtTrauma(float Damage) { return FMath::Clamp(Damage / 90.f, 0.f, 0.5f); }
	/** Landing at this downward speed (cm/s). Bunny hops and ordinary jumps land well under 1000, so they never shake. */
	static float LandTrauma(float FallSpeed) { return FMath::Clamp((FallSpeed - 1000.f) / 2500.f, 0.f, 0.25f); }

	/** Degrees of FOV a heavy shot briefly adds (2026-12-17): the view punches out, then settles. 0 = none. */
	static float FirePunch(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::Railcannon:   return 4.f;
		case EPressureWeapon::ReactorOrb:   return 5.f;
		case EPressureWeapon::StakeGun:     return 3.f;
		case EPressureWeapon::SuperShotgun: return 2.f;
		case EPressureWeapon::SawedOff:     return 2.5f;
		case EPressureWeapon::RocketArm:    return 1.5f;
		case EPressureWeapon::HandCannon:   return 1.5f;
		case EPressureWeapon::SniperRifle:  return 1.2f;
		case EPressureWeapon::Shotgun:      return 1.f;
		case EPressureWeapon::GrenadeLauncher: return 0.75f;
		default:                            return 0.f;
		}
	}
	/** The muzzle flash light of this weapon's shot; Alpha 0 = no flash (melee, thrown and held beams). */
	static FLinearColor MuzzleFlash(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::AssaultRifle: case EPressureWeapon::HandCannon: case EPressureWeapon::Shotgun:
		case EPressureWeapon::SuperShotgun: case EPressureWeapon::Nailgun: case EPressureWeapon::GrenadeLauncher:
		case EPressureWeapon::SawedOff: case EPressureWeapon::SniperRifle: case EPressureWeapon::MachineGun:
			return FLinearColor(1.f, 0.6f, 0.25f, 1.f);   // powder orange
		case EPressureWeapon::RocketArm:  return FLinearColor(1.f, 0.45f, 0.15f, 1.f);
		case EPressureWeapon::Railcannon: return FLinearColor(0.75f, 0.85f, 1.f, 1.f); // white-blue
		case EPressureWeapon::StakeGun:   return FLinearColor(1.f, 0.85f, 0.7f, 0.6f);  // a dull flash: it is a launcher, not a gun
		case EPressureWeapon::ReactorOrb: return FLinearColor(0.3f, 0.95f, 1.f, 1.f);  // reactor cyan
		default:                          return FLinearColor(0.f, 0.f, 0.f, 0.f);
		}
	}
	static constexpr float MuzzleFlashTime = 0.06f;

	/** The FOV punch drains this fast (an exponential approach to 0, per second): the biggest guns hang longer. */
	static constexpr float PunchSettle = 12.f;
	static float PunchSettleFor(EPressureWeapon W)
	{
		return W == EPressureWeapon::Railcannon || W == EPressureWeapon::ReactorOrb ? 7.f : W == EPressureWeapon::SuperShotgun || W == EPressureWeapon::StakeGun ? 9.f : PunchSettle;
	}
	/** A dash punches the FOV like a heavy shot (2026-12-27). */
	static constexpr float DashPunch = 2.5f;
	static constexpr float DashSettle = 8.f;
	/** Degrees the view tightens while a shot charges up (the Railcannon, the Reactor Orb), before it punches out. */
	static constexpr float ChargeZoom = 4.f;
	static float ChargeTighten(float Alpha) { return ChargeZoom * FMath::Square(FMath::Clamp(Alpha, 0.f, 1.f)); }

	/** A shot's own kick (2026-12-27): the view thrown up and back, a little to one side, each gun recovering at its own pace.
	 *  It carries most of a shot's jolt; the random shake keeps only FireShake of its size (the rumble keeps all of it). */
	static constexpr float FireShake = 0.5f;
	struct FFireKick { float Up; float Back; float Settle; }; // degrees, cm, per second
	static FFireKick FireKick(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::AssaultRifle:    return { 0.25f, 0.4f, 22.f };
		case EPressureWeapon::MachineGun:      return { 0.22f, 0.4f, 24.f };
		case EPressureWeapon::Nailgun:         return { 0.3f,  0.4f, 20.f };
		case EPressureWeapon::GrenadeLauncher: return { 1.f,   1.5f, 10.f };
		case EPressureWeapon::RocketArm:       return { 1.3f,  2.f,  9.f };
		case EPressureWeapon::Shotgun:         return { 1.4f,  2.f,  9.f };
		case EPressureWeapon::HandCannon:      return { 1.6f,  1.8f, 13.f };
		case EPressureWeapon::StakeGun:        return { 1.6f,  2.2f, 8.f };
		case EPressureWeapon::SniperRifle:     return { 1.7f,  2.2f, 8.f };
		case EPressureWeapon::ReactorOrb:      return { 1.8f,  2.5f, 6.f };
		case EPressureWeapon::SawedOff:        return { 1.9f,  2.5f, 10.f };
		case EPressureWeapon::SuperShotgun:    return { 1.9f,  2.5f, 7.f };
		case EPressureWeapon::Railcannon:      return { 2.f,   2.5f, 6.f };
		default:                               return { 0.f,   0.f,  12.f };
		}
	}

	/** Degrees a blast or a wound pushes your view, for this much trauma. */
	static float PushDegrees(float Trauma) { return FMath::Min(3.f * Trauma, 1.8f); }
	/** The view thrown along Push (the view's own frame: X ahead, Y right): shoved back it looks up, shoved right it swings right. */
	static FRotator PushKick(const FVector& Push, float Degrees)
	{
		const FVector P = Push.GetSafeNormal();
		return FRotator(-P.X * Degrees, P.Y * Degrees, P.Y * Degrees * 0.5f);
	}

	/** Controller rumble follows the shake: this strong (0..1) at this much trauma, refreshed every RumbleEvery seconds. */
	static float RumbleFor(float Trauma) { return Trauma < 0.05f ? 0.f : FMath::Clamp(FMath::Square(Trauma) * 1.6f, 0.f, 1.f); }
	static constexpr float RumbleEvery = 0.1f;

	/** Trauma after adding Amount, never past Cap (a held weapon) or 1. Adding never lowers trauma that is already higher. */
	static float Add(float Trauma, float Amount, float Cap = 1.f)
	{
		return FMath::Max(Trauma, FMath::Min(Trauma + FMath::Max(Amount, 0.f), FMath::Min(Cap, 1.f)));
	}
	static float Decay(float Trauma, float DeltaSeconds) { return FMath::Max(0.f, Trauma - DecayPerSecond * DeltaSeconds); }

	struct FOffset { FRotator Rotation; FVector Location; };
	/** The view offset at Time for this much trauma, times the player's ScreenShake setting (Scale, 0..1). */
	static FOffset Offset(float Trauma, float Time, float Scale)
	{
		const float Shake = FMath::Square(FMath::Clamp(Trauma, 0.f, 1.f)) * FMath::Clamp(Scale, 0.f, 1.f);
		if (Shake <= 0.f)
		{
			return { FRotator::ZeroRotator, FVector::ZeroVector };
		}
		const float T = Time * Frequency;
		auto Noise = [T](float Seed) { return FMath::PerlinNoise1D(T + Seed); }; // -1..1, smooth
		return { FRotator(MaxPitch * Shake * Noise(0.f), MaxYaw * Shake * Noise(31.7f), MaxRoll * Shake * Noise(77.3f)),
			FVector(0.f, MaxOffset * Shake * Noise(113.9f), MaxOffset * Shake * Noise(151.1f)) };
	}
};

/** Your view on a landing (2026-12-27): it sinks and springs back, deeper the further you fell. A hop does not move it. */
struct FPressureLandDip
{
	float Dip = 0.f;   // cm, negative = down
	float Speed = 0.f; // cm/s

	static constexpr float MinFall = 650.f;  // cm/s: bunny hops and small jumps land slower
	static constexpr float FullFall = 2500.f;
	static constexpr float FullKick = 230.f; // cm/s at FullFall
	static constexpr float MaxDip = 8.f;     // cm
	static constexpr float PitchPerCm = 0.25f; // degrees the view nods for each cm
	static constexpr float Stiffness = 160.f;
	static constexpr float Damping = 18.f;

	void Land(float FallSpeed) { Speed -= FullKick * FMath::Clamp((FallSpeed - MinFall) / (FullFall - MinFall), 0.f, 1.f); }
	void Tick(float DeltaSeconds)
	{
		if (Dip == 0.f && Speed == 0.f) { return; }
		for (float Left = FMath::Min(DeltaSeconds, 0.1f); Left > 0.f; Left -= 1.f / 240.f) // small steps: the same spring at any frame rate
		{
			const float Dt = FMath::Min(Left, 1.f / 240.f);
			Speed += (-Stiffness * Dip - Damping * Speed) * Dt;
			Dip = FMath::Clamp(Dip + Speed * Dt, -MaxDip, MaxDip);
		}
		if (FMath::Abs(Dip) < 0.01f && FMath::Abs(Speed) < 0.1f) { Dip = Speed = 0.f; }
	}
};

/** The held weapon's own life in first person (2026-12-17): it lags behind your look (sway), rocks as you run (bob), and dips
 * when you land. Cosmetic and local only; Reduce motion turns it off. Pure, so it is unit-tested. */
struct FPressureViewFeel
{
	FVector Sway = FVector::ZeroVector;       // cm, already smoothed
	FRotator SwayRot = FRotator::ZeroRotator;
	float BobPhase = 0.f;
	float BobWeight = 0.f;                    // 0 standing or in the air, 1 running
	float Dip = 0.f;                          // cm, negative = down
	float DipSpeed = 0.f;

	static constexpr float SwayPerDegree = 0.012f; // cm of lag per degree a second of look
	static constexpr float MaxSway = 3.f;          // cm
	static constexpr float SwayTurn = 0.006f;      // degrees of tilt per degree a second
	static constexpr float MaxSwayTurn = 4.f;
	static constexpr float SwaySettle = 10.f;      // per second
	static constexpr float RunSpeed = 600.f;       // cm/s for a full bob
	static constexpr float BobHz = 1.8f;           // steps a second at RunSpeed (one left-right cycle per two steps)
	static constexpr float BobSide = 1.2f;         // cm
	static constexpr float BobUp = 0.6f;           // cm
	static constexpr float BobRoll = 1.5f;         // degrees
	static constexpr float MaxDip = 8.f;           // cm
	static constexpr float DipStiffness = 180.f;
	static constexpr float DipDamping = 16.f;

	/** How hard a landing at FallSpeed (cm/s, downward) kicks the weapon down: 0..1. */
	static float LandKick(float FallSpeed) { return FMath::Clamp((FallSpeed - 300.f) / 1200.f, 0.f, 1.f); }

	/** One frame. LookRate: degrees a second (pitch, yaw). GroundSpeed: horizontal cm/s. LandSpeed: the fall speed if you
	 * landed this frame, else 0. */
	void Step(float Dt, const FRotator& LookRate, float GroundSpeed, bool bGrounded, float LandSpeed)
	{
		if (Dt <= 0.f)
		{
			return;
		}
		const float Blend = 1.f - FMath::Exp(-SwaySettle * Dt);
		// Turning right leaves the weapon behind on the left and rolls it into the turn; looking up leaves it low.
		const FVector SwayTarget(0.f, FMath::Clamp(-LookRate.Yaw * SwayPerDegree, -MaxSway, MaxSway), FMath::Clamp(-LookRate.Pitch * SwayPerDegree, -MaxSway, MaxSway));
		const FRotator TurnTarget(FMath::Clamp(LookRate.Pitch * SwayTurn, -MaxSwayTurn, MaxSwayTurn), FMath::Clamp(-LookRate.Yaw * SwayTurn, -MaxSwayTurn, MaxSwayTurn), FMath::Clamp(LookRate.Yaw * SwayTurn, -MaxSwayTurn, MaxSwayTurn));
		Sway = FMath::Lerp(Sway, SwayTarget, Blend);
		SwayRot = FMath::Lerp(SwayRot, TurnTarget, Blend);
		const float Run = bGrounded ? FMath::Clamp(GroundSpeed / RunSpeed, 0.f, 1.f) : 0.f;
		BobWeight = FMath::FInterpTo(BobWeight, Run, Dt, 8.f);
		BobPhase = FMath::Fmod(BobPhase + Dt * PI * BobHz * FMath::Clamp(GroundSpeed / RunSpeed, 0.6f, 1.4f), 2.f * PI);
		if (LandSpeed > 0.f)
		{
			DipSpeed -= LandKick(LandSpeed) * 140.f;
		}
		DipSpeed += (-DipStiffness * Dip - DipDamping * DipSpeed) * Dt;
		Dip = FMath::Clamp(Dip + DipSpeed * Dt, -MaxDip, MaxDip);
	}

	FVector Offset() const
	{
		return Sway + FVector(0.f, BobSide * BobWeight * FMath::Sin(BobPhase), BobUp * BobWeight * FMath::Sin(2.f * BobPhase) + Dip);
	}
	FRotator Rotation() const
	{
		return SwayRot + FRotator(-Dip * 0.6f, 0.f, BobRoll * BobWeight * FMath::Sin(BobPhase));
	}
};
