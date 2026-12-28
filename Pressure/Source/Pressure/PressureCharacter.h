// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/PressureHitFeel.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "PressureItems.h"
#include "PressureSpeedFOV.h"
#include "PressureShake.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"
#include "PressureCharacter.generated.h"

class UPressureArsenalComponent;
class UPressureComboComponent;
class UPressureChillComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPressureHarpoonComponent;
class UPressureChainHookComponent;

class UInputComponent;
class USkeletalMeshComponent;
class UCameraComponent;
class UInputAction;
class UPressureMovementComponent;
class UAnimSequenceBase;
class UStaticMeshComponent;
class USoundBase;
class UAudioComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A basic first person character
 */
UCLASS(abstract)
class APressureCharacter : public ACharacter
{
	GENERATED_BODY()

	/** Pawn mesh: first person view (arms; seen only by self) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USkeletalMeshComponent* FirstPersonMesh;

	/** First person camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

	/** Your own legs: a copy of the body mesh that only you see, with everything from the chest up
	 *  hidden, so you can see your legs and feet when you look down. Other players see the full body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USkeletalMeshComponent* LegsMesh;

protected:

	/** Your legs sit this far behind the camera so looking down doesn't show the inside of your hips (cm). */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float LegsBackOffset = 18.f;

	/** This bone and everything attached to it is hidden on your own legs mesh (chest, arms, head). */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	FName LegsHiddenFromBone = TEXT("spine_03");

	// ---- pressure (replaced health 2026-12-19; rules in Combat/PressureGauge.h)

	/** 0 to 100. Damage raises it, quiet time drains it, and at 100 you explode. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Pressure|Gauge")
	float Pressure = 0.f;

	/** Server: world time of the last damage you dealt or took. The gauge drains once this is FPressureGauge::DrainDelay ago. */
	float LastCombatTime = 0.f;

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Debug only: F3 or the console command "PressureThirdPerson" flips between your eyes and a camera behind you. */
	UFUNCTION(Exec)
	void PressureThirdPerson();
	/** Console: "PressureZoom 80" puts the debug third-person camera that many cm from your character (50 to 400; + / - keys step it). */
	UFUNCTION(Exec)
	void PressureZoom(float Distance = 260.f);
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	/** Console test command: "PressureDamage 25" hurts you, "PressureDamage -25" vents as much. */
	UFUNCTION(Exec)
	void PressureDamage(float Amount = 25.f);
	UFUNCTION(Server, Reliable)
	void ServerPressureDamage(float Amount);

	/** Console test command: "PressureRank 6" jumps your combo to a rank (1 C to 6 SSS), "PressureRank 0" ends it. Host only. */
	UFUNCTION(Exec)
	void PressureRank(int32 Rank = 4);

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* MouseLookAction;
	
public:
	/** Swaps the default CMC for UPressureMovementComponent. */
	APressureCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:

	/** Called from Input Actions for movement input */
	void MoveInput(const FInputActionValue& Value);

	/** Called from Input Actions for looking input (gamepad stick; uses controller sensitivity) */
	void LookInput(const FInputActionValue& Value);

	/** Called from the mouse look Input Action (uses mouse sensitivity) */
	void MouseLookInput(const FInputActionValue& Value);

	/** Slide/crouch key (hold or toggle, per settings) */
	void SlidePressed();
	void SlideReleased();

	/** Dash key */
	void DashPressed();

public:
	/** The grapple weapon's attack button (UPressureArsenalComponent::FirePressed): fire the hook, or let go. It left the Q key on 2026-12-20. */
	void GrapplePressed();
	void GrappleReleased();
protected:

	/** The grapple rope everyone sees (a thin stretched cylinder; no asset needed). */
	UPROPERTY(VisibleAnywhere, Category="Pressure|Grapple")
	TObjectPtr<UStaticMeshComponent> GrappleRope;

	/** The cable drawn as a chain of glowing links around a thin core (it was a plain cylinder). */
	UPROPERTY(VisibleAnywhere, Category="Pressure|Grapple")
	TObjectPtr<class UInstancedStaticMeshComponent> GrappleLinks;

	/** A light trail of dust from the feet while sliding (2026-12-19). */
	UPROPERTY(VisibleAnywhere, Category="Pressure|Movement")
	TObjectPtr<class UPressureSlideDust> SlideDust;

	/** Rope thickness (cm). */
	UPROPERTY(EditAnywhere, Category="Pressure|Grapple")
	float GrappleRopeThickness = 3.f;

	/** Other players' machines don't run your movement, so the server sends them the hook state. */
	UPROPERTY(Replicated) bool bRepGrappling = false;
	UPROPERTY(Replicated) FVector_NetQuantize RepGrappleAnchor;
	/** ...and who your meat hook (the chain hook's alt fire) is in (null = none). The same chain is drawn to them. */
	UPROPERTY(Replicated) TObjectPtr<AActor> RepMeatHookTarget;

	/** Toggle-slide state when the "toggle slide" setting is on */
	bool bSlideToggledOn = false;

	/** Handles aim inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoAim(float Yaw, float Pitch);

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles jump start inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump end inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

protected:

	/** Set up input action bindings */
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;

	/** Jumping is allowed while crouched (out of a slide) and for wall jumps after the double jump. */
	virtual bool CanJumpInternal_Implementation() const override;
	/** Coyote time: a normal jump right after walking off a ledge. */
	virtual bool CanJumpWhileFalling() const override;

	virtual void BeginPlay() override;
	virtual void NotifyControllerChanged() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** How far your view drops while crouched (cm). Crouch removes 2/3 of your height. */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float CrouchViewDrop = 105.f;

	/** How far your view drops while sliding (cm), a little lower than crouching, like Apex. */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float SlideViewDrop = 112.f;

	/** Horizontal speed (cm/s) where speed-based FOV widening reaches its maximum (matches the max slide speed). */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float SpeedFOVFullSpeed = FPressureSpeedFOVRules::DefaultFullSpeed;

	/** Maximum view scale applied to the player's base FOV at or above SpeedFOVFullSpeed (1.3 widens 90 to ~104.9 and 120 to ~132.1). */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float SpeedFOVMaxScale = FPressureSpeedFOVRules::DefaultMaxScale;

	/** Body animations other players see (imported from the GASP->Manny pack). Missing = fallback pose. */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<UAnimSequenceBase> SlideAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<UAnimSequenceBase> CrouchIdleAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<UAnimSequenceBase> CrouchWalkAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<UAnimSequenceBase> MantleAnimation;

	/** Player model everyone else sees (your own legs copy it). Must be on the
	 *  SK_Mannequin skeleton so every animation plays on it. Empty = keep the Blueprint's mesh. */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<USkeletalMesh> BodyMesh;

	/** First-person version of BodyMesh, for the arms you see and your body when you look down: without the
	 *  parts that would sit around the camera (hood, helmet, neck wrap). Empty = use BodyMesh. */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	TSoftObjectPtr<USkeletalMesh> FirstPersonBodyMesh;

	/** Speed (cm/s) at which the crouch-walk animation plays at normal rate. */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	float CrouchWalkAnimSpeed = 150.f;

	/** Movement sounds, generated by Scripts/generate_movement_sounds.py into /Game/Pressure/Audio. */
	enum class ESfx : uint8 { Jump, Land, Slide, Dash, WallRun, Mantle, GrappleFire, GrappleRelease, WallRunLoop, BarGrab, JumpPad, GrappleHit, Count };
	static const TCHAR* SfxAssetName(ESfx Sfx);

	virtual void OnJumped_Implementation() override;
	/**
	 *  Every launch that is not ours (grapple, harpoon, rockets) is a jump pad's: it plays the pad sound and pays combo points at D.
	 *  Our own launches set bOwnLaunch around their LaunchCharacter call.
	 */
	virtual void LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride) override;
	/** The double-jump air cloud, for everyone but the jumper (who spawns their own at once). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastAirPuff(FVector_NetQuantize Feet);
	virtual void Landed(const FHitResult& Hit) override;

	/** Other players see your body lean back this far while you slide (degrees). */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float SlideLeanBack = 25.f;

	/** How quickly the view eases down and back up. */
	UPROPERTY(EditAnywhere, Category="Pressure|Body")
	float BodyHeightInterpSpeed = 12.f;

private:
	/** Positions the body mesh (and with it the arms and camera) for standing, crouching or sliding. */
	void UpdateBodyPose(float DeltaSeconds);
	/** Plays crouch/slide/mantle animations on the body (other players' view) and on your own legs. */
	void UpdateBodyAnimation();
	/** Shows your own legs only while you control this character, and keeps them on the floor. */
	void UpdateLegs();
	/** Stretches the rope from the character to the hook, or hides it. */
	void UpdateGrappleRope();
	/** Plays sounds when movement states start/stop (slide, wall run, mantle, dash, grapple). */
	void UpdateMovementSounds();
	void PlaySfx(ESfx Sfx, float Volume = 1.f, float Pitch = 1.f);
	bool IsGrapplingForEffects() const;

	enum class EBodyAnim : uint8 { Default, Slide, CrouchIdle, CrouchWalk, Mantle };
	EBodyAnim CurrentBodyAnim = EBodyAnim::Default;
	EBodyAnim CurrentLegsAnim = EBodyAnim::Default;
	float BodyMantleAnimEndTime = 0.f;
	float LegsMantleAnimEndTime = 0.f;
	bool bLegsSetUp = false;
	bool bThirdPerson = false; // debug camera
	bool bAbilityCamera = false; // temporary third-person camera for an ability (e.g. greatsword whirlwind)
	float AbilityCameraStart = 0.f;
	float AbilityCameraEnd = 0.f;
	bool bOrbiting = false;
	FRotator OrbitOffset = FRotator::ZeroRotator; // camera spin on top of the aim, debug third person
	float ThirdPersonDistance = 260.f; // debug third person: how far the camera sits from your character (+ / - to zoom)
	static constexpr float AbilityCameraDistance = 300.f;
	static constexpr float AbilityCameraPivotHeight = 60.f;
	static constexpr float AbilityCameraBlendTime = 0.15f;

	/** Switches meshes, camera flags and weapon between first-person and third-person rendering. */
	void SetThirdPersonView(bool bOn);
	/** Ends the ability camera cleanly (switches back to first person unless debug third person is on). */
	void EndAbilityCamera();
	/** Camera location behind Pivot along Look, pulled forward of walls. */
	FVector ThirdPersonEyeLocation(const FVector& Pivot, const FRotator& Look, float Distance) const;

	/** Picks the animation a body mesh should play right now. */
	EBodyAnim ChooseBodyAnim(EBodyAnim Current, float MantleAnimEndTime, bool bWholeBody) const;
	/** Switches Target to Desired if it changed; starting a mantle clip sets MantleAnimEndTime. */
	void ApplyBodyAnim(USkeletalMeshComponent* Target, EBodyAnim Desired, EBodyAnim& Current, float& MantleAnimEndTime);

	/** How long the mantle clip keeps playing after the climb itself ends (the recovery). */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Animation")
	float MantleAnimRecoveryTime = 0.3f;

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> WallRunAudio;
	/** When jump was last pressed with no jump available (the jump buffer); -10 = none. */
	float LastBufferedJumpTime = -10.f;
	bool bWasOnBar = false;

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedSlideAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedCrouchIdleAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedCrouchWalkAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedMantleAnim;

	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> LoadedSounds;
	/** One reusable audio component per one-shot sound: replaying restarts it instead of stacking copies. */
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> OneShotAudio;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> SlideAudio;

	// Previous-tick states, to play sounds on transitions.
	bool bWasSliding = false;
	bool bWasWallRunning = false;
	bool bWasMantling = false;
	bool bWasDashing = false;
	bool bWasGrappling = false;
	bool bWasMeatHooked = false;
	bool bRopeStyled = false;

	float CurrentViewDrop = 0.f;
	float CurrentLean = 0.f;
	/** Smoothed speed-based view scale (1 = base FOV setting). */
	float CurrentFOVScale = 1.f;
	/** A heavy shot's brief FOV punch (FPressureShakeRules::FirePunch), settling back to 0. */
	float FOVPunch = 0.f;
	float FOVPunchSettle = FPressureShakeRules::PunchSettle;
	/** Degrees the view is tightened by a shot charging up. */
	float ChargeTighten = 0.f;

protected:

public:
	/** Applies the local player's settings (FOV, hop preference). Safe to call any time. */
	void ApplyUserSettings();


public:

	/** Returns the first person mesh **/
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	/** Debug third person: hold the middle mouse button and move the mouse to spin the camera round your character (aim is untouched). */
	void SetOrbiting(bool bOn) { bOrbiting = bOn && bThirdPerson; }
	/** Debug third person: + moves the camera in toward your character (Step < 0), - moves it back out. 50 to 400 cm, kept across F3 toggles. */
	void ZoomThirdPerson(float Step);
	/** Where the player aims: the crosshair (the controller's rotation), never the camera. The engine's version returns the
	 *  camera's rotation for a human player, which in the F3 camera includes the middle-mouse orbit (and always the screen
	 *  shake), so held weapons, arm pitch and nail spread turned with the camera. Without a controller (other players' copies),
	 *  the engine's replicated aim. */
	virtual FRotator GetBaseAimRotation() const override;
	static constexpr float ThirdPersonMinDistance = 50.f;
	static constexpr float ThirdPersonMaxDistance = 400.f;
	/** True while your own eyes are the camera: the first-person arms, weapon and effects draw only then (not in third person, where the full body shows). */
	bool SeesFirstPerson() const { return IsLocallyControlled() && !bThirdPerson && !bAbilityCamera; }
	/** Owner only: show yourself from behind for Seconds (an ability's camera, e.g. the greatsword's whirlwind), then return
	 *  to first person. Does nothing if the debug third person (F3) is already on. A second call extends it. */
	void StartAbilityCamera(float Seconds);
	/** Owner only: the ability is over early: its camera returns within Seconds. */
	void EndAbilityCameraIn(float Seconds);
	/** Your own heavy shot: the FOV punches out this many degrees, then settles (local only). */
	/** Every machine: this body jerks along Dir from a hit. Not your own, which carries your camera. */
	void Flinch(const FVector& Dir, bool bHeavy);
	/** Server, before damage: how the body flies if it kills. */
	void ServerSetDeathThrow(const FVector& Velocity) { NextThrow = Velocity; }
	void AddFOVPunch(float Degrees, float Settle = FPressureShakeRules::PunchSettle)
	{
		if (Degrees > FOVPunch) { FOVPunch = Degrees; FOVPunchSettle = Settle; }
	}

	/** Returns first person camera component **/
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

	/** Returns the PRESSURE movement component **/
	UPressureMovementComponent* GetPressureMovement() const;

	/** 0 to 100; at 100 you explode. */
	UFUNCTION(BlueprintPure, Category="Pressure|Gauge") float GetPressure() const { return Pressure; }
	bool IsDead() const { return bDead; }
	UPressureArsenalComponent* GetArsenal() const { return Arsenal; }
	UPressureHarpoonComponent* GetHarpoon() const { return Harpoon; }
	UPressureChainHookComponent* GetChainHook() const { return ChainHook; }
	UPressureComboComponent* GetCombo() const { return Combo; }
	/** The Freeze Ray's Chill on you (Combat/PressureChillComponent.h). */
	UPressureChillComponent* GetChill() const { return Chill; }
	/** Server: lowers your gauge by this many points. */
	void ServerVent(float Percent);
	/** Server: you dealt or took damage, so the gauge waits before draining. */
	void NoteCombat();
	/** Server: someone close by exploded. */
	void ServerCaughtInBurst();
	/** Server: the grapple is ready again (combo rewards). */
	void ClearGrappleCooldown();
	void ClearGrappleCooldownLocal();
	/** The weapon in slot 7. */
	EPressureWeapon GetAdvanced() const;
	/** Server: carry this weapon in slot 7 until you respawn or pick a new loadout. */
	void SetAdvanced(EPressureWeapon W);
	/** Server: reel this character toward another one. */
	void ServerStartReel(APressureCharacter* Towards, float Speed);
	void ServerStopReel();
	/** Server: launch this character (kick, rocket jump). Their own machine goes first, as with the reel.
	 *  bKeepJump: a gauntlet ram's, which keeps the rise of a jump made during the ram. */
	void ServerLaunch(const FVector& Velocity, float PassThroughSeconds = 0.f, bool bKeepJump = false);
	/** Both machines: other pawns stop blocking you for a moment (the greatsword dash cuts through). */
	void BeginPassThrough(float Seconds);
	/** Server: no movement or harpoon for a moment (LOOM's pull). */
	void ApplyStagger(float Seconds);
	bool IsStaggered() const;

	// ---------------------------------------------------------------- items + inspect (PressureCharacterItems.cpp)

	/**
	 *  The one hook the shop / Weapon Fusion calls (on the server) when an item is upgraded or modified.
	 *  Ignored on clients. The owner sees the new model and plays the inspect animation once.
	 *  Level 0 = not owned, 1..3 = owned at that level.
	 */
	UFUNCTION(BlueprintCallable, Category="Pressure|Items")
	void ApplyItemUpgrade(EPressureItem Item, int32 NewLevel);

	UFUNCTION(BlueprintPure, Category="Pressure|Items")
	int32 GetItemLevel(EPressureItem Item) const;

	UFUNCTION(BlueprintPure, Category="Pressure|Items")
	bool IsInspecting() const { return InspectEndTime > 0.f && !bAttacking && !bMantleClip; }

	/** Your own first-person mantle clip is playing: both hands are on the ledge, so the held weapon is put away. */
	bool IsMantleArmsPlaying() const { return InspectEndTime > 0.f && bMantleClip; }
	/** The whole body is playing its mantle clip (on every machine, recovery included): its hands are on the ledge. */
	bool IsBodyMantling() const { return CurrentBodyAnim == EBodyAnim::Mantle; }

	// ---------------------------------------------------------------- loadout + attacks (Weapons/PressureCharacterWeapons.cpp)

	/**
	 *  Server: your loadout (any 4 of the seven light weapons) as your machine saved it. Sanitized, then
	 *  applied now if you're not in a combo, otherwise at your next respawn.
	 */
	UFUNCTION(Server, Reliable)
	void ServerSetLoadout(const TArray<EPressureWeapon>& Weapons);
	/** Local owner: sends the loadout saved in the settings. */
	void SendSavedLoadout();
	/** Server: a loadout is waiting for your respawn. */
	bool HasPendingLoadout() const { return bPendingLoadout; }

	/** Left click: fire the weapon on your arm. */
	void AttackPressed();
	/** V: the basic melee attack. */
	void MeleePressed();
	/** Right click: the held weapon's alternate use (the trick cleaver changes form). */
	void AltFirePressed();
	void AltFireReleased();
	/** Look speed while the sniper's scope is up, as a share of the usual (1 otherwise): FPressureSniperRules::LookScale. */
	float ScopeLookScale(float ScopedSetting) const;
	/** The scope's lens view has hidden the first-person hands and gun (restored as it comes down). */
	bool bScopeHidHands = false;


	virtual void PossessedBy(AController* NewController) override;

protected:
	/** Arms show when you look down past this pitch (degrees; negative = down), or during an inspect. */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Items")
	float ArmsLookDownPitch = -55.f;

	UPROPERTY(EditDefaultsOnly, Category="Pressure|Items")
	TSoftObjectPtr<UAnimSequenceBase> InspectLeftAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Items")
	TSoftObjectPtr<UAnimSequenceBase> InspectRightAnimation;
	/** First-person mantle: both hands reach, plant on the ledge and push down (ArtSource/Animations/build_mantle_fp_anim.py). */
	UPROPERTY(EditDefaultsOnly, Category="Pressure|Items")
	TSoftObjectPtr<UAnimSequenceBase> MantleFirstPersonAnimation;

	/** Where the item models sit on the first-person arms (bone + offset). Tune in the gym. */
	UPROPERTY(EditAnywhere, Category="Pressure|Items")
	FName GrappleBone = TEXT("lowerarm_l");
	UPROPERTY(EditAnywhere, Category="Pressure|Items")
	FTransform GrappleOffset = FTransform(FRotator(0.f, 0.f, 90.f), FVector(12.f, 0.f, 0.f));

	/** Camera eases back onto the head bone over this long after an inspect (s). */
	UPROPERTY(EditAnywhere, Category="Pressure|Items")
	float InspectCameraReturnTime = 0.15f;

	/** Console test command "PressureWeaponShots": plays the Sawed-Off, Bone Die, Sniper Rifle and Chain Hook on the dummies,
	 *  logging WEAPONSHOTS lines and saving screenshots to Saved/WeaponShots, then quits. "PressureWeaponShots 1": the scope only;
	 *  "PressureWeaponShots 2": the greatsword's string (swing, swing, stab) and whirlwind;
	 *  "PressureWeaponShots 3": the machine gun; "PressureWeaponShots 4": the lightning gun;
	 *  "PressureWeaponShots 5": the melee attack on V. */
	UFUNCTION(Exec)
	void PressureWeaponShots(int32 Mode = 0);
	/** Console test command "PressureUpgrade 0" (grapple): plays the upgrade inspect. */
	UFUNCTION(Exec)
	void PressureUpgrade(int32 Item = 0);
	UFUNCTION(Server, Reliable) // that command only (does nothing in shipping builds)
	void ServerDebugSetItemLevel(EPressureItem Item, int32 NewLevel);

	UFUNCTION()
	void OnRep_ItemLevels(const TArray<uint8>& OldLevels);

private:
	/** Level per EPressureItem (index = enum value). */
	UPROPERTY(ReplicatedUsing=OnRep_ItemLevels)
	TArray<uint8> ItemLevels;

	UPROPERTY(VisibleAnywhere, Category="Pressure|Items")
	TObjectPtr<UStaticMeshComponent> GrappleDevice;

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedInspectLeft;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedInspectRight;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LoadedMantleFirstPerson;

	/** Local first-person view only: plays the mantle clip on your own arms, fitted to the climb. */
	void PlayMantleArms();

	float InspectEndTime = -1.f;
	/** The arm clip playing is the mantle (it plays through its own mantle; see FPressureItemRules::ShouldStopArmClip). */
	bool bMantleClip = false;
	bool bArmsShown = false;
	bool bCameraReturnPending = false;
	/** Item level each device mesh was last loaded for (-1 = never), so looking down never reloads. */
	TArray<int32> ShownMeshLevels;
	FTransform CameraRestRelative;
	float CameraReturnAlpha = 1.f;
	FVector CameraReturnFrom = FVector::ZeroVector;

	void InitItemComponents();          // constructor
	void BeginPlayItems();              // BeginPlay
	void TickItems(float DeltaSeconds); // Tick

	void HandleItemLevelChanged(EPressureItem Item, int32 OldLevel, int32 NewLevel);
	void RefreshItemMeshes();
	void PlayInspect(EPressureHand Hand);
	void StopInspect();
	void ReturnCameraToHead();
	UStaticMeshComponent* DeviceFor(EPressureItem Item) const;

	/** Slots 1-4. Starts as the default; the owner's saved pick replaces it on spawn. */
	EPressureWeapon Loadout[FPressureLoadoutRules::LoadoutSize];
	EPressureWeapon PendingLoadout[FPressureLoadoutRules::LoadoutSize];
	bool bPendingLoadout = false;
	/** Server: the loadout becomes slots 1-4 now. */
	void ApplyLoadout(const EPressureWeapon (&NewLoadout)[FPressureLoadoutRules::LoadoutSize]);
	bool bLoadoutSent = false;

	/** Plays a clip on the first-person arms with the camera held still. False if there is no world. */
	bool PlayArmClip(UAnimSequenceBase* Clip, float Rate, bool bIsAttack);
	void SyncLoadout();

	UPROPERTY(VisibleAnywhere, Category="Pressure|Weapons")
	TObjectPtr<UPressureComboComponent> Combo;
	UPROPERTY(VisibleAnywhere, Category="Pressure|Weapons")
	TObjectPtr<UPressureChillComponent> Chill;
	/** The frost on your own screen while you are chilled (2026-12-22): M_FrostScreen on your first-person camera, made the
	 *  first time you are chilled. Your own view only; everyone else sees the bar over your head. */
	void UpdateFrostScreen(float DeltaSeconds);
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FrostScreen;
	/** M_FrostScreen, loaded on your first tick (when you spawn) rather than when the first Freeze Ray tick lands mid-fight. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FrostMaterial;
	float FrostShownReach = 0.f;
	UFUNCTION(Client, Reliable)
	void ClientClearGrappleCooldown();
	FTimerHandle RespawnTimer;
	UPROPERTY(VisibleAnywhere, Category="Pressure|Weapons")
	TObjectPtr<UPressureArsenalComponent> Arsenal;
	void AttackReleased();
	UPROPERTY(VisibleAnywhere, Category="Pressure|Weapons")
	TObjectPtr<UPressureHarpoonComponent> Harpoon;
	/** The chain hook weapon's thrown hook (2026-12-20). */
	UPROPERTY(VisibleAnywhere, Category="Pressure|Weapons")
	TObjectPtr<UPressureChainHookComponent> ChainHook;
	// The owner starts its reel first and answers, so the server starts at the same point in its move stream.
	UFUNCTION(Client, Reliable)
	void ClientStartReel(APressureCharacter* Towards, float Speed);
	UFUNCTION(Server, Reliable)
	void ServerReelStarted();
	UFUNCTION(Client, Reliable)
	void ClientStopReel();

	UFUNCTION(Server, Reliable)
	void ServerReelStopped();
	UFUNCTION(Client, Reliable)
	void ClientStagger(float Seconds);
	void SetStaggeredFor(float Seconds);
	UFUNCTION(Client, Reliable)
	void ClientLaunch(FVector_NetQuantize Velocity, float PassThroughSeconds, bool bKeepJump);
	UFUNCTION(Server, Reliable)
	void ServerLaunched();
	TOptional<FVector> PendingLaunch;
	float PendingPass = 0.f;
	bool bPendingKeepJump = false;
	FTimerHandle PassTimer;
	bool bOwnLaunch = false;
	UPROPERTY(Transient) TObjectPtr<APressureCharacter> PendingReel;
	float PendingReelSpeed = 0.f;
	FTimerHandle StaggerTimer;
	FTimerHandle ReelStopTimer;
	template <int32 Slot> void WeaponKey() { SelectWeapon(Slot); }
	void SelectWeapon(int32 Slot);
	void WeaponNext();
	void WeaponPrev();
	void Die();
	void Respawn();
	/** The velocity the ragdoll starts with. Sent only with a death. */
	UPROPERTY(Replicated)
	FVector_NetQuantize DeathThrow = FVector::ZeroVector;
	FVector NextThrow = FVector::ZeroVector; // server: from the strike being dealt right now
	FPressureFlinch FlinchState;
	UPROPERTY(ReplicatedUsing=OnRep_Dead)
	bool bDead = false;
	UFUNCTION()
	void OnRep_Dead();

	bool bAttacking = false;
};

