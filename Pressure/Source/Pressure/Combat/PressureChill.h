// PRESSURE - Chill (2026-12-21): the Freeze Ray's build-up on whoever it hits. More Chill, slower movement, up to 50%
// slower when full. Drains once you go 5 s without being hit. Pure rules, unit-tested (Tests/PressureChillTest.cpp).

#pragma once

#include "CoreMinimal.h"

struct FPressureChillRules
{
	static constexpr float Max = 100.f;
	/** Added by each Freeze Ray tick that hits: 40 ticks, 2 s of beam, fill the bar. */
	static constexpr float PerHit = 2.5f;
	/** Seconds after the last hit before Chill drains, and how fast it drains then (a second from full to gone). */
	static constexpr float DrainDelay = 5.f;
	static constexpr float DrainRate = 100.f;
	/** Full Chill: 50% slower. The hard ceiling. */
	static constexpr float MaxSlow = 0.5f;
	/** Speed over the chilled limit bleeds away over about this long (95% of it), rather than being cut. */
	static constexpr float BleedTime = 0.5f;

	/** What a chilled player's speeds are multiplied by: 1 with no Chill, 0.5 when full. */
	static float SpeedScale(float Chill)
	{
		return 1.f - MaxSlow * FMath::Clamp(Chill / Max, 0.f, 1.f);
	}

	/**
	 * Speed this frame for someone going Speed against a chilled Limit: unchanged under it, otherwise the excess decays
	 * toward it. No state, so it is the same in prediction and replay, and the same at any frame rate.
	 */
	static float BleedSpeed(float Speed, float Limit, float DeltaSeconds)
	{
		if (Speed <= Limit) { return Speed; }
		return Limit + (Speed - Limit) * FMath::Exp(-3.f * DeltaSeconds / BleedTime);
	}

	/** The blue bar over a chilled head: shown at any Chill, empty at none and full at Max. */
	static bool ShowsBar(float Chill) { return Chill > 0.f; }
	static float BarFraction(float Chill) { return FMath::Clamp(Chill / Max, 0.f, 1.f); }

	/** The frost on a chilled player's own screen (M_FrostScreen, APressureCharacter::UpdateFrostScreen). How far in it
	 *  reaches from each edge, in screen heights: a third of the way to the centre at full Chill, so the middle where
	 *  you aim always stays clear. The material's Reach parameter is this value. */
	static constexpr float MaxFrostReach = 0.17f;
	static float FrostReach(float Chill) { return MaxFrostReach * BarFraction(Chill); }
	/** Only the chilled player's own view frosts; everyone else sees the bar over their head. */
	static bool FrostOnScreen(bool bOwnView, float Chill) { return bOwnView && Chill > 0.f; }
	/** The reach shown this frame: eases toward the Chill's (which arrives in 2.5 steps over the network) both ways, so a
	 *  thaw shrinks the last of it away; on death it is gone at once. */
	static float FrostShown(float Shown, float Target, float DeltaSeconds, bool bDead)
	{
		if (bDead)
		{
			return 0.f;
		}
		const float Next = FMath::FInterpTo(Shown, Target, DeltaSeconds, 8.f);
		return Target <= 0.f && Next < 0.001f ? 0.f : Next;
	}
};

/**
 * Chill as movement uses it, and as it is sent with each move: in half points, so both machines compute with the same number.
 * A joined player moves with the Chill they know of, which is a round trip behind by the time the server repeats the move. So each
 * move says which Chill it was made with, and the server takes its word if that was true within the last Window seconds.
 */
struct FPressureChillHistory
{
	static constexpr double Window = 0.5;
	static uint8 Pack(float Chill) { return static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(Chill, 0.f, FPressureChillRules::Max) * 2.f)); }
	static float Unpack(uint8 Packed) { return Packed * 0.5f; }

	/** Server: the Chill is Chill from Now on. */
	void Note(float Chill, double Now)
	{
		const uint8 Value = Pack(Chill);
		if (Value != Changes.Last().Value) { Changes.Add({ Now, Value }); }
		// The one in force as the window opens is still needed; older ones are not.
		while (Changes.Num() > 1 && Changes[1].Since <= Now - Window) { Changes.RemoveAt(0, EAllowShrinking::No); }
	}

	/** Server: the Chill to repeat a move with when the client says it used Claimed: that, or the nearest that was true lately. */
	uint8 Accept(uint8 Claimed, double Now) const
	{
		uint8 Least = Changes.Last().Value, Most = Least;
		for (int32 i = Changes.Num() - 2; i >= 0 && Changes[i + 1].Since > Now - Window; --i) // each held until the next began
		{
			Least = FMath::Min(Least, Changes[i].Value);
			Most = FMath::Max(Most, Changes[i].Value);
		}
		return FMath::Clamp(Claimed, Least, Most);
	}

private:
	struct FChange
	{
		double Since;
		uint8 Value;
	};
	/** Oldest first; never empty. */
	TArray<FChange> Changes = { { 0.0, 0 } };
};

/** One player's (or dummy's) Chill. The server owns it and replicates Value. */
struct FPressureChill
{
	float Value = 0.f;
	float SinceHit = 0.f;

	void Hit()
	{
		Value = FMath::Min(Value + FPressureChillRules::PerHit, FPressureChillRules::Max);
		SinceHit = 0.f;
	}

	void Tick(float DeltaSeconds)
	{
		const float Before = SinceHit;
		SinceHit += DeltaSeconds;
		const float Draining = FMath::Clamp(SinceHit - FMath::Max(Before, FPressureChillRules::DrainDelay), 0.f, DeltaSeconds);
		Value = FMath::Max(0.f, Value - FPressureChillRules::DrainRate * Draining);
	}

	void Reset()
	{
		Value = 0.f;
		SinceHit = 0.f;
	}
};
