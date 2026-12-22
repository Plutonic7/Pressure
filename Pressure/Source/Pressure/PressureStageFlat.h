#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "PressureStageFlat.generated.h"

class UPointLightComponent;
class USoundBase;

/** One of the two liftable shop fronts on False Front. The mesh pivot is at floor level. */
UCLASS()
class PRESSURE_API APressureStageFlat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	APressureStageFlat();
	virtual void Tick(float DeltaSeconds) override;

	/** Set on Market. The other flat takes the opposite half of the cycle. */
	UPROPERTY(EditInstanceOnly, Category="Stage")
	bool bStartsRaised = false;

	static constexpr float Interval = 75.f;
	static constexpr float Warning = 5.f;
	static constexpr float TravelTime = 1.2f;
	static constexpr float Rise = 510.f;

	static bool WantsOpen(float Elapsed, bool bFirst);
	static bool IsCalling(float Elapsed, bool bFirst);

private:
	UPROPERTY(VisibleAnywhere, Category="Stage")
	TObjectPtr<UPointLightComponent> Cue;

	UPROPERTY()
	TObjectPtr<USoundBase> Knock;

	bool bWasCalling = false;
	float SecondKnock = 0.f;
};
