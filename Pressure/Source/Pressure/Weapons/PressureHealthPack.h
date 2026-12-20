// PRESSURE - a vent in the map (it was the health pack): walk over it to lose 14% pressure, then it is gone for 10 s with a clock over it.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PressureHealthPack.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UTextRenderComponent;

UCLASS()
class PRESSURE_API APressureHealthPack : public AActor
{
	GENERATED_BODY()

public:
	APressureHealthPack();

	static constexpr float VentAmount = 14.f; // the old +50 health, in percent
	static constexpr float CooldownTime = 10.f;

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_Taken();

	UPROPERTY(ReplicatedUsing=OnRep_Taken) bool bTaken = false;
	float Remaining = 0.f; // counted down on every machine from the moment it is taken
	int32 ShownSecond = INDEX_NONE; // last second written to Label, so SetText only rebuilds the text mesh when it changes

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Trigger;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Bar;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Cross;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Label;
};
