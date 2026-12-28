// PRESSURE - the arm arsenal on a character: six earned slots, firing, the coin and axe,
// charges and placeholder visuals. The owner predicts switching and fire timing; the server decides every hit.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PressureArsenal.h"
#include "PressureShake.h"
#include "PressureArsenalComponent.generated.h"

class APressureCharacter;
class APressureCoin;
class APressureProjectile;
class USkeletalMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()
class PRESSURE_API UPressureArsenalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPressureArsenalComponent();

	EPressureWeapon GetCurrent() const { return Switch.Weapon; }
	EPressureWeapon GetSlot(int32 Index) const;
	void GetSlots(EPressureWeapon (&Out)[FPressureArsenalRules::NumSlots]) const;
	/** 0..1 through the arm transformation. */
	float GetSwitchAlpha() const;
	/** Seconds since the last weapon pick (the HUD's selection flash). */
	float GetSwitchAge() const { return GetWorld() ? GetWorld()->GetTimeSeconds() - Switch.StartTime : 99.f; }
	/** Owner and server: 1, or less while the whip winds up or recovers. */
	float GetSwingSpeedScale() const;
	const FPressureCharges& GetCharges() const { return Charges; }
	/** Owner: how much of this weapon's cooldown is left, 1 just fired, 0 ready. */
	float GetCooldownLeft(EPressureWeapon W) const;
	/** Owner: 0 just punched (V), 1 ready to punch again. For the HUD. */
	float GetMeleeReady() const;
	/** Owner: 1 just used, 0 ready: the greatsword's whirlwind (alt fire). For the HUD. */
	float GetWhirlwindCooldown() const;
	/** Every machine: true while the whirlwind spins the body, and how far round it is (0 with Reduce motion). */
	bool GetWhirlwindSpin(float& OutDegrees) const;
	/** Every machine: how far the Gauntlets' push is charged, 0 (not charging) to 1. */
	float GetGauntletCharge() const;
	/** Owner: 1 just used, 0 ready. Move: FPressureGauntletRules::EMove. For the HUD. */
	float GetGauntletCooldown(int32 Move) const;
	/** True on every machine while this character is spinning. */
	bool IsWhirling() const { return bWhirling; }

	void RequestSlot(int32 Index);
	void RequestCycle(int32 Dir);
	void FirePressed();
	/** Also lets go of the grapple in hold mode (Toggle grapple off). */
	void FireReleased();
	/** Server: bullets (or nails) that struck the level leave holes in it on every machine. */
	void ShowBulletHoles(const TArray<FVector_NetQuantize>& Points, const TArray<FVector_NetQuantizeNormal>& Normals) { MulticastBulletHoles(Points, Normals); }
	/** Server: one of this character's blasts (rocket, grenade, reactor orb) went off. Every machine sees a flash and nearby views shake. */
	void ShowBlast(const FVector& At, float Radius, EPressureWeapon W) { MulticastBlast(At, Radius, W); }
	/** V: the basic melee attack, whatever you hold (PressureArsenalMelee.cpp). */
	void MeleePressed();
	/** F: look the held weapon over (cosmetic, everyone sees it). Shooting or switching ends it. */
	void InspectPressed();
	/** Right click: the held weapon's alternate use. The trick cleaver changes form, and the change is itself a swing. */
	void AltFirePressed();
	/** Right click let go: the sniper's scope comes down. */
	void AltFireReleased();
	/** How far the sniper's scope is raised on this screen, 0 (at the hip, or not holding the sniper) to 1 (FPressureSniperRules). */
	float GetScopeAlpha() const;
	/** The trick cleaver's current form (every machine). */
	bool IsCleaverLong() const { return bCleaverLong; }
	/** Where the blade (base and tip, in camera space) has been over the last moments of a melee swing: the HUD draws the trail from this. */
	struct FBladeSample { FVector Base; FVector Tip; float Time; };
	const TArray<FBladeSample>& GetBladeTrail() const { return BladeTrail; }
	EPressureWeapon GetTrailWeapon() const { return TrailWeapon; }

	// ---- server
	void ServerSetSlots(const EPressureWeapon (&In)[FPressureArsenalRules::NumSlots]);
	/** Carried weapons with a charge and no long cooldown running. */
	uint32 ReadyMask() const;
	/** Charges, blood and kill refills for damage this character did. */
	void ServerDealt(AActor* Victim, float Damage, const FVector& Point, const FVector& Dir);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(Server, Reliable)
	void ServerSetWeapon(EPressureWeapon W);
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantizeNormal Dir, EPressureWeapon W, int32 Seed);
	UFUNCTION(Server, Reliable)
	void ServerCleaverFlip(FVector_NetQuantizeNormal Dir);
	/** The shotgun's alt fire: eject a core (FPressureArsenalRules::Core*). */
	UFUNCTION(Server, Reliable)
	void ServerCoreEject(FVector_NetQuantizeNormal Dir);
	/** The chain hook's alt fire: the meat hook latched onto Target on the owner's screen (PressureArsenalMeatHook.cpp). */
	UFUNCTION(Server, Reliable)
	void ServerMeatHook(AActor* Target);
	/** The server would not allow that hook: the owner lets go at once. */
	UFUNCTION(Client, Reliable)
	void ClientMeatHookRefused(AActor* Target);
	/** Owner: the enemy the meat hook would latch onto now, or null (also drives the HUD's lock marker). */
	AActor* FindMeatHookTarget() const;
	/** The debug third-person camera (F3) shows you the weapon other players see in your hand. */
	void SetOwnerSeesBody(bool bSee);

private:
	APressureCharacter* Character() const;
	void Equip(EPressureWeapon W);
	void Shoot(EPressureWeapon W);
	void ServerHitscan(const FVector& Origin, const FVector& Dir, EPressureWeapon W, int32 Seed);
	/** One tick of the lightning gun's beam: a short trace to the first thing in the way. Damage every tick, a combo hit every BeamHitEvery. */
	void ServerBeam(const FVector& Origin, const FVector& Dir, EPressureWeapon W);
	float ServerBeamCounted = -100.f; // server: when a beam tick last counted as a combo hit
	int32 LastSkateSlide = -1;        // server: the slide that last earned the freeze ray's Skate (once per slide)
	float LastBeamSound = -100.f;     // every machine: when the beam last crackled
	/** Where a beam of weapon W from Origin along Dir ends: the first enemy or wall within W's range. True when it lands on
	 *  one; OutVictim is filled only for an enemy. OutWall, if given, gets the wall or floor the line ends on (the freeze
	 *  ray's ice is laid there). The server's damage and the picture both use this. */
	bool TraceBeam(const FVector& Origin, const FVector& Dir, FVector& OutEnd, FHitResult& OutVictim, EPressureWeapon W, FHitResult* OutWall = nullptr) const;
	/** The held beam on this machine, traced and reshaped every frame (PressureArsenalBeam.cpp): the lightning gun's jagged
	 *  bolt, or the freeze ray's steady frost line. Each has its own pair of meshes. */
	void UpdateBeam();
	/** Owner: the hand cannon's kick of the view (PressureArsenalHandCannon.cpp). */
	void StartViewKick();
	void UpdateViewKick();
	float ViewKickStart = -10.f;
	float ViewKick = 0.f;   // how much of it is in the aim now
	float ViewKickSide = 1.f;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> BeamGlow;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> BeamCore;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FrostGlow;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FrostCore;
	float BeamSeenAt = -100.f;             // when the last tick arrived
	/** A melee swing that reaches a wall: the weapon stops there (never passes through). Tells every machine to thud, kick back and dent the wall. */
	void WallStrike(const FVector& Origin, const FVector& Dir, float Reach, EPressureWeapon W);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastWallHit(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, EPressureWeapon W);
	/** A decal that fades out over 15 s (slash cuts and bullet holes). */
	static void MarkWall(UWorld* World, const TCHAR* MaterialPath, const FVector& Size, const FVector& Point, const FVector& Normal);
	/** Bullets that struck the level: a hole in it on every machine. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBlast(FVector_NetQuantize At, float Radius, EPressureWeapon W);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBulletHoles(const TArray<FVector_NetQuantize>& Points, const TArray<FVector_NetQuantizeNormal>& Normals);
	float WallKickStart = -10.f;

	void ServerSwing(const FVector& Origin, const FVector& Dir, EPressureWeapon W, float DamageScale = 1.f, bool bFlip = false);
	/** Seconds between shots of W: the trick cleaver's depend on its form. */
	float IntervalFor(EPressureWeapon W) const;
	/** Seconds one attack of the greatsword's string takes, startup to recovery. */
	float SwordCycle(int32 Step) const;
	/** The trick cleaver changed form: every machine swings it round and swaps its model. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastCleaverFlip(bool bLong);
	/** The held model for the trick cleaver's form (the long form has its own part, TrickCleaverLong). */
	void ShowCleaverForm();
	bool bCleaverLong = false;          // every machine: the server's flip tells everyone
	float NextCleaverFlip = 0.f;        // owner
	float ServerNextCleaverFlip = 0.f;  // server
	/** Owner: fire the meat hook at the enemy nearest the crosshair, predicting the pull at once. */
	void FireMeatHook();
	/** Owner: raise or lower the sniper's scope, telling the server (which judges the scoped shot). */
	void SetScope(bool bUp);
	UFUNCTION(Server, Reliable)
	void ServerSetScope(bool bUp);
	bool bScopeUp = false;              // owner: the sniper's scope is held up
	float ScopeUpAt = 0.f;              // owner: when it went up
	bool bServerScopeUp = false;        // server
	float ServerScopeUpAt = 0.f;        // server
	float NextCore = 0.f;               // owner: the shotgun's core eject
	float ServerNextCore = 0.f;         // server
	/** A brief light at the muzzle of a shot (FPressureShakeRules::MuzzleFlash); every machine but a dedicated server. */
	void FlashMuzzle(EPressureWeapon W);
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> MuzzleLight;
	float MuzzleFlashStart = -10.f;
	float MuzzleStrength = 0.f;
	/** Your own weapon's sway, bob and landing dip (local only). */
	FPressureViewFeel Feel;
	FRotator LastLook = FRotator::ZeroRotator;
	bool bFeelStarted = false;
	bool bWasFalling = false;
	float FallSpeed = 0.f;
	/** Server: one attack of the greatsword's string (PressureArsenalGreatsword.cpp, rules in PressureGreatsword.h). The tick
	 *  waits out the startup, then cuts everyone the blade reaches while it is active. */
	void ServerSwordAttack(const FVector& Aim, int32 Step);
	void ServerSwordTick();
	/** Server: the string's third attack once its startup is over: a dash that stabs the first enemy. T: seconds into the attack. */
	void ServerStabTick(float T);
	FVector StabFrom = FVector::ZeroVector;
	FVector StabDir = FVector::ForwardVector;
	float StabLength = 0.f;
	static constexpr float RushTick = 0.05f;      // how often the stab's and the whirlwind's rush are re-sent
	/** How far you can rush along Dir, up to Max, before a wall (Wall: the one in the way, if any). */
	float RushRoom(const FVector& Dir, float Max, FHitResult& Wall) const;
	/** The first living enemy within Distance along Dir. */
	AActor* EnemyAhead(const FVector& Dir, float Distance, float Radius, bool bSkipBehind = false) const;
	FTimerHandle SwordTimer;
	int32 SwordAttackStep = 0;
	float SwordAttackStart = 0.f;
	bool bSwordActive = false;
	TArray<TWeakObjectPtr<AActor>> SwordCut;      // each victim is cut once per attack
	/** Owner: the greatsword's alt fire, the whirlwind (PressureArsenalWhirlwind.cpp). */
	void FireWhirlwind();
	UFUNCTION(Server, Reliable)
	void ServerWhirlwind(FVector_NetQuantizeNormal Dir);
	/** Owner let go of alt fire. */
	UFUNCTION(Server, Reliable)
	void ServerStopWhirlwind();
	void EndWhirlwind();      // server
	void StopWhirlwindRush(); // server
	UFUNCTION(NetMulticast, Reliable)
	void MulticastWhirlwindEnd();
	float WhirlSpinStart = -100.f;                // every machine: the body's spin, and how long after its start it stopped
	float WhirlSpinStop = 0.f;
	float TrailDegrees = 0.f;                     // every machine: how far round, and where, the spin's red trail has got to
	FVector TrailFrom = FVector::ZeroVector;
	/** Every machine: the whirlwind's slash, a ring of radius WhirlwindRadius around Center. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastWhirlwindRing(FVector_NetQuantize Center);
	/** Every machine: play a greatsword move's first-person motion (the whirlwind's; the string's play through MulticastFired). */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastGreatswordMove(uint8 Move);
	int32 SwordStep = 0;                          // owner: the string's step just thrown (FPressureGreatswordRules::NextStep)
	float SwordEnd = -10.f;                       // owner: when that attack is over
	int32 ServerSwordStep = 0;                    // server
	float ServerSwordEnd = -10.f;
	int32 SwordMoveStep = 0;                      // every machine: the string step its swing motion shows
	float SwordMoveEnd = -10.f;
	float NextWhirlwind = 0.f;                    // owner
	float ServerNextWhirlwind = 0.f;              // server
	FTimerHandle WhirlwindTimer;                  // server: the rush's ticks
	FVector WhirlwindFrom = FVector::ZeroVector;  // server: where the rush started
	FVector WhirlwindDirection = FVector::ForwardVector;
	float WhirlwindStart = 0.f;
	float WhirlwindSpeed = 0.f;                   // server: the opening rush's speed
	float NextWhirlwindRing = 0.f;                // server: seconds into the spin
	bool bWhirlRushing = false;                   // server
	bool bWhirling = false;                       // every machine
	bool bWhirlHeld = false;                      // owner: alt fire still down
	TArray<TWeakObjectPtr<AActor>> WhirlwindCut;  // server: each victim is cut once per whirlwind
	// ---- the Gauntlets (PressureArsenalGauntlets.cpp, rules in PressureGauntlets.h). Moves are FPressureGauntletRules::EMove.
	bool CanUseGauntlets() const;
	void GauntletPressed();   // owner
	void GauntletReleased();
	void GauntletPush(float Held);
	void GauntletAlt();
	void DropGauntletCharge();
	void UpdateGauntlets();
	UFUNCTION(Server, Reliable)
	void ServerGauntletHold(bool bHold);
	UFUNCTION(Server, Reliable)
	void ServerGauntletPush(FVector_NetQuantizeNormal Dir, bool bRam, float Charge);
	UFUNCTION(Server, Reliable)
	void ServerGauntletAlt(FVector_NetQuantizeNormal Dir);
	bool TakeGauntlet(int32 Move); // server: off cooldown? Then it starts again.
	/** Living enemies in the open within Reach, in the greatsword's arc about Aim. */
	TArray<AActor*> GauntletFront(const FRotator& Aim, float Reach) const;
	void GauntletStrike(AActor* Victim, float Scale, const FVector& Dir, bool bCountHit);
	void StartGauntletMove(int32 Move, const FVector& Dir, float Charge); // server: the ram and the ground pound take time
	void EndGauntletMove();
	void ServerGauntletTick();
	void ServerRamTick(float T);
	void ServerSlamTick(float T);
	void GauntletShockwave(float Fall);
	void WatchForWall(AActor* Victim, const FVector& Dir);
	UFUNCTION()
	void OnGauntletLanded(const FHitResult& Hit);
	/** Move: EMove, or FPressureArsenalRules::GauntletLeftShove. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastGauntletMove(uint8 Move);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastGauntletToll(FVector_NetQuantize Point, float Weight);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastGauntletSlam(FVector_NetQuantize At, float Radius);
	UFUNCTION()
	void OnRep_GauntletCharging();
	UPROPERTY(ReplicatedUsing=OnRep_GauntletCharging) bool bGauntletCharging = false; // for the other screens
	/** The left fist and the glow in the cracks, for the held weapon. */
	void ShowGauntletPair();
	void SetGauntletGlow(float Charge);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LeftView;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LeftBody;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> GauntletGlow;
	bool bGauntletHeld = false;           // owner
	bool bGauntletQueued = false;         // owner: tapped before it could shove
	float GauntletHoldStart = 0.f;        // owner, and other screens
	float NextGauntlet[4] = {};           // owner
	float ServerNextGauntlet[4] = {};     // server, as is the rest
	float ServerGauntletHoldStart = -1.f;
	bool bGauntletLeft = true;            // the hand that shoved last
	FTimerHandle GauntletTimer;
	FTimerHandle WallTimer;
	int32 GauntletMove = 0;
	FVector GauntletDir = FVector::ForwardVector;
	FVector GauntletFrom = FVector::ZeroVector;
	float GauntletStart = 0.f;
	float GauntletCharge = 0.f;
	float GauntletLength = 0.f;           // how far this ram goes
	bool bGauntletHit = false;
	float GauntletTop = 0.f;              // the dive's highest point
	bool bGauntletHop = false;
	bool bGauntletAirborne = false;
	bool bGauntletLanded = false;
	APressureProjectile* Launch(EPressureWeapon W, const FVector& Origin, const FVector& Dir, float Speed);
	void ServerNail();
	void ShowWeapon();
	void SendCharges();
	void CancelInspect() { InspectStart = -10.f; }

	UFUNCTION()
	void OnRep_Current();
	UFUNCTION()
	void OnRep_Charges();
	UFUNCTION()
	void OnRep_Slots();
	UFUNCTION(Client, Reliable)
	void ClientHit(bool bKill);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFired(EPressureWeapon W);
	// ---- the coin (PressureArsenalCoin.cpp, rules in PressureCoin.h)
	/** Owner: throw one now, if you have one. */
	void ThrowCoin();
	void ServerThrowCoin(const FVector& Aim);
	void RefillCoins(); // server, every tick
	/** Server: how far behind this player sees the world, to judge a shot at a coin where they saw it. 0 for the host. */
	float ShooterLag() const;
	/** Server: W's shot hit this coin. It goes through every other coin in the open, then to your own explosive or the nearest enemy. */
	void ServerRicochet(APressureCoin* First, EPressureWeapon W, float GunScale, int32 Rank);
	/** Server: a punch sends a coin in reach to the nearest enemy, and it bounces up again. False: no coin in reach. */
	bool ServerPunchCoin(const FVector& Origin, const FVector& Aim);
	/** The coins a shot went through, and where it ended. Cosmetic. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCoinShot(const TArray<FVector_NetQuantize>& Path, const TArray<FVector_NetQuantize>& Ends);
	float CoinFlickStart = -10.f; // every screen: when the hand last threw one (the owner's from the press, others' from MulticastFired)
	float NextCoinAt = 0.f;       // server: when the next one comes back
	/** Bullet tracers: one streak per pellet from the weapon to where it ended (every hitscan shot has them). The lightning gun's
	 *  ticks only say its beam is still on (UpdateBeam). Cosmetic. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastTracers(EPressureWeapon W, const TArray<FVector_NetQuantize>& Ends);
	UFUNCTION(Server, Unreliable)
	void ServerInspect();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastInspect();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBlood(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, float Damage, bool bKill);

	UPROPERTY(ReplicatedUsing=OnRep_Current) EPressureWeapon Current = EPressureWeapon::AssaultRifle;
	UPROPERTY(ReplicatedUsing=OnRep_Charges) TArray<uint8> RepCharges;
	UPROPERTY(ReplicatedUsing=OnRep_Slots) TArray<EPressureWeapon> RepSlots;

	/** This machine: the punch starts now (hand and swish). */
	void ShowMelee();
	/** A punch that hit someone: the thud, and a shake for the puncher. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMeleeLanded(FVector_NetQuantize Point);
	float MeleeStart = -10.f; // this machine: when the last punch started
	FPressureSwitchState Switch;
	FPressureCharges Charges;   // the server's is the truth; the owner mirrors it
	float NextShot[static_cast<int32>(EPressureWeapon::Count)] = {};       // owner
	float ServerNextShot[static_cast<int32>(EPressureWeapon::Count)] = {}; // server
	float ChargeUpEnd = 0.f;
	float RegenAt = 0.f;
	bool bTriggerHeld = false;

	// a nail burst in progress (server)
	int32 NailsLeft = 0;
	int32 NailVolley = 0;
	int32 NailRank = 0;
	FRandomStream NailRandom;
	FTimerHandle NailTimer;

	TWeakObjectPtr<APressureProjectile> OutAxe; // server only

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ViewBlock;   // first person placeholder
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BodyBlock;   // what opponents see
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> InspectHand; // your free hand during an inspect
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> InspectBall; // the kusarigama ball it tosses
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BodyBall;    // ...as others see it
	float InspectStart = -10.f;
	EPressureWeapon InspectWeapon = EPressureWeapon::Count;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SickleView;  // the kusarigama's sickle, thrown out on its chain
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> ChainView; // the chain from your hand to the sickle: a row of black links
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> ChainGold; // ...with a gold link every fourth
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> HandleMesh;           // the kusarigama's handle alone, in your hand while the sickle flies
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> FullKusaMesh;
	bool bKusaThrown = false;
	bool bKusaRestLook = false; // the sickle head shown at rest in your view (its own materials, not the flight glow)
	float ThrowDist = 500.f;                                           // how far the sickle goes (cm): a wall or 5 m, whichever is first
	/** Where the blade (base and tip, in camera space) has been over the last moments of a melee swing: the HUD draws the trail from this. */
	TArray<FBladeSample> BladeTrail;
	EPressureWeapon TrailWeapon = EPressureWeapon::Greatsword;
	void SampleBlade(const UStaticMeshComponent* Mesh, EPressureWeapon W, float Now);
	FVector BlockScale = FVector::OneVector;                           // 1 for a rough model, the block size for the cube
	int32 FireVariant = 0;        // which swing of the whip string is playing (0 right, 1 left, 2 backhand)
	float LastWhipFire = -10.f;   // every machine counts the swings the same way
	int32 WhipStep = 0;           // owner: the swing about to be thrown
	float WhipStepTime = -10.f;
	int32 ServerWhipStep = 0;
	float ServerWhipTime = -10.f;
	float FireSwingStart = -10.f; // when the last shot was fired, for the firing motion
	float HitStopUntil = 0.f;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> BodyModule; // the art plan's module, once it exists
};
