// PRESSURE - for the console test commands: a long, clear stretch of wall high enough to wall run on.

#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "Weapons/PressureIce.h"

struct FPressureDrillWall
{
	FVector Start = FVector::ZeroVector; // on the wall
	FVector Normal = FVector::ZeroVector;
	FVector Along = FVector::ZeroVector; // the way to run

	/** The nearest to From that is Length cm long with Clear cm of open space in front, or false. */
	static bool Find(const UWorld* World, const FVector& From, float Length, float Clear, const AActor* Ignore, FPressureDrillWall& Out)
	{
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureDrillWall), false, Ignore);
		float Best = MAX_flt;
		for (int32 I = 0; I < 1600; ++I)
		{
			const FVector At = From + FVector((I % 40 - 20) * 200.f, (I / 40 - 20) * 200.f, 0.f);
			FHitResult Floor;
			if (FVector::DistSquared(At, From) >= Best || !World->LineTraceSingleByChannel(Floor, At + FVector(0.f, 0.f, 50.f), At - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params) || Floor.bStartPenetrating) { continue; }
			for (int32 Way = 0; Way < 4; ++Way)
			{
				const FVector Eye = Floor.ImpactPoint + FVector(0.f, 0.f, 420.f);
				FHitResult Wall;
				if (!World->LineTraceSingleByChannel(Wall, Eye, Eye + FRotator(0.f, Way * 90.f, 0.f).Vector() * 300.f, ECC_Visibility, Params) || Wall.bStartPenetrating || FMath::Abs(Wall.ImpactNormal.Z) > 0.05f) { continue; }
				const FVector N = Wall.ImpactNormal;
				for (const float Sign : { 1.f, -1.f })
				{
					const FVector D = FPressureIceRules::Axes(N).A * Sign;
					bool bGood = true;
					for (float S = 0.f; bGood && S <= Length; S += 50.f)
					{
						for (const float Z : { 80.f, -80.f, -260.f })
						{
							const FVector P = Wall.ImpactPoint + D * S + FVector(0.f, 0.f, Z);
							FHitResult Hit;
							bGood = bGood && World->LineTraceSingleByChannel(Hit, P + N * Clear, P - N * 5.f, ECC_Visibility, Params) && !Hit.bStartPenetrating
								&& FMath::Abs(Hit.Distance - Clear) < 2.f && FVector::DotProduct(Hit.ImpactNormal, N) > 0.99f;
						}
					}
					if (bGood)
					{
						Best = FVector::DistSquared(At, From);
						Out = { Wall.ImpactPoint, N, D };
					}
				}
			}
		}
		return Best < MAX_flt;
	}
};
