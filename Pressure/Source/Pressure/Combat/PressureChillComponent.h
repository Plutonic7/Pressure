// PRESSURE - Chill on a player or a training dummy (2026-12-21). The server adds it when the Freeze Ray hits and drains it
// (rules: Combat/PressureChill.h); the value replicates to everyone, since the chilled player's own movement needs it and
// the blue bar over their head needs it on every other screen. Ticks only while there is Chill to drain.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/PressureChill.h"
#include "PressureChillComponent.generated.h"

UCLASS(ClassGroup=(Pressure))
class PRESSURE_API UPressureChillComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPressureChillComponent();

	/** 0 to 100. */
	float GetChill() const { return Chill; }
	/** Server: the Chill to repeat a client's move with, given the one it says it used (FPressureChillHistory). */
	uint8 ServerAccept(uint8 Claimed) const;
	/** Server: one Freeze Ray tick landed. */
	void ServerHit();
	/** Server: back to none (death). */
	void ServerReset();

	/** The Chill on Actor, or 0 if it has no Chill component. */
	static float ChillOf(const AActor* Actor);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** The replicated value; the server's working copy is State. */
	UPROPERTY(Replicated) float Chill = 0.f;
	FPressureChill State;
	/** Server: what Chill was over the last half second. */
	FPressureChillHistory History;
	/** Server: State changed. */
	void ServerPublish();
};
