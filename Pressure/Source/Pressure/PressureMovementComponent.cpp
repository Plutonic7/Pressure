// PRESSURE - universal hero movement.
// Slide and wall-run approach adapted from delgoodie/Zippy (MIT License).

#include "PressureMovementComponent.h"
#include "Weapons/PressureHarpoon.h"
#include "PressureCharacter.h"
#include "Combat/PressureComboComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Weapons/PressureIce.h"
#include "Weapons/PressureIceSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "PressureMantle.h"
#include "PressureMonkeyBar.h"
#include "EngineUtils.h"
#include "PressureLadder.h"
#include "PressureMapMarkers.h"
#include "Weapons/PressureGauntlets.h"

static TAutoConsoleVariable<int32> CVarPressureMovementDebug(
	TEXT("pressure.MovementDebug"),
	0,
	TEXT("1 = show horizontal speed, vertical speed, movement mode and jump count on screen."),
	ECVF_Cheat);

namespace
{
	/**
	 *  One client move as the CMC records it, plus Pressure's custom inputs.
	 *  The client sends these to the server and replays them after a server correction,
	 *  so every input that changes movement must be saved here.
	 */
	class FSavedMove_Pressure : public FSavedMove_Character
	{
	public:
		typedef FSavedMove_Character Super;

		// Our inputs ride in the spare bits of the flags byte the CMC already sends (0x10-0x80).
		static constexpr uint8 FLAG_WantsToHop   = FLAG_Custom_0;
		static constexpr uint8 FLAG_WantsToSlide = FLAG_Custom_1;
		static constexpr uint8 FLAG_WantsToDash  = FLAG_Custom_2;
		static constexpr uint8 FLAG_WantsToGrapple = FLAG_Custom_3; // last spare bit

		uint8 bSavedWantsToHop : 1;
		uint8 bSavedWantsToSlide : 1;
		uint8 bSavedWantsToDash : 1;
		uint8 bSavedWantsToGrapple : 1;

		// Not an input (never sent): local state the move started with, restored when replaying.
		float SavedDashTimeRemaining = 0.f;
		float SavedSlideBoostCooldown = 0.f;
		float SavedSlideElapsed = 0.f;
		UPressureMovementComponent::FGrappleState SavedGrapple;
		UPressureMovementComponent::FMeatHookState SavedHook;
		UPressureMovementComponent::FMantleState SavedMantle;
		UPressureMovementComponent::FMonkeyBarState SavedBar;
		bool bSavedMantling = false;
		bool bSavedOnBar = false;
		bool bSavedReeling = false;
		uint8 SavedChill = 0; // sent with the move, so the server repeats it with the same slow (FPressureChillHistory)

		FSavedMove_Pressure() : bSavedWantsToHop(0), bSavedWantsToSlide(0), bSavedWantsToDash(0), bSavedWantsToGrapple(0) {}

		virtual void Clear() override
		{
			Super::Clear();
			bSavedWantsToHop = 0;
			bSavedWantsToSlide = 0;
			bSavedWantsToDash = 0;
			bSavedWantsToGrapple = 0;
			SavedDashTimeRemaining = 0.f;
			SavedSlideBoostCooldown = 0.f;
			SavedSlideElapsed = 0.f;
			SavedGrapple = UPressureMovementComponent::FGrappleState();
			SavedHook = UPressureMovementComponent::FMeatHookState();
			SavedMantle = UPressureMovementComponent::FMantleState();
			SavedBar = UPressureMovementComponent::FMonkeyBarState();
			bSavedMantling = false;
			bSavedOnBar = false;
			bSavedReeling = false;
			SavedChill = 0;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Flags = Super::GetCompressedFlags();
			if (bSavedWantsToHop)     { Flags |= FLAG_WantsToHop; }
			if (bSavedWantsToSlide)   { Flags |= FLAG_WantsToSlide; }
			if (bSavedWantsToDash)    { Flags |= FLAG_WantsToDash; }
			if (bSavedWantsToGrapple) { Flags |= FLAG_WantsToGrapple; }
			return Flags;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			// Two moves may only be merged into one network packet if our inputs match.
			// One-shot events (dash, grapple fire/release) and timed windows are never merged.
			const FSavedMove_Pressure* Other = static_cast<const FSavedMove_Pressure*>(NewMove.Get());
			if (bSavedWantsToDash || Other->bSavedWantsToDash
				|| bSavedWantsToGrapple || Other->bSavedWantsToGrapple
				|| SavedGrapple.bAttached || Other->SavedGrapple.bAttached
				|| SavedHook.Target.IsValid() || Other->SavedHook.Target.IsValid()
				|| bSavedMantling || Other->bSavedMantling
				|| bSavedOnBar || Other->bSavedOnBar
				|| bSavedReeling || Other->bSavedReeling
				|| SavedBar.RegrabCooldown > 0.f || Other->SavedBar.RegrabCooldown > 0.f
				|| SavedMantle.SlideWindowRemaining > 0.f || Other->SavedMantle.SlideWindowRemaining > 0.f
				|| SavedDashTimeRemaining > 0.f || Other->SavedDashTimeRemaining > 0.f)
			{
				return false;
			}
			return bSavedWantsToHop == Other->bSavedWantsToHop
				&& bSavedWantsToSlide == Other->bSavedWantsToSlide
				&& SavedChill == Other->SavedChill
				&& Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
			if (const UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(C->GetCharacterMovement()))
			{
				bSavedWantsToHop = Move->WantsToHop();
				bSavedWantsToSlide = Move->WantsToSlide();
				bSavedWantsToDash = Move->WantsToDash();
				SavedDashTimeRemaining = Move->GetDashTimeRemaining();
				SavedSlideBoostCooldown = Move->GetSlideBoostCooldownRemaining();
				SavedSlideElapsed = Move->GetSlideElapsed();
				bSavedWantsToGrapple = Move->WantsToGrapple();
				SavedGrapple = Move->GetGrappleState();
				SavedHook = Move->GetMeatHookState();
				SavedMantle = Move->GetMantleState();
				SavedBar = Move->GetMonkeyBarState();
				bSavedMantling = Move->IsMantling();
				bSavedOnBar = Move->IsOnMonkeyBar();
				bSavedReeling = Move->IsReeling();
				SavedChill = Move->PackedChill();
			}
		}

		virtual void PrepMoveFor(ACharacter* C) override
		{
			Super::PrepMoveFor(C);
			if (UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(C->GetCharacterMovement()))
			{
				Move->SetWantsToHop(bSavedWantsToHop);
				Move->SetWantsToSlide(bSavedWantsToSlide);
				Move->SetWantsToDash(bSavedWantsToDash);
				Move->SetDashTimeRemaining(SavedDashTimeRemaining);
				Move->SetSlideBoostCooldownRemaining(SavedSlideBoostCooldown);
				Move->SetSlideElapsed(SavedSlideElapsed);
				Move->SetWantsToGrapple(bSavedWantsToGrapple);
				Move->SetGrappleState(SavedGrapple);
				Move->SetMeatHookState(SavedHook);
				Move->SetMantleState(SavedMantle);
				Move->SetMonkeyBarState(SavedBar);
				Move->SetMoveChill(SavedChill); // unset after the last replayed move (ClientUpdatePositionAfterServerUpdate)
			}
		}
	};

	class FNetworkPredictionData_Client_Pressure : public FNetworkPredictionData_Client_Character
	{
	public:
		typedef FNetworkPredictionData_Client_Character Super;

		explicit FNetworkPredictionData_Client_Pressure(const UCharacterMovementComponent& ClientMovement)
			: Super(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FSavedMove_Pressure());
		}
	};

	/** A move as it is sent to the server, plus the Chill it was made with: one bit when there is none. */
	struct FNetworkMoveData_Pressure : public FCharacterNetworkMoveData
	{
		typedef FCharacterNetworkMoveData Super;
		uint8 Chill = 0;

		virtual void ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType) override
		{
			Super::ClientFillNetworkMoveData(ClientMove, MoveType);
			Chill = static_cast<const FSavedMove_Pressure&>(ClientMove).SavedChill;
		}

		virtual bool Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType) override
		{
			const bool bRead = Super::Serialize(CharacterMovement, Ar, PackageMap, MoveType);
			SerializeOptionalValue<uint8>(Ar.IsSaving(), Ar, Chill, 0);
			return bRead && !Ar.IsError();
		}
	};

	struct FNetworkMoveDataContainer_Pressure : public FCharacterNetworkMoveDataContainer
	{
		FNetworkMoveData_Pressure Moves[3];

		FNetworkMoveDataContainer_Pressure()
		{
			NewMoveData = &Moves[0];
			PendingMoveData = &Moves[1];
			OldMoveData = &Moves[2];
		}
	};

	/** Static and moving geometry only: you can't wall run on other players. */
	const FCollisionObjectQueryParams WorldGeometry(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));

	/** Walls steeper than this count for wall running / wall jumping (|normal.Z| below it). */
	constexpr float MaxWallNormalZ = 0.2588f; // cos 75 degrees: at 75 and steeper, a wall ride has priority
	static_assert(MaxWallNormalZ == FPressureIceRules::MaxWallZ, "ice goes on the walls you can run on");
}

UPressureMovementComponent::UPressureMovementComponent()
{
	MoveDataContainer = MakeUnique<FNetworkMoveDataContainer_Pressure>();
	SetNetworkMoveDataContainer(*MoveDataContainer);

	// Starting numbers. Tune them in the gym map, then record the final values in docs/movement.md.
	// Horizontal speeds halved 2026-11-23 (was 650 walk / 2048 accel); jump and gravity unchanged.
	// 2026-12-09: walk speed raised to 1500. Every horizontal speed (and the accelerations that reach
	// them) is multiplied by the same SpeedScale below, so the game feels the same, just faster.
	// Distances (ranges, reach, heights) and vertical speeds are not scaled.
	MaxWalkSpeed = 325.f;
	MaxAcceleration = 1800.f;          // 1024 -> 1536 -> 1800 (2026-12-21): walk speed in about 0.18 s, was 0.21. Wall runs keep WallRunAcceleration
	JumpZVelocity = 690.f;             // 520 -> 600 (2026-12-11) -> 690 (2026-12-21): ~195 cm jumps, was ~160
	GravityScale = 1.25f;             // 1.4 -> 1.0 -> 0.65 (2026-12-09) -> 0.85 (2026-12-10) -> 1.15 (2026-12-11) -> 1.25 (2026-12-21)

	// Ground grip. Engine defaults were 8 / 2 / 2048 (~0.05 s stop, "way too high" on 2026-12-10),
	// then 3 / 1 / 512 (~0.36 s, too slippery on 2026-12-19), then 5 / 1 / 768 (~0.23 s), then 5.5 / 1 / 832. Now (5 / 1 / 832) a stop from
	// walk speed takes about 0.22 s, and moving faster than walk speed (landing with momentum) uses OverspeedFrictionScale on top of this.
	GroundFriction = 5.f;
	BrakingFrictionFactor = 1.f;
	BrakingDecelerationWalking = 832.f; // scaled by SpeedScale below

	// Air: keep momentum. Air strafing needs AirControl > 0 because the engine scales the
	// input acceleration by it before CalcVelocity sees it; we only use its direction.
	AirControl = 1.f;
	AirControlBoostMultiplier = 1.f;
	BrakingDecelerationFalling = 0.f;
	FallingLateralFriction = 0.f;

	// Slide uses the crouched capsule.
	NavAgentProps.bCanCrouch = true;
	// Crouch removes 2/3 of the height: 192 cm -> 64 cm wanted; a capsule can't be shorter than
	// it is wide, so this is a 68 cm sphere (half height = the 34 cm radius).
	SetCrouchedHalfHeight(34.f);
	MaxWalkSpeedCrouched = 150.f;      // Quake-style: crouching is slow
	bCanWalkOffLedgesWhenCrouching = true;

	// ---- speed scale (see the class comment). Change TargetWalkSpeed to retune everything at once.
	constexpr float BaseWalkSpeed = 325.f;
	constexpr float TargetWalkSpeed = 520.f; // 1500 felt far too fast (2026-12-09); 650 -> 520, a 20% nerf (2026-12-10)
	constexpr float SpeedScale = TargetWalkSpeed / BaseWalkSpeed;
	for (float* Value : {
		&MaxWalkSpeed, &MaxAcceleration, &BrakingDecelerationWalking, &MaxWalkSpeedCrouched,
		&AirWishSpeedCap, &MaxAirHorizontalSpeed,
		&MinSlideEnterSpeed, &MinSlideSpeed, &SlideEnterBoost, &SlideBoostSpeedCap, &SlideGravityForce,
		&BrakingDecelerationSliding, &BrakingDecelerationSlidingLate, &SlideWishSpeedCap, &MaxSlideSpeed,
		&MantleExitSpeed, &MantleSlideBoostSpeed,
		&MinWallRunSpeed, &MaxWallRunSpeed, &WallRunAcceleration, &WallAttractionForce, &WallJumpOffSpeed,
		&DashSpeed,
		&GrapplePullAcceleration, &GrappleMaxSpeed })
	{
		*Value *= SpeedScale;
	}
}

// ---------------------------------------------------------------- networking

FNetworkPredictionData_Client* UPressureMovementComponent::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UPressureMovementComponent* MutableThis = const_cast<UPressureMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_Pressure(*this);
	}
	return ClientPredictionData;
}

void UPressureMovementComponent::ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData)
{
	// Repeat the move with the Chill the client made it with, if that was true lately.
	const APressureCharacter* Me = Cast<APressureCharacter>(GetOwner());
	if (Me && Me->GetChill()) { SetMoveChill(Me->GetChill()->ServerAccept(static_cast<const FNetworkMoveData_Pressure&>(MoveData).Chill)); }
	Super::ServerMove_PerformMovement(MoveData);
	SetMoveChill({});
}

bool UPressureMovementComponent::ClientUpdatePositionAfterServerUpdate()
{
	const bool bReplayed = Super::ClientUpdatePositionAfterServerUpdate(); // each replayed move sets its own Chill (PrepMoveFor)
	SetMoveChill({});
	return bReplayed;
}

void UPressureMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToHop = (Flags & FSavedMove_Pressure::FLAG_WantsToHop) != 0;
	bWantsToSlide = (Flags & FSavedMove_Pressure::FLAG_WantsToSlide) != 0;
	bWantsToDash = (Flags & FSavedMove_Pressure::FLAG_WantsToDash) != 0;
	bWantsToGrapple = (Flags & FSavedMove_Pressure::FLAG_WantsToGrapple) != 0;
}

// ---------------------------------------------------------------- state

bool UPressureMovementComponent::IsCustomMode(EPressureMovementMode Mode) const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == static_cast<uint8>(Mode);
}

bool UPressureMovementComponent::IsSliding() const
{
	return IsCustomMode(EPressureMovementMode::Slide);
}

bool UPressureMovementComponent::IsWallRunning() const
{
	return IsCustomMode(EPressureMovementMode::WallRun);
}

bool UPressureMovementComponent::IsMantling() const
{
	return IsCustomMode(EPressureMovementMode::Mantle);
}

float UPressureMovementComponent::GetMantleClimbDuration() const
{
	const bool bSimulated = CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy;
	return !bSimulated && IsMantling() && Mantle.Duration > 0.f ? Mantle.Duration : MantleDuration;
}

bool UPressureMovementComponent::IsOnMonkeyBar() const
{
	return IsCustomMode(EPressureMovementMode::MonkeyBar);
}

void UPressureMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	if (IsSliding())
	{
		// The engine treats every mode except Walking as "in the air": it clears the floor and stops
		// crouching from keeping your feet on the ground. That made the capsule shrink toward its
		// middle, lifted you off the floor, and cancelled the slide instantly. Sliding is on the ground.
		bCrouchMaintainsBaseLocation = true;
		FindFloor(UpdatedComponent->GetComponentLocation(), CurrentFloor, false);
	}
}

bool UPressureMovementComponent::IsMovingOnGround() const
{
	return Super::IsMovingOnGround() || IsSliding();
}

float UPressureMovementComponent::GetMaxSpeed() const
{
	// Chill (the Freeze Ray) slows every one of these, up to half.
	const float Chilled = ChillScale();
	if (IsSliding())     { return MaxWalkSpeedCrouched * Chilled; } // steering input only; momentum is kept above it
	if (IsWallRunning()) { return MaxWallRunSpeed * Chilled; }
	// Position only, so the client and the server always agree.
	if (MovementMode == MOVE_Walking && !IsCrouching() && IsInShip()) { return FMath::Min(Super::GetMaxSpeed(), ShipWalkSpeed) * Chilled; }
	if (MovementMode == MOVE_Walking)
	{
		if (const APressureCharacter* Me = Cast<APressureCharacter>(GetOwner()); Me && Me->GetArsenal()) { return Super::GetMaxSpeed() * Me->GetArsenal()->GetSwingSpeedScale() * Chilled; }
	}
	return Super::GetMaxSpeed() * Chilled;
}

uint8 UPressureMovementComponent::PackedChill() const
{
	const APressureCharacter* Me = Cast<APressureCharacter>(GetOwner());
	return Me && Me->GetChill() ? FPressureChillHistory::Pack(Me->GetChill()->GetChill()) : 0;
}

float UPressureMovementComponent::ChillScale() const
{
	return FPressureChillRules::SpeedScale(FPressureChillHistory::Unpack(MoveChill.Get(PackedChill())));
}

bool UPressureMovementComponent::IsOnIce() const
{
	const UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld());
	if (!Ice || Ice->Num() == 0 || !UpdatedComponent || !IsMovingOnGround())
	{
		return false;
	}
	// The replicated patches: the same on the client's prediction and replay as on the server.
	return Ice->IsOnIce(UpdatedComponent->GetComponentLocation() - FVector(0.f, 0.f, CapsuleHalfHeight()));
}

bool UPressureMovementComponent::IsOnWallIce(const FHitResult& Wall) const
{
	const UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld());
	if (!Ice || Ice->Num() == 0) { return false; }
	// Anywhere from your shins to your shoulders counts: patches are round, and you can't choose your height to the centimetre.
	const FVector Point = Wall.ImpactPoint, Side(0.f, 0.f, CapsuleHalfHeight() * 0.6f);
	return Ice->IsOnWallIce(Point, Wall.ImpactNormal) || Ice->IsOnWallIce(Point + Side, Wall.ImpactNormal) || Ice->IsOnWallIce(Point - Side, Wall.ImpactNormal);
}

void UPressureMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<APressureLadder> It(GetWorld()); It; ++It)
	{
		Ladders.Add(*It);
	}
	for (TActorIterator<APressureMapZone> It(GetWorld()); It; ++It)
	{
		if (It->SectorCode == TEXT("SHIP"))
		{
			ShipZones.Add(*It);
		}
	}
}

bool UPressureMovementComponent::IsInShip() const
{
	if (!UpdatedComponent)
	{
		return false;
	}
	const FVector Location = UpdatedComponent->GetComponentLocation();
	return ShipZones.ContainsByPredicate([&Location](const TWeakObjectPtr<APressureMapZone>& Zone)
	{
		return Zone.IsValid() && Zone->Contains(Location);
	});
}

bool UPressureMovementComponent::IsOnLadder() const
{
	return IsCustomMode(EPressureMovementMode::LadderUp) || IsCustomMode(EPressureMovementMode::LadderDown);
}

bool UPressureMovementComponent::TryLadder()
{
	if (LadderCooldown > 0.f || !CharacterOwner || !(IsFalling() || MovementMode == MOVE_Walking))
	{
		return false;
	}
	const FVector Feet = UpdatedComponent->GetComponentLocation() - FVector(0.f, 0.f, CapsuleHalfHeight());
	for (const TWeakObjectPtr<APressureLadder>& Weak : Ladders)
	{
		const APressureLadder* Ladder = Weak.Get();
		float Along = 0.f;
		if (!Ladder || !Ladder->Contains(Feet, Along))
		{
			continue;
		}
		const float Climbed = Feet.Z - Ladder->GetActorLocation().Z;
		// Stepping into the hatch from above takes you down; walking into the rungs below takes you up.
		const bool bDown = IsFalling() && Climbed > Ladder->Height * 0.5f && Velocity.Z <= 0.f;
		const bool bUp = Climbed < 60.f && Along < 10.f
			&& FVector::DotProduct(Acceleration.GetSafeNormal2D(), -Ladder->GetActorForwardVector()) > 0.5f;
		if (!bDown && !bUp)
		{
			continue;
		}
		// Centre on the ladder so the hatch edges never snag the capsule.
		const FVector Location = UpdatedComponent->GetComponentLocation();
		const FVector Centre(Ladder->GetActorLocation().X, Ladder->GetActorLocation().Y, Location.Z);
		FHitResult Hit;
		SafeMoveUpdatedComponent(Centre - Location, UpdatedComponent->GetComponentQuat(), true, Hit);
		Velocity = FVector::ZeroVector;
		SetMovementMode(MOVE_Custom, static_cast<uint8>(bDown ? EPressureMovementMode::LadderDown : EPressureMovementMode::LadderUp));
		return true;
	}
	return false;
}

void UPressureMovementComponent::PhysLadder(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}
	const bool bDown = IsCustomMode(EPressureMovementMode::LadderDown);
	const FVector Feet = UpdatedComponent->GetComponentLocation() - FVector(0.f, 0.f, CapsuleHalfHeight());
	const APressureLadder* Ladder = nullptr;
	float Along = 0.f;
	for (const TWeakObjectPtr<APressureLadder>& Weak : Ladders)
	{
		if (Weak.IsValid() && Weak->Contains(Feet, Along, APressureLadder::StepOff + 20.f))
		{
			Ladder = Weak.Get();
			break;
		}
	}

	const float Climbed = Ladder ? Feet.Z - Ladder->GetActorLocation().Z : 0.f;
	// At the top you are walked off the hatch whatever you're pressing, so holding W (toward the
	// rungs) can't drop you straight back down it.
	const bool bSteppingOff = Ladder && !bDown && Climbed >= Ladder->Height + 5.f;
	FHitResult Hit;
	if (Ladder)
	{
		Velocity = bSteppingOff ? Ladder->GetActorForwardVector() * LadderClimbSpeed
			: FVector(0.f, 0.f, bDown ? -LadderClimbSpeed : LadderClimbSpeed);
		SafeMoveUpdatedComponent(Velocity * deltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);
	}
	const bool bAtEnd = Ladder && (bDown ? (Climbed <= 10.f || Hit.bBlockingHit) : bSteppingOff && Along >= APressureLadder::StepOff);
	if (!Ladder || bAtEnd || CharacterOwner->bPressedJump || Hit.bBlockingHit)
	{
		Velocity = Ladder ? Ladder->GetActorForwardVector() * 350.f : FVector::ZeroVector;
		LadderCooldown = 0.8f;
		SetMovementMode(MOVE_Falling);
	}
}

float UPressureMovementComponent::GetMaxAcceleration() const
{
	return IsWallRunning() ? WallRunAcceleration : Super::GetMaxAcceleration();
}

float UPressureMovementComponent::GetMaxBrakingDeceleration() const
{
	if (IsSliding())     { return BrakingDecelerationSliding; }
	if (IsWallRunning()) { return 0.f; }
	return Super::GetMaxBrakingDeceleration();
}

FCollisionQueryParams UPressureMovementComponent::IgnoreOwnerParams() const
{
	return FCollisionQueryParams(SCENE_QUERY_STAT(PressureMovement), false, CharacterOwner);
}

float UPressureMovementComponent::CapsuleRadius() const
{
	return CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
}

float UPressureMovementComponent::CapsuleHalfHeight() const
{
	return CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

bool UPressureMovementComponent::IsNearFloor(float ExtraDistance) const
{
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector End = Start - FVector(0.f, 0.f, CapsuleHalfHeight() + ExtraDistance);
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, WorldGeometry, IgnoreOwnerParams());
}

// ---------------------------------------------------------------- per-tick state changes

void UPressureMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	// The slide key crouches (smaller capsule) on the ground only; sliding also needs speed.
	bWantsToCrouch = ShouldCrouch(bWantsToSlide, IsFalling() || IsWallRunning() || IsOnMonkeyBar()); // no crouching in mid-air
	TimeSinceGrounded = IsMovingOnGround() ? 0.f : (TimeSinceGrounded >= 0.f ? TimeSinceGrounded + DeltaSeconds : -1.f);

	DashTimeRemaining = FMath::Max(0.f, DashTimeRemaining - DeltaSeconds);
	SlideBoostCooldownRemaining = FMath::Max(0.f, SlideBoostCooldownRemaining - DeltaSeconds);
	Mantle.SlideWindowRemaining = FMath::Max(0.f, Mantle.SlideWindowRemaining - DeltaSeconds);
	Bar.RegrabCooldown = FMath::Max(0.f, Bar.RegrabCooldown - DeltaSeconds);
	LadderCooldown = FMath::Max(0.f, LadderCooldown - DeltaSeconds);
	TryLadder();
	if (IsSliding())
	{
		SlideElapsed += FPressureIceRules::GlideTimeStep(DeltaSeconds, IsOnIce()); // the glide never runs out while you stay on ice
	}

	if (bStaggered)
	{
		bWantsToDash = false;
		bWantsToGrapple = false;
		CharacterOwner->bPressedJump = false;
	}
	UpdateGrapple(DeltaSeconds);
	UpdateMeatHook(DeltaSeconds);
	UpdateReel();
	UpdateDashChase(DeltaSeconds);

	// In the air: a bar at your head comes first, then a ledge in front (mantle), then a wall beside
	// you (wall run).
	if (IsFalling() && !IsGrappling() && !IsReeling() && !IsMeatHooked())
	{
		if (!TryMonkeyBar(DeltaSeconds) && !TryMantle())
		{
			TryWallRun();
		}
	}

	if (bWantsToDash)
	{
		// The client enforces stamina when the key is pressed. The server re-checks it for remote
		// clients (with a little slack for network jitter) so a modified client can't spam dash.
		const bool bServerCheckingClient = CharacterOwner && CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled();
		const bool bCooldownOk = !bServerCheckingClient || GetDashCooldownRemaining() <= DashCooldown * 0.1f;
		if (bCooldownOk)
		{
			PerformDash();
		}
		bWantsToDash = false;
	}

	// Crouch/uncrouch happens in here. It must run *before* the slide starts: while still Walking,
	// crouching keeps your feet on the floor.
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);

	const bool bFastEnough = Velocity.SizeSquared2D() >= FMath::Square(MinSlideEnterSpeed);
	if (MovementMode == MOVE_Walking && bWantsToSlide && (bFastEnough || Mantle.SlideWindowRemaining > 0.f))
	{
		EnterSlide();
	}
}

void UPressureMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
	switch (static_cast<EPressureMovementMode>(CustomMovementMode))
	{
	case EPressureMovementMode::Slide:
		PhysSlide(deltaTime, Iterations);
		break;
	case EPressureMovementMode::WallRun:
		PhysWallRun(deltaTime, Iterations);
		break;
	case EPressureMovementMode::Mantle:
		PhysMantle(deltaTime, Iterations);
		break;
	case EPressureMovementMode::MonkeyBar:
		PhysMonkeyBar(deltaTime, Iterations);
		break;
	case EPressureMovementMode::LadderUp:
	case EPressureMovementMode::LadderDown:
		PhysLadder(deltaTime, Iterations);
		break;
	default:
		Super::PhysCustom(deltaTime, Iterations);
		break;
	}
}

// ---------------------------------------------------------------- velocity

void UPressureMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	CalcVelocityUncapped(DeltaTime, Friction, bFluid, BrakingDeceleration);

	// Hard speed cap, lowered by Chill (which bleeds speed off rather than cutting it). Runs on client and server alike, so
	// prediction stays in step.
	if (MaxHorizontalSpeed > 0.f)
	{
		Velocity = ApplyChillLimit(Velocity, MaxHorizontalSpeed, ChillScale(), DeltaTime);
	}
}

void UPressureMovementComponent::CalcVelocityUncapped(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (HasAnimRootMotion() || CurrentRootMotion.HasOverrideVelocity() || !HasValidData() || DeltaTime < MIN_TICK_TIME)
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
		return;
	}

	if (IsSliding())
	{
		// Quake crouch-slide: a long, low-friction glide that you steer the way you air strafe.
		// Downhill pull: the horizontal part of the floor normal points downhill (zero on flat ground).
		FVector SlopePull = CurrentFloor.HitResult.ImpactNormal;
		SlopePull.Z = 0.f;
		// Speed gains (slope and strafing) shrink as you near MaxSlideSpeed, so top speed takes skill.
		const FVector BeforePull = Velocity;
		Velocity += SlopePull * SlideGravityForce * DeltaTime;
		const float SlideCap = MaxSlideSpeed * ChillScale(); // Chill lowers what a slide can gain, never what it has
		Velocity = ApplySoftCap(BeforePull, Velocity, SlideCap);

		// Friction: for the first SlideGlideTime seconds you lose only a small fraction of your speed
		// plus a small constant each second, so momentum carries. After that the friction ramps up to
		// the "late" values and the slide dies off quickly.
		const float Late = SlideDecayRampTime > 0.f
			? FMath::Clamp((SlideElapsed - SlideGlideTime) / SlideDecayRampTime, 0.f, 1.f)
			: (SlideElapsed >= SlideGlideTime ? 1.f : 0.f);
		// On Freeze Ray ice a slide loses nothing at all.
		const bool bIce = IsOnIce();
		const float FrictionNow = FPressureIceRules::SlideFriction(FMath::Lerp(SlideFriction, SlideLateFriction, Late), bIce);
		const float BrakingNow = FPressureIceRules::SlideBraking(FMath::Lerp(BrakingDecelerationSliding, BrakingDecelerationSlidingLate, Late), bIce);
		const float Speed = Velocity.Size2D();
		if (Speed > KINDA_SMALL_NUMBER)
		{
			const float NewSpeed = FMath::Max(0.f, Speed - (Speed * FrictionNow + BrakingNow) * DeltaTime);
			Velocity.X *= NewSpeed / Speed;
			Velocity.Y *= NewSpeed / Speed;
		}

		// Steering: Quake acceleration toward your input. Strafing while turning adds a little speed.
		const FVector WishDir = Acceleration.GetSafeNormal2D();
		if (!WishDir.IsNearlyZero())
		{
			const FVector BeforeSteer = Velocity;
			ApplyQuakeAcceleration(WishDir, SlideWishSpeedCap, SlideAccelerate, DeltaTime);
			Velocity = ApplySoftCap(BeforeSteer, Velocity, SlideCap);
		}
		Velocity = Velocity.GetClampedToMaxSize(MaxSlideSpeed); // backstop
		return;
	}

	if (!IsFalling())
	{
		// During a dash's short window, no ground friction or braking: the burst carries along the
		// ground instead of being eaten in a few frames. Input can still steer it.
		const bool bDashCarries = IsDashing() && MovementMode == MOVE_Walking;
		// Faster than walk speed on the ground (just landed from a bhop, slide, grapple or dash):
		// glide back down to walk speed instead of stopping dead. Based on speed only, not on a
		// timer, so client and server always agree without another saved-move field.
		const bool bOverspeed = MovementMode == MOVE_Walking
			&& Velocity.SizeSquared2D() > FMath::Square(GetMaxSpeed() * 1.05f);
		// After a grapple the floor bites 35% harder while you skate (Quinn 2026-12-13).
		const float SkateScale = GetWorld()->GetTimeSeconds() - GrappleEndTime < 6.f ? 1.35f : 1.f;
		const float Scale = bDashCarries ? 0.f : (bOverspeed ? OverspeedFrictionScale * SkateScale : 1.f);
		// Freeze Ray ice: friction and braking nearly gone, so you carry momentum and turn and stop sluggishly.
		const bool bIce = IsOnIce();
		Super::CalcVelocity(DeltaTime, FPressureIceRules::GroundFriction(Friction * Scale, bIce), bFluid, FPressureIceRules::WalkBraking(BrakingDeceleration * Scale, bIce));
		return;
	}

	// Falling. PhysFalling has set Velocity.Z to 0 for this call and put the (air-control scaled)
	// horizontal input in Acceleration. No friction or braking here: momentum is preserved.
	const float SpeedBefore = Velocity.Size2D();
	const FVector WishDir = Acceleration.GetSafeNormal2D();
	if (!WishDir.IsNearlyZero())
	{
		ApplyQuakeAcceleration(WishDir, AirWishSpeedCap, AirAccelerate, DeltaTime);
	}

	// The cap stops air strafing from *adding* speed past it, but never takes speed away:
	// a grapple slingshot or dash that put you above it keeps that momentum until you land.
	if (MaxAirHorizontalSpeed > 0.f)
	{
		Velocity = Velocity.GetClampedToMaxSize2D(FMath::Max(MaxAirHorizontalSpeed, SpeedBefore));
	}
}

FVector UPressureMovementComponent::ApplyChillLimit(const FVector& Velocity, float Cap, float ChillScale, float DeltaTime)
{
	FVector Out = Velocity.GetClampedToMaxSize2D(Cap);
	const float Limit = Cap * ChillScale;
	const float Speed = Out.Size2D();
	if (ChillScale < 1.f && Speed > Limit && Speed > KINDA_SMALL_NUMBER)
	{
		const float Keep = FPressureChillRules::BleedSpeed(Speed, Limit, DeltaTime) / Speed;
		Out.X *= Keep;
		Out.Y *= Keep;
	}
	return Out;
}

FVector UPressureMovementComponent::ApplySoftCap(const FVector& VelocityBefore, const FVector& VelocityAfter, float Cap)
{
	const double SpeedBefore = VelocityBefore.Size2D();
	const double SpeedAfter = VelocityAfter.Size2D();
	if (Cap <= 0.f || SpeedAfter <= SpeedBefore || SpeedAfter < KINDA_SMALL_NUMBER)
	{
		return VelocityAfter; // no gain to soften (or no cap set)
	}
	const double Factor = FMath::Clamp(1.0 - FMath::Square(SpeedBefore / Cap), 0.0, 1.0);
	const double NewSpeed = SpeedBefore + (SpeedAfter - SpeedBefore) * Factor;
	FVector Result = VelocityAfter.GetSafeNormal2D() * NewSpeed;
	Result.Z = VelocityAfter.Z;
	return Result;
}

FVector UPressureMovementComponent::RedirectAlongWall(const FVector& Velocity, const FVector& WallNormal)
{
	const FVector AlongWall = FVector::VectorPlaneProject(Velocity, WallNormal);
	const FVector Dir = AlongWall.GetSafeNormal2D();
	FVector Result = Dir * Velocity.Size2D(); // zero when heading straight into the wall
	Result.Z = Velocity.Z;
	return Result;
}

bool UPressureMovementComponent::IsPastWallEnd(const FVector& Velocity, const FVector& WallNormal)
{
	// The wall you're on is side-on to your travel (dot ~0); an inside corner faces back at you (< 0).
	// A face within 60 degrees of your travel direction (> 0.5) is the end you just ran past.
	const FVector TravelDir = Velocity.GetSafeNormal2D();
	if (TravelDir.IsNearlyZero())
	{
		return false; // no horizontal speed: nothing to judge (and no momentum to protect)
	}
	return FVector::DotProduct(TravelDir, WallNormal.GetSafeNormal2D()) > 0.5f;
}

bool UPressureMovementComponent::IsKickingOffWall(const FVector& Velocity, const FVector& WallNormal, float WallJumpOffSpeed)
{
	// A wall jump always leaves you moving away from the wall at exactly WallJumpOffSpeed (DoJump drops
	// any into-wall speed first), so half of it separates a kick from wall-run entry drift.
	const FVector Horizontal(Velocity.X, Velocity.Y, 0.f);
	return FVector::DotProduct(Horizontal, WallNormal.GetSafeNormal2D()) > WallJumpOffSpeed * 0.5f;
}

void UPressureMovementComponent::ApplyQuakeAcceleration(const FVector& WishDir, float WishSpeedCap, float Accelerate, float DeltaTime)
{
	// Quake's SV_AirAccelerate. Only the speed *along* WishDir is capped (WishSpeedCap), so
	// steering input slightly away from your velocity keeps adding speed: that's strafing.
	const float CurrentSpeedAlongWish = FVector::DotProduct(Velocity, WishDir);
	const float AddSpeed = WishSpeedCap - CurrentSpeedAlongWish;
	if (AddSpeed <= 0.f)
	{
		return;
	}

	// Quake scales by the uncapped wish speed (full walk speed), which makes turns feel sharp.
	const float AccelSpeed = FMath::Min(Accelerate * MaxWalkSpeed * DeltaTime, AddSpeed);
	Velocity += AccelSpeed * WishDir;
}

// ---------------------------------------------------------------- jumping

FVector UPressureMovementComponent::WallBounceVelocity(const FVector& InVelocity, const FVector& WallNormal, float OffSpeed, float UpSpeed)
{
	FVector Horizontal(InVelocity.X, InVelocity.Y, 0.f);
	const float IntoWall = FVector::DotProduct(Horizontal, WallNormal);
	if (IntoWall < 0.f)
	{
		Horizontal -= IntoWall * WallNormal;
	}
	FVector Out = Horizontal + WallNormal * OffSpeed;
	Out.Z = UpSpeed;
	return Out;
}

float UPressureMovementComponent::GetGravityZ() const
{
	// Fast fall: heavier on the way down, only in plain falling (not wall runs, grapple swings or bars).
	const float Base = Super::GetGravityZ();
	if (IsMeatHooked())
	{
		return 0.f; // the meat hook hauls you in a straight line; gravity is back the moment it lets go
	}
	if (MovementMode == MOVE_Falling && !IsGrappling())
	{
		return Base * FallingGravityScale(Velocity.Z, FastFallGravityMultiplier);
	}
	return Base;
}

bool UPressureMovementComponent::CanAttemptJump() const
{
	// Unlike the engine's version, jumping while crouched is allowed (jumping out of a slide).
	return IsJumpAllowed() && (IsMovingOnGround() || IsFalling() || IsWallRunning() || IsOnMonkeyBar());
}

bool UPressureMovementComponent::FindWallJumpWall(FVector& OutWallNormal) const
{
	if (!UpdatedComponent || !CharacterOwner || !(IsFalling() || IsWallRunning()))
	{
		return false;
	}
	if (IsWallRunning())
	{
		// The wall you are running on: the same trace the wall run uses, so a bounce never misses it.
		FHitResult RunWall;
		bool bRight = false;
		if (FindRunnableWall(RunWall, bRight))
		{
			OutWallNormal = RunWall.ImpactNormal.GetSafeNormal2D();
			return true;
		}
	}
	else if (IsNearFloor(20.f))
	{
		return false; // just above the floor a normal jump is what you want
	}

	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector Forward = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	const FVector Right = UpdatedComponent->GetRightVector().GetSafeNormal2D();
	const float Reach = CapsuleRadius() + WallJumpReach;
	const FCollisionQueryParams Params = IgnoreOwnerParams();

	float BestTime = 2.f;
	for (const FVector& Dir : {Right, -Right, Forward, -Forward})
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start + Dir * Reach, WorldGeometry, Params)
			&& FMath::Abs(Hit.ImpactNormal.Z) < MaxWallNormalZ && Hit.Time < BestTime)
		{
			BestTime = Hit.Time;
			OutWallNormal = Hit.ImpactNormal.GetSafeNormal2D();
		}
	}
	return BestTime <= 1.f;
}

bool UPressureMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	const bool bFromBar = IsOnMonkeyBar();
	FVector WallNormal = FVector::ZeroVector;
	const bool bWallJump = !bFromBar && FindWallJumpWall(WallNormal);
	if (IsWallRunning() && !bWallJump)
	{
		return false; // on a wall, jump only ever bounces off it (2026-12-11)
	}

	const bool bAirJump = IsFalling() && CharacterOwner && CharacterOwner->JumpCurrentCount >= 1 && !bFromBar;
	if (!Super::DoJump(bReplayingMoves, DeltaTime))
	{
		return false;
	}

	if (!bReplayingMoves) { bRamJumped = true; } // only read during a ram, which clears it first

	if (CharacterOwner->HasAuthority() && !bReplayingMoves) // combo points are the server's
	{
		if (bWallJump)
		{
			OnMoveEvent.Broadcast(EPressureMoveKind::WallBounce);
		}
		else if (bAirJump)
		{
			OnMoveEvent.Broadcast(EPressureMoveKind::DoubleJump);
		}
	}

	if (bFromBar)
	{
		// Monkey bar launch: thrust up hard, drifting gently forward where you're looking.
		const AController* Controller = CharacterOwner->GetController();
		FVector Forward = (Controller ? Controller->GetControlRotation() : CharacterOwner->GetActorRotation()).Vector().GetSafeNormal2D();
		if (Forward.IsNearlyZero())
		{
			Forward = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
		}
		Velocity = Forward * MonkeyBarLaunchForwardSpeed;
		Velocity.Z = MonkeyBarLaunchUpSpeed;
		Bar.Elapsed = 0.f;
		Bar.RegrabCooldown = MonkeyBarRegrabDelay;
		// Super::DoJump already switched to Falling. The launch counts as your first jump, so the
		// double jump is still available (CheckJumpInput adds 1 after we return).
		CharacterOwner->JumpCurrentCount = 0;
		return true;
	}

	if (bWallJump)
	{
		// Wall bounce: drop any velocity into the wall, then kick away from it and a little up.
		Velocity = WallBounceVelocity(Velocity, WallNormal, WallJumpOffSpeed, WallJumpUpSpeed);
		if (bGrappleAir) { Velocity.X *= 0.7f; Velocity.Y *= 0.7f; bGrappleAir = false; } // 30% slower off a wall after a grapple

		// A wall jump doesn't use up the double jump: CheckJumpInput adds 1 after we return.
		CharacterOwner->JumpCurrentCount = 0;
	}
	return true;
}

bool UPressureMovementComponent::HandlePendingLaunch()
{
	if (PendingLaunchVelocity.IsZero()) { return Super::HandlePendingLaunch(); }
	// Here and not when the launch is sent: a jump pressed this frame is already in Velocity, and would be overwritten.
	bRamOffGround = bLaunchKeepsJump && (bRamOffGround || IsMovingOnGround());
	if (bLaunchKeepsJump && bRamJumped)
	{
		PendingLaunchVelocity.Z = FPressureGauntletRules::RamJumpRise(PendingLaunchVelocity.Z, Velocity.Z, JumpZVelocity);
	}
	bLaunchKeepsJump = false;
	return Super::HandlePendingLaunch();
}

void UPressureMovementComponent::ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations)
{
	bRamOffGround = false;
	bGrappleAir = false;
	const bool bHop = bHoldToBunnyHop && bWantsToHop;
	const bool bSlideHop = !bHop && bWantsToSlide && Velocity.SizeSquared2D() >= FMath::Square(MinSlideEnterSpeed);

	if (bSlideHop && CharacterOwner && IsFalling())
	{
		// Titanfall slide-hop: landing with crouch held at speed goes straight into a slide on the
		// same tick. Skipping the usual walking tick means no ground friction ever touches your speed.
		if (CharacterOwner->ShouldNotifyLanded(Hit))
		{
			CharacterOwner->Landed(Hit);
		}
		SetPostLandedPhysics(Hit); // Walking + floor, like the engine's landing
		Velocity.Z = 0.f;
		if (MovementMode == MOVE_Walking)
		{
			EnterSlide();
			if (CharacterOwner->HasAuthority())
			{
				OnMoveEvent.Broadcast(EPressureMoveKind::SlideHop);
			}
		}
		StartNewPhysics(remainingTime, Iterations);
		return;
	}

	if (!bHop || !CharacterOwner || !IsFalling())
	{
		Super::ProcessLanded(Hit, remainingTime, Iterations);
		return;
	}

	// Bunny hop: touch down and leave on the same tick. We never enter Walking, so ground
	// friction and over-max-speed braking never run and horizontal speed carries over exactly.
	if (CharacterOwner->ShouldNotifyLanded(Hit))
	{
		CharacterOwner->Landed(Hit); // keep landing events (sounds, effects, fall damage) working
	}

	// The hop counts as the first jump, so the double jump is available again in the air.
	CharacterOwner->JumpCurrentCountPreJump = 0;
	CharacterOwner->JumpCurrentCount = 1;

	Velocity = HopVelocity(Velocity, Hit.ImpactNormal, JumpZVelocity);
	CharacterOwner->OnJumped();

	// Spend the rest of this tick in the air, as the engine's version does after landing.
	StartNewPhysics(remainingTime, Iterations);
}

// ---------------------------------------------------------------- slide

void UPressureMovementComponent::EnterSlide()
{
	const float Speed = Velocity.Size2D();
	const FVector Dir = Speed > KINDA_SMALL_NUMBER ? Velocity.GetSafeNormal2D() : UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	SlideElapsed = 0.f; // a fresh slide gets the full glide
	++SlideCount;

	if (Mantle.SlideWindowRemaining > 0.f)
	{
		// Deadlock mantle-slide: sliding right out of a mantle launches you forward.
		Velocity = Dir * FMath::Max(Speed, MantleSlideBoostSpeed) + FVector(0.f, 0.f, Velocity.Z);
		Mantle.SlideWindowRemaining = 0.f;
	}
	else if (SlideEnterBoost > 0.f && SlideBoostCooldownRemaining <= 0.f && Speed < SlideBoostSpeedCap)
	{
		// Optional entry boost (0 by default: Quake slides keep your speed but don't add to it),
		// once per cooldown window so slide-spamming can't keep you fast.
		const float Boosted = FMath::Min(Speed + SlideEnterBoost, SlideBoostSpeedCap);
		Velocity = Dir * Boosted + FVector(0.f, 0.f, Velocity.Z);
		SlideBoostCooldownRemaining = SlideBoostCooldown;
	}
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EPressureMovementMode::Slide));
}

void UPressureMovementComponent::PhysSlide(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}

	if (!bWantsToSlide || Velocity.SizeSquared2D() < FMath::Square(MinSlideSpeed))
	{
		SetMovementMode(MOVE_Walking); // still crouched while the key is held
		StartNewPhysics(deltaTime, Iterations);
		return;
	}

	// Epic's walking physics (floor following, step-ups, ledges) is built to run inside custom
	// modes; slide friction and the downhill pull happen in our CalcVelocity.
	PhysWalking(deltaTime, Iterations);
}

// ---------------------------------------------------------------- mantle (Deadlock style)

bool UPressureMovementComponent::TryMantle()
{
	// In the air, pushing toward a ledge that's within reach above your feet.
	if (!IsFalling() || Acceleration.IsNearlyZero() || !CharacterOwner)
	{
		return false;
	}
	const FVector Forward = Acceleration.GetSafeNormal2D();
	const float Radius = CapsuleRadius();
	const float HalfHeight = CapsuleHalfHeight();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const float FeetZ = Location.Z - HalfHeight;
	const FCollisionQueryParams Params = IgnoreOwnerParams();

	// 1) A wall right in front of you, that you're facing. The centre of the capsule first; a low ledge passes
	// under that ray, so then try halfway down and just under the lowest ledge.
	const float Lowest = MantleMinHeight - 1.f;
	FHitResult WallHit;
	bool bFoundWall = false;
	for (const float Height : { HalfHeight, (HalfHeight + Lowest) * 0.5f, Lowest })
	{
		const FVector From(Location.X, Location.Y, FeetZ + Height);
		if (GetWorld()->LineTraceSingleByObjectType(WallHit, From, From + Forward * (Radius + MantleReach), WorldGeometry, Params)
			&& FMath::Abs(WallHit.ImpactNormal.Z) <= MaxWallNormalZ
			&& FVector::DotProduct(Forward, -WallHit.ImpactNormal.GetSafeNormal2D()) >= 0.5f)
		{
			bFoundWall = true;
			break;
		}
	}
	if (!bFoundWall)
	{
		return false;
	}

	// 2) The top of that wall: trace down from above, one capsule width past the wall's face.
	const FVector WallInward = -WallHit.ImpactNormal.GetSafeNormal2D();
	const FVector TopXY = WallHit.ImpactPoint + WallInward * (Radius + 5.f);
	FHitResult TopHit;
	const FVector TopStart(TopXY.X, TopXY.Y, FeetZ + MantleMaxHeight + 5.f);
	const FVector TopEnd(TopXY.X, TopXY.Y, FeetZ + MantleMinHeight);
	if (!GetWorld()->LineTraceSingleByObjectType(TopHit, TopStart, TopEnd, WorldGeometry, Params)
		|| TopHit.bStartPenetrating || !IsWalkable(TopHit))
	{
		return false;
	}

	// A jump that already takes your feet over the ledge is left alone.
	const float LedgeHeight = TopHit.ImpactPoint.Z - FeetZ;
	const float Gap = FVector::DotProduct(WallHit.ImpactPoint - Location, WallInward) - Radius;
	if (FPressureMantle::WillClear(LedgeHeight, Gap, FVector::DotProduct(Velocity, WallInward), Velocity.Z,
		-Super::GetGravityZ(), FastFallGravityMultiplier))
	{
		return false;
	}

	// 3) Room for you: standing on the ledge, and at the top of the climb before stepping over.
	const FVector Target = TopHit.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 2.f);
	const FVector RiseTop(Location.X, Location.Y, Target.Z);
	const FCollisionShape Shape = CharacterOwner->GetCapsuleComponent()->GetCollisionShape();
	const FName Profile = UpdatedPrimitive->GetCollisionProfileName();
	if (GetWorld()->OverlapBlockingTestByProfile(Target, FQuat::Identity, Profile, Shape, Params)
		|| GetWorld()->OverlapBlockingTestByProfile(RiseTop, FQuat::Identity, Profile, Shape, Params))
	{
		return false;
	}

	Mantle.Start = Location;
	Mantle.Target = Target;
	Mantle.Elapsed = 0.f;
	Mantle.Duration = FPressureMantle::ClimbDuration(LedgeHeight, MantleMinHeight, MantleMaxHeight, MantleMinDuration, MantleDuration);
	// Remember the speed you carried into the ledge before the climb takes over.
	const float EntrySpeed = FVector::DotProduct(Velocity, (Target - Location).GetSafeNormal2D());
	Mantle.ExitSpeed = FPressureMantle::ExitSpeed(EntrySpeed, MantleSpeedKept, MantleExitSpeed, MaxAirHorizontalSpeed);
	Velocity = FVector::ZeroVector;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EPressureMovementMode::Mantle));
	return true;
}

void UPressureMovementComponent::PhysMantle(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}

	// A fixed, timed path: climb up, then step over onto the ledge. It used to rise, stop dead at
	// 60%, then slide sideways, which looked chopped. Now the step-over starts (slowly) at 45%, while
	// the climb is already 97% of the way up, so the motion never stops; a small hump during the
	// step-over keeps your feet clear of the ledge's edge.
	// Start, target and elapsed time are saved in each move, so replays follow the same path.
	Mantle.Elapsed += deltaTime;
	const float Alpha = FMath::Clamp(Mantle.Elapsed / FMath::Max(Mantle.Duration, FPressureMantle::ShortestClimb), 0.f, 1.f);
	const float Rise = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Alpha / 0.55f, 0.f, 1.f), 2.f);
	const float Over = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((Alpha - 0.45f) / 0.55f, 0.f, 1.f), 2.f);
	constexpr float StepOverHump = 6.f;
	const FVector Desired(
		FMath::Lerp(Mantle.Start.X, Mantle.Target.X, Over),
		FMath::Lerp(Mantle.Start.Y, Mantle.Target.Y, Over),
		FMath::Lerp(Mantle.Start.Z, Mantle.Target.Z, Rise) + StepOverHump * FMath::Sin(PI * Over));

	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	FHitResult Hit;
	const FVector Delta = Desired - OldLocation;
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true); // brushing the edge: slide over it
	}
	Velocity = (UpdatedComponent->GetComponentLocation() - OldLocation) / deltaTime;

	if (Alpha >= 1.f)
	{
		// Done: walk off the ledge, keeping some of the speed you came in with. Sliding within the next moment
		// launches you (see EnterSlide).
		const FVector Forward = (Mantle.Target - Mantle.Start).GetSafeNormal2D();
		Velocity = Forward * Mantle.ExitSpeed;
		Mantle.SlideWindowRemaining = MantleSlideWindow;
		SetMovementMode(MOVE_Walking);
		if (bWantsToSlide)
		{
			EnterSlide(); // already holding slide: launch right away
		}
	}
}

// ---------------------------------------------------------------- wall run

bool UPressureMovementComponent::FindRunnableWall(FHitResult& OutHit, bool& bOutIsRight) const
{
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector Right = UpdatedComponent->GetRightVector().GetSafeNormal2D();
	const float Reach = CapsuleRadius() * 2.f;
	const FCollisionQueryParams Params = IgnoreOwnerParams();

	// Check the side we're already running on first, so we don't flip walls in a corridor.
	const bool bSides[2] = { bWallRunIsRight, !bWallRunIsRight };
	for (const bool bRight : bSides)
	{
		const FVector End = Start + (bRight ? Right : -Right) * Reach;
		if (GetWorld()->LineTraceSingleByObjectType(OutHit, Start, End, WorldGeometry, Params)
			&& FMath::Abs(OutHit.ImpactNormal.Z) < MaxWallNormalZ)
		{
			bOutIsRight = bRight;
			return true;
		}
	}
	return false;
}

bool UPressureMovementComponent::TryWallRun()
{
	if (!IsFalling() || Acceleration.IsNearlyZero())
	{
		return false; // must be airborne and holding a direction
	}
	if (Velocity.SizeSquared2D() < FMath::Square(MinWallRunSpeed) || Velocity.Z < -MaxVerticalWallRunSpeed)
	{
		return false;
	}
	if (IsNearFloor(MinWallRunHeight))
	{
		return false;
	}

	FHitResult WallHit;
	bool bRight = false;
	if (!FindRunnableWall(WallHit, bRight))
	{
		return false;
	}

	// Moving or pushing into the wall (not away from it).
	const FVector WallNormal = WallHit.ImpactNormal;
	if (FVector::DotProduct(Velocity, WallNormal) >= 0.f && FVector::DotProduct(Acceleration, WallNormal) >= 0.f)
	{
		return false;
	}
	// Just kicked off this wall: holding toward it must not re-grab it and flatten the kick.
	if (IsKickingOffWall(Velocity, WallNormal, WallJumpOffSpeed))
	{
		return false;
	}

	const FVector AlongWall = FVector::VectorPlaneProject(Velocity, WallNormal);
	if (AlongWall.SizeSquared2D() < FMath::Square(MinWallRunSpeed))
	{
		return false;
	}

	Velocity = RedirectAlongWall(Velocity, WallNormal); // keep your full speed, turned along the wall
	Velocity.Z = FMath::Clamp(Velocity.Z, 0.f, MaxVerticalWallRunSpeed);
	bWallRunIsRight = bRight;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EPressureMovementMode::WallRun));

	// Touching a wall refreshes the double jump.
	CharacterOwner->JumpCurrentCount = FMath::Min(CharacterOwner->JumpCurrentCount, 1);
	return true;
}

void UPressureMovementComponent::PhysWallRun(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}
	if (!CharacterOwner || (!CharacterOwner->GetController() && !bRunPhysicsWithNoController && !HasAnimRootMotion()
		&& !CurrentRootMotion.HasOverrideVelocity() && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy))
	{
		Acceleration = FVector::ZeroVector;
		Velocity = FVector::ZeroVector;
		return;
	}

	bJustTeleported = false;
	float RemainingTime = deltaTime;
	const float PullAwayDot = FMath::Sin(FMath::DegreesToRadians(WallRunPullAwayAngle));

	while (RemainingTime >= MIN_TICK_TIME && Iterations < MaxSimulationIterations && CharacterOwner
		&& (CharacterOwner->GetController() || bRunPhysicsWithNoController || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy))
	{
		Iterations++;
		bJustTeleported = false;
		const float TimeTick = GetSimulationTimeStep(RemainingTime, Iterations);
		RemainingTime -= TimeTick;
		const FVector OldLocation = UpdatedComponent->GetComponentLocation();

		FHitResult WallHit;
		bool bRight = false;
		// A face pointing the way you run is the wall's end, not a new wall: fall off with your speed.
		const bool bHasWall = FindRunnableWall(WallHit, bRight) && !IsPastWallEnd(Velocity, WallHit.ImpactNormal);
		const bool bPullingAway = bHasWall && !Acceleration.IsNearlyZero()
			&& FVector::DotProduct(Acceleration.GetSafeNormal(), WallHit.ImpactNormal) > PullAwayDot;
		if (!bHasWall || bPullingAway)
		{
			SetMovementMode(MOVE_Falling);
			StartNewPhysics(RemainingTime + TimeTick, Iterations);
			return;
		}
		bWallRunIsRight = bRight;
		const FVector WallNormal = WallHit.ImpactNormal;

		// Input only acts along the wall.
		Acceleration = FVector::VectorPlaneProject(Acceleration, WallNormal);
		Acceleration.Z = 0.f;
		const FVector BeforeInput = Velocity;
		CalcVelocity(TimeTick, 0.f, false, GetMaxBrakingDeceleration());
		Velocity = ApplySoftCap(BeforeInput, Velocity, MaxWallRunSpeed); // input gains taper toward the cap
		Velocity = FVector::VectorPlaneProject(Velocity, WallNormal);

		// Gravity: full while still rising, light while pushing along the wall, medium otherwise.
		const bool bHoldingAlongWall = !Acceleration.IsNearlyZero()
			&& FVector::DotProduct(Acceleration.GetSafeNormal(), Velocity.GetSafeNormal2D()) > 0.5f;
		const float WallGravityScale = Velocity.Z > 0.f ? WallRunGravityScaleRising
			: (bHoldingAlongWall ? WallRunGravityScaleHolding : WallRunGravityScaleIdle);
		const float BeforeFall = Velocity.Z;
		Velocity.Z += GetGravityZ() * WallGravityScale * TimeTick;
		if (bHoldingAlongWall && IsOnWallIce(WallHit)) { Velocity.Z = FPressureIceRules::WallFall(BeforeFall, Velocity.Z, -GetGravityZ(), TimeTick); }

		if (Velocity.SizeSquared2D() < FMath::Square(MinWallRunSpeed) || Velocity.Z < -MaxVerticalWallRunSpeed)
		{
			SetMovementMode(MOVE_Falling);
			StartNewPhysics(RemainingTime + TimeTick, Iterations);
			return;
		}

		const FVector Delta = Velocity * TimeTick;
		if (Delta.IsNearlyZero())
		{
			RemainingTime = 0.f;
		}
		else
		{
			FHitResult Hit;
			SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
			if (Hit.IsValidBlockingHit())
			{
				SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
			}
			FHitResult AttractHit;
			SafeMoveUpdatedComponent(-WallNormal * WallAttractionForce * TimeTick, UpdatedComponent->GetComponentQuat(), true, AttractHit);
		}

		if (UpdatedComponent->GetComponentLocation() == OldLocation)
		{
			RemainingTime = 0.f;
			break;
		}
		Velocity = (UpdatedComponent->GetComponentLocation() - OldLocation) / TimeTick;
	}

	// Close to the floor: drop out so PhysFalling lands us normally.
	if (IsWallRunning() && IsNearFloor(MinWallRunHeight * 0.5f))
	{
		SetMovementMode(MOVE_Falling);
	}
}

// ---------------------------------------------------------------- dash

// Stamina is stored as one number: the time when every charge will be full again. Each dash pushes
// it DashCooldown later, so charges refill one after another, e.g. with 2 charges and a 1 s refill:
// dash twice at t=10 -> full at t=12; one charge is back at t=11.

float UPressureMovementComponent::GetDashCharges() const
{
	if (!GetWorld() || DashCooldown <= 0.f)
	{
		return static_cast<float>(DashMaxCharges);
	}
	const float Missing = FMath::Max(0.f, DashChargesFullTime - GetWorld()->GetTimeSeconds()) / DashCooldown;
	return FMath::Clamp(DashMaxCharges - Missing, 0.f, static_cast<float>(DashMaxCharges));
}

float UPressureMovementComponent::GetDashCooldownRemaining() const
{
	if (!GetWorld())
	{
		return 0.f;
	}
	// A charge is available once the "all full" time is at most (Max - 1) refills away.
	const float FirstChargeTime = DashChargesFullTime - (DashMaxCharges - 1) * DashCooldown;
	return FMath::Max(0.f, FirstChargeTime - GetWorld()->GetTimeSeconds());
}

bool UPressureMovementComponent::CanDashNow() const
{
	return GetWorld() && GetDashCooldownRemaining() <= 0.f;
}

void UPressureMovementComponent::RequestDash()
{
	if (CanDashNow())
	{
		bWantsToDash = true;
	}
}

FVector UPressureMovementComponent::ComputeDashHorizontalVelocity(const FVector& DashDir) const
{
	// Keep the faster speed: the dash redirects your momentum toward DashDir and guarantees at
	// least DashSpeed, but never slows you down and never stacks on top of bhop speed.
	const float Speed = FMath::Max(Velocity.Size2D(), DashSpeed);
	return DashDir * Speed;
}

void UPressureMovementComponent::UpdateDashChase(float DeltaSeconds)
{
	// Any dash that runs into an enemy bounces off them, homing or not (Quinn 2026-12-13).
	DashAge += DeltaSeconds;
	if (!DashChase.IsValid() && DashAge < 0.35f && CharacterOwner)
	{
		const FVector At = UpdatedComponent->GetComponentLocation();
		TArray<FOverlapResult> Near;
		if (GetWorld()->OverlapMultiByObjectType(Near, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(CapsuleRadius() + 30.f), IgnoreOwnerParams()))
		{
			for (const FOverlapResult& Over : Near)
			{
				const AActor* Other = Over.GetActor();
				if (Other && PressureCombat::IsEnemy(CharacterOwner, Other) && PressureCombat::IsAlive(Other))
				{
					FVector Away = (At - Other->GetActorLocation()).GetSafeNormal2D();
					if (Away.IsNearlyZero()) { Away = -UpdatedComponent->GetForwardVector().GetSafeNormal2D(); }
					Velocity = Away * GrappleBounceAway * HomingBounceScale + FVector::UpVector * GrappleBounceUp * HomingBounceScale;
					SetMovementMode(MOVE_Falling);
					DashTimeRemaining = 0.f;
					return;
				}
			}
		}
	}
	const AActor* Target = DashChase.Get();
	if (!Target)
	{
		return;
	}
	// Fly straight at the target's feet (where my feet would land), re-aiming every tick; on arrival bounce off, away and up, at a fraction of the grapple's.
	const FVector Loc = UpdatedComponent->GetComponentLocation();
	FVector Origin, Extent;
	Target->GetActorBounds(true, Origin, Extent);
	const FVector Aim(Origin.X, Origin.Y, Origin.Z - Extent.Z + CapsuleHalfHeight());
	const FVector To = Aim - Loc;
	DashChaseTime -= DeltaSeconds;
	// Touching them anywhere counts (landing on a head too), not only reaching the feet point (Quinn 2026-12-13).
	const bool bTouch = FVector::Dist2D(Loc, Origin) < FMath::Max(Extent.X, Extent.Y) + CapsuleRadius() + 40.f
		&& Loc.Z > Origin.Z - Extent.Z - CapsuleHalfHeight() && Loc.Z < Origin.Z + Extent.Z + CapsuleHalfHeight() + 60.f;
	const bool bArrived = To.Size() < GrappleReleaseDistance || bTouch;
	if (bArrived || DashChaseTime <= 0.f || !PressureCombat::IsAlive(Target))
	{
		if (bArrived)
		{
			ClearGrappleCooldown(); // the dash hit: the grapple is back
			FVector Away = -To.GetSafeNormal2D();
			if (Away.IsNearlyZero()) { Away = -UpdatedComponent->GetForwardVector().GetSafeNormal2D(); }
			Velocity = Away * GrappleBounceAway * HomingBounceScale + FVector::UpVector * GrappleBounceUp * HomingBounceScale;
			SetMovementMode(MOVE_Falling);
			DashTimeRemaining = 0.f;
		}
		DashChase = nullptr;
		return;
	}
	Velocity = To.GetSafeNormal() * HomingDashSpeed;
	DashTimeRemaining = FMath::Max(DashTimeRemaining, 0.05f);
	if (IsMovingOnGround() && Velocity.Z > 0.f) { SetMovementMode(MOVE_Falling); }
}

void UPressureMovementComponent::PerformDash()
{
	DashChase = nullptr;
	DashAge = 0.f;
	// Replays after a server correction re-run the dash but mustn't spend another charge.
	if (!CharacterOwner->bClientUpdating)
	{
		DashChargesFullTime = FMath::Max(GetWorld()->GetTimeSeconds(), DashChargesFullTime) + DashCooldown;
	}

	// Dash where you're steering (WASD); with no input, dash where you're facing. A look-direction
	// dash was tried on 2026-12-10 and reverted the same day: the movement keys pick the direction.
	const FVector Input = Acceleration.GetSafeNormal2D();
	FVector DashDir = Input.IsNearlyZero() ? UpdatedComponent->GetForwardVector().GetSafeNormal2D() : Input;

	// Mid combo, a dash goes at the enemy you are looking at. A few degrees of slack (DashAssistDegrees) so you need not be dead on.
	const bool bHoming = HomingActive();
	if (const APressureCharacter* Me = Cast<APressureCharacter>(CharacterOwner); Me && Me->GetCombo() && (bHoming || Me->GetCombo()->Get().Rank >= 1))
	{
		const AController* Controller = Me->GetController();
		const FVector Eye = UpdatedComponent->GetComponentLocation() + FVector(0.f, 0.f, Me->BaseEyeHeight);
		const FVector Look = (Controller ? Controller->GetControlRotation() : Me->GetActorRotation()).Vector();
		if (const AActor* Target = PressureCombat::AimedEnemy(Me, Eye, Look, bHoming ? HomingDegrees : DashAssistDegrees, DashAssistRange))
		{
			if (bHoming) { DashChase = Target; DashChaseTime = 0.8f; }
			const FVector To = (Target->GetActorLocation() - UpdatedComponent->GetComponentLocation()).GetSafeNormal2D();
			if (!To.IsNearlyZero()) { DashDir = To; }
		}
	}

	ClearHoming(); // the dash spends it

	// Horizontal only: vertical speed is left exactly as it was (no hop on the ground, no
	// change to your arc in the air).
	if (!DashChase.IsValid())
	{
		const FVector Horizontal = ComputeDashHorizontalVelocity(DashDir);
		Velocity.X = Horizontal.X;
		Velocity.Y = Horizontal.Y;
	}
	DashTimeRemaining = DashDuration;

	// Dashing with jump held on a slope over 20 degrees: bhop out of it instead of sticking to it (Quinn 2026-12-13).
	if (IsMovingOnGround() && bHoldToBunnyHop && bWantsToHop && CurrentFloor.IsWalkableFloor() && CurrentFloor.HitResult.ImpactNormal.Z < FMath::Cos(FMath::DegreesToRadians(20.f)))
	{
		Velocity = HopVelocity(Velocity, CurrentFloor.HitResult.ImpactNormal, JumpZVelocity);
		CharacterOwner->JumpCurrentCount = 1;
		SetMovementMode(MOVE_Falling);
	}

	// Dashing off a wall leaves the wall run (the wall run would otherwise flatten the dash
	// onto the wall's surface), and dashing off a monkey bar lets go of it.
	if (IsWallRunning())
	{
		SetMovementMode(MOVE_Falling);
	}
	else if (IsOnMonkeyBar())
	{
		ReleaseMonkeyBar();
	}
}

// ---------------------------------------------------------------- monkey bars

bool UPressureMovementComponent::TryMonkeyBar(float DeltaSeconds)
{
	if (!IsFalling() || Bar.RegrabCooldown > 0.f || !CharacterOwner || !GetWorld())
	{
		return false;
	}

	// Where the top of your head is now, and where it was a moment ago. At these speeds you can move
	// more than a bar's reach in one frame, so we test the whole path, not just the current point.
	const FVector Up = FVector::UpVector;
	const FVector Head = UpdatedComponent->GetComponentLocation() + Up * CapsuleHalfHeight();
	const FVector PrevHead = Head - Velocity * DeltaSeconds;
	const float SearchRadius = MonkeyBarGrabReach + (Head - PrevHead).Size();

	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Head, FQuat::Identity,
		FCollisionObjectQueryParams(APressureMonkeyBar::BarObjectType), FCollisionShape::MakeSphere(SearchRadius), IgnoreOwnerParams());

	float BestDist = MonkeyBarGrabReach;
	FVector BestPoint = FVector::ZeroVector;
	bool bFound = false;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APressureMonkeyBar* BarActor = Cast<APressureMonkeyBar>(Overlap.GetActor());
		if (!BarActor)
		{
			continue;
		}
		FVector A, B;
		BarActor->GetBarSegment(A, B);
		FVector OnPath, OnBar;
		FMath::SegmentDistToSegmentSafe(PrevHead, Head, A, B, OnPath, OnBar);
		const float Dist = FVector::Dist(OnPath, OnBar);
		// The bar has to be up at your hands: not well below the top of your head.
		if (Dist <= BestDist && OnBar.Z >= Head.Z - MonkeyBarBelowHeadTolerance)
		{
			BestDist = Dist;
			BestPoint = OnBar;
			bFound = true;
		}
	}
	if (!bFound)
	{
		return false;
	}

	// Hang straight under the grab point, arms up.
	const FVector HangLocation = BestPoint - Up * (CapsuleHalfHeight() + MonkeyBarHangDrop);
	const FCollisionShape Shape = CharacterOwner->GetCapsuleComponent()->GetCollisionShape();
	if (GetWorld()->OverlapBlockingTestByProfile(HangLocation, FQuat::Identity, UpdatedPrimitive->GetCollisionProfileName(), Shape, IgnoreOwnerParams()))
	{
		return false; // no room to hang there
	}

	Bar.Start = UpdatedComponent->GetComponentLocation();
	Bar.HangLocation = HangLocation;
	Bar.Elapsed = 0.f;
	Velocity = FVector::ZeroVector;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EPressureMovementMode::MonkeyBar));

	// Grabbing a bar gives your jumps back: jumping off is a fresh jump, then the double jump.
	CharacterOwner->JumpCurrentCount = 0;
	return true;
}

void UPressureMovementComponent::PhysMonkeyBar(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}

	// Pressing slide, or hanging too long, lets go. (Jumping off is handled in DoJump.)
	Bar.Elapsed += deltaTime;
	if (bWantsToSlide || Bar.Elapsed >= MonkeyBarMaxHangTime)
	{
		ReleaseMonkeyBar();
		StartNewPhysics(deltaTime, Iterations);
		return;
	}

	// Swing into the hanging position over MonkeyBarCatchTime, then hold still.
	const float Alpha = MonkeyBarCatchTime > 0.f ? FMath::Clamp(Bar.Elapsed / MonkeyBarCatchTime, 0.f, 1.f) : 1.f;
	const FVector Desired = FMath::Lerp(Bar.Start, Bar.HangLocation, FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f));
	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	FHitResult Hit;
	SafeMoveUpdatedComponent(Desired - OldLocation, UpdatedComponent->GetComponentQuat(), true, Hit);
	Velocity = FVector::ZeroVector;
}

void UPressureMovementComponent::ReleaseMonkeyBar()
{
	if (IsOnMonkeyBar())
	{
		Bar.RegrabCooldown = MonkeyBarRegrabDelay;
		SetMovementMode(MOVE_Falling);
	}
}

// ---------------------------------------------------------------- grapple (Titanfall 2 style)

void UPressureMovementComponent::StartReel(ACharacter* Towards, float Speed)
{
	ReelTarget = Towards;
	ReelFrozenAt.Reset();
	ReelSpeed = Speed;
	ReleaseGrapple(); // one rope at a time
}

void UPressureMovementComponent::FreezeReel()
{
	if (const ACharacter* Towards = ReelTarget.Get())
	{
		ReelFrozenAt = Towards->GetActorLocation();
	}
}

void UPressureMovementComponent::UpdateReel()
{
	const ACharacter* Towards = ReelTarget.Get();
	if (!Towards || !CharacterOwner)
	{
		return;
	}
	if (Grapple.bAttached)
	{
		ReelTarget.Reset(); // you hooked a wall mid-reel: the grapple wins
		return;
	}
	const FVector To = ReelFrozenAt.Get(Towards->GetActorLocation()) - UpdatedComponent->GetComponentLocation();
	if (To.Size() <= FPressureHarpoonRules::ArriveDistance * 0.9f)
	{
		Velocity = FVector::ZeroVector; // there: hold short of them, or the two machines can disagree about the bump
		return; // the server ends the reel
	}
	if (!IsFalling())
	{
		SetMovementMode(MOVE_Falling); // off the ground or wall, or friction would fight the cable
	}
	Velocity = To.GetSafeNormal() * ReelSpeed;
}

FVector UPressureMovementComponent::ScaleInputAcceleration(const FVector& InputAcceleration) const
{
	return bStaggered || IsReeling() ? FVector::ZeroVector : Super::ScaleInputAcceleration(InputAcceleration);
}

bool UPressureMovementComponent::HasGrappleItem() const
{
	return true; // everyone carries one now: it is a step in the combo
}

void UPressureMovementComponent::RequestGrapple()
{
	// Pressing while attached lets go; otherwise fire if recharged. The server re-checks both.
	if (Grapple.bAttached || Grapple.CooldownRemaining <= 0.f)
	{
		bWantsToGrapple = true;
	}
}

bool UPressureMovementComponent::FindGrappleTarget(FHitResult& OutHit, bool* bOutEnemy) const
{
	if (bOutEnemy) { *bOutEnemy = false; }
	if (!CharacterOwner || !UpdatedComponent || !GetWorld())
	{
		return false;
	}
	// Eye height and view rotation are the same on the client and the server (the server gets the
	// client's view rotation with every move), so both find the same anchor.
	const FVector Start = UpdatedComponent->GetComponentLocation() + FVector(0.f, 0.f, CharacterOwner->BaseEyeHeight);
	const AController* Controller = CharacterOwner->GetController();
	const FVector Dir = (Controller ? Controller->GetControlRotation() : CharacterOwner->GetActorRotation()).Vector();
	const bool bWorld = GetWorld()->LineTraceSingleByObjectType(OutHit, Start, Start + Dir * GrappleRange, WorldGeometry, IgnoreOwnerParams());
	// An enemy or a training dummy in front of the wall takes the hook too.
	FHitResult Body;
	const FVector End = bWorld ? FVector(OutHit.ImpactPoint) : Start + Dir * GrappleRange;
	if (GetWorld()->SweepSingleByObjectType(Body, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(40.f), IgnoreOwnerParams())
		&& PressureCombat::IsEnemy(CharacterOwner, Body.GetActor()) && PressureCombat::IsAlive(Body.GetActor()))
	{
		OutHit = Body;
		FVector Origin, Extent;
		Body.GetActor()->GetActorBounds(true, Origin, Extent);
		OutHit.ImpactPoint = Origin; // the belt: the middle of the body, not the feet
		if (bOutEnemy) { *bOutEnemy = true; }
		return true;
	}
	return bWorld;
}

void UPressureMovementComponent::ReleaseGrapple()
{
	if (Grapple.bAttached)
	{
		Grapple.bAttached = false;
		Grapple.bEnemy = false;
		Grapple.TimeRemaining = 0.f;
		Grapple.CooldownRemaining = GrappleCooldown;
		bGrappleAir = true;
		GrappleEndTime = GetWorld()->GetTimeSeconds();
	}
}

void UPressureMovementComponent::UpdateGrapple(float DeltaSeconds)
{
	Grapple.CooldownRemaining = FMath::Max(0.f, Grapple.CooldownRemaining - DeltaSeconds);

	// Input: fire or let go.
	if (bWantsToGrapple)
	{
		bWantsToGrapple = false;
		if (Grapple.bAttached)
		{
			ReleaseGrapple();
		}
		else if (Grapple.CooldownRemaining <= 0.f && !IsMantling() && HasGrappleItem())
		{
			FHitResult Hit;
			bool bEnemy = false;
			if (FindGrappleTarget(Hit, &bEnemy))
			{
				Grapple.bAttached = true;
				Grapple.bEnemy = bEnemy;
				Grapple.Anchor = Hit.ImpactPoint;
				Grapple.TimeRemaining = GrappleMaxDuration;
				ReleaseMonkeyBar(); // the hook pulls you off a bar
				EndMeatHook(EMeatHookEnd::Switched); // one rope at a time: the grapple wins
			}
		}
	}

	if (!Grapple.bAttached)
	{
		return;
	}

	// Jumping lets go (the jump itself already happened this tick, so you get its height too).
	Grapple.TimeRemaining -= DeltaSeconds;
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector ToAnchor = Grapple.Anchor - Location;
	const float Distance = ToAnchor.Size();
	// Space, pressing the key again, or looking more than 65 degrees away from the hook lets go. Your speed is kept either way (the jump itself already happened this tick).
	const AController* Looker = CharacterOwner->GetController();
	const FVector LookDir = (Looker ? Looker->GetControlRotation() : CharacterOwner->GetActorRotation()).Vector();
	const bool bLookedAway = FVector::DotProduct(LookDir, ToAnchor.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(65.f));
	if (CharacterOwner->bPressedJump || bLookedAway || Grapple.TimeRemaining <= 0.f || Distance < GrappleReleaseDistance)
	{
		if (Grapple.bEnemy && Distance < GrappleReleaseDistance)
		{
			// You reached them: bounce off, away and mostly up, and the next dash homes (see HomingDegrees).
			ArmHoming();
			Velocity = -ToAnchor.GetSafeNormal2D() * GrappleBounceAway + FVector::UpVector * GrappleBounceUp;
			SetMovementMode(MOVE_Falling);
		}
		ReleaseGrapple();
		return;
	}

	// Line of sight to the hook: if the rope wraps behind geometry, it snaps.
	FHitResult Blocked;
	const FVector RopeEnd = Grapple.Anchor - ToAnchor.GetSafeNormal() * 20.f;
	if (GetWorld()->LineTraceSingleByObjectType(Blocked, Location, RopeEnd, WorldGeometry, IgnoreOwnerParams()))
	{
		ReleaseGrapple();
		return;
	}

	// The pull: a strong acceleration toward the hook, added on top of your current velocity. Because
	// it's an acceleration (not a fixed speed), sideways momentum turns into a swing, and letting go
	// at the right moment slingshots you. It stops adding speed above GrappleMaxSpeed.
	const float SpeedBefore = Velocity.Size();
	// 10% weaker pull, and the first half second 40% weaker again (Quinn 2026-12-13); full strength after that.
	const float Pull = GrapplePullAcceleration * 0.9f * (GrappleMaxDuration - Grapple.TimeRemaining < 0.5f ? 0.6f : 1.f);
	Velocity += ToAnchor.GetSafeNormal() * Pull * DeltaSeconds;
	Velocity = Velocity.GetClampedToMaxSize(FMath::Max(GrappleMaxSpeed * ChillScale(), SpeedBefore)); // Chill lowers the top speed the pull reaches

	// A pull from the ground lifts you off it (ground friction would fight the rope), and a pull
	// while wall running takes you off the wall (the wall run would flatten the pull onto the wall).
	if ((IsMovingOnGround() && ToAnchor.Z > 0.f) || IsWallRunning())
	{
		SetMovementMode(MOVE_Falling);
	}
}

// ---------------------------------------------------------------- debug

void UPressureMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if !UE_BUILD_SHIPPING
	if (CVarPressureMovementDebug.GetValueOnGameThread() > 0 && GEngine && CharacterOwner && CharacterOwner->IsLocallyControlled())
	{
		const TCHAR* Mode = IsSliding() ? TEXT("Slide") : IsWallRunning() ? TEXT("WallRun") : IsMantling() ? TEXT("Mantle")
			: IsOnMonkeyBar() ? TEXT("MonkeyBar") : nullptr;
		GEngine->AddOnScreenDebugMessage(-1, 0.f, FColor::Cyan, FString::Printf(
			TEXT("%s  speed %.0f  vZ %.0f  mode %s  jumps %d  dash %.1f/%d  slide %.1fs  grapple %s %.1fs"),
			*GetNameSafe(CharacterOwner), Velocity.Size2D(), Velocity.Z, Mode ? Mode : *GetMovementName(),
			CharacterOwner->JumpCurrentCount, GetDashCharges(), DashMaxCharges, IsSliding() ? SlideElapsed : 0.f,
			IsGrappling() ? TEXT("ON") : TEXT("off"), Grapple.CooldownRemaining));
	}
#endif
}

bool UPressureMovementComponent::CouldWallRunSoon(bool& bOutRight, float& OutFraction) const
{
	if (!IsFalling() || IsWallRunning() || !UpdatedComponent || Velocity.SizeSquared2D() < FMath::Square(MinWallRunSpeed)
		|| Velocity.Z < -MaxVerticalWallRunSpeed || IsNearFloor(MinWallRunHeight))
	{
		return false; // the same conditions TryWallRun needs, minus the wall being right there
	}
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector Right = UpdatedComponent->GetRightVector().GetSafeNormal2D();
	const float Latch = CapsuleRadius() * 2.f;
	const float Reach = Latch * PromptReachScale;
	bool bFound = false;
	float Best = Reach;
	for (const bool bRight : { true, false })
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start + (bRight ? Right : -Right) * Reach, WorldGeometry, IgnoreOwnerParams())
			&& FMath::Abs(Hit.ImpactNormal.Z) < MaxWallNormalZ && Hit.Distance < Best)
		{
			Best = Hit.Distance;
			bOutRight = bRight;
			bFound = true;
		}
	}
	OutFraction = WallPromptFraction(Best, Latch, Reach);
	return bFound;
}
