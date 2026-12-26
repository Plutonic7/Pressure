// PRESSURE - universal hero movement.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/PressureRules.h"
#include "Weapons/PressureMeatHook.h"
#include "PressureMovementComponent.generated.h"

/** PRESSURE's custom movement modes (used with MOVE_Custom). */
UENUM(BlueprintType)
enum class EPressureMovementMode : uint8
{
	None     UMETA(Hidden),
	Slide    UMETA(DisplayName="Slide"),
	WallRun  UMETA(DisplayName="Wall Run"),
	Mantle   UMETA(DisplayName="Mantle"),
	MonkeyBar UMETA(DisplayName="Monkey Bar"),
	LadderUp  UMETA(DisplayName="Ladder Up"),
	LadderDown UMETA(DisplayName="Ladder Down"),
};

/**
 *  Movement shared by every PRESSURE hero.
 *
 *  All universal mechanics live here, inside the Character Movement Component, so they run in
 *  the CMC's client prediction and server replay. Mechanics bolted on from outside
 *  (e.g. LaunchCharacter from Blueprint) rubber-band in multiplayer.
 *
 *  - Air: no air friction, Quake-style air strafing, horizontal air speed cap.
 *  - Jump: double jump; hold jump to bunny hop (re-jump on the landing tick).
 *  - Slide (Quake crouch-slide): low-friction glide steered with Quake strafe acceleration; reuses
 *    Epic's PhysWalking. Landing with crouch held slides on the same tick (slide-hop).
 *  - Mantle: pushing into a ledge in the air climbs it; sliding right after a mantle gives a
 *    Deadlock-style speed boost.
 *  - Wall run, wall jump, dash, Titanfall-style grapple.
 *
 *  - Monkey bars: flying into an APressureMonkeyBar near your head grabs it; jump to launch upward.
 *
 *  All speeds were halved on 2026-11-23 (Quinn: "make everything 50 percent slower"). On 2026-12-09
 *  walk speed went to 1500 and every horizontal speed was scaled up by the same ratio (SpeedScale in
 *  the .cpp), so the header values below are the old base values before that scaling. Gravity was
 *  lowered (GravityScale 1.4 -> 1.0); jump speeds were kept, so jumps are higher and floatier.
 *  Later on 2026-12-09 (feel pass): walk 650, GravityScale 0.65, wall runs keep your full speed on
 *  entry, longer slide glide, and slide/wall-run speed gains taper near the cap (ApplySoftCap).
 *  2026-12-11: GravityScale 1.15 with JumpZVelocity 600 (same ~160 cm jump, less hang time), fast fall
 *  (x1.25 gravity on the way down), wall-run gravity scaled down to match; jump on a wall is always a
 *  wall bounce (650 out, 450 up), never a plain jump; no crouching in mid-air; coyote time and a
 *  jump buffer (0.1 s each).
 *
 *  Inputs that change movement travel to the server as custom saved-move flags (all four spare
 *  bits are used: hop, slide, dash, grapple). Timed state is saved in each move and restored on
 *  replay; see FSavedMove_Pressure in the .cpp. Slide/wall-run approach adapted from delgoodie/Zippy (MIT).
 */
/** Server only: a jump or hop worth combo points (a double jump, a wall bounce, a slide-hop). */
DECLARE_MULTICAST_DELEGATE_OneParam(FPressureMoveEvent, EPressureMoveKind);

UCLASS()
class PRESSURE_API UPressureMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()
	friend struct FPressureMantleTestAccess; // Tests/PressureMantleTest.cpp

public:
	FPressureMoveEvent OnMoveEvent;

	UPressureMovementComponent();

	// ---------------------------------------------------------------- speed cap

	/** Hard cap on horizontal speed (cm/s), on the ground and in the air. Applied after every velocity
	 *  update, so it also clips dashes, grapple slingshots and slides. Vertical speed is untouched. 0 = no cap. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Speed", meta=(ClampMin="0", Units="CentimetersPerSecond"))
	float MaxHorizontalSpeed = 1900.f;

	// ---------------------------------------------------------------- air / jump

	/** Air strafing: the most speed air acceleration may add along the wish direction (cm/s). Quake uses 30. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Air", meta=(ClampMin="0", Units="CentimetersPerSecond"))
	float AirWishSpeedCap = 30.f;

	/** Air strafing: how quickly air acceleration reaches the cap (like Source's sv_airaccelerate). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Air", meta=(ClampMin="0"))
	float AirAccelerate = 12.f;

	/** Air strafing can't add speed past this (speed you already have above it is kept). 0 = no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Air", meta=(ClampMin="0", Units="CentimetersPerSecond"))
	float MaxAirHorizontalSpeed = 900.f;

	/** Landing while jump is held re-jumps on the same tick (no ground friction). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Jump")
	bool bHoldToBunnyHop = true;

	// ---------------------------------------------------------------- slide (Quake crouch-slide)

	/** Minimum ground speed to start a slide (below it, the slide key just crouches). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float MinSlideEnterSpeed = 225.f;

	/** The slide ends (into a crouch) below this speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float MinSlideSpeed = 150.f;

	/** Speed added when a slide starts. Quake has none, so 0; the mantle slide has its own boost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float SlideEnterBoost = 0.f;

	/** The entry boost never takes you above this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float SlideBoostSpeedCap = 550.f;

	/** After a boosted slide, slides within this window get no boost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="Seconds"))
	float SlideBoostCooldown = 2.f;

	/** How strongly slopes pull you downhill while sliding (cm/s^2 at a vertical slope). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float SlideGravityForce = 1500.f;

	/** Slide friction during the glide: fraction of speed lost per second (low, so momentum carries). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float SlideFriction = 0.06f;

	/** Constant slowdown while sliding (cm/s^2), on top of SlideFriction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float BrakingDecelerationSliding = 40.f;

	/** How long a slide glides with the low friction above before it starts to die off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="Seconds"))
	float SlideGlideTime = 3.f;

	/** After the glide, friction ramps up to these over SlideDecayRampTime, so the slide ends quickly. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float SlideLateFriction = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float BrakingDecelerationSlidingLate = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="Seconds"))
	float SlideDecayRampTime = 1.f;

	/** Strafe-steering while sliding: speed cap and acceleration, like air strafing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float SlideWishSpeedCap = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide")
	float SlideAccelerate = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Slide", meta=(Units="CentimetersPerSecond"))
	float MaxSlideSpeed = 1000.f;

	// ---------------------------------------------------------------- mantle (Deadlock style)

	/** Highest ledge you can mantle, measured from your feet (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle")
	float MantleMaxHeight = 200.f;

	/** Lowest ledge that triggers a mantle (lower ones are just stepped or jumped onto). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle")
	float MantleMinHeight = 45.f;

	/** How far in front of the capsule a wall can be to mantle it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle")
	float MantleReach = 40.f;

	/** Climb time for a ledge at MantleMaxHeight; lower ledges are quicker (see MantleMinDuration). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(Units="Seconds"))
	float MantleDuration = 0.35f;

	/** Climb time for a ledge at MantleMinHeight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(Units="Seconds"))
	float MantleMinDuration = 0.18f;

	/** Slowest forward speed out of a mantle (walk speed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(Units="CentimetersPerSecond"))
	float MantleExitSpeed = 325.f;

	/** How much of your speed into the ledge you still have when the mantle finishes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(ClampMin="0"))
	float MantleSpeedKept = 0.5f;

	/** Deadlock mantle-slide: sliding within this long after a mantle... */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(Units="Seconds"))
	float MantleSlideWindow = 0.3f;

	/** ...launches you into the slide at this speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Mantle", meta=(Units="CentimetersPerSecond"))
	float MantleSlideBoostSpeed = 650.f;

	// ---------------------------------------------------------------- wall run / wall jump

	/** Below this horizontal speed you can't start or keep a wall run. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun", meta=(Units="CentimetersPerSecond"))
	float MinWallRunSpeed = 225.f;

	/** Input acceleration cap while wall running (momentum above it is kept). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun", meta=(Units="CentimetersPerSecond"))
	float MaxWallRunSpeed = 450.f;

	/** Acceleration from your input along a wall. Separate from MaxAcceleration, so retuning the run on the ground leaves wall runs alone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun", meta=(ClampMin="0"))
	float WallRunAcceleration = 1024.f;

	/** Vertical speed is clamped to this on entry, and falling faster than it ends the run. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun", meta=(Units="CentimetersPerSecond"))
	float MaxVerticalWallRunSpeed = 250.f;

	/** Must be at least this high above the floor to start a wall run. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun")
	float MinWallRunHeight = 60.f;

	/** Gravity multiplier while moving up the wall, along it with input, and along it without input. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun")
	float WallRunGravityScaleRising = 0.68f; // 1.0 / 0.6 / 0.15 x (0.85 / 1.25): same wall runs under the heavier gravity (2026-12-21)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun")
	float WallRunGravityScaleHolding = 0.10f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun")
	float WallRunGravityScaleIdle = 0.41f;

	/** Pushing away from the wall by more than this angle ends the run. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun", meta=(Units="Degrees"))
	float WallRunPullAwayAngle = 75.f;

	/** Small pull toward the wall so you stick to it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallRun")
	float WallAttractionForce = 200.f;

	/** How far past the capsule a wall can be and still count for wall jumps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallJump")
	float WallJumpReach = 35.f;

	/** Speed away from the wall in a wall bounce (any jump on a wall). 225 -> 450 (2026-12-10) -> 650 (2026-12-11): a bounce, not a climb.
	 *  650 -> 500 (2026-12-11, Quinn): bounce a bit softer.
	 *  500 -> 400 (2026-12-21, Quinn): a softer wall bounce. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallJump", meta=(Units="CentimetersPerSecond"))
	float WallJumpOffSpeed = 330.f;

	/** Vertical speed of a wall bounce (vertical: not speed-scaled). 560 -> 450 (2026-12-11).
	 *  450 -> 400 (2026-12-21, Quinn): a softer wall bounce. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|WallJump", meta=(Units="CentimetersPerSecond"))
	float WallJumpUpSpeed = 540.f;

	// ---------------------------------------------------------------- jump assists (2026-12-11)

	/** Gravity multiplier while falling (Velocity.Z < 0, Falling mode only): a punchier arc. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Jump")
	float FastFallGravityMultiplier = 1.25f;

	/** A normal jump still works this long after walking off a ledge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Jump", meta=(Units="Seconds"))
	float CoyoteTime = 0.1f;

	/** A jump pressed this long before landing fires on landing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Jump", meta=(Units="Seconds"))
	float JumpBufferTime = 0.1f;

	// ---------------------------------------------------------------- dash

	/** Mid combo, a dash heads for the enemy within this many degrees of where you look (the target must be in sight). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Degrees"))
	float DashAssistDegrees = 7.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Centimeters"))
	float DashAssistRange = 4000.f;
	/** After a grapple bounce off an enemy, or a greatsword super jump, the next dash homes on whoever is within this many degrees of your aim,
	 *  for this long, until you dash or use a weapon. The HUD brackets the candidates while it is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Degrees"))
	float HomingDegrees = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Seconds"))
	float HomingWindow = 4.f;
	void ArmHoming() { HomingUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + HomingWindow : 0.f; }
	void ClearHoming() { HomingUntil = 0.f; }
	bool HomingActive() const { return GetWorld() && GetWorld()->GetTimeSeconds() < HomingUntil; }
	float HomingUntil = 0.f;
	float HomingRemaining() const { return GetWorld() ? FMath::Max(0.f, HomingUntil - GetWorld()->GetTimeSeconds()) : 0.f; }

	/** A homing dash flies at the target's feet at this speed, then bounces off with this fraction of the grapple's bounce. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="CentimetersPerSecond"))
	float HomingDashSpeed = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash")
	float HomingBounceScale = 0.575f; // +15% (Quinn 2026-12-13)
	TWeakObjectPtr<const AActor> DashChase;
	float DashChaseTime = 0.f;
	void UpdateDashChase(float DeltaSeconds);
	/** Dash burst speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="CentimetersPerSecond"))
	float DashSpeed = 750.f;

	/** For this long after a dash, ground friction and braking are off so the burst carries.
	 *  Dash never changes vertical speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Seconds"))
	float DashDuration = 0.15f; // 25% shorter (Quinn 2026-12-13)

	/** Time for one dash charge (stamina) to refill. Charges refill one after another. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(Units="Seconds"))
	float DashCooldown = 2.f; // 2 s a charge (Quinn 2026-12-13)

	/** Stamina: how many dashes you can store. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Dash", meta=(ClampMin="1"))
	int32 DashMaxCharges = 2;

	// ---------------------------------------------------------------- grapple (Titanfall 2 style)

	/** How far the hook reaches (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple")
	float GrappleRange = 2200.f; // 22 units (Quinn: 15 on 2026-12-13, 22 on 2026-12-21)

	/** Pull toward the hook (cm/s^2). Stronger than gravity, so you can swing and slingshot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple")
	float GrapplePullAcceleration = 2100.f;

	/** The pull stops adding speed above this (momentum you already have is kept). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple", meta=(Units="CentimetersPerSecond"))
	float GrappleMaxSpeed = 977.5f; // 1150 - 15% (Quinn 2026-12-13)

	/** The hook lets go on its own after this long. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple", meta=(Units="Seconds"))
	float GrappleMaxDuration = 2.f;

	/** Lets go when you get this close to the hook (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple")
	float GrappleReleaseDistance = 150.f;

	/** Hooking an enemy or a dummy bounces you off them: this much away, and this much straight up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple")
	float GrappleBounceAway = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple")
	float GrappleBounceUp = 1350.f;

	/** Recharge time after the hook is used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Grapple", meta=(Units="Seconds"))
	float GrappleCooldown = 6.f;

	// ---------------------------------------------------------------- monkey bars

	/** How close the top of your head has to pass to a bar to grab it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar")
	float MonkeyBarGrabReach = 60.f;

	/** A bar more than this far below the top of your head can't be grabbed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar")
	float MonkeyBarBelowHeadTolerance = 30.f;

	/** While hanging, the top of your head sits this far below the bar (your arms). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar")
	float MonkeyBarHangDrop = 25.f;

	/** How long it takes to swing into the hanging position after grabbing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar", meta=(Units="Seconds"))
	float MonkeyBarCatchTime = 0.1f;

	/** You let go on your own after hanging this long. Pressing slide also lets go. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar", meta=(Units="Seconds"))
	float MonkeyBarMaxHangTime = 2.f;

	/** Jumping off a bar thrusts you up at this speed (a normal jump is 520). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar", meta=(Units="CentimetersPerSecond"))
	float MonkeyBarLaunchUpSpeed = 1100.f;

	/** ...and gently forward (where you're looking) at this speed. The speed you grabbed the bar with
	 *  is not kept: the launch is a thrust upward. Not affected by the speed scale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar", meta=(Units="CentimetersPerSecond"))
	float MonkeyBarLaunchForwardSpeed = 150.f;

	/** After letting go, bars can't be grabbed again for this long (so you don't re-catch the same bar). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|MonkeyBar", meta=(Units="Seconds"))
	float MonkeyBarRegrabDelay = 0.35f;

	// ---------------------------------------------------------------- input (set by the character)

	void SetWantsToHop(bool bIn) { bWantsToHop = bIn; }
	bool WantsToHop() const { return bWantsToHop; }
	void SetWantsToSlide(bool bIn) { bWantsToSlide = bIn; }
	bool WantsToSlide() const { return bWantsToSlide; }
	/** Requests a dash; ignored while on cooldown. */
	void RequestDash();
	bool WantsToDash() const { return bWantsToDash; }
	void SetWantsToDash(bool bIn) { bWantsToDash = bIn; }
	/** Grapple key: fires the hook, or lets go if already attached. */
	void RequestGrapple();
	bool HasGrappleItem() const;
	void ClearGrappleCooldown() { Grapple.CooldownRemaining = 0.f; }
	/** Gives back part of a dash charge (a rank up gives half). */
	void RestoreDashCharge(float Charges) { DashChargesFullTime -= Charges * DashCooldown; }
	bool WantsToGrapple() const { return bWantsToGrapple; }
	void SetWantsToGrapple(bool bIn) { bWantsToGrapple = bIn; }

	// ---------------------------------------------------------------- saved/replayed state

	float GetDashTimeRemaining() const { return DashTimeRemaining; }
	void SetDashTimeRemaining(float InTime) { DashTimeRemaining = InTime; }
	float GetSlideBoostCooldownRemaining() const { return SlideBoostCooldownRemaining; }
	void SetSlideBoostCooldownRemaining(float InTime) { SlideBoostCooldownRemaining = InTime; }

	/**
	 * Being reeled toward another player (the harpoon). Set by the server and told to the owner, not an
	 * input, so replayed moves must not rewind it (that would drop a reel that arrived mid-replay).
	 */
	void StartReel(ACharacter* Towards, float Speed);
	void StopReel() { ReelTarget.Reset(); ReelFrozenAt.Reset(); }
	/** Keep reeling to where the target is now, so a knocked-away target doesn't drag you with it. */
	void FreezeReel();
	bool IsReeling() const { return ReelTarget.IsValid(); }
	/** Staggered: no steering, jumping, dashing or grappling. */
	void SetStaggered(bool bIn) { bStaggered = bIn; }
	bool IsStaggered() const { return bStaggered; }
	/** The gauntlets' ram, on the owner's machine and the server: jumps from here on are jumps in the ram. */
	void BeginRam() { bRamJumped = false; }
	bool HasRamJumped() const { return bRamJumped; }
	/** Whether the launch about to be applied is a ram's, which keeps the rise of a jump made in it. */
	void SetLaunchKeepsJump(bool bKeep) { bLaunchKeepsJump = bKeep; }
	/** A ram took you off the ground, not a jump: your first jump is still to come. */
	bool IsRamOffGround() const { return bRamOffGround; }
	virtual FVector ScaleInputAcceleration(const FVector& InputAcceleration) const override;

	struct FGrappleState
	{
		bool bAttached = false;
		FVector Anchor = FVector::ZeroVector;
		float TimeRemaining = 0.f;
		float CooldownRemaining = 0.f;
		bool bEnemy = false; // the hook is in an enemy or a dummy: letting go bounces you
	};
	const FGrappleState& GetGrappleState() const { return Grapple; }
	void SetGrappleState(const FGrappleState& In) { Grapple = In; }

	/**
	 * The super shotgun's meat hook (Weapons/PressureMeatHook.h). The owner starts it the moment they click and the server
	 * starts it when told (UPressureArsenalComponent::ServerMeatHook); after that both run the same pull and the same release
	 * checks each move, so it is predicted like the grapple and replayed from saved moves.
	 */
	struct FMeatHookState
	{
		TWeakObjectPtr<AActor> Target;  // set while hooked
		float Held = 0.f;               // seconds hooked
		float CooldownRemaining = 0.f;  // counted from when it let go
		bool bJumpHeld = false;         // jump was already held when it latched: only a fresh press lets go
	};
	const FMeatHookState& GetMeatHookState() const { return Hook; }
	void SetMeatHookState(const FMeatHookState& In) { Hook = In; }
	/** Latch onto Target and start pulling (lets go of the grapple and any bar). */
	void StartMeatHook(AActor* Target);
	/** Owner: the server refused this hook, so let go without the cooldown, in replays too. */
	void RefuseMeatHook(AActor* Target);
	bool IsMeatHooked() const { return Hook.Target.IsValid(); }
	AActor* GetMeatHookTarget() const { return Hook.Target.Get(); }
	float GetMeatHookCooldownRemaining() const { return Hook.CooldownRemaining; }
	/** Where the chain bites: the middle of the target's body. */
	static FVector MeatHookPoint(const AActor* Target);
	/** Why the hook last let go and when (this machine's clock), for sounds and the HUD. */
	EMeatHookEnd GetLastMeatHookEnd() const { return LastHookEnd; }

	struct FMantleState
	{
		FVector Start = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		float Elapsed = 0.f;
		float SlideWindowRemaining = 0.f;
		float Duration = 0.f;  // of this climb
		float ExitSpeed = 0.f; // worked out from your speed as you grabbed
	};
	const FMantleState& GetMantleState() const { return Mantle; }
	void SetMantleState(const FMantleState& In) { Mantle = In; }
	/** Length of the climb in progress, for the animations. MantleDuration when not climbing or on other players (mantle state isn't replicated). */
	float GetMantleClimbDuration() const;

	struct FMonkeyBarState
	{
		FVector Start = FVector::ZeroVector;         // where you were when you grabbed
		FVector HangLocation = FVector::ZeroVector;  // capsule centre while hanging
		float Elapsed = 0.f;
		float RegrabCooldown = 0.f;
	};
	const FMonkeyBarState& GetMonkeyBarState() const { return Bar; }
	void SetMonkeyBarState(const FMonkeyBarState& In) { Bar = In; }

	float GetSlideElapsed() const { return SlideElapsed; }
	/** How many slides you have started: the Freeze Ray's Skate is earned once per slide. Server-read only. */
	int32 GetSlideCount() const { return SlideCount; }
	void SetSlideElapsed(float In) { SlideElapsed = In; }

	// ---------------------------------------------------------------- state queries

	UFUNCTION(BlueprintPure, Category="Pressure") bool IsSliding() const;
	UFUNCTION(BlueprintPure, Category="Pressure") bool IsWallRunning() const;
	/**
	 *  The HUD cue: you are in the air, fast enough and high enough, and a runnable wall is close on one side
	 *  (up to PromptReachScale x the latch distance). Steering is not needed. OutFraction: 0 at the far edge, 1 at latch distance.
	 */
	bool CouldWallRunSoon(bool& bOutRight, float& OutFraction) const;
	/**
	 *  The velocity of a bunny hop off a surface with this normal: straight up at JumpZ, keeping horizontal speed exactly on flat ground.
	 *  On a slope it also drops any part that still points into the slope. The engine counts any hit on walkable ground as a landing,
	 *  even while rising, so a hop that pointed into the slope landed again every sweep and held you on it while jump was held.
	 */
	static FVector HopVelocity(const FVector& Velocity, const FVector& SurfaceNormal, float JumpZ)
	{
		FVector Out = Velocity;
		Out.Z = JumpZ;
		const float Into = FVector::DotProduct(Out, SurfaceNormal);
		return Into < 0.f ? Out - SurfaceNormal * Into : Out;
	}
	static constexpr float PromptReachScale = 3.f;
	static float WallPromptFraction(float Distance, float LatchReach, float PromptReach) { return FMath::Clamp((PromptReach - Distance) / FMath::Max(PromptReach - LatchReach, 1.f), 0.f, 1.f); }
	UFUNCTION(BlueprintPure, Category="Pressure") bool IsMantling() const;
	UFUNCTION(BlueprintPure, Category="Pressure") bool IsOnMonkeyBar() const;
	/** True while wall running on a wall to the right (for camera tilt). */
	UFUNCTION(BlueprintPure, Category="Pressure") bool IsWallOnRight() const { return bWallRunIsRight; }
	/** Stamina: dash charges stored, the refilling one as a fraction (1.4 = one ready, the next 40% full). */
	UFUNCTION(BlueprintPure, Category="Pressure") float GetDashCharges() const;
	/** Seconds until at least one dash is ready (0 = ready). */
	UFUNCTION(BlueprintPure, Category="Pressure") float GetDashCooldownRemaining() const;
	/** True during a dash's no-friction window. */
	UFUNCTION(BlueprintPure, Category="Pressure") bool IsDashing() const { return DashTimeRemaining > 0.f; }
	/** True if a jump now would be a wall jump; OutWallNormal points away from the wall. */
	bool FindWallJumpWall(FVector& OutWallNormal) const;

	UFUNCTION(BlueprintPure, Category="Pressure") bool IsGrappling() const { return Grapple.bAttached; }
	UFUNCTION(BlueprintPure, Category="Pressure") FVector GetGrappleAnchor() const { return Grapple.Anchor; }
	UFUNCTION(BlueprintPure, Category="Pressure") float GetGrappleCooldownRemaining() const { return Grapple.CooldownRemaining; }
	/** Traces where the hook would land from the current view. Used by the movement and the HUD. */
	bool FindGrappleTarget(FHitResult& OutHit, bool* bOutEnemy = nullptr) const;

	// ---------------------------------------------------------------- CMC overrides

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual void ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData) override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;
	virtual bool IsMovingOnGround() const override;
	virtual float GetMaxSpeed() const override;
	virtual void BeginPlay() override;

	/** Ground friction and braking multiplier while faster than walk speed (e.g. right after landing
	 *  with momentum). Low, so you glide back down to walk speed instead of stopping dead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Ground", meta=(ClampMin="0", ClampMax="1"))
	float OverspeedFrictionScale = 0.15f;

	/** Walking speed inside a ship (a map zone with sector code "SHIP"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Ship", meta=(Units="CentimetersPerSecond"))
	float ShipWalkSpeed = 360.f; // 450 before the 20% nerf (2026-12-10)

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pressure|Ladder", meta=(Units="CentimetersPerSecond"))
	float LadderClimbSpeed = 240.f; // 300 before the 20% nerf (2026-12-10)

	UFUNCTION(BlueprintPure, Category="Pressure") bool IsOnLadder() const;
	bool IsInShip() const;
	/** WallRunAcceleration on a wall, MaxAcceleration everywhere else. */
	virtual float GetMaxAcceleration() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual bool CanAttemptJump() const override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual bool HandlePendingLaunch() override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;

protected:
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	/** The velocity update itself, before the MaxHorizontalSpeed cap. CalcVelocity calls it, then caps. */
	void CalcVelocityUncapped(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration);
	virtual void ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations) override;
	virtual void PhysCustom(float deltaTime, int32 Iterations) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

public:
	/**
	 *  Soft speed cap. Given the velocity before and after this tick's speed *gains* (slope pull, strafing,
	 *  input acceleration), shrinks the horizontal gain by 1 - (SpeedBefore/Cap)^2: full gains at rest,
	 *  75% at half the cap, none at or above it. Never removes speed you already had, never touches
	 *  losses, keeps After's direction (steering still works at the cap) and After's Z. Cap <= 0: no-op.
	 */
	static FVector ApplySoftCap(const FVector& VelocityBefore, const FVector& VelocityAfter, float Cap);

	/**
	 *  The horizontal speed cap with Chill (2026-12-21): clamps to Cap as always, then any speed over Cap * ChillScale bleeds
	 *  away (FPressureChillRules::BleedSpeed) instead of being cut, so a chilled slide, grapple or dash carries on, slower.
	 *  Keeps the direction and Z. ChillScale 1: just the old clamp.
	 */
	static FVector ApplyChillLimit(const FVector& Velocity, float Cap, float ChillScale, float DeltaTime);
	/** 1, or less while the Freeze Ray has you chilled. Your Chill as it is now, except while a move is repeated (the server
	 *  repeating a client's, or a client replaying its own after a correction): then the Chill that move was made with. */
	float ChillScale() const;
	/** Your Chill now, as moves are saved and sent with it (FPressureChillHistory::Pack). */
	uint8 PackedChill() const;
	/** Moves from here on use this Chill, until it is unset. */
	void SetMoveChill(TOptional<uint8> Packed) { MoveChill = Packed; }
	/** On the ground and standing on Freeze Ray ice (Weapons/PressureIceSubsystem.h): it keeps your speed. */
	bool IsOnIce() const;
	/** Wall running with your side against Freeze Ray ice on this wall: you don't sink. */
	bool IsOnWallIce(const FHitResult& Wall) const;

	/**
	 *  Wall-run entry: turns your full horizontal speed along the wall (the way you were already heading
	 *  along it) instead of dropping the part that went into the wall. Z is passed through. Straight
	 *  into the wall (no along-wall direction) gives zero horizontal speed.
	 */
	static FVector RedirectAlongWall(const FVector& Velocity, const FVector& WallNormal);

	/** Wall bounce: drops speed into the wall, pushes OffSpeed away from it, sets Z to UpSpeed. Speed along the wall stays. */
	static FVector WallBounceVelocity(const FVector& Velocity, const FVector& WallNormal, float OffSpeed, float UpSpeed);
	/** Gravity multiplier in the air: FastFall on the way down, 1 on the way up. */
	static float FallingGravityScale(float VelocityZ, float FastFall) { return VelocityZ < 0.f ? FastFall : 1.f; }
	/** The slide key crouches only on the ground: no crouching in mid-air. */
	static bool ShouldCrouch(bool bWantsToSlide, bool bInAir) { return bWantsToSlide && !bInAir; }
	/** True if Elapsed (seconds since the event; negative = never) is inside Window. Coyote time and jump buffer. */
	static bool InJumpWindow(float Elapsed, float Window) { return Elapsed >= 0.f && Elapsed <= Window; }

	/** Seconds since you were last on the ground (walking or sliding); -1 before the first landing. */
	float GetTimeSinceGrounded() const { return TimeSinceGrounded; }
	virtual float GetGravityZ() const override;

	/**
	 *  Wall run: true when a wall the side trace found faces the way you're travelling, i.e. it's the
	 *  END face of the wall you just ran past, not a wall to run on. Taking it as the new wall would
	 *  project your forward speed away. Inside corners (faces pointing back at you) are not the end.
	 */
	static bool IsPastWallEnd(const FVector& Velocity, const FVector& WallNormal);

	/**
	 *  Wall-run entry: true when you're moving away from this wall at wall-jump speed (over half of
	 *  WallJumpOffSpeed), i.e. you just kicked off it. Holding toward the wall must not re-grab it and
	 *  flatten the kick. Independent of speed along the wall; other walls are judged by their own normal.
	 */
	static bool IsKickingOffWall(const FVector& Velocity, const FVector& WallNormal, float WallJumpOffSpeed);

private:
	bool IsCustomMode(EPressureMovementMode Mode) const;
	/** Quake's accelerate: only speed *along* WishDir is capped, so steering adds speed. */
	void ApplyQuakeAcceleration(const FVector& WishDir, float WishSpeedCap, float Accelerate, float DeltaTime);

	void EnterSlide();
	void PhysSlide(float deltaTime, int32 Iterations);

	bool TryMantle();
	void PhysMantle(float deltaTime, int32 Iterations);

	bool TryMonkeyBar(float DeltaSeconds);
	void PhysMonkeyBar(float deltaTime, int32 Iterations);
	void ReleaseMonkeyBar();

	bool TryWallRun();
	void PhysWallRun(float deltaTime, int32 Iterations);
	/** Traces left and right for a runnable wall. */
	bool FindRunnableWall(FHitResult& OutHit, bool& bOutIsRight) const;
	bool IsNearFloor(float ExtraDistance) const;

	bool CanDashNow() const;
	void PerformDash();
	/** The dash's new horizontal velocity, given the dash direction (unit, horizontal). */
	FVector ComputeDashHorizontalVelocity(const FVector& DashDir) const;

	void UpdateGrapple(float DeltaSeconds);
	void UpdateReel();
	TWeakObjectPtr<ACharacter> ReelTarget;
	float ReelSpeed = 0.f;
	TOptional<FVector> ReelFrozenAt;
	bool bStaggered = false;
	bool bRamJumped = false;
	bool bRamOffGround = false;
	bool bLaunchKeepsJump = false;
	void ReleaseGrapple();

	void UpdateMeatHook(float DeltaSeconds);
	void EndMeatHook(EMeatHookEnd Why);
	FMeatHookState Hook;
	TWeakObjectPtr<AActor> RefusedHook; // owner: not saved, so a replayed move can't bring back a hook the server refused
	EMeatHookEnd LastHookEnd = EMeatHookEnd::None;

	bool TryLadder();
	void PhysLadder(float deltaTime, int32 Iterations);

	// Map actors that never move, found once. shortcut: a ladder or ship streamed in later is missed.
	TArray<TWeakObjectPtr<class APressureLadder>> Ladders;
	TArray<TWeakObjectPtr<class APressureMapZone>> ShipZones;
	/** Stops you being caught again right after stepping off. */
	float LadderCooldown = 0.f;
	float TimeSinceGrounded = -1.f;

	FCollisionQueryParams IgnoreOwnerParams() const;
	float CapsuleRadius() const;
	float CapsuleHalfHeight() const;

	// Input state: travels to the server in every saved move (custom compressed flags).
	bool bWantsToHop = false;
	bool bWantsToSlide = false;
	bool bWantsToDash = false;
	bool bWantsToGrapple = false;

	FGrappleState Grapple;
	/** Set when a grapple lets go; cleared on landing. Your next wall bounce in this window is 30% slower. */
	bool bGrappleAir = false;
	/** Seconds since the last dash began; a dash can bounce off an enemy for a moment after its burst ends. */
	float DashAge = 10.f;
	/** World time the last grapple let go: the floor skates 35% harder for a few seconds after. */
	float GrappleEndTime = -1000.f;
	FMantleState Mantle;
	FMonkeyBarState Bar;

	// Derived state (not sent; recomputed every tick on both client and server).
	bool bWallRunIsRight = false;
	/** World time at which every dash charge is full again; each dash pushes it DashCooldown later.
	 *  Like the old single-dash timer, replays don't change it. */
	float DashChargesFullTime = -1000.f;

	TOptional<uint8> MoveChill;
	/** Carries each move's Chill to the server (PressureMovementComponent.cpp). */
	TUniquePtr<FCharacterNetworkMoveDataContainer> MoveDataContainer;

	// Timed movement state: saved in each move and restored on replay (see FSavedMove_Pressure).
	float DashTimeRemaining = 0.f;
	float SlideBoostCooldownRemaining = 0.f;
	float SlideElapsed = 0.f;
	int32 SlideCount = 0;
};
