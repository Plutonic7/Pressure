// The bone die (Weapons/PressureBoneDie.h): rolling, swapping, rerolling, face normals/rotations, throw direction and swap spot.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureBoneDie.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BoneDieFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoneDieRollTest, "Pressure.BoneDie.Roll", BoneDieFlags)
bool FBoneDieRollTest::RunTest(const FString&)
{
	using R = FPressureBoneDieRules;
	FRandomStream Random(1234);
	bool bSeen[R::Faces + 1] = {};
	bool bAllInRange = true;
	for (int32 i = 0; i < 600; ++i)
	{
		const int32 Face = R::Roll(Random);
		if (Face < 1 || Face > R::Faces)
		{
			bAllInRange = false;
		}
		else
		{
			bSeen[Face] = true;
		}
	}
	TestTrue(TEXT("every roll is within 1..6"), bAllInRange);
	for (int32 Face = 1; Face <= R::Faces; ++Face)
	{
		TestTrue(FString::Printf(TEXT("face %d appears at least once in 600 rolls"), Face), bSeen[Face]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoneDieSwapTest, "Pressure.BoneDie.Swap", BoneDieFlags)
bool FBoneDieSwapTest::RunTest(const FString&)
{
	using R = FPressureBoneDieRules;
	TestTrue(TEXT("face 1 swaps"), R::Swaps(1));
	TestTrue(TEXT("face 3 swaps"), R::Swaps(3));
	TestTrue(TEXT("face 5 swaps"), R::Swaps(5));
	TestFalse(TEXT("face 2 does not swap"), R::Swaps(2));
	TestFalse(TEXT("face 4 does not swap"), R::Swaps(4));
	TestFalse(TEXT("face 6 does not swap"), R::Swaps(6));
	TestFalse(TEXT("face 0 does not swap"), R::Swaps(0));
	TestFalse(TEXT("face 7 does not swap"), R::Swaps(7));
	TestTrue(TEXT("can reroll when not yet rerolled and still in flight"), R::CanReroll(false, false));
	TestFalse(TEXT("cannot reroll once already rerolled"), R::CanReroll(true, false));
	TestFalse(TEXT("cannot reroll once settled"), R::CanReroll(false, true));
	TestFalse(TEXT("cannot reroll when already rerolled and settled"), R::CanReroll(true, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoneDieFacesTest, "Pressure.BoneDie.Faces", BoneDieFlags)
bool FBoneDieFacesTest::RunTest(const FString&)
{
	using R = FPressureBoneDieRules;
	const float Yaws[] = { 0.f, 37.f, 90.f, 180.f, 270.f };
	for (int32 Face = 1; Face <= R::Faces; ++Face)
	{
		const FVector Normal = R::FaceNormal(Face);
		TestTrue(FString::Printf(TEXT("face %d normal has unit length"), Face), FMath::IsNearlyEqual(Normal.Size(), 1.0, 1e-4));
		TestTrue(FString::Printf(TEXT("face %d is opposite face %d"), Face, 7 - Face), Normal.Equals(-R::FaceNormal(7 - Face), 1e-4));
		for (const float Yaw : Yaws)
		{
			const FVector Up = R::FaceUp(Face, Yaw).RotateVector(Normal);
			TestTrue(FString::Printf(TEXT("face %d rotated with yaw %.0f points up"), Face, Yaw), Up.Equals(FVector::UpVector, 1e-4));
		}
	}
	TestTrue(TEXT("face 0 normal is zero"), R::FaceNormal(0).IsZero());
	TestTrue(TEXT("face 7 normal is zero"), R::FaceNormal(7).IsZero());
	TestTrue(TEXT("face 0 FaceUp is zero"), R::FaceUp(0, 45.f).IsZero());
	TestTrue(TEXT("face 7 FaceUp is zero"), R::FaceUp(7, 45.f).IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoneDieThrowTest, "Pressure.BoneDie.Throw", BoneDieFlags)
bool FBoneDieThrowTest::RunTest(const FString&)
{
	using R = FPressureBoneDieRules;
	const FVector Forward = FVector::ForwardVector;
	const FVector Dir = R::ThrowDir(Forward);
	TestTrue(TEXT("throw direction is unit length"), FMath::IsNearlyEqual(Dir.Size(), 1.0, 1e-4));
	TestTrue(TEXT("throw direction points above a forward aim"), Dir.Z > 0.0 && Dir.X > 0.0);
	TestTrue(TEXT("throw direction of a long vector equals the unit one"), R::ThrowDir(Forward * 5.0).Equals(Dir, 1e-4));
	TestTrue(TEXT("zero aim throws straight forward +X"), R::ThrowDir(FVector::ZeroVector).Equals(FVector::ForwardVector, 1e-4));
	const FVector Spot = R::SwapSpot(FVector(100.0, 200.0, 7.0), 90.f);
	TestTrue(TEXT("swap spot adds capsule half height minus die half size plus 2 cm"), Spot.Equals(FVector(100.0, 200.0, 7.0 + 90.0 - 7.0 + 2.0), 1e-4));
	return true;
}

#endif
