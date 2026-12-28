#include "PressureBodyMesh.h"
#include "Engine/SkinnedAsset.h"
#include "ReferenceSkeleton.h"
#include "PressureGripPose.h"

void UPressureBodyMesh::ApplyFlinch()
{
	if (Flinch.IsIdentity() || !GetSkinnedAsset()) { return; }
	TArray<FTransform>& Space = GetEditableComponentSpaceTransforms();
	const FReferenceSkeleton& Ref = GetSkinnedAsset()->GetRefSkeleton();
	const int32 Spine = GetBoneIndex(TEXT("spine_02"));
	if (Spine == INDEX_NONE || Space.Num() != Ref.GetNum()) { return; }
	// Everything from the belly up turns about it; the legs stay planted.
	const FQuat ToWorld = GetComponentQuat();
	const FQuat Turn = ToWorld.Inverse() * Flinch * ToWorld;
	const FVector Pivot = Space[Spine].GetLocation();
	TBitArray<> Moved(false, Space.Num());
	Moved[Spine] = true;
	for (int32 i = Spine; i < Space.Num(); ++i) // parents always come before their children
	{
		const int32 Parent = Ref.GetParentIndex(i);
		if (i != Spine && (Parent == INDEX_NONE || !Moved[Parent])) { continue; }
		Moved[i] = true;
		Space[i].SetLocation(Pivot + Turn.RotateVector(Space[i].GetLocation() - Pivot));
		Space[i].SetRotation((Turn * Space[i].GetRotation()).GetNormalized());
	}
}

void UPressureBodyMesh::FinalizeBoneTransform()
{
	ApplyFlinch();
	// Give the free arm its resting pose before solving any exact grip targets.
	if (HoldHand != NoHold && GetSkinnedAsset() && CanPoseArms())
	{
		TArray<FTransform>& Space = GetEditableComponentSpaceTransforms();
		const TArray<FTransform> Local = GetBoneSpaceTransforms();
		const FReferenceSkeleton& Ref = GetSkinnedAsset()->GetRefSkeleton();
		if (Space.Num() == Local.Num() && Space.Num() == Ref.GetNum())
		{
			const FTransform ToActor = GetRelativeTransform();
			// A direction given in the character's frame (X forward, Y right, Z up), in this mesh's space.
			auto Dir = [&](float Fwd, float Right, float Up) { return ToActor.InverseTransformVectorNoScale(FVector(Fwd, Right, Up)).GetSafeNormal(); };
			// Turn one bone so it points at its child along Want, carrying everything below it.
			auto Point = [&](int32 Bone, int32 Child, const FVector& Want, float Alpha)
			{
				if (Bone == INDEX_NONE || Child == INDEX_NONE || Alpha <= 0.f) { return; }
				const FVector Now = (Space[Child].GetLocation() - Space[Bone].GetLocation()).GetSafeNormal();
				if (Now.IsNearlyZero()) { return; }
				const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Now, Want), FMath::Min(Alpha, 1.f));
				Space[Bone].SetRotation((Turn * Space[Bone].GetRotation()).GetNormalized());
				TBitArray<> Moved(false, Space.Num());
				Moved[Bone] = true;
				for (int32 i = Bone + 1; i < Space.Num(); ++i) // parents always come before their children
				{
					const int32 Parent = Ref.GetParentIndex(i);
					if (Parent != INDEX_NONE && Moved[Parent]) { Moved[i] = true; Space[i] = Local[i] * Space[Parent]; }
				}
			};
			// Forearm Angle degrees up from straight down, the upper arm ElbowBend less; Inward pulls the hand toward the middle.
			auto Arm = [&](bool bRight, float Angle, float Inward, float Alpha)
			{
				const float Side = bRight ? 1.f : -1.f;
				const int32 Upper = GetBoneIndex(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
				const int32 Lower = GetBoneIndex(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
				const int32 Hand = GetBoneIndex(bRight ? TEXT("hand_r") : TEXT("hand_l"));
				const float A = FMath::DegreesToRadians(Angle), B = FMath::DegreesToRadians(Angle - ElbowBend);
				Point(Upper, Lower, Dir(FMath::Sin(B), 0.18f * Side, -FMath::Cos(B)), Alpha);
				const FVector Direction = !SleeveAxis[bRight].IsNearlyZero() ? GetComponentTransform().InverseTransformVectorNoScale(SleeveAxis[bRight])
					: Dir(FMath::Sin(A), -Inward * Side, -FMath::Cos(A));
				Point(Lower, Hand, Direction, Alpha);
			};
			const float Held = 90.f + 0.7f * FMath::Clamp(AimPitch, -60.f, 60.f) + Lift;
			const float Angle = FMath::Lerp(12.f, Held, FMath::SmoothStep(0.25f, 1.f, Draw)); // down at the pocket, then up with the weapon
			const bool bRightHolds = HoldHand >= 0;
			Arm(bRightHolds, Angle, 0.2f, 1.f);
			if (HoldHand == 0)
			{
				Arm(false, Angle - 8.f, 0.85f, 1.f); // two hands: the left steadies it from the middle
			}
			else
			{
				Arm(!bRightHolds, Angle - 5.f, 0.8f, OffReach);
			}
		}
	}
	ApplyReach();
	ApplyGrip();
	Super::FinalizeBoneTransform();
}

void UPressureBodyMesh::ApplyReach()
{
	if ((bReach[0] || bReach[1]) && GetSkinnedAsset() && CanPoseArms())
	{
		TArray<FTransform>& Space = GetEditableComponentSpaceTransforms();
		const TArray<FTransform> Local = GetBoneSpaceTransforms();
		const FReferenceSkeleton& Ref = GetSkinnedAsset()->GetRefSkeleton();
		if (Space.Num() == Local.Num() && Space.Num() == Ref.GetNum())
		{
			// Turn one bone so it points at its child along Want, carrying everything below it.
			auto Point = [&](int32 Bone, int32 Child, const FVector& Want)
			{
				const FVector Now = (Space[Child].GetLocation() - Space[Bone].GetLocation()).GetSafeNormal();
				if (Now.IsNearlyZero() || Want.IsNearlyZero()) { return; }
				Space[Bone].SetRotation((FQuat::FindBetweenNormals(Now, Want) * Space[Bone].GetRotation()).GetNormalized());
				TBitArray<> Moved(false, Space.Num());
				Moved[Bone] = true;
				for (int32 i = Bone + 1; i < Space.Num(); ++i) // parents always come before their children
				{
					const int32 Parent = Ref.GetParentIndex(i);
					if (Parent != INDEX_NONE && Moved[Parent]) { Moved[i] = true; Space[i] = Local[i] * Space[Parent]; }
				}
			};
			const FTransform ToActor = GetRelativeTransform();
			const FTransform ToWorld = GetComponentTransform();
			// Move a bone and everything below it.
			auto Shift = [&](int32 Bone, const FVector& By)
			{
				TBitArray<> Below(false, Space.Num());
				Below[Bone] = true;
				Space[Bone].AddToTranslation(By);
				for (int32 i = Bone + 1; i < Space.Num(); ++i)
				{
					const int32 Parent = Ref.GetParentIndex(i);
					if (Parent != INDEX_NONE && Below[Parent]) { Below[i] = true; Space[i].AddToTranslation(By); }
				}
			};
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (!bReach[Side]) { continue; }
				const bool bRight = Side == 1;
				const TCHAR* Suffix = bRight ? TEXT("r") : TEXT("l");
				const int32 Upper = GetBoneIndex(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
				const int32 Lower = GetBoneIndex(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
				const int32 Hand = GetBoneIndex(bRight ? TEXT("hand_r") : TEXT("hand_l"));
				if (Upper == INDEX_NONE || Lower == INDEX_NONE || Hand == INDEX_NONE) { continue; }
				// Your own arms: the shoulder keeps its place relative to the camera as you look up and down, so the weapon in view and
				// the shoulder move together and the arm never stretches or folds (the arms of a viewmodel are parented to the camera).
				if (bFollowCamera)
				{
					const FVector InCamera(ViewShoulder.X, bRight ? ViewShoulder.Y : -ViewShoulder.Y, ViewShoulder.Z);
					const FTransform Turned(CameraFrame.Rotator(), CameraFrame.GetLocation());
					Shift(Upper, ToWorld.InverseTransformPosition(Turned.TransformPosition(InCamera)) - Space[Upper].GetLocation());
				}
				FVector U = Space[Upper].GetLocation();
				const double A = (Space[Lower].GetLocation() - U).Size();
				const double B = (Space[Hand].GetLocation() - Space[Lower].GetLocation()).Size();
				const FVector Fist = ToWorld.InverseTransformPosition(ReachTarget[Side]);
				FVector Wrist = Fist - (Fist - U).GetSafeNormal() * GripBack;
				// Turned to the handle: the hand's own frame (wrist to middle knuckle, index knuckle to little finger's) is matched to
				// the grip's, and the wrist goes wherever that puts the handle through the middle of the closed fist.
				FQuat HandTurned = FQuat::Identity;
				const int32 IndexK = GetBoneIndex(*FString::Printf(TEXT("index_01_%s"), Suffix));
				const int32 MiddleK = GetBoneIndex(*FString::Printf(TEXT("middle_01_%s"), Suffix));
				const int32 PinkyK = GetBoneIndex(*FString::Printf(TEXT("pinky_01_%s"), Suffix));
				const bool bTurnHand = bTurn[Side] && IndexK != INDEX_NONE && MiddleK != INDEX_NONE && PinkyK != INDEX_NONE;
				if (bTurnHand)
				{
					// Use the same bind-pose metacarpals as the finger solver, even when a clip bends the palm.
					auto FromWrist = [&](int32 Bone)
					{
						FVector P = FVector::ZeroVector;
						for (; Bone != Hand && Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
						{
							P = Ref.GetRefBonePose()[Bone].TransformPosition(P);
						}
						return P;
					};
					const FVector Index = FromWrist(IndexK), Pinky = FromWrist(PinkyK);
					const FVector ToKnuckle = FromWrist(MiddleK);
					// Preserve the handle axis. The little knuckle sits further back than the index.
					const FMatrix Was = FRotationMatrix::MakeFromYX(Pinky - Index, ToKnuckle);
					const FQuat Want = FRotationMatrix::MakeFromYX(ToWorld.InverseTransformVectorNoScale(GripAcross[Side]), ToWorld.InverseTransformVectorNoScale(GripFwd[Side])).ToQuat();
					HandTurned = (Want * Was.ToQuat().Inverse()).GetNormalized();
					const FVector Forward = Was.GetUnitAxis(EAxis::X);
					const FVector Palm = Was.GetUnitAxis(EAxis::Z) * (bRight ? -1.0 : 1.0);
					const FVector2D Size = GripSize[Side];
					// Measure from the outside knuckles, allowing for the leather over the palm and fingers.
					const FVector Centre = (Index + Pinky) * 0.5;
					const FVector Offset = bFlick[Side] ? ToKnuckle * 0.78 + Palm * 2.6
						: Centre - Forward * (Size.X + 0.25) + Palm * (Size.Y + 0.8);
					Wrist = Fist - HandTurned.RotateVector(Offset) * HandScale;
				}
				// Part way in (an inspect hand coming to the weapon): between where the animation left the hand and the grip.
				const double Alpha = GripAlpha[Side];
				if (Alpha < 1.0)
				{
					Wrist = FMath::Lerp(Space[Hand].GetLocation(), Wrist, Alpha);
					if (bTurnHand) { HandTurned = FQuat::Slerp(Space[Hand].GetRotation(), HandTurned, Alpha).GetNormalized(); }
				}
				const FVector Reach = Wrist - U;
				const double D = FMath::Clamp(Reach.Size(), FMath::Abs(A - B) + 0.5, A + B - 0.5);
				const FVector Dir = Reach.GetSafeNormal();
				// For a distant fore-end, move the off-screen shoulder instead of separating the glove and cuff.
				if (bFollowCamera && Reach.Size() > D)
				{
					const FVector Extra = Reach - Dir * D;
					Shift(Upper, Extra);
					U += Extra;
				}
				// The elbow hangs below and out to the side of the line from the shoulder to the wrist: in the aim when it is given, so it
				// stays put as the player looks around.
				const FVector Down = ToActor.InverseTransformVectorNoScale(FVector(-0.2, bRight ? 0.7 : -0.7, -1.0));
				const FVector PoleDir = bPole[Side] ? ToWorld.InverseTransformVectorNoScale(Pole[Side]) : Down;
				FVector Bend = (PoleDir - Dir * FVector::DotProduct(PoleDir, Dir)).GetSafeNormal();
				if (Bend.IsNearlyZero()) { Bend = (Down - Dir * FVector::DotProduct(Down, Dir)).GetSafeNormal(); }
				const double Along = (A * A + D * D - B * B) / (2.0 * D);
				const double Out = FMath::Sqrt(FMath::Max(A * A - Along * Along, 0.0));
				const FVector Elbow = U + Dir * Along + Bend * Out;
				Point(Upper, Lower, (Elbow - U).GetSafeNormal());
				Point(Lower, Hand, (Wrist - Space[Lower].GetLocation()).GetSafeNormal());
				Space[Hand].SetTranslation(Wrist);
				if (bTurnHand) { Space[Hand].SetRotation(HandTurned); }
				Space[Hand].SetScale3D(Space[Hand].GetScale3D() * HandScale);
				TBitArray<> Below(false, Space.Num());
				Below[Hand] = true;
				for (int32 i = Hand + 1; i < Space.Num(); ++i)
				{
					const int32 Parent = Ref.GetParentIndex(i);
					if (Parent != INDEX_NONE && Below[Parent]) { Below[i] = true; Space[i] = Local[i] * Space[Parent]; }
				}
			}
		}
	}
}

// ABP_FP_Copy can already contain the body's closed fingers. Always curl from the bind pose.
void UPressureBodyMesh::ApplyGrip()
{
	const bool bSleeve[2] = { !SleeveAxis[0].IsNearlyZero(), !SleeveAxis[1].IsNearlyZero() };
	if ((!bTurn[0] && !bTurn[1] && !bSleeve[0] && !bSleeve[1]) || !GetSkinnedAsset() || !CanPoseArms()) { return; }
	TArray<FTransform>& Space = GetEditableComponentSpaceTransforms();
	const FReferenceSkeleton& Ref = GetSkinnedAsset()->GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	if (Space.Num() != Local.Num()) { return; }
	// Reset just the hand's descendants. The wrist and the rest of the animation stay intact.
	auto ResetFingers = [&](int32 Hand)
	{
		TBitArray<> Below(false, Space.Num());
		Below[Hand] = true;
		for (int32 i = Hand + 1; i < Space.Num(); ++i)
		{
			const int32 Parent = Ref.GetParentIndex(i);
			if (Parent != INDEX_NONE && Below[Parent]) { Below[i] = true; Space[i] = Local[i] * Space[Parent]; }
		}
	};
	static const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!bTurn[Side] && !bSleeve[Side]) { continue; }
		const TCHAR* Suffix = Side == 1 ? TEXT("r") : TEXT("l");
		auto Bone = [&](const FString& Name) { return GetBoneIndex(*(Name + TEXT("_") + Suffix)); };
		auto At = [&](int32 B) { return Space[B].GetLocation(); };
		const int32 Hand = Bone(TEXT("hand")), IndexK = Bone(TEXT("index_01")), PinkyK = Bone(TEXT("pinky_01")), MiddleK = Bone(TEXT("middle_01"));
		if (Hand == INDEX_NONE || IndexK == INDEX_NONE || MiddleK == INDEX_NONE || PinkyK == INDEX_NONE) { continue; }
		if (bSleeve[Side])
		{
			// Only this pose hides the glove. Switching weapons or mantling restores it.
			Space[Hand].SetScale3D(FVector::ZeroVector);
			ResetFingers(Hand);
			continue;
		}
		ResetFingers(Hand);
		const FVector Across = (At(PinkyK) - At(IndexK)).GetSafeNormal();
		const double Sign = Side == 1 ? 1.0 : -1.0;
		const bool bHandle = !bFlick[Side];
		const FVector2D Size = bHandle ? GripSize[Side] : FVector2D::ZeroVector;
		const bool bCradle = bHandle && Size.Y == 0.0;
		const double Thick = FMath::Clamp((Size.Y - 1.5) / 1.1, 0.0, 1.0);
		const double Closed = GripAlpha[Side] * CurlScale[Side]; // a hand still coming in to the weapon is still opening into the grip
		const FVector Bend = Closed * (!bHandle ? FVector(50, 55, 40) : bCradle ? FVector(45, 12, 8)
			: FMath::Lerp(FVector(58, 51, 38), FVector(47, 25, 18), Thick));
		for (const TCHAR* Finger : Fingers)
		{
			static const TCHAR* const Joints[] = { TEXT("_01"), TEXT("_02"), TEXT("_03") };
			for (int32 J = 0; J < 3; ++J)
			{
				const int32 B = Bone(FString(Finger) + Joints[J]);
				if (B == INDEX_NONE) { continue; }
				Space[B] = Local[B] * Space[Ref.GetParentIndex(B)];
				const FQuat Turn(Across, Sign * FMath::DegreesToRadians(Bend[J]));
				Space[B].SetRotation((Turn * Space[B].GetRotation()).GetNormalized());
			}
		}

		// Oppose the fingers around the back edge. A supporting thumb stays on the near side of the fore-end.
		const int32 Thumb[] = { Bone(TEXT("thumb_01")), Bone(TEXT("thumb_02")), Bone(TEXT("thumb_03")) };
		const int32 IndexMid = Bone(TEXT("index_02")), IndexTip = Bone(TEXT("index_03")), MiddleMid = Bone(TEXT("middle_02"));
		if (Thumb[0] == INDEX_NONE || Thumb[1] == INDEX_NONE || Thumb[2] == INDEX_NONE ||
			IndexMid == INDEX_NONE || IndexTip == INDEX_NONE || MiddleMid == INDEX_NONE) { continue; }
		const FVector Palm = FVector::CrossProduct(Across, At(MiddleK) - At(Hand)).GetSafeNormal() * Sign;
		const FVector Forward = FVector::CrossProduct(Palm, Across) * Sign;
		const FVector Fist = GetComponentTransform().InverseTransformPosition(ReachTarget[Side]);
		// The flick: the thumb tucked under the index finger snaps up past it (striking the coin's near edge), then settles back.
		const FVector Target = bFlick[Side] ? (At(IndexK) + At(IndexMid)) * 0.5 + (Forward * 2.5 - Across * 7.0 - Palm * 2.0) * (FlickLift[Side] * HandScale)
			: At(MiddleMid);
		for (int32 J = 0; J < 3; ++J)
		{
			const int32 B = Thumb[J];
			Space[B] = Local[B] * Space[Ref.GetParentIndex(B)];
			const FVector Seg = J < 2 ? Space[B].TransformVector(Local[Thumb[J + 1]].GetLocation()) : At(B) - At(Thumb[1]);
			FVector Aim = Target - At(B);
			double Amount = FMath::Lerp(J == 0 ? 0.35 : 0.5, 1.0, (double)FlickLift[Side]); // the flick turns the thumb all the way up
			if (bHandle)
			{
				if (bCradle) { Aim = Palm - Across * (J == 0 ? 0.65 : 0.1) - Forward * (J == 0 ? 1.5 : 0.0); }
				else if (J == 0) { Aim = Fist + (Palm * 1.4 - Forward * (Size.X + 1.0) - Across * 3.1) * HandScale - At(B); }
				else if (J == 1) { Aim = Fist + (Palm * (Size.Y + 1.45) - Forward * (Size.X - 0.6) - Across * 2.5) * HandScale - At(B); }
				else { Aim = At(IndexTip) + Palm * HandScale - At(B); }
				Amount = 1.0;
			}
			Amount *= FMath::Min(Closed, 1.0);
			const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Seg, Aim), Amount);
			Space[B].SetRotation((Turn * Space[B].GetRotation()).GetNormalized());
		}
	}
}
