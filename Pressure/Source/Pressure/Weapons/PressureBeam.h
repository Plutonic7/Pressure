// PRESSURE - the lightning gun's beam as you see it: when it is on and the shape of the bolt. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"

struct FPressureBeamRules
{
	/** How often the bolt takes a new shape, a second. Fixed, so it crackles the same at any frame rate. */
	static constexpr float JagRate = 30.f;
	static constexpr float SegmentLength = 55.f; // cm
	static constexpr int32 MinSegments = 4;
	static constexpr int32 MaxSegments = 28;
	/** Someone else's beam stays on this long after its last tick (ticks come every 0.05 s; the rest is network jitter). */
	static constexpr float HoldSlack = 0.12f;

	/** Yours is on exactly while you hold the trigger; anyone else's while the server's ticks keep arriving. */
	static bool IsOn(bool bLocal, bool bHolding, float SinceLastTick) { return bLocal ? bHolding : SinceLastTick < HoldSlack; }

	static int32 Segments(float Length) { return FMath::Clamp(FMath::RoundToInt(Length / SegmentLength), MinSegments, MaxSegments); }

	/** The freeze ray's lens in its model's own space (cm): where its beam starts. */
	static FVector FrostLens() { return FVector(42.45f, 0.f, 7.f); }
	/** One straight shaft from Start to End, as a transform for the engine's cylinder (100 cm across and tall, along its Z). */
	static FTransform Shaft(const FVector& Start, const FVector& End, float Width)
	{
		const FVector Along = End - Start;
		const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
		return FTransform(Turn, Start + Along * 0.5f, FVector(Width / 100.f, Width / 100.f, FMath::Max(Along.Size(), 0.1) / 100.f));
	}

	/** The bolt's joints from Start to End: both ends exact, each joint between pushed sideways by up to Amplitude. */
	static void Bolt(const FVector& Start, const FVector& End, float Amplitude, FRandomStream& Random, TArray<FVector>& Out)
	{
		const int32 Count = Segments(FVector::Dist(Start, End));
		FVector Side, Up;
		(End - Start).GetSafeNormal().FindBestAxisVectors(Side, Up);
		Out.Reset(Count + 1);
		Out.Add(Start);
		for (int32 i = 1; i < Count; ++i)
		{
			const float Angle = Random.FRandRange(0.f, UE_TWO_PI);
			const float T = static_cast<float>(i) / Count;
			// Tighter at the gun, where it is inches from your eye and any jitter looks huge.
			const float Off = Random.FRandRange(0.35f, 1.f) * Amplitude * FMath::Min(1.f, T * 3.f);
			Out.Add(FMath::Lerp(Start, End, T) + (Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Off);
		}
		Out.Add(End);
	}
};
