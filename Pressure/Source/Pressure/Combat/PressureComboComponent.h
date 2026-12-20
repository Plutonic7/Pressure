// PRESSURE - a character's combo. The server owns the rank, deals all damage through ServerStrike and fires
// finishers; the owner gets a copy to draw and to grey out locked weapons.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/PressureRules.h"
#include "PressureComboComponent.generated.h"

class APressureCharacter;
class UStaticMeshComponent;

/** Who can be hurt: other-team players and training targets. */
namespace PressureCombat
{
	PRESSURE_API bool IsAlive(const AActor* Who);
	/** 0 to 100; at 100 they explode. */
	PRESSURE_API float Pressure(const AActor* Who);
	/** Server: Who just exploded. Every other player and training target close by, in the open, gains FPressureGauge::BurstPressure. */
	PRESSURE_API void Burst(const AActor* Who);
	/** Every machine: the look and sound of that explosion. */
	PRESSURE_API void ShowBurst(const AActor* Who);
	PRESSURE_API bool IsEnemy(const AActor* Me, const AActor* Other);
	PRESSURE_API FString Name(const AActor* Who);
	PRESSURE_API bool CanSee(const UWorld* World, const FVector& Eye, const AActor* Who);
	/** The living enemy closest to where you look, or null. */
	PRESSURE_API AActor* AimedEnemy(const APressureCharacter* Me, const FVector& Eye, const FVector& Dir, float MaxDegrees, float Range);
}

/** One landed attack, for ServerStrike. */
struct FPressureStrike
{
	AActor* Victim = nullptr;
	EPressureWeapon Attack = EPressureWeapon::AssaultRifle;
	int32 SourceRank = -1; // the rank when the shot was made; -1 = now
	int32 LitAtFire = -1;  // 1/0 = was the weapon lit when the shot was made; -1 = judge at landing
	FVector Point = FVector::ZeroVector;
	FVector Dir = FVector::ForwardVector;
	bool bCountHit = true;   // a sequence step (false: extra victims, second coin)
	bool bReturn = false;    // a parried shot coming back
	bool bSmacked = false;   // the smacked axe
	EPressureTrick Bonus = EPressureTrick::Count;
	EPressureTrick Trick = EPressureTrick::Count;
	float Volley = 1.f;
	float DamageScale = 1.f;
	int32 Landed = 1;        // for the feed counter
};

/** The owner's copy of the combo. */
USTRUCT()
struct FPressureComboNet
{
	GENERATED_BODY()

	UPROPERTY() uint8 Rank = 0;
	UPROPERTY() float Bar = 0.f;
	UPROPERTY() bool bTree = false;
	UPROPERTY() float TimeLeft = 0.f;
	UPROPERTY() float HeadStart = 0.f;
	UPROPERTY() uint32 Lit = ~0u;
	UPROPERTY() EPressureWeapon Element = EPressureWeapon::Count;
	UPROPERTY() EPressureWeapon Shape = EPressureWeapon::Count;
};

UCLASS()
class PRESSURE_API UPressureComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPressureComboComponent();

	const FPressureComboNet& Get() const { return Net; }
	bool IsBoostCarried() const { return bBoost; }
	/** May this attack be used now? Always, since the lock was removed (2026-12-11). */
	bool CanUse(EPressureWeapon W) const;
	/** Server: was W lit just now (with the short grace after the lights change). Snapshotted by projectiles at fire time. */
	bool IsLitNow(EPressureWeapon W) const { return WasLit(W); }
	/** Server: something other than your legs or the grapple launched you. */
	void NoteLaunched() { bWeaponLaunched = true; LaunchedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f; }

	// ---- server
	int32 GetRank() const { return State.Rank; }
	/** Server, testing only: jump straight to a rank with a running combo. 0 ends it. */
	void DebugSetRank(int32 Rank);
	void ServerStrike(const FPressureStrike& Strike);
	/** Nails and coins: several projectiles, one hit. */
	void ServerVolleyHit(int32 VolleyId, FPressureStrike Strike);
	int32 ServerNewVolley(int32 Fired);
	void ServerParried();
	void ServerTookHit();
	void ServerDied();

	/** Owner: a short line under the crosshair. */
	UFUNCTION(Client, Unreliable)
	void ClientNote(const FString& Text);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	APressureCharacter* Character() const;
	void ServerTick(float DeltaTime);
	/** Server: a movement burst (double jump, dash, mantle, wall bounce, slide-hop) fills D to C and shows its word. */
	void OnMoveEvent(EPressureMoveKind Kind);
	void Finisher(const FPressureStrike& Strike);
	void Vent(float Percent);
	void RestoreCooldowns();
	void Damage(AActor* Victim, float Amount, const FVector& Point, const FVector& Dir);
	void Publish();

	/** One live MOMENTUM line: the number follows your speed past 1000 and the line locks at its peak when you slow down. */
	UFUNCTION(Client, Unreliable)
	void ClientMomentum(int32 Past, bool bEnded);
	UFUNCTION(Client, Reliable)
	void ClientFeed(EPressureWeapon Attack, int32 Count, bool bTrick, const FString& Label);
	UFUNCTION(Client, Reliable)
	void ClientFinisher(const FString& Word, int32 Theme, int32 Shape, int32 Effect, int32 Special);
	/** Owner: the timer ran out and the combo lost a rank. */
	UFUNCTION(Client, Unreliable)
	void ClientRankDropped();
	UFUNCTION(Client, Reliable)
	void ClientWarn(float Seconds, const FString& Word);
	UFUNCTION(Client, Reliable)
	void ClientRestored();
	UFUNCTION(Client, Reliable)
	void ClientGrappleRestored();
	UFUNCTION(Client, Reliable)
	void ClientDashRestored();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCyclone(AActor* Target);

	UPROPERTY(Replicated) FPressureComboNet Net;
	UPROPERTY(Replicated) bool bBoost = false;

	FPressureComboState State;
	TWeakObjectPtr<AActor> LastVictim;
	/** Server: was this attack lit when it was used? Allows a moment of grace for lag. */
	bool WasLit(EPressureWeapon W) const;
	uint32 PrevLit = ~0u;
	float LitChanged = -10.f;
	bool bWasMoving[static_cast<int32>(EPressureMoveKind::Count)] = {};
	bool bWasDashing = false;
	bool bWasMantling = false;
	bool bWasFast = false;
	float MomentumShown = 0.f; // the "past 1000" figure last put in the feed
	bool bWeaponLaunched = false; // a launch (not legs or grapple) gave the speed: no momentum from it
	float LaunchedAt = 0.f; // the launch lands on the velocity a moment later, so the mute cannot clear in its own tick
	float MomentumPeak = 0.f;

	struct FVolleyRecord { int32 Fired = 1; int32 Landed = 0; float Extra = 0.f; };
	TMap<int32, FVolleyRecord> Volleys;
	int32 NextVolley = 0;

	struct FPending { TWeakObjectPtr<AActor> Target; float Time = 0.f; bool bEscaped = false; bool bWasDashing = false; };
	TArray<FPending> Ultimates;

	// cosmetic: the CYCLONE axe orbiting its target
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Orbit;
	TWeakObjectPtr<AActor> OrbitTarget;
	float OrbitLeft = 0.f;
};
