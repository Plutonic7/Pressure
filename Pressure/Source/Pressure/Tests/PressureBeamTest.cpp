// The lightning gun's beam (2026-12-21): a jagged bolt, on the instant the trigger is held.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureBeam.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BeamFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using B = FPressureBeamRules;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBeamBoltTest, "Pressure.Beam.Bolt", BeamFlags)
bool FBeamBoltTest::RunTest(const FString&)
{
	const FVector Start(10.f, 20.f, 30.f), End(1010.f, 20.f, 30.f);
	FRandomStream Random(7);
	TArray<FVector> Points;
	B::Bolt(Start, End, 6.f, Random, Points);
	TestEqual(TEXT("one point more than segments"), Points.Num(), B::Segments(1000.f) + 1);
	TestTrue(TEXT("starts at the gun"), Points[0].Equals(Start));
	TestTrue(TEXT("ends exactly where it hits"), Points.Last().Equals(End));
	bool bJagged = false;
	for (const FVector& P : Points)
	{
		const float Off = FVector2D(P.Y - Start.Y, P.Z - Start.Z).Size();
		TestTrue(TEXT("never further off the aim line than the amplitude"), Off <= 6.f + 0.01f);
		bJagged |= Off > 1.f;
	}
	TestTrue(TEXT("jagged"), bJagged);
	B::Bolt(Start, End, 0.f, Random, Points);
	for (const FVector& P : Points) { TestTrue(TEXT("no amplitude (reduce motion): straight"), FMath::IsNearlyEqual(P.Y, Start.Y) && FMath::IsNearlyEqual(P.Z, Start.Z)); }
	TestEqual(TEXT("a short beam still crackles"), B::Segments(50.f), B::MinSegments);
	TestEqual(TEXT("a long one is capped"), B::Segments(100000.f), B::MaxSegments);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBeamOnTest, "Pressure.Beam.On", BeamFlags)
bool FBeamOnTest::RunTest(const FString&)
{
	TestTrue(TEXT("your own: on while you hold the trigger, no waiting for the server"), B::IsOn(true, true, 100.f));
	TestFalse(TEXT("your own: off the moment you let go"), B::IsOn(true, false, 0.f));
	TestTrue(TEXT("someone else's: on while ticks arrive"), B::IsOn(false, false, 0.05f));
	TestFalse(TEXT("someone else's: off once they stop"), B::IsOn(false, false, 0.2f));
	return true;
}

#endif
