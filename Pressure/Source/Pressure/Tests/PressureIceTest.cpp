// Ice (Weapons/PressureIce.h): where the Freeze Ray lays floor ice, how long it lasts, and how slippery it is.

#include "Misc/AutomationTest.h"
#include "Materials/Material.h"
#include "Weapons/PressureIce.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags IceFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	/** Unreal's default walkable floor: 44.765 degrees. */
	constexpr float WalkableZ = 0.71f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceWhereTest, "Pressure.Ice.Where", IceFlags)
bool FIceWhereTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	TestTrue(TEXT("flat floor takes ice"), R::TakesIce(FVector::UpVector, WalkableZ));
	TestTrue(TEXT("a gentle ramp takes ice"), R::TakesIce(FVector(0.3f, 0.f, 0.954f), WalkableZ));
	TestTrue(TEXT("a wall takes ice"), R::TakesIce(FVector(1.f, 0.f, 0.f), WalkableZ));
	TestTrue(TEXT("an overhang you can still run on does"), R::TakesIce(FVector(0.98f, 0.f, -0.2f), WalkableZ));
	TestTrue(TEXT("two walls in line face the same way"), R::SameFace(FVector::ForwardVector, FVector::ForwardVector));
	TestFalse(TEXT("a wall and the floor at its foot don't"), R::SameFace(FVector::ForwardVector, FVector::UpVector));
	TestFalse(TEXT("nor a leaning wall and a steep ramp"), R::SameFace(FVector(0.97f, 0.f, 0.243f), FVector(0.7f, 0.f, 0.714f)));
	TestFalse(TEXT("nor the two sides of a thin wall"), R::SameFace(FVector::ForwardVector, -FVector::ForwardVector));
	TestTrue(TEXT("a floor and the ramp it runs into do"), R::SameFace(FVector::UpVector, FVector(0.5f, 0.f, 0.866f)));
	TestFalse(TEXT("a too-steep slope doesn't"), R::TakesIce(FVector(0.8f, 0.f, 0.6f), WalkableZ));
	TestFalse(TEXT("a ceiling doesn't"), R::TakesIce(FVector::DownVector, WalkableZ));
	TestEqual(TEXT("patches are 150 cm across"), R::Radius * 2.f, 150.f);
	const FVector C(1000.f, 0.f, 0.f);
	TestTrue(TEXT("standing on the centre is on ice"), R::IsOnPatch(C, C));
	TestTrue(TEXT("just inside the edge is on ice"), R::IsOnPatch(C + FVector(74.f, 0.f, 0.f), C));
	TestFalse(TEXT("just outside isn't"), R::IsOnPatch(C + FVector(0.f, 76.f, 0.f), C));
	TestFalse(TEXT("a floor above or below isn't"), R::IsOnPatch(C + FVector(0.f, 0.f, 200.f), C));
	// A 40 degree ramp rising along X: the patch lies on it, so distance is measured along the slope.
	const float Rad = FMath::DegreesToRadians(40.f);
	const FVector Up(-FMath::Sin(Rad), 0.f, FMath::Cos(Rad));
	const FVector Slope(FMath::Cos(Rad), 0.f, FMath::Sin(Rad));
	TestTrue(TEXT("70 cm up a ramp is still on its ice"), R::IsOnPatch(C + Slope * 70.f, C, Up));
	TestTrue(TEXT("and 70 cm down it"), R::IsOnPatch(C - Slope * 70.f, C, Up));
	TestFalse(TEXT("80 cm up the ramp isn't"), R::IsOnPatch(C + Slope * 80.f, C, Up));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceEdgeTest, "Pressure.Ice.Edge", IceFlags)
bool FIceEdgeTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	const FVector C(500.f, -200.f, 30.f);
	const FVector Flat = FVector::UpVector;
	TestTrue(TEXT("no measurements: floor everywhere"), R::HasFloor(C + FVector(70.f, 0.f, 0.f), C, Flat, {}));
	TArray<uint8> Full;
	Full.Init(255, R::Spokes);
	for (int32 Deg = 0; Deg < 360; Deg += 7)
	{
		const float Rad = FMath::DegreesToRadians(static_cast<float>(Deg));
		TestTrue(TEXT("floor all round leaves the whole disc"), R::HasFloor(C + FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.f) * 74.9f, C, Flat, Full));
	}
	// The floor ends in a straight line 30 cm along +X.
	TArray<uint8> Ledge;
	for (int32 i = 0; i < R::Spokes; ++i)
	{
		const float Ahead = R::Spoke(i, Flat).X;
		Ledge.Add(Ahead > 30.f ? static_cast<uint8>(255.f * 30.f / Ahead) : 255);
	}
	TestTrue(TEXT("just before the ledge is ice"), R::HasFloor(C + FVector(28.f, 0.f, 0.f), C, Flat, Ledge));
	TestTrue(TEXT("and further along it"), R::HasFloor(C + FVector(28.f, 40.f, 0.f), C, Flat, Ledge));
	TestFalse(TEXT("past the ledge is air"), R::HasFloor(C + FVector(32.f, 0.f, 0.f), C, Flat, Ledge));
	TestFalse(TEXT("and further along it"), R::HasFloor(C + FVector(32.f, 40.f, 0.f), C, Flat, Ledge));
	TestFalse(TEXT("between two spokes too"), R::HasFloor(C + FVector(32.f, 6.f, 0.f), C, Flat, Ledge));
	TestTrue(TEXT("the side with floor is untouched"), R::HasFloor(C + FVector(-74.f, 0.f, 0.f), C, Flat, Ledge));
	// Laid right on the edge: no floor at all on the +X side.
	TArray<uint8> Brink;
	for (int32 i = 0; i < R::Spokes; ++i) { Brink.Add(R::Spoke(i, Flat).X > 1.f ? 0 : 255); }
	TestFalse(TEXT("a patch on the brink has no ice past it"), R::HasFloor(C + FVector(20.f, 5.f, 0.f), C, Flat, Brink));
	TestTrue(TEXT("but keeps the side with floor"), R::HasFloor(C + FVector(-40.f, 5.f, 0.f), C, Flat, Brink));
	// On a 40 degree ramp a spoke lies in the ramp and is still 75 cm long.
	const float Rad = FMath::DegreesToRadians(40.f);
	const FVector Up(-FMath::Sin(Rad), 0.f, FMath::Cos(Rad));
	TestEqual(TEXT("a spoke is a full radius along the ramp"), static_cast<float>(R::Spoke(0, Up).Size()), R::Radius, 0.01f);
	TestEqual(TEXT("and lies in it"), static_cast<float>(FVector::DotProduct(R::Spoke(3, Up), Up)), 0.f, 0.01f);
	TestTrue(TEXT("floor all round a ramp patch leaves all of it"), R::HasFloor(C + FVector(FMath::Cos(Rad), 0.f, FMath::Sin(Rad)) * 74.f, C, Up, Full));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceWallEdgeTest, "Pressure.Ice.WallEdge", IceFlags)
bool FIceWallEdgeTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	const FVector C(500.f, -200.f, 330.f);
	TArray<uint8> Full;
	Full.Init(255, R::Spokes);
	// Walls facing every way, upright and leaning up to 14 degrees either way.
	for (int32 Yaw = 0; Yaw < 360; Yaw += 45)
	{
		for (const float Lean : { -14.f, 0.f, 14.f })
		{
			const FVector N = FRotator(Lean, static_cast<float>(Yaw), 0.f).Vector();
			for (int32 i = 0; i < R::Spokes; ++i)
			{
				TestEqual(TEXT("a spoke is a full radius along the wall"), static_cast<float>(R::Spoke(i, N).Size()), R::Radius, 0.01f);
				TestEqual(TEXT("and lies in it"), static_cast<float>(FVector::DotProduct(R::Spoke(i, N), N)), 0.f, 0.01f);
				TestTrue(TEXT("wall all round leaves the whole disc"), R::HasFloor(C + R::Spoke(i, N) * 0.98f, C, N, Full));
			}
			// The wall's top is 30 cm above the centre.
			TArray<uint8> Top;
			for (int32 i = 0; i < R::Spokes; ++i)
			{
				const float Rise = R::Spoke(i, N).Z;
				Top.Add(Rise > 30.f ? static_cast<uint8>(255.f * 30.f / Rise) : 255);
			}
			const FVector UpWall = R::Spoke(4, N) / R::Radius;
			TestTrue(TEXT("the fifth spoke points up the wall"), UpWall.Z > 0.96f);
			TestTrue(TEXT("just below the top is ice"), R::HasFloor(C + UpWall * 27.f, C, N, Top));
			TestFalse(TEXT("above it is air"), R::HasFloor(C + UpWall * 34.f, C, N, Top));
			TestTrue(TEXT("the rest is untouched"), R::HasFloor(C - UpWall * 73.f, C, N, Top));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceWallHoldTest, "Pressure.Ice.WallHold", IceFlags)
bool FIceWallHoldTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	constexpr float G = 1225.f, Dt = 1.f / 120.f;
	TestEqual(TEXT("level stays level"), R::WallFall(0.f, -1.f, G, Dt), 0.f);
	TestEqual(TEXT("a rise slows as usual"), R::WallFall(200.f, 193.f, G, Dt), 193.f);
	TestEqual(TEXT("and ends level, not sinking"), R::WallFall(3.f, -4.f, G, Dt), 0.f);
	float Z = -250.f;
	Z = R::WallFall(Z, Z, G, Dt);
	TestTrue(TEXT("a sink isn't cut dead"), Z < -200.f && Z > -250.f);
	for (int32 i = 0; i < 30; ++i) { Z = R::WallFall(Z, Z, G, Dt); }
	TestEqual(TEXT("but is over within a quarter second, and never becomes a rise"), Z, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIcePaintTest, "Pressure.Ice.Paint", IceFlags)
bool FIcePaintTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	const TArray<FVector> Centres = { FVector(0.f, 0.f, 0.f), FVector(300.f, 0.f, 0.f), FVector(340.f, 0.f, 0.f) };
	TestEqual(TEXT("far from every patch: a new one"), R::FindRefresh(Centres, FVector(150.f, 0.f, 0.f)), INDEX_NONE);
	TestEqual(TEXT("within 50 cm of one: refresh it"), R::FindRefresh(Centres, FVector(0.f, 40.f, 0.f)), 0);
	TestEqual(TEXT("near two: refresh the nearer"), R::FindRefresh(Centres, FVector(330.f, 0.f, 0.f)), 2);
	TestEqual(TEXT("no patches yet: a new one"), R::FindRefresh(TArray<FVector>(), FVector::ZeroVector), INDEX_NONE);
	TestFalse(TEXT("59 of yours: room for one more"), R::MustRemoveOldest(59));
	TestTrue(TEXT("60 of yours: the 61st removes your oldest"), R::MustRemoveOldest(60));
	TestFalse(TEXT("a patch just laid isn't refreshed 20 times a second"), R::ShouldRefresh(0.2f));
	TestTrue(TEXT("but is after half a second"), R::ShouldRefresh(0.6f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceLifeTest, "Pressure.Ice.Life", IceFlags)
bool FIceLifeTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	TestEqual(TEXT("lasts 8 s"), R::Life, 8.f);
	TestEqual(TEXT("fully there when fresh"), R::Opacity(0.f), 1.f);
	TestEqual(TEXT("fully there at 7 s"), R::Opacity(7.f), 1.f);
	TestEqual(TEXT("half faded at 7.5 s"), R::Opacity(7.5f), 0.5f);
	TestEqual(TEXT("gone at 8 s"), R::Opacity(8.f), 0.f);
	TestEqual(TEXT("and after"), R::Opacity(20.f), 0.f);
	TestEqual(TEXT("a new patch starts from nothing"), R::Grown(0.f), 0.f);
	TestEqual(TEXT("half grown at 0.1 s"), R::Grown(0.1f), 0.5f, 0.001f);
	TestEqual(TEXT("fully grown at 0.2 s"), R::Grown(0.2f), 1.f, 0.001f);
	TestEqual(TEXT("and stays so"), R::Grown(5.f), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceMaterialTest, "Pressure.Ice.Material", IceFlags)
bool FIceMaterialTest::RunTest(const FString&)
{
	// Made by Scripts/make_ice_patch_material.py; each patch drives Opacity as it grows and fades.
	const UMaterial* Ice = LoadObject<UMaterial>(nullptr, TEXT("/Game/Pressure/Effects/M_IcePatch.M_IcePatch"));
	if (!TestNotNull(TEXT("the ice material exists"), Ice)) { return true; }
	float Value = 0.f;
	TestTrue(TEXT("it has an Opacity parameter"), Ice->GetScalarParameterValue(TEXT("Opacity"), Value));
	TestEqual(TEXT("which starts fully there"), Value, 1.f);
	FLinearColor Edge;
	for (int32 i = 0; i < 4; ++i)
	{
		TestTrue(TEXT("it has the Reach parameters that cut it at a ledge"), Ice->GetVectorParameterValue(FName(*FString::Printf(TEXT("Reach%d"), i)), Edge));
	}
	TestTrue(TEXT("and the axes that lay it on a wall"), Ice->GetVectorParameterValue(TEXT("AxisA"), Edge) && Ice->GetVectorParameterValue(TEXT("AxisB"), Edge));
	TestFalse(TEXT("not additive: overlapping patches must not add up to brighter circles"), Ice->GetBlendMode() == BLEND_Additive);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIceSlipTest, "Pressure.Ice.Slip", IceFlags)
bool FIceSlipTest::RunTest(const FString&)
{
	using R = FPressureIceRules;
	TestEqual(TEXT("ground friction drops to 10%"), R::GroundFriction(5.5f, true), 0.55f, 0.001f);
	TestEqual(TEXT("off ice it's untouched"), R::GroundFriction(5.5f, false), 5.5f);
	TestEqual(TEXT("walking braking drops to 10%"), R::WalkBraking(1331.f, true), 133.1f, 0.01f);
	TestEqual(TEXT("slide friction is zero on ice"), R::SlideFriction(0.06f, true), 0.f);
	TestEqual(TEXT("slide braking is zero on ice"), R::SlideBraking(500.f, true), 0.f);
	TestEqual(TEXT("off ice the slide is untouched"), R::SlideFriction(0.06f, false), 0.06f);
	TestEqual(TEXT("the glide timer pauses on ice"), R::GlideTimeStep(1.f / 240.f, true), 0.f);
	TestEqual(TEXT("and runs off it"), R::GlideTimeStep(1.f / 240.f, false), 1.f / 240.f);
	return true;
}

#endif
