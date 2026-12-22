// PRESSURE - the arm arsenal on a character: six earned slots, firing, the shoto and parry, the coin and axe,
// charges and placeholder visuals. The owner predicts switching and fire timing; the server decides every hit.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PressureArsenal.h"
#include "PressureShake.h"
#include "PressureArsenalComponent.generated.h"

class APressureCharacter;
class APressureProjectile;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()
class PRESSURE_API UPressureArsenalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Seconds since this player heard their own perfect-parry cue (the rank-up sound ducks under it). */
	float SecondsSincePerfectCue() const { return GetWorld() ? GetWorld()->GetTimeSeconds() - PerfectCueAt : 100.f; }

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
	/** Owner: seconds the coin still hovers (0 = no coin out). */
	float GetCoinHover() const;
	/** Owner: how much of this weapon's cooldown is left, 1 just fired, 0 ready. */
	float GetCooldownLeft(EPressureWeapon W) const;
	/** 0..1: how much of the Shoto tandem window is left (a parry, smack or coin just happened). 0 = the Shoto alone, which does nothing. */
	float GetShotoArmed() const;
	/** Owner and server: Onslaught stacks, 0 unless you hold the greatsword (PressureArsenalGreatsword.cpp). */
	int32 GetOnslaught() const;
	/** Owner: 1 just used, 0 ready: the greatsword's whirlwind (alt fire). For the HUD. */
	float GetWhirlwindCooldown() const;
	/** Every machine: true while the whirlwind spins the body, and how far round it is (0 with Reduce motion). */
	bool GetWhirlwindSpin(float& OutDegrees) const;
	/** Owner: the shot V would parry now, with the seconds until it lands. */
	APressureProjectile* FindParryable(float& OutSeconds) const;
	/** Owner: your returning axe, if V would smack it now. */
	APressureProjectile* FindSmackable() const;

	void RequestSlot(int32 Index);
	void RequestCycle(int32 Dir);
	void FirePressed();
	/** Also lets go of the grapple in hold mode (Toggle grapple off). */
	void FireReleased();
	/** Server: bullets (or nails) that struck the level leave holes in it on every machine. */
	void ShowBulletHoles(const TArray<FVector_NetQuantize>& Points, const TArray<FVector_NetQuantizeNormal>& Normals) { MulticastBulletHoles(Points, Normals); }
	/** Server: one of this character's blasts (rocket, grenade, reactor orb) went off. Every machine sees a flash and nearby views shake. */
	void ShowBlast(const FVector& At, float Radius, EPressureWeapon W) { MulticastBlast(At, Radius, W); }
	/** V: parry, else smack the axe, else parry the coin, else swing. */
	void ShotoPressed();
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
	void DebugShotoAt(float Seconds) { ShotoFreeze = Seconds; if (Seconds >= 0.f) { ShotoSwipeStart = GetWorld()->GetTimeSeconds(); } }
	/** The green swipe shown when V parries, smacks an axe or splits the coin (no punch). */
	void ParrySwipe() const;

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
	void ServerParry(APressureProjectile* Shot, float SeenSeconds);
	UFUNCTION(Server, Reliable)
	void ServerSmack(APressureProjectile* Axe, FVector_NetQuantizeNormal Dir);
	UFUNCTION(Server, Reliable)
	void ServerCoinChoose(bool bParry, FVector_NetQuantizeNormal Dir);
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
	float LastBeamSound = -100.f;     // every machine: when the beam last crackled
	/** The lightning gun's beam on this machine: a glow and a bright core stretched from the weapon to where the last tick ended.
	 *  Shown while ticks keep arriving, it follows the weapon every frame. */
	void UpdateBeam(float DeltaTime);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BeamGlow;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BeamCore;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamGlowPaint;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamCorePaint;
	FVector BeamEnd = FVector::ZeroVector; // where the last tick ended (eased toward on each machine)
	FVector BeamTarget = FVector::ZeroVector;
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
	/** Seconds one attack of the greatsword's string takes, startup to recovery, at your Onslaught speed. */
	float SwordCycle(int32 Step) const;
	/** Seconds the held weapon's firing motion takes now. */
	float SwingTimeNow() const;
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
	AActor* EnemyAhead(const FVector& Dir, float Distance, float Radius) const;
	FTimerHandle SwordTimer;
	int32 SwordAttackStep = 0;
	float SwordAttackStart = 0.f;
	float SwordAttackSpeed = 1.f;                 // Onslaught's, when the attack began
	bool bSwordActive = false;
	TArray<TWeakObjectPtr<AActor>> SwordCut;      // each victim is cut once per attack
	/** Server: an attack landed. */
	void ServerAddOnslaught();
	UFUNCTION(Client, Reliable)
	void ClientOnslaught(uint8 Stacks);
	int32 OnslaughtStacks = 0;                    // owner and server
	float OnslaughtUntil = -10.f;
	/** Owner: the greatsword's alt fire, the whirlwind (PressureArsenalWhirlwind.cpp). */
	void FireWhirlwind();
	UFUNCTION(Server, Reliable)
	void ServerWhirlwind(FVector_NetQuantizeNormal Dir);
	void ServerWhirlwindTick();
	UFUNCTION(Server, Reliable)
	void ServerStopWhirlwind();
	bool bWhirlwindHeld = false;                  // owner
	bool bWhirlwindReleased = false;              // server
	float WhirlSpinStart = -100.f;                // every machine: the spin, and how long after its start the rush stopped
	float WhirlSpinStop = 0.f;
	float TrailDegrees = 0.f;                     // every machine: how far round, and where, the spin's red trail has got to
	FVector TrailFrom = FVector::ZeroVector;
	/** Server: the slash that ends the rush. Impact: the enemy that stopped it, if one did. */
	void ServerWhirlwindSlash(AActor* Impact);
	/** Owner: the slash came (perhaps early, on an enemy or a wall), so the recovery starts now. */
	UFUNCTION(Client, Reliable)
	void ClientWhirlwindEnded();
	/** Every machine: the whirlwind's slash, a ring of radius WhirlwindRadius around Center. */
	UFUNCTION(NetMulticast, Reliable)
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
	float WhirlwindLength = 0.f;                  // server: how far the rush can go before a wall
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
	/** The coin was shot or parried out of the air: other screens stop drawing it falling back into the hand. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCoinGone();
	/** Bullet tracers: one streak per pellet from the weapon to where it ended (every hitscan shot has them). The lightning gun's
	 *  ticks instead move the end of its continuous beam (UpdateBeam). Cosmetic. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastTracers(EPressureWeapon W, const TArray<FVector_NetQuantize>& Ends);
	/** The parry cue: heard flat by the parrier (rising with a chain of perfect ones), from the shot by everyone else. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastParried(bool bPerfect, int32 Chain, FVector_NetQuantize Where);
	UFUNCTION(Server, Unreliable)
	void ServerInspect();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastInspect();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBlood(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, float Damage, bool bKill);

	UPROPERTY(ReplicatedUsing=OnRep_Current) EPressureWeapon Current = EPressureWeapon::AssaultRifle;
	UPROPERTY(ReplicatedUsing=OnRep_Charges) TArray<uint8> RepCharges;
	UPROPERTY(ReplicatedUsing=OnRep_Slots) TArray<EPressureWeapon> RepSlots;

	float PerfectCueAt = -100.f; // this machine: when the parrier last heard a perfect-parry cue
	int32 ParryChain = -1;       // server: perfect parries in a row (-1 = none yet)
	float LastPerfectTime = -100.f; // server
	FPressureSwitchState Switch;
	FPressureCharges Charges;   // the server's is the truth; the owner mirrors it
	float NextShot[static_cast<int32>(EPressureWeapon::Count)] = {};       // owner
	float ServerNextShot[static_cast<int32>(EPressureWeapon::Count)] = {}; // server
	float ChargeUpEnd = 0.f;
	float CoinEnd = 0.f;        // owner
	// Every screen: the flicked coin is in the air until CoinTossEnd (the owner times it from the click, others from
	// MulticastFired). Shot out of the air it is gone until then; a fresh one is on the finger after.
	float CoinTossEnd = 0.f;
	bool bCoinGone = false;
	float OwnerParryTime = -100.f; // owner: when you last parried / smacked / redirected a coin with the Shoto
	float ServerCoinEnd = 0.f;  // server
	float ServerParryTime = -100.f; // server: when you last parried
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
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BackSword;    // the sheathed Shoto, on the back (pinned to the spine once there is a pose)
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BackSheath;   // its scabbard: stays on the back while the blade is out
	bool bBackPinned = false;
	FTransform BackRelative;   // where it rests, relative to its bone
	float BodyDrawStart = -10.f; // when the body last began drawing it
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
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ShotoView;   // the katana swung by V
	FVector ShotoScale = FVector::OneVector;
	mutable float ShotoSwipeStart = -10.f;
	/** Where the blade (base and tip, in camera space) has been over the last moments of a melee swing: the HUD draws the trail from this. */
	TArray<FBladeSample> BladeTrail;
	EPressureWeapon TrailWeapon = EPressureWeapon::Shoto;
	void SampleBlade(const UStaticMeshComponent* Mesh, EPressureWeapon W, float Now);
	float ShotoFreeze = -1.f; // debug: hold the sequence at this second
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
