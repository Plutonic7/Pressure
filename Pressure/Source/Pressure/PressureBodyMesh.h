// PRESSURE - the full body other players see. After the Anim Blueprint runs, the arm holding the weapon is posed
// forward with a 70 degree elbow, aimed where the player looks; during an inspect the other arm reaches in.
// Cosmetic, worked out on every machine from replicated state (held weapon, aim pitch, inspect start).

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "PressureGripPose.h"
#include "PressureBodyMesh.generated.h"

UCLASS()
class PRESSURE_API UPressureBodyMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 NoHold = 2;
	static constexpr float ElbowBend = 70.f; // user, 2026-12-12
	/** -1 left, 1 right, 0 both hands, NoHold = arms left to the animation. */
	int32 HoldHand = NoHold;
	float AimPitch = 0.f;  // degrees, up is positive
	float Lift = 0.f;      // extra forearm raise in degrees (inspect: bring the weapon up to look at it)
	float Draw = 1.f;      // 0..1 through the weapon pullout: the hand starts at the hip pocket and brings the weapon up (1 = held)
	float OffReach = 0.f;  // 0..1: the free hand reaching in to the weapon (inspect)
	/** World-space turn of the upper body, away from a hit (FPressureFlinch); identity = none. */
	FQuat Flinch = FQuat::Identity;
	/** Set by APressureCharacter::ApplyBodyAnim for clips that need a weapon grip. */
	bool bHoldOverClip = false;

	/** Reach the left (0) or right (1) hand so the fist closes around World (two-bone IK after the pose); cleared with Release. */
	void Reach(int32 Side, const FVector& World) { ReachTarget[Side] = World; bReach[Side] = true; bTurn[Side] = false; GripAlpha[Side] = 1.f; }
	/** Close the hand around the weapon's actual, scaled handle. Alpha (0..1) blends from the animated hand to the grip, so a hand
	 *  can come in to the weapon (the inspect) rather than snap onto it. */
	void ReachGrip(int32 Side, const FTransform& Weapon, const FPressureGrip& Grip, float Alpha = 1.f)
	{
		Reach(Side, Weapon.TransformPosition(Grip.Point));
		GripAlpha[Side] = FMath::Clamp(Alpha, 0.f, 1.f);
		GripFwd[Side] = Weapon.TransformVectorNoScale(Grip.Fwd);
		GripAcross[Side] = Weapon.TransformVectorNoScale(Grip.Across);
		GripSize[Side] = FVector2D(Grip.HalfDepth, Grip.HalfWidth) * (Weapon.GetScale3D().X / HandScale);
		bTurn[Side] = !GripFwd[Side].IsNearlyZero() && !GripAcross[Side].IsNearlyZero();
	}
	/** Which way the elbow bends (world direction), set from the aim so it does not flip as the player looks around. */
	void SetPole(int32 Side, const FVector& WorldDir) { Pole[Side] = WorldDir.GetSafeNormal(); bPole[Side] = !Pole[Side].IsNearlyZero(); }
	/** Your own arms: the shoulders turn with the camera as it pitches, as a viewmodel's arms do, so the reach to the weapon in
	 *  view stays the same length whether you look up or down. Cleared with Release. */
	void FollowCamera(const FTransform& Camera) { CameraFrame = Camera; bFollowCamera = true; }
	void Release()
	{
		bReach[0] = bReach[1] = bFlick[0] = bFlick[1] = bTurn[0] = bTurn[1] = bPole[0] = bPole[1] = false;
		FlickLift[0] = FlickLift[1] = 0.f;
		GripAlpha[0] = GripAlpha[1] = 1.f;
		CurlScale[0] = CurlScale[1] = 1.f;
		bFollowCamera = false;
		SleeveAxis[0] = SleeveAxis[1] = FVector::ZeroVector;
	}
	/** Left (0) or right (1): the glove is enclosed by an arm weapon and the forearm follows its housing. Zero: not. */
	FVector SleeveAxis[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** The coin-flick grip: the thumb tucked under the curled index finger (not wrapped over the fingers); cleared with Release. */
	/** How far the fingers close on a grip: 1 as the grip asks, under 1 opening the hand, over 1 cupping it (the kusarigama ball). */
	void SetCurl(int32 Side, float Curl) { CurlScale[Side] = Curl; }
	void SetFlick(int32 Side, bool bOn, float ThumbLift = 0.f) { bFlick[Side] = bOn; FlickLift[Side] = bOn ? ThumbLift : 0.f; }
	/** Centimetres from the wrist to the middle of the fist, and the size the hand bone is drawn at. */
	float GripBack = 7.f;
	float HandScale = 1.f;
	/** Shoulder in camera space, mirrored for the left arm. */
	FVector ViewShoulder = FVector(9.f, 24.f, -22.f);

protected:
	/** The arms may be posed after the animation: over the normal Anim Blueprint, or over a clip with a held weapon. */
	bool CanPoseArms() const
	{
		const EAnimationMode::Type Mode = GetAnimationMode();
		return Mode == EAnimationMode::AnimationBlueprint || (bHoldOverClip && Mode == EAnimationMode::AnimationSingleNode);
	}
	void ApplyFlinch();
	void ApplyReach();
	void ApplyGrip();
	FVector ReachTarget[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bReach[2] = { false, false };
	bool bFlick[2] = { false, false };
	float FlickLift[2] = { 0.f, 0.f };  // 0..1: the thumb kicked up off the index finger as it flicks the coin
	float GripAlpha[2] = { 1.f, 1.f };
	float CurlScale[2] = { 1.f, 1.f };
	FVector GripFwd[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector GripAcross[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector2D GripSize[2] = { FVector2D::ZeroVector, FVector2D::ZeroVector };
	bool bTurn[2] = { false, false };
	FVector Pole[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bPole[2] = { false, false };
	FTransform CameraFrame;
	bool bFollowCamera = false;
	virtual void FinalizeBoneTransform() override;
};
