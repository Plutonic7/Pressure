// PRESSURE - floor ice (2026-12-21): the Freeze Ray leaves round patches where its beam lands on a floor. Ice keeps your
// speed: friction and braking nearly vanish and a slide stops losing speed. It adds no speed and leaves the cap alone.
// Pure rules, unit-tested (Tests/PressureIceTest.cpp).

#pragma once

#include "CoreMinimal.h"

struct FPressureIceRules
{
	/** Patches are 150 cm across. */
	static constexpr float Radius = 75.f;
	/** A floor point this far above or below a patch's centre isn't on it (another floor, or a step). */
	static constexpr float HalfHeight = 40.f;
	/** Painting this close to a patch's centre refreshes it instead of laying another. */
	static constexpr float RefreshDistance = 50.f;
	/** Seconds a patch lasts; the last FadeTime of it fades out. */
	static constexpr float Life = 8.f;
	static constexpr float FadeTime = 1.f;
	/** Patches one player can have at once; past that, painting removes their oldest. */
	static constexpr int32 MaxPerPlayer = 60;
	/** Ground friction and walking braking on ice, of what they are off it. */
	static constexpr float GripScale = 0.1f;

	/** Floors take ice; walls, ceilings and too-steep slopes don't. Normal is the hit surface's, unit length. */
	static bool TakesIce(const FVector& Normal, float WalkableFloorZ) { return Normal.Z >= WalkableFloorZ; }

	/** Up is the floor's normal where the patch lies: on a ramp the ice is as wide along the slope as on the flat. */
	static bool IsOnPatch(const FVector& Foot, const FVector& Centre, const FVector& Up = FVector::UpVector)
	{
		const FVector Off = Foot - Centre;
		const float Height = FVector::DotProduct(Off, Up);
		return FMath::Abs(Height) <= HalfHeight && (Off - Up * Height).SizeSquared() <= FMath::Square(Radius);
	}

	/** A patch by an edge stops where the floor does. The server measures the floor along Spokes evenly spaced directions and
	 *  keeps how much of the full Radius each reaches (255 = all of it); between two spokes the edge is a straight line, so a
	 *  straight ledge comes out straight. The material (Scripts/make_ice_patch_material.py) cuts the picture the same way. */
	static constexpr int32 Spokes = 16;
	/** The spoke's full length along the patch's own plane, from its centre. Its bearing is in world XY. */
	static FVector Spoke(int32 Index, const FVector& Up)
	{
		const float Angle = UE_TWO_PI * Index / Spokes;
		const FVector Flat(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		return (Flat - FVector::UpVector * (FVector::DotProduct(Flat, Up) / FMath::Max(Up.Z, 0.01))).GetSafeNormal() * Radius;
	}
	/** Where the spoke ends in world XY, from the centre. A full one goes slightly past the disc, so the lines between never cut it. */
	static FVector2D SpokeEnd(int32 Index, uint8 Reach, const FVector& Up)
	{
		return FVector2D(Spoke(Index, Up)) * (Reach == 255 ? 1.03f : Reach / 255.f);
	}
	/** Is this point within the part of the patch that has floor under it? No reaches: all of it has. */
	static bool HasFloor(const FVector& Foot, const FVector& Centre, const FVector& Up, TConstArrayView<uint8> Reach)
	{
		if (Reach.Num() != Spokes) { return true; }
		// Straight down onto the patch's plane along its normal, then between which two spokes?
		const FVector Off = Foot - Centre;
		const FVector2D P(Off - Up * FVector::DotProduct(Off, Up));
		const double Turn = FMath::Atan2(P.Y, P.X) / UE_DOUBLE_TWO_PI;
		const int32 I = FMath::FloorToInt32((Turn < 0.0 ? Turn + 1.0 : Turn) * Spokes) % Spokes;
		const int32 J = (I + 1) % Spokes;
		const FVector2D A = SpokeEnd(I, Reach[I], Up);
		const FVector2D B = SpokeEnd(J, Reach[J], Up);
		return FVector2D::CrossProduct(B - A, P - A) > 0.0; // inside the line from one spoke's end to the next (never, if neither has any floor)
	}

	/** The patch to refresh when painting At: the nearest centre within RefreshDistance, or INDEX_NONE to lay a new one. */
	static int32 FindRefresh(const TArray<FVector>& Centres, const FVector& At)
	{
		int32 Best = INDEX_NONE;
		float BestDist = FMath::Square(RefreshDistance);
		for (int32 i = 0; i < Centres.Num(); ++i)
		{
			const float D = FVector::DistSquared(Centres[i], At);
			if (D <= BestDist) { Best = i; BestDist = D; }
		}
		return Best;
	}

	static bool MustRemoveOldest(int32 OwnCount) { return OwnCount >= MaxPerPlayer; }

	/** Holding the beam on one spot refreshes its patch at most this often, not on every 0.05 s tick. */
	static constexpr float RefreshAfter = 0.5f;
	static bool ShouldRefresh(float Age) { return Age >= RefreshAfter; }

	/** 1 while fresh, fading to 0 over the last FadeTime of its Life. */
	static float Opacity(float Age) { return FMath::Clamp((Life - Age) / FadeTime, 0.f, 1.f); }

	/** A new patch grows over the floor this fast. Only when first laid: a refresh doesn't replay it. */
	static constexpr float GrowTime = 0.2f;
	static float Grown(float SinceLaid) { return FMath::Clamp(SinceLaid / GrowTime, 0.f, 1.f); }

	static float GroundFriction(float Base, bool bOnIce) { return bOnIce ? Base * GripScale : Base; }
	static float WalkBraking(float Base, bool bOnIce) { return bOnIce ? Base * GripScale : Base; }
	/** A slide on ice loses nothing: no friction, no braking. */
	static float SlideFriction(float Base, bool bOnIce) { return bOnIce ? 0.f : Base; }
	static float SlideBraking(float Base, bool bOnIce) { return bOnIce ? 0.f : Base; }
	/** How much of the slide's glide time a frame uses up: none on ice, so the late friction never starts while you stay on it. */
	static float GlideTimeStep(float DeltaSeconds, bool bOnIce) { return bOnIce ? 0.f : DeltaSeconds; }

	/** The Freeze Ray's skill move, Skate: a beam hit landed while you slide on ice at SkateSpeed or more. Once per slide:
	 *  Slide counts your slides, LastSkateSlide is the one that last earned it. */
	static constexpr float SkateSpeed = 1200.f;
	static bool IsSkate(bool bSlidingOnIce, float Speed, int32 Slide, int32 LastSkateSlide)
	{
		return bSlidingOnIce && Speed >= SkateSpeed && Slide != LastSkateSlide;
	}
};
