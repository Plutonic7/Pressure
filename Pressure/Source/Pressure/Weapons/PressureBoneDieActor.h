// PRESSURE - the thrown bone die (2026-12-20). The server rolls it, bounces it and judges where it lands: an odd face swaps the
// thrower to it, an even face busts. Your own hitscan shot through it in flight rerolls it once. Rules: PressureBoneDie.h.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PressureBoneDieActor.generated.h"

class APressureCharacter;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class PRESSURE_API APressureBoneDie : public AActor
{
	GENERATED_BODY()

public:
	APressureBoneDie();

	/** Server, right after spawning: who threw it, along which aim, and the seed of its rolls. */
	void Throw(APressureCharacter* By, const FVector& Aim, int32 Seed);
	/** Server: a hitscan shot by By from Origin along Dir (unit) for Range. Rerolls the die once if it is By's and still flying,
	 *  and the shot passes close enough. Returns true if it rerolled. */
	bool TryReroll(APressureCharacter* By, const FVector& Origin, const FVector& Dir, float Range);

	/** The face showing now, 1-6. */
	int32 GetFace() const { return Face; }
	bool IsSettled() const { return bSettled; }
	bool WasRerolled() const { return bRerolled; }
	APressureCharacter* GetThrower() const { return Thrower; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnStop(const FHitResult& Hit);
	/** Server: it has landed (or flown too long): swap on odd, bust on even. */
	void Resolve();
	UFUNCTION()
	void OnRep_Settled();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastResult(bool bSwapped);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastRerolled();
	void PlayDieSound(const TCHAR* Name, float Pitch) const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Sphere;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(Replicated) int32 Face = 1;
	UPROPERTY(Replicated) bool bRerolled = false;
	UPROPERTY(ReplicatedUsing=OnRep_Settled) bool bSettled = false;
	UPROPERTY(Replicated) TObjectPtr<APressureCharacter> Thrower;

	FRandomStream Random;
	FRotator Spin = FRotator::ZeroRotator; // tumble while flying (degrees per second)
	float Age = 0.f;
	bool bResolved = false;
};
