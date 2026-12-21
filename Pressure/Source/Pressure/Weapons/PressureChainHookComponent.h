// PRESSURE - the chain hook (2026-12-20): thrown on a chain, it catches the first enemy it touches and drags them to you.
// The server flies the hook and judges the catch; a caught player is reeled with the movement component's predicted reel
// (APressureCharacter::ServerStartReel), a training dummy is slid over by the server. Rules: PressureChainHook.h.
// Its alt fire is the meat hook (PressureArsenalMeatHook.cpp), which pulls you to them instead.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapons/PressureChainHook.h"
#include "PressureChainHookComponent.generated.h"

class APressureCharacter;
class UStaticMeshComponent;

/** What every machine needs to draw the hook and its chain. */
USTRUCT()
struct FPressureChainHookNet
{
	GENERATED_BODY()

	UPROPERTY() uint8 Phase = 0; // EChainHookPhase
	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector::ForwardVector;
	UPROPERTY() TObjectPtr<AActor> Target = nullptr; // who is caught (a player or a training dummy)
	UPROPERTY() float CooldownLength = 0.f;
};

UCLASS()
class PRESSURE_API UPressureChainHookComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPressureChainHookComponent();

	/** Owner: throw the hook (the chain hook in hand, attack button). */
	void Throw();
	/** 1 = ready, less while it is out or recharging. For the HUD. */
	float GetReadyAlpha() const;
	/** Every machine: true while the chain is out, with where its hook is now. */
	bool GetChainEnd(FVector& OutHook) const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(Server, Reliable)
	void ServerThrow(FVector_NetQuantizeNormal Dir);

private:
	APressureCharacter* Character() const;
	EChainHookPhase Phase() const { return static_cast<EChainHookPhase>(Net.Phase); }
	void Advance(const FChainHookEvent& Event);
	void ServerTick(float DeltaTime);
	void ServerFly(float DeltaTime);
	void ServerPull(float DeltaTime);
	void Catch(AActor* Victim, const FVector& Point);
	/** Stops whoever is being reeled. */
	void Release();
	void Draw();

	UFUNCTION()
	void OnRep_Net();

	UPROPERTY(ReplicatedUsing=OnRep_Net) FPressureChainHookNet Net;
	UPROPERTY(Transient) TObjectPtr<APressureCharacter> Reeled; // server: the player being dragged

	float PhaseStart = 0.f;     // this machine's clock, when the phase last changed
	float FlownDistance = 0.f;  // server
	uint8 LastDrawnPhase = 0;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Hook; // the hook's head (a placeholder block)
};
