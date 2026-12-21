// PRESSURE - the Zweihander harpoon. The server flies the blade and judges the hit; whoever gets reeled
// (you) predicts the reel in their own movement component.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PressureHarpoon.h"
#include "PressureHarpoonComponent.generated.h"

class APressureCharacter;
class UStaticMeshComponent;

/** What everyone needs to draw the sword and cable. */
USTRUCT()
struct FPressureHarpoonNet
{
	GENERATED_BODY()

	UPROPERTY() uint8 Phase = 0; // EHarpoonPhase
	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector::ForwardVector;
	UPROPERTY() TObjectPtr<APressureCharacter> Target = nullptr;
	UPROPERTY() float CooldownLength = 0.f;
	UPROPERTY() uint8 Redirects = 0; // the blade was shot mid-flight and turned
};

UCLASS()
class PRESSURE_API UPressureHarpoonComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPressureHarpoonComponent();

	/** Owner: fire with the greatsword on your arm. */
	void Throw();
	/** 1 = ready, less while it's out or recovering. For the HUD. */
	float GetReadyAlpha() const;
	bool IsAttachedTo(const APressureCharacter* Who) const;
	/** Server: your own gunshot passing through your flying blade sends it where you aim (a trick). */
	void TryTrickShot(const FVector& Origin, const FVector& Dir, float Range);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(Server, Reliable)
	void ServerThrow(FVector_NetQuantizeNormal Dir);

private:
	APressureCharacter* Character() const;
	EHarpoonPhase Phase() const { return static_cast<EHarpoonPhase>(Net.Phase); }
	void Advance(const FHarpoonEvent& Event);
	void ServerTick(float DeltaTime);
	void ServerFly(float DeltaTime);
	void ServerAttached();
	void Attach(APressureCharacter* Victim);
	void Kick(APressureCharacter* Victim);
	void Strike(AActor* Victim, const FVector& Point);
	/** Stops whoever is being reeled. */
	void Release();
	void Draw();

	UFUNCTION()
	void OnRep_Net();

	UPROPERTY(ReplicatedUsing=OnRep_Net) FPressureHarpoonNet Net;
	UPROPERTY(Transient) TObjectPtr<APressureCharacter> Reeled; // server: who is being dragged

	float PhaseStart = 0.f;       // this machine's clock, when the phase last changed
	float FlownDistance = 0.f;    // server
	bool bTrickShot = false;      // server
	uint8 LastRedirects = 0;
	uint8 LastDrawnPhase = 0;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Blade;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cable;
};
