// PRESSURE - a training target: a player's pressure gauge, shows the last number, gets up again, and throws
// slow blades at whoever stands near so dodging can be practised (console: pressure.DummyShoots 0).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/PressureGauge.h"
#include "Combat/PressureHitFeel.h"
#include "PressureTarget.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS()
class PRESSURE_API APressureTarget : public AActor
{
	GENERATED_BODY()

public:
	APressureTarget();

	/** The dummy you are looking at within reach, for the E key (2026-12-11). */
	static APressureTarget* FindInReach(const APawn* Pawn);
	bool IsShooting() const { return bShooting; }
	/** Server: blades on or off. They start off. */
	void ServerToggleShooting();

	/** 0 to 100; at 100 it explodes. */
	float GetPressure() const { return Pressure; }
	/** Hits taken so far, and the damage of the last one. */
	int32 GetHits() const { return Hits; }
	float GetLastDamage() const { return LastDamage; }
	bool IsDown() const { return FPressureGauge::IsFull(Pressure); }
	/** Server: someone close by exploded. */
	void ServerCaughtInBurst();
	/** Server: thrown by the Gauntlets, in a simple arc that walls and floors stop (2026-12-23). */
	void ServerKnock(const FVector& Velocity);

	/** Every machine: the figure jerks along Dir from a hit. */
	void Flinch(const FVector& Dir, bool bHeavy) { FlinchState.Add(Dir, bHeavy); }
	/** Server, before damage: how the figure flies if this bursts it. */
	void ServerSetDeathThrow(const FVector& Velocity) { NextThrow = Velocity; }

	virtual float TakeDamage(float Amount, FDamageEvent const& Event, AController* EventInstigator, AActor* Causer) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_Hits();
	UFUNCTION()
	void OnRep_Pressure();
	UFUNCTION()
	void OnRep_Shooting();
	UFUNCTION()
	void OnRep_Throws();
	void ServerShoot();
	void UpdateKnock(float DeltaSeconds);
	FVector KnockVelocity = FVector::ZeroVector; // server
	FVector KnockFrom = FVector::ZeroVector;     // where the first knock found it, in case it falls off the map
	float KnockAge = -1.f;                       // below 0: standing
	void Release(TWeakObjectPtr<AActor> At);
	/** Every part back to its own colour (black, orange belt, red head while armed), or all flashed by a hit. */
	void Paint(bool bFlash);

	UPROPERTY(ReplicatedUsing=OnRep_Pressure) float Pressure = 0.f;
	float SinceDamaged = 0.f; // server: drains like a player once nobody has hit it for a while

	UPROPERTY(ReplicatedUsing=OnRep_Shooting) bool bShooting = false;
	UPROPERTY(Replicated) float LastDamage = 0.f;
	UPROPERTY(ReplicatedUsing=OnRep_Hits) int32 Hits = 0;
	float SinceHit = 100.f;
	/** A throw: the count plays the arm swing everywhere, the yaw turns the figure to its target. */
	UPROPERTY(ReplicatedUsing=OnRep_Throws) int32 Throws = 0;
	UPROPERTY(Replicated) float ThrowYaw = 0.f;
	float ThrowAge = 100.f;
	bool bWasDown = false;
	FPressureFlinch FlinchState;
	FVector NextThrow = FVector::ZeroVector; // server: from the strike being dealt right now; copied, and sent, only when it bursts
	UPROPERTY(Replicated) FVector_NetQuantize DeathThrow = FVector::ZeroVector;
	float FlyAge = -1.f;     // below 0: not flying
	float FlyFar = 0.f;      // how far along the throw before a wall
	FQuat Facing = FQuat::Identity; // the figure's own turn, under the flinch and the tumble
	void UpdateFigure(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Figure; // the whole body; turns to face whoever it throws at
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> RightShoulder; // swings for the throw
	UPROPERTY(VisibleAnywhere, Transient) TObjectPtr<UStaticMeshComponent> Body; // Transient: levels saved this pointing at the old Body/Head parts
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Belt;
	UPROPERTY(VisibleAnywhere, Transient) TObjectPtr<UStaticMeshComponent> Head; // Transient: levels saved this pointing at the old Body/Head parts
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Limbs; // legs and arms
	UPROPERTY() TObjectPtr<UMaterialInterface> Orange;
	UPROPERTY() TObjectPtr<UMaterialInterface> Armed;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Number;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> StateLabel;
	UPROPERTY() TObjectPtr<UMaterialInterface> Calm;
	UPROPERTY() TObjectPtr<UMaterialInterface> Flash;
};
