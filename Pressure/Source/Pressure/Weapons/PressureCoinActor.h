// PRESSURE - a coin in the air (2026-12-27). The server throws it and judges every shot through it
// (UPressureArsenalComponent::ServerRicochet); everyone sees it fly. Anyone's gun can shoot anyone's coin. Rules: PressureCoin.h.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PressureCoinActor.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class PRESSURE_API APressureCoin : public AActor
{
	GENERATED_BODY()

public:
	APressureCoin();

	/** Server, right after spawning. */
	void Throw(const FVector& Velocity);
	/** In the air and not shot yet. */
	bool IsLive() const { return !bSpent && !bLanded; }
	/** Server: a shot now would split in two. */
	bool SplitsNow(float SecondsAgo = 0.f) const;
	/** Server: it is at the top of its arc or falling, so a punch sends it. */
	bool CanPunch() const;
	/** Where it was SecondsAgo, for a shooter with that much lag. */
	FVector PositionAgo(float SecondsAgo) const;
	/** Server: shot out of the air. */
	void Spend();
	/** Server: punched: it bounces up again from At, as if just thrown. */
	void Bounce(const FVector& At);

	/** Server: the first live coin a shot from Origin along Dir (unit) passes within MaxDistance, for a shooter SecondsAgo behind. */
	static APressureCoin* FirstAlong(const UWorld* World, const FVector& Origin, const FVector& Dir, float MaxDistance, float SecondsAgo);
	/** Server: the nearest live coin in the open from From, or null. */
	static APressureCoin* Nearest(const UWorld* World, const FVector& From);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostNetReceiveVelocity(const FVector& NewVelocity) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnStop(const FHitResult& Hit);
	UFUNCTION()
	void OnRep_Landed();
	/** Every screen: the glint at the top of its arc, when a shot splits. */
	void Glint();
	float Age() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Sphere;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Trail;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(ReplicatedUsing=OnRep_Landed) bool bLanded = false;

	float ThrownAt = 0.f;
	bool bSpent = false;   // server
	bool bRising = true;   // every screen, for the glint
};
