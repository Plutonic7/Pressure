// PRESSURE - the arm arsenal: switching, firing (server side hits), coin, axe, charges.
// UPressureArsenalComponent: the per-frame update of the arsenal (timers, poses, held attacks).

#include "PressureArsenalComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Weapons/PressureIceSubsystem.h"
#include "Weapons/PressureIce.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/PressureLoadout.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Weapons/PressureTarget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "PressureBodyMesh.h"
#include "PressureViewArms.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "PressureGameUserSettings.h"
#include "PressureHUD.h"
#include "PressureCameraManager.h"
#include "PressureShake.h"
#include "Weapons/PressureHandCannon.h"
#include "PressureTracer.h"
#include "Components/PointLightComponent.h"
#include "TimerManager.h"
#include "Weapons/PressureArsenalSockets.h"
#include "Weapons/PressureBlood.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureGreatsword.h"
#include "Weapons/PressureMeatHook.h"
#include "Weapons/PressureSawedOff.h"
#include "Weapons/PressureBoneDieActor.h"
#include "Weapons/PressureSniper.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Weapons/PressureProjectile.h"
#include "Weapons/PressureMelee.h"
#include "Weapons/PressureArsenalShared.h"

using PressureArsenalShared::CoinHover;

void UPressureArsenalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APressureCharacter* Owner = Character();
	if (!Owner)
	{
		return;
	}
	if (bScopeUp && (Switch.Weapon != EPressureWeapon::SniperRifle || Owner->IsDead()))
	{
		SetScope(false); // switched away or died: the scope comes down
	}
	UpdateGauntlets();
	// The camera normally picks up control rotation after skeletal animation. Use this frame's aim for the view attachments too.
	UCameraComponent* ViewCamera = Owner->GetFirstPersonCameraComponent();
	if (Owner->SeesFirstPerson() && ViewCamera->bUsePawnControlRotation)
	{
		ViewCamera->SetWorldRotation(Owner->GetViewRotation());
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Owner->HasAuthority() && Now >= RegenAt)
	{
		if (RegenAt > 0.f)
		{
			Charges.AddToAll();
			SendCharges();
		}
		RegenAt = Now + FPressureArsenalRules::ChargeRegenTime;
	}
	if (Now < HitStopUntil) { FireSwingStart += DeltaTime; } // a landed hit freezes the swing for a moment
	if (MuzzleLight && MuzzleLight->IsVisible())
	{
		const float FlashAge = (Now - MuzzleFlashStart) / FPressureShakeRules::MuzzleFlashTime;
		const UPressureGameUserSettings* FlashSettings = UPressureGameUserSettings::Get();
		if (FlashAge >= 1.f) { MuzzleLight->SetVisibility(false); }
		else { MuzzleLight->SetIntensity(9000.f * MuzzleStrength * (1.f - FlashAge) * (FlashSettings && FlashSettings->bReduceMotion ? 0.3f : 1.f)); } // Reduce motion: dimmer flashes
	}
	// V: how far out the punch is. The held weapon dips aside for it.
	const float Punch = Owner->IsDead() ? 0.f : FPressureMeleeRules::Reach(Now - MeleeStart);
	if (ViewBlock && Switch.Weapon < EPressureWeapon::Count)
	{
		const FPressureGrip Grip = FPressureArsenalRules::Grip(Switch.Weapon);
		const FVector Full = BlockScale;
		const float Alpha = GetSwitchAlpha();
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		const bool bCalm = Settings && Settings->bReduceMotion;
		const FVector ViewFull = Full * FPressureArsenalRules::ViewScale(Switch.Weapon);
		const FVector ViewSize = bCalm ? ViewFull * Alpha : ViewFull;
		// This weapon's own pullout (or, with Reduce motion, the old quick grow); other players see the grow.
		const FPressureArsenalRules::FPulloutPose Pose = FPressureArsenalRules::PulloutPose(Switch.Weapon, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f));
		// ...and the motion of the last shot (a flail for the whip, a thrust for the greatsword, a small kick for guns).
		float SwingAlpha = (Now - FireSwingStart) / FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant);
		if (bWhirling && Switch.Weapon == EPressureWeapon::Greatsword && FireVariant == FPressureGreatswordRules::WhirlwindMove)
		{
			SwingAlpha = FPressureGreatswordRules::WhirlwindPoseAlpha(SwingAlpha); // keep turning while it lasts
		}
		FPressureArsenalRules::FPulloutPose Swing = FPressureArsenalRules::FireSwingPose(Switch.Weapon, SwingAlpha, FireVariant);
		const bool bFists = Switch.Weapon == EPressureWeapon::Gauntlets; // one on each hand
		if (bFists)
		{
			const float Charge = GetGauntletCharge();
			Swing.Offset += FVector(-14.f, 4.f, -3.f) * Charge; // drawn back for the ram
			Swing.Rotation = FPressureArsenalRules::GauntletTurn(Swing.Offset);
			SetGauntletGlow(Charge);
		}
		// A left-handed weapon sits on the left and its motion is mirrored.
		const int32 Hand = FPressureArsenalRules::Hand(Switch.Weapon);
		const float Side = Hand < 0 ? -1.f : 1.f;
		const int32 PunchHand = Hand < 0 ? 1 : 0; // the hand the weapon is not in; a two-handed weapon lets go with the left
		const FPressureArsenalRules::FPulloutPose Held = FPressureArsenalRules::HeldPose(Switch.Weapon);
		// Melee swings are blown up, anime style: the weapon travels far and fast.
		const float Big = Switch.Weapon == EPressureWeapon::ChainWhip ? 0.25f : Switch.Weapon == EPressureWeapon::Axe ? 1.6f : Switch.Weapon == EPressureWeapon::Greatsword ? 1.3f : 1.f;
		// F inspect: cosmetic, on every screen; ends at once on a shot or a switch (CancelInspect).
		const float InspectAge = (Now - InspectStart) / FPressureArsenalRules::InspectTime;
		const FPressureArsenalRules::FInspectPose Insp = InspectWeapon == Switch.Weapon && !Owner->IsDead() && InspectAge >= 0.f && InspectAge < 1.f
			? FPressureArsenalRules::InspectPose(Switch.Weapon, InspectAge) : FPressureArsenalRules::FInspectPose();
		// A melee swing that struck a wall rebounds: the weapon kicks back toward you and its tip comes up, then settles.
		const float WallAge = (Now - WallKickStart) / 0.28f;
		const float Kick = WallAge >= 0.f && WallAge < 1.f ? FMath::Sin(WallAge * PI) * (1.f - WallAge) * 2.f : 0.f;
		// Sway, bob and the landing dip (2026-12-17): your own weapon only, screen-space (not mirrored for the left hand).
		FVector FeelOffset = FVector::ZeroVector;
		FRotator FeelTurn = FRotator::ZeroRotator;
		if (Owner->IsLocallyControlled())
		{
			const FRotator Look = Owner->GetControlRotation();
			const FRotator Rate = bFeelStarted && DeltaTime > 0.f ? (Look - LastLook).GetNormalized() * (1.f / DeltaTime) : FRotator::ZeroRotator;
			LastLook = Look;
			bFeelStarted = true;
			const UPressureMovementComponent* Move = Owner->GetPressureMovement();
			const bool bFalling = Move->IsFalling();
			float Landed = 0.f;
			if (bFalling)
			{
				FallSpeed = FMath::Max(0.f, -Owner->GetVelocity().Z);
			}
			else if (bWasFalling)
			{
				Landed = FallSpeed;
				APressureCameraManager::ShakePawn(Owner, FPressureShakeRules::LandTrauma(FallSpeed), 1.f, 0.5f); // only a long drop shakes
				APressureCameraManager::LandPawn(Owner, FallSpeed);
			}
			bWasFalling = bFalling;
			Feel.Step(DeltaTime, Rate, Owner->GetVelocity().Size2D(), Move->IsMovingOnGround() && !Move->IsSliding(), Landed);
			if (!bCalm)
			{
				FeelOffset = Feel.Offset();
				FeelTurn = Feel.Rotation();
			}
		}
		const float Stow = bCalm ? 0.f : 0.3f * Punch;
		const FVector Moved = Held.Offset + (bCalm ? FVector::ZeroVector : Pose.Offset + Swing.Offset * Big) + FVector(-4.f, 12.f, -34.f) * Stow + Insp.Offset + FVector(-12.f, 0.f, 2.f) * Kick;
		ViewBlock->SetRelativeLocation(FVector(55.f, Hand == 0 ? 12.f : 24.f * Side, Hand == 0 ? -21.f : -15.f) + FVector(Moved.X, Moved.Y * Side, Moved.Z) + FeelOffset);
		const FRotator InView = FRotator(Held.Rotation.Pitch - 28.f * Stow, Held.Rotation.Yaw * Side, Held.Rotation.Roll * Side)
			+ (bCalm ? FRotator::ZeroRotator : FRotator(Pose.Rotation.Pitch + Swing.Rotation.Pitch * Big, (Pose.Rotation.Yaw + Swing.Rotation.Yaw * Big) * Side, (Pose.Rotation.Roll + Swing.Rotation.Roll * Big) * Side))
			+ FRotator(Insp.Rotation.Pitch, Insp.Rotation.Yaw * Side, Insp.Rotation.Roll * Side) + FRotator(14.f * Kick, 0.f, 0.f);
		ViewBlock->SetRelativeRotation(InView + FeelTurn);
		if (const float Tilt = FPressureArsenalRules::HeldTilt(Switch.Weapon); Tilt != 0.f) // lean the blade out over the edge of the screen
		{
			ViewBlock->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Tilt * Side)) * ViewBlock->GetRelativeRotation().Quaternion());
		}
		// Held by its handle: the weapon sits so its grip, not its origin, is where the hand rests in view, so the fist stays on
		// screen and the weapon hangs from it.
		if (Switch.Weapon != EPressureWeapon::ChainWhip) // the kusarigama keeps its own tuned framing
		{
			ViewBlock->AddRelativeLocation(-ViewBlock->GetRelativeRotation().RotateVector(Grip.Point * ViewSize));
		}
		// The left gauntlet: the right one's place mirrored, with its own part of each move. V punches with it.
		FVector LeftMotion = FVector::ZeroVector;
		if (bFists && LeftView)
		{
			FRotator LeftTurn = FRotator::ZeroRotator;
			if (!bCalm)
			{
				const FPressureArsenalRules::FPulloutPose Part = FPressureArsenalRules::FireSwingPose(Switch.Weapon, SwingAlpha, FPressureArsenalRules::GauntletLeftPart(FireVariant));
				LeftMotion = Pose.Offset + Part.Offset;
				const FRotator Turn = FPressureArsenalRules::GauntletTurn(Part.Offset);
				LeftTurn = FRotator(Pose.Rotation.Pitch + Turn.Pitch, -Pose.Rotation.Yaw - Turn.Yaw, -Pose.Rotation.Roll);
			}
			const FVector Rest = FVector(55.f + LeftMotion.X, -24.f - LeftMotion.Y, -15.f + LeftMotion.Z - 20.f * Insp.Lift) + FeelOffset;
			const FVector Fist = FMath::Lerp(Rest, FPressureMeleeRules::ViewStrike(-1.f), Punch);
			LeftView->SetRelativeLocation(Fist);
			LeftView->SetRelativeRotation(LeftTurn + FeelTurn + FPressureArsenalRules::GauntletTurn(Fist - Rest));
			LeftView->SetRelativeScale3D(ViewSize);
		}
		// The coin lies flat on the curled index finger (the model's face is its Y axis, so it is rolled flat). A click flicks it
		// up, tumbling, and it drops back onto the finger: only the coin moves, the hand stays where it rests. Shot out of the air,
		// it is gone until it would have landed.
		const bool bCoin = Switch.Weapon == EPressureWeapon::Coin;
		const bool bCoinAir = bCoin && Now < CoinTossEnd;
		const bool bCoinHidden = bCoinAir && bCoinGone;
		const FPressureArsenalRules::FPulloutPose Toss = FPressureArsenalRules::CoinToss(bCoinAir ? 1.f - (CoinTossEnd - Now) / CoinHover : 0.f, Side);
		const FQuat CoinFlat = FRotator(0.f, 0.f, 90.f).Quaternion();
		const float ThumbLift = bCoinAir ? FPressureArsenalRules::CoinThumbLift(CoinHover - (CoinTossEnd - Now)) : 0.f; // the thumb that flicked it
		// F inspect: where the free hand takes hold of the weapon as it comes in (none: it stays down, or tosses the kusarigama's ball).
		const FPressureGrip FreeGrip = FPressureArsenalRules::InspectGrip(Switch.Weapon);
		const bool bFreeGrip = Hand != 0 && Insp.Hand > 0.01f && FreeGrip.HalfDepth > 0.f;
		FVector CoinHand = FVector::ZeroVector; // view: where the fist sits under the coin, beside the camera
		if (bCoin)
		{
			CoinHand = ViewBlock->GetRelativeLocation();
			ViewBlock->AddRelativeLocation(Toss.Offset);
			ViewBlock->SetRelativeRotation(ViewBlock->GetRelativeRotation().Quaternion() * Toss.Rotation.Quaternion() * CoinFlat);
		}
		// Others see the same weapon in the hand, pointing where the player aims, with the arm posed to hold it.
		const FQuat Aim = Owner->GetBaseAimRotation().Quaternion();
		// Blades swap the first-person framing for how a blade is really held (FPressureArsenalRules::BodyHold); the pullout,
		// swing and inspect motion stay, turned in the aim, then the hold.
		const FRotator BladeHold = FPressureArsenalRules::BodyHold(Switch.Weapon);
		const FRotator BodyInView = BladeHold.IsZero() ? InView : InView - FRotator(Held.Rotation.Pitch, Held.Rotation.Yaw * Side, Held.Rotation.Roll * Side);
		// A blade keeps its guard as the player looks up or down: only a third of the aim pitch turns it, where a gun follows the aim.
		const FRotator AimFull = Owner->GetBaseAimRotation();
		const float BladePitchShare = BladeHold.IsZero() ? 1.f : 0.3f;
		const FQuat BodyAim = BladeHold.IsZero() ? Aim : FRotator(FRotator::NormalizeAxis(AimFull.Pitch) * BladePitchShare, AimFull.Yaw, 0.f).Quaternion();
		BodyBlock->SetWorldRotation(BodyAim * BodyInView.Quaternion() * FRotator(BladeHold.Pitch, BladeHold.Yaw * Side, BladeHold.Roll * Side).Quaternion());
		// Set the scale before placing either hand, including during the draw.
		ViewBlock->SetRelativeScale3D(ViewSize);
		BodyBlock->SetWorldScale3D((Switch.Weapon == EPressureWeapon::ChainWhip ? FVector::OneVector : Full) * (bCoin ? 1.25f : 1.f) /* the coin 2.5x its old 0.5, as in your own view (2026-12-19) */ * Alpha);
		const bool bOnArm = Switch.Weapon == EPressureWeapon::RocketArm || Switch.Weapon == EPressureWeapon::FlameArm;
		float SpinDegrees = 0.f;
		const bool bSpinning = GetWhirlwindSpin(SpinDegrees) && !Owner->IsDead();
		const FQuat SpinFacing = FRotator(0.f, AimFull.Yaw + SpinDegrees, 0.f).Quaternion();
		FVector LeftFist = FVector::ZeroVector; // the left gauntlet, when the pair is worn
		FVector BodyFist = FVector::ZeroVector; // where the body's holding fist closes (zero: an arm-mounted weapon, no reach)
		if (!bOnArm)
		{
			USkeletalMeshComponent* Mesh = Owner->GetMesh();
			const FName ShoulderBone = Hand < 0 ? TEXT("upperarm_l") : TEXT("upperarm_r");
			if (Mesh->GetBoneIndex(ShoulderBone) != INDEX_NONE)
			{
				// The weapon is placed first, from the holding shoulder along the aim, and the hands are then locked to it (2026-12-18), so
				// the grip does not slide as the player looks around. It comes up from the hip pocket through the pullout; swings move it.
				const FRotator AimRot = Owner->GetBaseAimRotation();
				const float Pitch = FMath::Clamp(FRotator::NormalizeAxis(AimRot.Pitch), -60.f, 60.f);
				const FQuat Lean = FRotator(Pitch * FMath::Min(0.85f, BladePitchShare), AimRot.Yaw, 0.f).Quaternion();
				const FQuat Facing = FRotator(0.f, AimRot.Yaw, 0.f).Quaternion();
				const FVector Shoulder = Mesh->GetBoneLocation(ShoulderBone);
				const FVector HoldAt = FPressureArsenalRules::BodyHoldAt(Switch.Weapon);
				const FVector Motion = bCalm ? FVector::ZeroVector : (Pose.Offset + Swing.Offset * Big) * 0.5f + FVector(0.f, 0.f, 12.f * Insp.Lift);
				const FVector Held3P = Shoulder + Lean.RotateVector(FVector(HoldAt.X + Motion.X, (HoldAt.Y + Motion.Y) * Side, HoldAt.Z + Motion.Z));
				const FVector Pocket = Shoulder + Facing.RotateVector(FVector(4.f, 6.f * Side, -52.f));
				BodyFist = FMath::Lerp(Pocket, Held3P, FMath::SmoothStep(0.25f, 1.f, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f)));
				BodyBlock->SetWorldLocation(BodyFist - BodyBlock->GetComponentTransform().TransformVector(Grip.Point));
				if (bFists)
				{
					// Each cuff lies along its forearm (last frame's elbow), so the fist and the arm stay one line.
					auto Along = [&](const TCHAR* Elbow, const FVector& Fist)
					{
						const FVector Arm = Mesh->GetBoneIndex(Elbow) != INDEX_NONE ? (Fist - Mesh->GetBoneLocation(Elbow)).GetSafeNormal() : FVector::ZeroVector;
						return Arm.IsNearlyZero() ? Aim : FRotationMatrix::MakeFromXZ(Arm, FVector::UpVector).ToQuat();
					};
					BodyBlock->SetWorldRotation(Along(TEXT("lowerarm_r"), BodyFist));
					if (LeftBody && Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
					{
						const FVector LeftShoulder = Mesh->GetBoneLocation(TEXT("upperarm_l"));
						const FVector LeftHold = FMath::Lerp(FVector(HoldAt.X + LeftMotion.X * 0.5f, -HoldAt.Y - LeftMotion.Y * 0.5f, HoldAt.Z + LeftMotion.Z * 0.5f), FPressureMeleeRules::BodyStrike(-1.f), Punch);
						const FVector LeftPocket = LeftShoulder + Facing.RotateVector(FVector(4.f, -6.f, -52.f));
						LeftFist = FMath::Lerp(LeftPocket, LeftShoulder + Lean.RotateVector(LeftHold), FMath::SmoothStep(0.25f, 1.f, FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f)));
						LeftBody->SetWorldLocationAndRotation(LeftFist, Along(TEXT("lowerarm_l"), LeftFist));
						LeftBody->SetWorldScale3D(Full * Alpha);
					}
				}
				if (bSpinning) // the whirlwind: held out level in both hands, turning with the body, the blade trailing behind the turn
				{
					BodyFist = Shoulder + SpinFacing.RotateVector(FVector(42.f, -20.f, -12.f));
					BodyBlock->SetWorldRotation(SpinFacing * FRotator(2.f, -35.f, 90.f).Quaternion());
					BodyBlock->SetWorldLocation(BodyFist - BodyBlock->GetComponentTransform().TransformVector(Grip.Point));
					// The trail: two arcs, off the blade's tip and its middle, in equal steps round the turn so it is as round at 30 fps as at 200.
					constexpr float TrailStep = 24.f;
					const FVector Here = Owner->GetActorLocation();
					const FTransform Blade = BodyBlock->GetComponentTransform();
					const float Length = BodyBlock->GetStaticMesh() ? BodyBlock->GetStaticMesh()->GetBoundingBox().Max.X : 100.f;
					const float First = TrailDegrees;
					while (GetNetMode() != NM_DedicatedServer && TrailDegrees + TrailStep <= SpinDegrees)
					{
						for (const float Along : { 1.f, 0.6f })
						{
							const FVector Out = Blade.TransformPosition(FVector(Length * Along, 0.f, 0.f)) - Here;
							auto At = [&](float Degrees)
							{
								return FMath::Lerp(TrailFrom, Here, (Degrees - First) / (SpinDegrees - First)) + FRotator(0.f, Degrees - SpinDegrees, 0.f).RotateVector(Out);
							};
							APressureTracer::Spawn(GetWorld(), At(TrailDegrees), At(TrailDegrees + TrailStep), FLinearColor(1.f, 0.12f, 0.08f), Along == 1.f ? 7.f : 3.f, 0.22f);
						}
						TrailDegrees += TrailStep;
					}
					if (TrailDegrees > First) { TrailFrom = FMath::Lerp(TrailFrom, Here, (TrailDegrees - First) / (SpinDegrees - First)); }
				}
				if (bCoin) // on the finger, above the fist, and tossed from there
				{
					BodyBlock->SetWorldLocation(BodyFist + Aim.RotateVector(FVector(0.f, 0.f, FPressureArsenalRules::CoinSeat) + Toss.Offset * 1.5f));
					BodyBlock->SetWorldRotation(Aim * InView.Quaternion() * Toss.Rotation.Quaternion() * CoinFlat);
				}
			}
		}
		if (BodyModule) { BodyModule->SetWorldRotation(Aim * InView.Quaternion()); }
		if (UPressureBodyMesh* BodyMesh = Cast<UPressureBodyMesh>(Owner->GetMesh()))
		{
			BodyMesh->HoldHand = Owner->IsDead() ? UPressureBodyMesh::NoHold : bFists ? 0 : Hand;
			BodyMesh->AimPitch = FRotator::NormalizeAxis(Owner->GetBaseAimRotation().Pitch);
			// Blades are held up at the shoulder (vom Tag); the upright sickle lower, so the chain hand on its coil stays at the chest.
			const float HoldLift = Switch.Weapon == EPressureWeapon::ChainWhip ? -25.f : FPressureArsenalRules::BodyHold(Switch.Weapon).IsZero() ? 0.f : 15.f;
			BodyMesh->Lift = 25.f * Insp.Lift + HoldLift;
			BodyMesh->Draw = FMath::Clamp((Now - Switch.StartTime) / FPressureArsenalRules::PulloutTime, 0.f, 1.f); // same clock as the first-person pullout
			BodyMesh->OffReach = Insp.Hand;
			BodyMesh->Release();
			if (bOnArm && !Owner->IsDead()) { BodyMesh->SleeveAxis[1] = BodyBlock->GetForwardVector(); }
			// The hands are locked to the weapon (placed above from the shoulder), turned to its handle; the elbows bend down and out
			// in the aim, so neither the grip nor the arm moves as the player looks around.
			const FRotator AimNow = Owner->GetBaseAimRotation();
			const FQuat Elbows = bSpinning ? SpinFacing : FRotator(FMath::Clamp(FRotator::NormalizeAxis(AimNow.Pitch), -60.f, 60.f) * 0.85f, AimNow.Yaw, 0.f).Quaternion();
			if (!BodyFist.IsZero() && !Owner->IsDead())
			{
				const int32 HoldSide = Hand < 0 ? 0 : 1;
				if (bFists)
				{
					BodyMesh->SleeveAxis[1] = BodyBlock->GetForwardVector();
					if (LeftBody && !LeftFist.IsZero())
					{
						BodyMesh->SleeveAxis[0] = LeftBody->GetForwardVector();
						BodyMesh->Reach(0, LeftFist);
						BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
					}
				}
				BodyMesh->ReachGrip(HoldSide, bCoin ? FTransform(Aim, BodyFist) : BodyBlock->GetComponentTransform(), Grip);
				BodyMesh->SetFlick(HoldSide, bCoin, ThumbLift);
				BodyMesh->SetPole(HoldSide, Elbows.RotateVector(FVector(-0.3f, HoldSide == 1 ? 0.9f : -0.9f, -1.f)));
				// Two hands stay on through an inspect too; the kusarigama's left hand leaves its coil to toss the ball.
				if (Hand == 0 || (Switch.Weapon == EPressureWeapon::ChainWhip && Insp.Hand <= 0.01f))
				{
					BodyMesh->ReachGrip(0, BodyBlock->GetComponentTransform(), FPressureArsenalRules::SupportGrip(Switch.Weapon));
					BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
				}
				else if (Switch.Weapon == EPressureWeapon::ChainWhip && Insp.Hand > 0.01f && Owner->GetMesh()->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
				{
					// The ball toss others see: the left hand palm up in front of the chest, opening and closing on the ball.
					const FQuat Yaw = FRotator(0.f, AimNow.Yaw, 0.f).Quaternion();
					const FVector At = Owner->GetMesh()->GetBoneLocation(TEXT("upperarm_l")) + Yaw.RotateVector(FPressureArsenalRules::KusaBodyBallHand() + FVector(0.f, 0.f, Insp.HandOffset.Z));
					BodyMesh->ReachGrip(0, FTransform(Yaw, At), FPressureArsenalRules::KusaBallHand(), Insp.Hand);
					BodyMesh->SetCurl(0, FPressureArsenalRules::KusaBallCurl(Insp.HandClosed));
					BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
				}
				else if (bFreeGrip)
				{
					BodyMesh->ReachGrip(1 - HoldSide, BodyBlock->GetComponentTransform(), FreeGrip, Insp.Hand);
					BodyMesh->SetPole(1 - HoldSide, Elbows.RotateVector(FVector(-0.3f, HoldSide == 1 ? -0.9f : 0.9f, -1.f)));
				}
			}
			else if (bOnArm && bFreeGrip && !Owner->IsDead())
			{
				BodyMesh->ReachGrip(0, BodyBlock->GetComponentTransform(), FreeGrip, Insp.Hand);
				BodyMesh->SetPole(0, Elbows.RotateVector(FVector(-0.3f, -0.9f, -1.f)));
			}
			const FName Shoulder = PunchHand == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r");
			if (Punch > 0.f && !bFists && Owner->GetMesh()->GetBoneIndex(Shoulder) != INDEX_NONE)
			{
				// From the weapon's support grip, or from wherever the animation has the free hand (the grip's blend), out along the aim.
				const FVector Strike = Owner->GetMesh()->GetBoneLocation(Shoulder) + Elbows.RotateVector(FPressureMeleeRules::BodyStrike(-Side));
				const FVector From = BodyBlock->GetComponentTransform().TransformPosition(FPressureArsenalRules::SupportGrip(Switch.Weapon).Point);
				BodyMesh->ReachGrip(PunchHand, FTransform(Elbows, Hand == 0 ? FMath::Lerp(From, Strike, Punch) : Strike), FPressureMeleeRules::Fist(-Side), Hand == 0 ? 1.f : Punch);
				BodyMesh->SetCurl(PunchHand, FPressureMeleeRules::FistCurl);
				BodyMesh->SetPole(PunchHand, Elbows.RotateVector(FVector(-0.3f, -0.9f * Side, -1.f)));
			}
		}
		// The free hand (left, or right for the left-handed knives) and the kusarigama ball.
		if (InspectHand && InspectBall && BodyBall)
		{
			const FVector HandAt = FMath::Lerp(FVector(30.f, -40.f, -70.f), FPressureArsenalRules::InspectHandRest() + Insp.HandOffset, Insp.Hand);
			InspectHand->SetRelativeLocationAndRotation(FVector(HandAt.X, HandAt.Y * Side, HandAt.Z), FRotator(10.f, 30.f * Side, 0.f)); // forearm trailing back, fist toward the weapon
			InspectHand->SetRelativeScale3D(FVector(1.f, Side, 1.f) * 0.28f); // a glove at the size it is drawn with; mirrored for a right hand
			InspectHand->SetHiddenInGame(!Owner->SeesFirstPerson() || Insp.Hand <= 0.01f);
			const bool bBall = Insp.Ball >= 0.f && Insp.Hand > 0.01f;
			InspectBall->SetRelativeLocation(FVector(HandAt.X, HandAt.Y * Side, HandAt.Z + Insp.Ball - FPressureArsenalRules::InspectBallSeat)); // in the fist at rest, thrown up out of it and caught
			InspectBall->SetHiddenInGame(!Owner->SeesFirstPerson() || !bBall);
			const FName FreeHand = Side < 0.f ? TEXT("hand_r") : TEXT("hand_l");
			if (bBall && Owner->GetMesh()->GetBoneIndex(FreeHand) != INDEX_NONE)
			{
				// On the palm (the ball hand's grip point, above), tossed from there.
				const FQuat Yaw = FRotator(0.f, Owner->GetBaseAimRotation().Yaw, 0.f).Quaternion();
				const FVector Palm = Owner->GetMesh()->GetBoneLocation(TEXT("upperarm_l")) + Yaw.RotateVector(FPressureArsenalRules::KusaBodyBallHand() + FVector(0.f, 0.f, Insp.HandOffset.Z));
				BodyBall->SetWorldLocation(Palm + FVector(0.f, 0.f, 1.6f * (Insp.Ball - FPressureArsenalRules::InspectBallSeat)));
			}
			BodyBall->SetHiddenInGame(!bBall);
		}
		// Mantling in your own view: both hands are on the ledge, so the weapon is put away until the clip ends.
		ViewBlock->SetHiddenInGame(Owner->IsDead() || !Owner->SeesFirstPerson() || bCoinHidden || Owner->IsMantleArmsPlaying());
		if (LeftView && LeftBody)
		{
			LeftView->SetHiddenInGame(!bFists || ViewBlock->bHiddenInGame);
			LeftBody->SetHiddenInGame(!bFists || Owner->IsBodyMantling());
		}
		BodyBlock->SetHiddenInGame(bCoinHidden || Owner->IsBodyMantling()); // the body mantles with both hands too, on every screen
		if (UPressureViewArms* Arms = Cast<UPressureViewArms>(Owner->GetFirstPersonMesh()))
		{
			Arms->Release();
			const bool bView = !ViewBlock->bHiddenInGame || bCoinHidden; // a shot coin is gone, not the hand
			Arms->SetHolding(bView);
			if (bView)
			{
				const int32 Hold = Hand < 0 ? 0 : 1;
				const FTransform& BlockToWorld = ViewBlock->GetComponentTransform();
				const FTransform& Camera = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
				Arms->FollowCamera(Camera);
				Arms->SetPole(1, Camera.GetRotation().RotateVector(FVector(-0.2f, 0.7f, -1.f)));
				Arms->SetPole(0, Camera.GetRotation().RotateVector(FVector(-0.2f, -0.7f, -1.f)));
				// Behind the gauntlets, not below them, or the arm hangs in the bottom of the open cuff.
				Arms->ViewShoulder = bFists ? FVector(9.f, 24.f, -14.f) : GetDefault<UPressureViewArms>()->ViewShoulder;
				if (bFists)
				{
					Arms->SleeveAxis[1] = ViewBlock->GetForwardVector();
					Arms->SleeveAxis[0] = LeftView->GetForwardVector();
					Arms->Reach(1, BlockToWorld.TransformPosition(FVector(13, 0, 0))); // well in, so the arm is straight in the cuff
					Arms->Reach(0, LeftView->GetComponentTransform().TransformPosition(FVector(13, 0, 0)));
				}
				else if (bOnArm)
				{
					Arms->SleeveAxis[1] = ViewBlock->GetForwardVector();
					Arms->Reach(1, BlockToWorld.TransformPosition(FVector(13, 0, 0)));
				}
				else
				{
					const FTransform CoinRest(Camera.GetRotation(), Camera.TransformPosition(CoinHand - FVector(0, 0, FPressureArsenalRules::CoinSeat * Arms->HandScale)));
					Arms->ReachGrip(Hold, bCoin ? CoinRest : BlockToWorld, Grip);
					Arms->SetFlick(Hold, bCoin, ThumbLift);
				}
				if (Hand == 0 || (Switch.Weapon == EPressureWeapon::ChainWhip && InspectHand->bHiddenInGame))
				{
					Arms->ReachGrip(0, BlockToWorld, FPressureArsenalRules::SupportGrip(Switch.Weapon));
				}
				else if (bFreeGrip) { Arms->ReachGrip(1 - Hold, BlockToWorld, FreeGrip, Insp.Hand); }
				else if (!InspectHand->bHiddenInGame) // the kusarigama's ball toss: palm up under the ball, opening and closing on it
				{
					Arms->ReachGrip(1 - Hold, FTransform(Camera.GetRotation(), InspectHand->GetComponentLocation()), FPressureArsenalRules::KusaBallHand(), Insp.Hand);
					Arms->SetCurl(1 - Hold, FPressureArsenalRules::KusaBallCurl(Insp.HandClosed));
				}
				if (Punch > 0.f && !bFists)
				{
					const FVector From = Hand == 0 ? BlockToWorld.TransformPosition(FPressureArsenalRules::SupportGrip(Switch.Weapon).Point) : Camera.TransformPosition(FPressureMeleeRules::ViewRest(-Side));
					const FVector Strike = Camera.TransformPosition(FPressureMeleeRules::ViewStrike(-Side));
					Arms->ReachGrip(PunchHand, FTransform(Camera.GetRotation(), FMath::Lerp(From, Strike, Punch)), FPressureMeleeRules::Fist(-Side));
					Arms->SetCurl(PunchHand, FPressureMeleeRules::FistCurl);
				}
			}
		}
		const float SwingAge = Now - FireSwingStart;
		const bool bBladeWeapon = Switch.Weapon == EPressureWeapon::Greatsword || Switch.Weapon == EPressureWeapon::Axe || Switch.Weapon == EPressureWeapon::TrickCleaver;
		// The greatsword trails only its two swings: on the stab's straight thrust the ribbon filled the screen, and in the
		// whirlwind you watch from behind (seen in play, 2026-12-21).
		const bool bTrailMove = Switch.Weapon != EPressureWeapon::Greatsword || FireVariant < FPressureGreatswordRules::StabMove;
		if (bBladeWeapon && bTrailMove && Owner->SeesFirstPerson() && SwingAge >= 0.f && SwingAge < FPressureArsenalRules::FireSwingTime(Switch.Weapon, FireVariant))
		{
			SampleBlade(ViewBlock, Switch.Weapon, Now);
		}
	}
	for (int32 i = BladeTrail.Num() - 1; i >= 0; --i)
	{
		if (Now - BladeTrail[i].Time > 0.5f) { BladeTrail.RemoveAt(0, i + 1); break; }
	}
	// The kusarigama: on a click the sickle flies out along your aim (up to 5 m, or the first wall) on its chain and comes back. Your hand keeps the handle.
	if (SickleView && ChainView)
	{
		using R = FPressureArsenalRules;
		const float A = (Now - FireSwingStart) / R::FireSwingTime(EPressureWeapon::ChainWhip, FireVariant);
		// F inspect: the tossed "ball" is the weapon's own sickle head, still on its chain, not a stand-in sphere.
		const float InspAge = (Now - InspectStart) / R::InspectTime;
		const bool bInsp = Switch.Weapon == EPressureWeapon::ChainWhip && InspectWeapon == Switch.Weapon && Owner->SeesFirstPerson() && !Owner->IsDead()
			&& InspAge >= 0.f && InspAge < 1.f && InspectBall && !InspectBall->bHiddenInGame;
		const bool bThrow = bInsp || (Switch.Weapon == EPressureWeapon::ChainWhip && Owner->SeesFirstPerson() && !Owner->IsDead() && A >= 0.f && A < 1.f);
		// At rest in your own view the kusarigama is held like the real weapon (2026-12-17): the sickle upright in the right fist, its
		// blade on top pointing forward, and the chain running from the butt of the handle down to the left hand held low, the weight
		// hanging under it. The full model's coil sits beside the blade, so this pose is put together from the separate handle,
		// sickle head, chain links and ball the throw uses. A click goes straight into the throw.
		const bool bRest = Switch.Weapon == EPressureWeapon::ChainWhip && Owner->SeesFirstPerson() && !Owner->IsDead() && !bThrow
			&& !(InspectWeapon == Switch.Weapon && InspAge >= 0.f && InspAge < 1.f);
		const bool bHandleOnly = bThrow || bRest;
		if (bHandleOnly != bKusaThrown)
		{
			bKusaThrown = bHandleOnly;
			if (UStaticMesh* Mesh = bHandleOnly ? HandleMesh.Get() : FullKusaMesh.Get(); Mesh && (bHandleOnly || Switch.Weapon == EPressureWeapon::ChainWhip)) { ViewBlock->SetStaticMesh(Mesh); }
		}
		if (bRest != bKusaRestLook) // the sickle glows gold only in flight
		{
			bKusaRestLook = bRest;
			if (bRest) { SickleView->EmptyOverrideMaterials(); }
			else if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Weapons/Materials/MI_Weapon_GoldGlow")))
			{
				for (int32 i = 0; i < SickleView->GetNumMaterials(); ++i) { SickleView->SetMaterial(i, Glow); }
			}
		}
		SickleView->SetHiddenInGame(!((bThrow && !bInsp) || bRest)); // an inspect tosses the black ball, not the sickle
		ChainView->SetHiddenInGame(!bHandleOnly);
		ChainGold->SetHiddenInGame(!bHandleOnly);
		if (bRest)
		{
			// The view block was framed for the whole model; keep its sway, pullout and kick (its offset from that framing) and
			// stand it up from there: handle near upright, the sickle's blade forward and turned a little in so its curve shows.
			const FVector Base = FVector(55.f, 20.f, -18.f); // where the framing above puts the kusarigama at rest
			const FVector Fist = R::KusaRestFist() + (ViewBlock->GetRelativeLocation() - Base);
			const FQuat Q = ViewBlock->GetRelativeRotation().Quaternion() * R::KusaRestTurn().Quaternion();
			const FVector S = ViewBlock->GetRelativeScale3D();
			const FVector Origin = Fist - Q.RotateVector(R::Grip(EPressureWeapon::ChainWhip).Point * S);
			ViewBlock->SetRelativeLocationAndRotation(Origin, Q);
			SickleView->SetRelativeLocationAndRotation(Origin + Q.RotateVector(R::KusaSickleSeat() * S), Q);
			SickleView->SetRelativeScale3D(S);
			// The chain: from the pommel, sagging, to the left fist; then hanging straight down to the ball.
			const FVector Pommel = Origin + Q.RotateVector(R::KusaPommel() * S);
			const FVector Left = R::KusaRestChainHand() + (Fist - R::KusaRestFist()) * 0.5f; // the left hand follows the sway at half strength
			const FVector Ball = Left - FVector(0.f, 0.f, R::KusaRestHang);
			TArray<FTransform> Chain, Gold;
			int32 N = 0;
			auto Run = [&](const FVector& From, const FVector& To, float Sag)
			{
				const float Len = (To - From).Size() + (Sag > 0.f ? 2.667f * Sag * Sag / FMath::Max((To - From).Size(), 1.f) : 0.f);
				const int32 Links = FMath::Clamp(FMath::CeilToInt(Len / (4.f * S.X)), 1, 60);
				auto On = [&](float T) { return FMath::Lerp(From, To, T) - FVector::UpVector * Sag * 4.f * T * (1.f - T); };
				for (int32 i = 0; i < Links; ++i, ++N)
				{
					const float T = (i + 0.5f) / Links;
					const FVector Along = (On(T + 0.5f / Links) - On(T - 0.5f / Links)).GetSafeNormal();
					(N % 4 == 3 ? Gold : Chain).Add(FTransform(FRotationMatrix::MakeFromX(Along).ToQuat() * FQuat(FVector::XAxisVector, (N % 2) * HALF_PI), On(T), S));
				}
			};
			Run(Pommel, Left, 5.f);
			Run(Left, Ball + FVector(0.f, 0.f, 6.f * S.Z), 0.f);
			ChainView->ClearInstances();
			ChainView->AddInstances(Chain, false);
			ChainGold->ClearInstances();
			ChainGold->AddInstances(Gold, false);
			if (InspectBall)
			{
				InspectBall->SetRelativeLocation(Ball);
				InspectBall->SetHiddenInGame(false);
			}
			if (UPressureViewArms* Arms = Cast<UPressureViewArms>(Owner->GetFirstPersonMesh()))
			{
				const FTransform CamToWorld = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
				Arms->ReachGrip(1, ViewBlock->GetComponentTransform(), R::Grip(EPressureWeapon::ChainWhip));
				if (Punch <= 0.f) { Arms->ReachGrip(0, CamToWorld, {Left, {1, 0, 0}, {0, 0, -1}, 1.f, 1.f}); }
			}
		}
		if (bThrow)
		{
			const float Out = FMath::SmoothStep(0.f, 1.f, A / 0.45f);
			const float Back = FMath::SmoothStep(0.f, 1.f, (A - 0.55f) / 0.45f);
			const float E = A < 0.5f ? Out : 1.f - Back;
			// The chain comes off the coil the left hand holds (the model's own coil of links): a throw pulls links off it, never all of them.
			const FTransform BlockToWorld = ViewBlock->GetComponentTransform(), CamToWorld = Owner->GetFirstPersonCameraComponent()->GetComponentTransform();
			auto ToCam = [&](const FVector& P) { return CamToWorld.InverseTransformPosition(BlockToWorld.TransformPosition(P)); };
			const int32 Coiled = bInsp ? 12 : R::KusaCoil - FMath::RoundToInt(8.f * E);
			const FVector Hand = ToCam(R::KusaCoilLink(Coiled - 1));
			const FVector Bulge = (FireVariant == 0 ? FVector(0.f, 70.f, 0.f) : FireVariant == 1 ? FVector(0.f, -70.f, 0.f) : FVector(0.f, 0.f, 70.f)) * FMath::Sin(E * PI);
			const FVector Pos = bInsp ? InspectBall->GetRelativeLocation() : Hand + FVector(FMath::Max(60.f, ThrowDist) * E, 0.f, 0.f) + Bulge;
			SickleView->SetRelativeLocationAndRotation(Pos, FRotator(0.f, 0.f, A * 720.f));
			SickleView->SetRelativeScale3D(FVector(1.f)); // a constant size (never grows with distance), big enough to follow across 5 m
			// The chain is a row of links from your hand to the sickle, each turned a quarter-turn from the last.
			const FVector Reach = Pos - Hand;
			const float Length = Reach.Size();
			const float Sag = bInsp ? 45.f : 0.f; // an inspect lets the chain hang loose
			const float Arc = Length + (Length > 1.f ? 2.667f * Sag * Sag / Length : 0.f);
			const int32 Links = FMath::Clamp(FMath::CeilToInt(Arc / 5.f), 1, 160);
			auto OnChain = [&](float T) { return Hand + Reach * T - FVector::UpVector * Sag * 4.f * T * (1.f - T); };
			TArray<FTransform> Chain, Gold; // black links, with a gold one every fourth
			Chain.Reserve(Links);
			for (int32 i = 0; i < Links; ++i)
			{
				const float T = (i + 0.5f) / Links;
				const FVector Along = (OnChain(T + 0.5f / Links) - OnChain(T - 0.5f / Links)).GetSafeNormal();
				(i % 4 == 3 ? Gold : Chain).Add(FTransform(FRotationMatrix::MakeFromX(Along).ToQuat() * FQuat(FVector::XAxisVector, (i % 2) * HALF_PI), OnChain(T), FVector(1.5f)));
			}
			TArray<FVector> Pts; // the links from the pommel to the coil, and the ones still coiled
			for (int32 i = 0; i < R::KusaConnector; ++i) { Pts.Add(FMath::Lerp(R::KusaPommel(), R::KusaCoilLink(0), (i + 0.5f) / float(R::KusaConnector))); }
			for (int32 k = 0; k < Coiled; ++k) { Pts.Add(R::KusaCoilLink(k)); }
			for (int32 i = 0; i < Pts.Num(); ++i)
			{
				const FVector Tangent = (Pts[FMath::Min(i + 1, Pts.Num() - 1)] - Pts[FMath::Max(i - 1, 0)]).GetSafeNormal();
				const FQuat Local = FRotationMatrix::MakeFromX(Tangent).ToQuat() * FQuat(FVector::XAxisVector, (i % 2) * HALF_PI);
				(i % 4 == 3 ? Gold : Chain).Add(FTransform(CamToWorld.GetRotation().Inverse() * BlockToWorld.GetRotation() * Local, ToCam(Pts[i]), BlockToWorld.GetScale3D()));
			}
			ChainView->ClearInstances();
			ChainView->AddInstances(Chain, false);
			ChainGold->ClearInstances();
			ChainGold->AddInstances(Gold, false);
			if (!bInsp) { SampleBlade(SickleView, EPressureWeapon::ChainWhip, Now); }
		}
	}
	UpdateViewKick();
	UpdateBeam(); // after the view attachments moved, so the bolt leaves the gun where it is drawn this frame
	if (!Owner->IsLocallyControlled() || Owner->IsDead())
	{
		return;
	}

	const FPressureWeaponSpec& Spec = FPressureArsenalRules::Spec(Switch.Weapon);
	if (Switch.bChargeUpPending)
	{
		if (Now >= ChargeUpEnd)
		{
			Switch.bChargeUpPending = false;
			Shoot(Switch.Weapon);
		}
		return;
	}
	if (Switch.Weapon == EPressureWeapon::Grapple || Switch.Weapon == EPressureWeapon::ChainHook || Switch.Weapon == EPressureWeapon::Gauntlets)
	{
		bTriggerHeld = false; // the grapple, chain hook and gauntlets fire from FirePressed only
		return;
	}
	// No slashing in the middle of a spin.
	if (!bTriggerHeld || !Switch.CanFire(Now) || (Switch.Weapon == EPressureWeapon::Greatsword && (bWhirlHeld || bWhirling)))
	{
		return; // a click during the switch still fires when it's done
	}
	if (Spec.bPerPress)
	{
		bTriggerHeld = false;
	}
	if (Now < NextShot[static_cast<int32>(Switch.Weapon)] || !Owner->GetCombo()->CanUse(Switch.Weapon)
		|| (Spec.MaxCharges > 0 && Charges.Get(Switch.Weapon) <= 0))
	{
		return;
	}
	if (Spec.ChargeUpTime > 0.f)
	{
		Switch.bChargeUpPending = true;
		ChargeUpEnd = Now + Spec.ChargeUpTime;
		return;
	}
	Shoot(Switch.Weapon);
}

float UPressureArsenalComponent::GetChargeUpAlpha() const
{
	const float Time = FPressureArsenalRules::Spec(Switch.Weapon).ChargeUpTime;
	return Switch.bChargeUpPending && Time > 0.f && GetWorld() ? FMath::Clamp(1.f - (ChargeUpEnd - GetWorld()->GetTimeSeconds()) / Time, 0.f, 1.f) : 0.f;
}
