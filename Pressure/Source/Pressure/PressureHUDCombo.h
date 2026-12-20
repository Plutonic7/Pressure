// PRESSURE - combo meter layout and motion, shared by the canvas and its tests. No world access.
// Positions are in the prototype's units, centred on the letter: 1.25 of them make one pixel at 1080p (MeterScale).
// The numbers come from the approved prototype, design/ux/hud-mockups/round6/rupture.js.
#pragma once

#include "CoreMinimal.h"

namespace PressureHUDCombo
{
	constexpr int32 Ranks = 7;           // D C B A S SS SSS
	constexpr float MeterScale = 1.25f;  // 25% bigger (Quinn 2026-12-19)
	constexpr float FromRight = 275.4f;  // the letter's centre on a 1080p screen: every rank shares it
	constexpr float FromTop = 173.75f;
	constexpr int32 FeedRows = 5;
	constexpr float Arrive = .145f;      // the new letter breaks through the old one at this moment
	constexpr float ChangeTime = .45f;   // and the last shard is gone by this one
	constexpr float CalmFade = .09f;     // Reduce motion: a plain cross-fade

	/** One rank's letter: its cell in T_ComboSteel and T_ComboCore, and where that cell sits around the centre. */
	struct FLetter
	{
		float U, V, CellW;   // atlas pixels; every cell is 512 high
		float W, H, X, Y;    // drawn size, and the cell's top left corner
		float RX, RY;        // half the size of the visible steel
		float GlassScale;    // T_ComboGlassN pixels to meter units
		float Radius;        // how far the pieces fly
	};

	inline const FLetter& Letter(int32 Rank)
	{
		static const FLetter Letters[Ranks] = {
			{    0.f,   0.f, 384.f, 137.25f, 183.f,  -65.77f,  -91.14f,  48.61f,  79.35f, 183.f / 193.f,  91.f },
			{  384.f,   0.f, 384.f, 143.25f, 191.f,  -69.57f,  -95.50f,  48.31f,  82.44f, 191.f / 211.f, 111.f },
			{  768.f,   0.f, 384.f, 146.25f, 195.f,  -68.94f,  -98.07f,  51.42f,  83.60f, 195.f / 234.f, 126.f },
			{ 1152.f,   0.f, 384.f, 153.00f, 204.f,  -76.30f, -101.60f,  57.97f,  89.25f, 204.f / 257.f, 139.f },
			{ 1536.f,   0.f, 384.f, 162.00f, 216.f,  -81.42f, -108.42f,  61.17f,  92.81f, 216.f / 310.f, 155.f },
			{    0.f, 512.f, 832.f, 359.13f, 221.f, -178.48f, -110.93f, 112.01f,  89.35f, 221.f / 304.f, 167.f },
			{  832.f, 512.f, 832.f, 360.75f, 222.f, -179.51f, -111.22f, 143.09f, 100.81f, 222.f / 329.f, 175.f } };
		return Letters[FMath::Clamp(Rank, 0, Ranks - 1)];
	}

	/** What the meter is doing about the last rank change. Old < 0: nothing was on screen before. */
	struct FChange
	{
		int32 Old = -1;
		int32 New = 0;
		float Age = 10.f;
		bool Up() const { return New > Old; }
		bool Running() const { return Age < ChangeTime; }
	};

	/** The rank whose glass and title show. Going up, the old one holds until the new letter breaks through. -1: none yet. */
	inline int32 VisibleRank(const FChange& C, bool bReduced)
	{
		return !bReduced && C.Up() && C.Age < Arrive ? C.Old : C.New;
	}

	/** 0..1: how far the new letter has come forward. It waits a moment as it cuts through, then stops at the surface. */
	inline float Push(const FChange& C)
	{
		if (!C.Up()) { return 1.f; }
		if (C.Age < Arrive) { return .72f * FMath::Clamp(C.Age / Arrive, 0.f, 1.f); }
		return .72f + .28f * FMath::Clamp((C.Age - Arrive - .024f) / .06f, 0.f, 1.f);
	}
	inline float LetterScale(const FChange& C) { return .57f + .43f * Push(C); }
	inline float LetterAlpha(const FChange& C, bool bReduced)
	{
		if (bReduced) { return FMath::Clamp(C.Age / CalmFade, 0.f, 1.f); }
		return C.Up() ? FMath::Clamp((Push(C) - .15f) / .62f, 0.f, 1.f) : FMath::Clamp(C.Age / .095f, 0.f, 1.f);
	}

	/** White flash on the glass as the new letter lands. */
	inline float Flash(const FChange& C)
	{
		const float Age = C.Age - Arrive;
		return C.Up() && Age >= 0.f ? .75f * FMath::Clamp(1.f - Age / .12f, 0.f, 1.f) : 0.f;
	}
	/** The glass jumps outwards by this much for a tenth of a second. */
	inline float Kick(const FChange& C)
	{
		const float Age = C.Age - Arrive;
		return C.Up() && Age >= 0.f && Age < .102f ? (.017f + .006f * C.New) * FMath::Sin(PI * FMath::Pow(Age / .102f, .58f)) : 0.f;
	}

	/** The old letter breaking up. Losing a rank is a smaller, dimmer version of gaining one. */
	struct FBurst
	{
		float Seams = 0.f;   // 0..1: cracks lighting up before it breaks
		float Life = 0.f;    // 0 = still whole, 1 = gone
		float Travel = 0.f;  // eased distance, 0..1
		float Alpha = 1.f;
		float Force = 1.f;
		float Elapsed = 0.f; // seconds since it broke
	};
	inline FBurst Burst(const FChange& C)
	{
		FBurst B;
		const bool bUp = C.Up();
		B.Elapsed = C.Age - (bUp ? Arrive : .042f);
		B.Force = bUp ? 1.f : .56f;
		B.Seams = bUp ? .83f * FMath::Clamp((C.Age - .044f) / .1f, 0.f, 1.f) : 0.f;
		B.Life = FMath::Clamp(B.Elapsed / (bUp ? .305f : .244f), 0.f, 1.f);
		B.Travel = 1.f - FMath::Pow(1.f - B.Life, 3.9f + .4f * C.New);
		B.Alpha = (bUp || B.Elapsed <= 0.f ? 1.f : .6f) * (1.f - FMath::Clamp((B.Life - .33f) / .67f, 0.f, 1.f));
		return B;
	}

	/** One triangle of a broken letter. */
	struct FChip
	{
		FVector2f P[3];     // corners in the whole letter
		FVector2f Middle;
		float Spin = 0.f;
		float Depth = 0.f;
		float Tip = 0.f;
	};

	/** Cuts a letter's face into small triangles that fit together exactly. The same rank always cuts the same way. */
	inline TArray<FChip> Cut(int32 Rank)
	{
		const FLetter& L = Letter(Rank);
		FRandomStream Rand(754 + Rank);
		const int32 Cols = FMath::CeilToInt(2.f * L.RX / 21.f) + 1, Rows = FMath::CeilToInt(2.f * L.RY / 20.f) + 1;
		TArray<FVector2f> Grid;
		Grid.Reserve((Cols + 1) * (Rows + 1));
		for (int32 j = 0; j <= Rows; ++j)
		{
			for (int32 i = 0; i <= Cols; ++i)
			{
				const float JitterX = (Rand.FRand() - .5f) * 5.f, JitterY = (Rand.FRand() - .5f) * 6.f;
				Grid.Emplace((i - Cols * .5f) * 21.f + (j % 2 ? 4.f : -4.f) + JitterX, (j - Rows * .5f) * 20.f + JitterY);
			}
		}
		TArray<FChip> Chips;
		Chips.Reserve(2 * Cols * Rows);
		auto Slice = [&](const FVector2f& A, const FVector2f& B, const FVector2f& C)
		{
			FChip Chip;
			Chip.P[0] = A; Chip.P[1] = B; Chip.P[2] = C;
			Chip.Middle = (A + B + C) / 3.f;
			const float Side = Rand.FRand() < .5f ? -1.f : 1.f;
			Chip.Spin = Side * (1.7f + Rand.FRand() * 4.5f);
			Chip.Depth = Rand.FRand();
			Chip.Tip = Rand.FRand();
			Chips.Add(Chip);
		};
		for (int32 j = 0; j < Rows; ++j)
		{
			for (int32 i = 0; i < Cols; ++i)
			{
				const FVector2f A = Grid[j * (Cols + 1) + i], B = Grid[j * (Cols + 1) + i + 1];
				const FVector2f D = Grid[(j + 1) * (Cols + 1) + i], E = Grid[(j + 1) * (Cols + 1) + i + 1];
				if (j % 2) { Slice(A, B, E); Slice(E, D, A); }
				else { Slice(B, A, D); Slice(D, E, B); }
			}
		}
		return Chips;
	}

	/** Where a corner of a chip is now. Pieces fly straight out from the centre and tumble; none of them fall. */
	inline FVector2f Fly(const FChip& Chip, int32 Corner, int32 NewRank, const FBurst& B)
	{
		const FVector2f Local = Chip.P[Corner] - Chip.Middle;
		if (B.Elapsed <= 0.f) { return Chip.P[Corner] * (1.f + .065f * FMath::Square(B.Seams / .83f)); }
		const float Start = FMath::Max(1.f, Chip.Middle.Size());
		const float Radius = Letter(NewRank).Radius * B.Force;
		const float Reach = FMath::Min((.891f + .066f * Chip.Tip + .006f * NewRank) * Radius, (.52f + .007f * NewRank) * Radius + .84f * Start);
		const float R = Start + FMath::Max(0.f, Reach - Start) * B.Travel;
		const float Angle = Chip.Spin * (B.Travel * .54f + B.Life * .46f);
		const float Size = (.73f - .36f * B.Travel) * (.82f + .34f * Chip.Depth);
		const float Flat = Size * FMath::Cos(B.Travel * (.42f + .92f * Chip.Tip)); // turning away from you
		const float Co = FMath::Cos(Angle), Si = FMath::Sin(Angle);
		return Chip.Middle * (R / Start) + FVector2f(Co * Flat * Local.X - Si * Size * Local.Y, Si * Flat * Local.X + Co * Size * Local.Y);
	}

	/** A loose shard of glass hanging around the letter from B up. */
	struct FShard
	{
		float Angle = 0.f, Radius = 0.f, W = 0.f, H = 0.f, Turn = 0.f, Phase = 0.f;
		int32 Speed = 1;
	};
	inline TArray<FShard> Shards(int32 Rank)
	{
		static const int32 Counts[Ranks] = { 0, 0, 20, 25, 64, 72, 83 };
		static const float Near[Ranks] = { 0.f, 0.f, 76.f, 90.f, 115.f, 116.f, 123.f };
		static const float Spread[Ranks] = { 0.f, 0.f, 85.f, 85.f, 120.f, 100.f, 114.f };
		static const float Floor[Ranks] = { 0.f, 0.f, 109.f, 128.f, 147.f, 0.f, 0.f }; // keeps them off the title; SS and SSS run behind it
		Rank = FMath::Clamp(Rank, 0, Ranks - 1);
		const bool bHigh = Rank >= 4;
		FRandomStream Rand(799);
		TArray<FShard> Out;
		for (int32 j = 0; j < Counts[Rank]; ++j)
		{
			FShard Q;
			Q.Angle = Rand.FRand() * 2.f * PI;
			Q.Radius = Near[Rank] + FMath::Square(Rand.FRand()) * Spread[Rank];
			Q.H = 4.f + FMath::Square(Rand.FRand()) * (bHigh ? 51.f : 26.f);
			Q.W = Q.H * (.12f + .32f * Rand.FRand());
			Q.Turn = Q.Angle - .92f + Rand.FRand() * .87f;
			Q.Phase = j * 2.31f;
			Q.Speed = j % 3 == 1 ? 2 : 1;
			if (Floor[Rank] > 0.f && Q.Radius * (FMath::Sin(Q.Angle) + FMath::Cos(Q.Angle) * (bHigh ? .17f : .12f)) + Q.H * .68f > Floor[Rank]) { continue; }
			Out.Add(Q);
		}
		return Out;
	}

	/** The letter's lit height: how much of the rank is charged, sinking as its time runs out. */
	inline float Fill(float Charge, float TimeLeft) { return FMath::Clamp(Charge, 0.f, 1.f) * FMath::Clamp(TimeLeft, 0.f, 1.f); }
}
