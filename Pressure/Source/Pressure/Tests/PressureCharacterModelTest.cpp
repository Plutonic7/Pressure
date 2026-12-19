// Player model (2026-12-19 Fordkeeper import): the body and first-person meshes must be skinned to the
// mannequin skeleton, or no animation reaches them (the first import came in as a rigid one-bone mesh).
// Run: UnrealEditor-Cmd Pressure.uproject -ExecCmds="Automation RunTests Pressure.Character.Model;Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "PressureCharacter.h"
#include "PressureViewArms.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ModelFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* MannequinSkeleton = TEXT("/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin");

	/** The mesh a soft-pointer setting on the character's defaults points at (read by name, so it can stay protected). */
	FSoftObjectPath CharacterSetting(const TCHAR* Name)
	{
		const FSoftObjectProperty* Prop = FindFProperty<FSoftObjectProperty>(APressureCharacter::StaticClass(), Name);
		return Prop ? Prop->GetPropertyValue_InContainer(GetDefault<APressureCharacter>()).ToSoftObjectPath() : FSoftObjectPath();
	}

	/** A player model has to load, use SK_Mannequin and carry its bones (hands included) so every clip plays on it. */
	void CheckPlayerModel(FAutomationTestBase& Test, const FString& What, const FSoftObjectPath& Path)
	{
		USkeletalMesh* Mesh = Cast<USkeletalMesh>(Path.TryLoad());
		if (!Test.TestNotNull(What + TEXT(" loads (") + Path.ToString() + TEXT(")"), Mesh))
		{
			return;
		}
		const USkeleton* Skeleton = Mesh->GetSkeleton();
		Test.TestTrue(What + TEXT(" uses SK_Mannequin"), Skeleton && Skeleton->GetPathName() == MannequinSkeleton);
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		Test.TestTrue(What + TEXT(" has the mannequin's bones (got ") + FString::FromInt(Ref.GetNum()) + TEXT(")"), Ref.GetNum() >= 88);
		for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("head"), TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l") })
		{
			Test.TestTrue(What + TEXT(" has bone ") + Bone, Ref.FindBoneIndex(Bone) != INDEX_NONE);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterModelSkinnedToMannequinTest, "Pressure.Character.Model.SkinnedToMannequin", ModelFlags)
bool FCharacterModelSkinnedToMannequinTest::RunTest(const FString&)
{
	CheckPlayerModel(*this, TEXT("BodyMesh"), CharacterSetting(TEXT("BodyMesh")));
	CheckPlayerModel(*this, TEXT("FirstPersonBodyMesh"), CharacterSetting(TEXT("FirstPersonBodyMesh")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterWeaponGripTest, "Pressure.Character.Model.WeaponGrip", ModelFlags)
bool FCharacterWeaponGripTest::RunTest(const FString&)
{
	using R = FPressureArsenalRules;
	using W = EPressureWeapon;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	for (const bool bView : { false, true })
	{
		const FString View = bView ? TEXT("First person") : TEXT("Body");
		USkeletalMesh* Model = Cast<USkeletalMesh>(CharacterSetting(bView ? TEXT("FirstPersonBodyMesh") : TEXT("BodyMesh")).TryLoad());
		if (!TestNotNull(View, Model)) { continue; }
		UPressureBodyMesh* Mesh = bView ? NewObject<UPressureViewArms>(World) : NewObject<UPressureBodyMesh>(World);
		Mesh->SetSkeletalMeshAsset(Model);
		Mesh->RegisterComponentWithWorld(World);
		const FTransform Gun(FRotator(26, 75, -12), FVector(35, 12, 126), FVector(bView ? R::ViewScale(W::AssaultRifle) : 1.0f));
		Mesh->ReachGrip(1, Gun, R::Grip(W::AssaultRifle));
		Mesh->RefreshBoneTransforms();
		auto At = [&](const TCHAR* Bone) { return Gun.InverseTransformPosition(Mesh->GetBoneLocation(Bone)); };
		// The rifle handle is 5.2 cm deep, tilted back 18 degrees, centred at (-1, 0, -3.8) in the asset.
		const FVector Middle = At(TEXT("middle_02_r"));
		const FVector Front(0.951, 0, -0.309);
		TestTrue(View + TEXT(" middle joint wraps around the front of the rifle grip ") + Middle.ToString(),
			FVector::DotProduct(Middle - FVector(-1, 0, -3.8), Front) > 2.6);
		TestTrue(View + TEXT(" fingers cross to the opposite side of the handle"),
			At(TEXT("middle_01_r")).Y > 2.25 && At(TEXT("middle_03_r")).Y < -2.25);
		Mesh->UnregisterComponent();
	}
	World->DestroyWorld(false);
	return true;
}

#endif
