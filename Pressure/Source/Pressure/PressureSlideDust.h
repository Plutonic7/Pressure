// PRESSURE - a light trail of dust on the ground while a player slides (2026-12-19).
// Cosmetic, worked out on every machine from the replicated movement mode. Same style as the air puff and the blood:
// instanced meshes, no particle system. Kept small, few and quick so it does not distract.

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PressureSlideDust.generated.h"

/** Pure rules for the slide dust, unit-tested. */
struct PRESSURE_API FPressureSlideDustRules
{
	static constexpr float EmitEvery = 0.045f; // seconds between kicks of dust while sliding
	static constexpr int32 PerKick = 2;        // grains per kick, one from each foot's side
	static constexpr float Life = 0.42f;       // seconds a grain lasts
	static constexpr int32 MaxGrains = 24;     // never more than this many at once
	static constexpr float GrainSize = 0.045f; // of the 100 cm sphere: a 4.5 cm mote at its largest
	/** Size of a grain (fraction of GrainSize) at Age01 of its life: pops in, then shrinks away. */
	static float GrainScale(float Age01)
	{
		const float A = FMath::Clamp(Age01, 0.f, 1.f);
		return FMath::SmoothStep(0.f, 0.15f, A) * (1.f - FMath::SmoothStep(0.35f, 1.f, A));
	}
};

UCLASS()
class PRESSURE_API UPressureSlideDust : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UPressureSlideDust();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FGrain { FVector At; FVector Velocity; float Age; };
	TArray<FGrain> Grains;
	float SinceKick = 0.f;
};
