// PRESSURE - everything that flies: blades, knives, nails, rockets, the axe, coins, grenades, stakes and the reactor orb. Spawned and judged by the
// server; clients watch them fly. Parrying turns one round, faster each time.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PressureArsenal.h"
#include "Combat/PressureRules.h"
#include "PressureProjectile.generated.h"

class APressureCharacter;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class PRESSURE_API APressureProjectile : public AActor
{
	GENERATED_BODY()

public:
	APressureProjectile();

	/** Server only, right after spawning. Source is a character or a training target. */
	void Init(EPressureWeapon InWeapon, AActor* InSource, float Speed, int32 InRank);
	/** Nails and coins: several of these make one hit. */
	void SetVolley(int32 Id, int32 InRank, float InDamageScale);
	void SetHomingTarget(AActor* Target) { HomingTarget = Target; }
	/** Server: look like a small spinning shuriken (the training dummy's throw). */
	void SetShuriken() { bShuriken = true; OnRep_Look(); }
	/** Server: the shotgun's ejected core (alt fire): arcs, bursts on contact or after its fuse, and can be shot in the air. */
	void SetCore();
	bool IsCore() const { return bCore; }

	AActor* GetSource() const { return Source; }
	AActor* GetHomingTarget() const { return HomingTarget; }
	float GetSpeed() const;

	bool CanBeParriedBy(const APressureCharacter* Who) const;
	/** Seconds until it reaches them, or a big number if it will miss. */
	float SecondsToHit(const AActor* Who) const;
	bool CanBeSmackedBy(const APressureCharacter* Who) const;

	// ---- server
	void Reflect(APressureCharacter* By, bool bIsPerfect, int32 InRank);
	void Smack(const FVector& Dir, AActor* Target, int32 InRank);
	/** A hitscan shot from your own gun passing through your rocket (redirects it), or your grenade or reactor orb (sets it off). */
	void TryTrickShot(APressureCharacter* By, const FVector& Origin, const FVector& Dir, float Range);

	virtual void Tick(float DeltaSeconds) override;
	virtual void PostNetReceiveVelocity(const FVector& NewVelocity) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnPawn(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, int32 Body, bool bFromSweep, const FHitResult& Hit);
	UFUNCTION()
	void OnWorld(const FHitResult& Hit);
	void Impact(AActor* Direct, const FHitResult& Hit);
	void Splash(const FVector& At, AActor* Direct);
	/** Damage on the source's behalf, so the combo counts it. */
	void Deal(AActor* Victim, const FVector& Dir, const FVector& Point, bool bCountHit);
	void Fly(const FVector& Dir, float Speed);
	/** Slows while closing on an enemy player, so there is time to parry; speeds up again once past. */
	void SlowNearTargets(float DeltaSeconds);
	void StartReturn();
	/** Grenade and reactor orb: blow up here, RadiusScale times the usual blast. Trick: what it counts as (Count = an ordinary blast). */
	void Detonate(float RadiusScale, EPressureTrick Trick);
	/** True for anything that goes off on a fuse and can be shot out of the air: a grenade or the shotgun's core. */
	bool IsFused() const { return Weapon == EPressureWeapon::GrenadeLauncher || bCore; }
	float BlastRadius() const;
	float BlastSelfDamage() const;
	/** The reactor orb: arcs to the nearest enemies around it (FPressureArsenalRules::OrbZapTargets). */
	void Zap();
	/** The stake: knocked back along the shot, or pinned to a wall close behind. Returns true for a pin. */
	bool StakePinsVictim(AActor* Victim, const FVector& Dir) const;
	void StakeAfterHit(AActor* Victim, const FVector& Dir, bool bPinned);
	/** The orb's arcs, drawn on every machine. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastZaps(const TArray<FVector_NetQuantize>& Ends);

	UFUNCTION()
	void OnRep_Look();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Sphere;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Trail; // the glowing streak behind it
	UPROPERTY(ReplicatedUsing=OnRep_Look) bool bShuriken = false;
	UPROPERTY(ReplicatedUsing=OnRep_Look) bool bCore = false; // the shotgun's ejected core
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StarB; // the shuriken's second blade, crossed at 45 degrees
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TrailPaint;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(ReplicatedUsing=OnRep_Look) EPressureWeapon Weapon = EPressureWeapon::Nailgun;
	UPROPERTY(Replicated) TObjectPtr<AActor> Source;
	UPROPERTY(Replicated) TObjectPtr<AActor> HomingTarget;
	UPROPERTY(ReplicatedUsing=OnRep_Look) uint8 Rally = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Look) bool bReturning = false; // the axe on its way back
	UPROPERTY(Replicated) bool bSmackUsed = false;

	int32 SourceRank = 0;
	int32 VolleyId = 0;
	float DamageScale = 1.f;
	float Age = 0.f;
	float CruiseSpeed = 0.f; // the full speed, while slowed (0 = not slowed)
	bool bParried = false;
	bool bPerfect = false;
	bool bSmacked = false;
	bool bTrickShot = false;
	bool bSpent = false;
	float FuseLeft = 0.f;                  // grenade
	float NextZap = 0.f;                   // reactor orb
	float SplashScale = 1.f;               // a grenade or orb shot out of the air blasts wider
	EPressureTrick BlastTrick = EPressureTrick::Count;
	EPressureTrick HitBonus = EPressureTrick::Count; // the stake's pin, for the hit being dealt
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Zapped; // the orb counts each victim as a combo hit once
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> AlreadyHit;
};
