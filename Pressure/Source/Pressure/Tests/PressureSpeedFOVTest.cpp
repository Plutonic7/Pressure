// Speed-driven FOV widening (PressureSpeedFOV.h): scale from horizontal speed, applied by view scale.

#include "Misc/AutomationTest.h"
#include "PressureSpeedFOV.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags SpeedFOVFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpeedFOVScale, "Pressure.Camera.SpeedFOV.Scale", SpeedFOVFlags)
bool FSpeedFOVScale::RunTest(const FString&)
{
	using R = FPressureSpeedFOVRules;
	constexpr float Walk = 600.f;
	constexpr float Full = 1600.f;
	constexpr float MaxScale = 1.3f;

	TestEqual(TEXT("none at rest"), R::TargetScale(0.f, Walk, Full, MaxScale, false), 1.f);
	TestEqual(TEXT("none below walk speed"), R::TargetScale(Walk * 0.5f, Walk, Full, MaxScale, false), 1.f);
	TestEqual(TEXT("none at walk speed"), R::TargetScale(Walk, Walk, Full, MaxScale, false), 1.f);

	float LastScale = 1.f;
	float LastFOV = R::ApplyScale(90.f, 1.f);
	for (float Speed = Walk + 100.f; Speed <= Full; Speed += 100.f)
	{
		const float Scale = R::TargetScale(Speed, Walk, Full, MaxScale, false);
		const float FOV = R::ApplyScale(90.f, Scale);
		TestTrue(TEXT("faster means wider scale"), Scale > LastScale);
		TestTrue(TEXT("faster means wider FOV"), FOV > LastFOV);
		LastScale = Scale;
		LastFOV = FOV;
	}

	TestEqual(TEXT("reaches max at full speed"), R::TargetScale(Full, Walk, Full, MaxScale, false), MaxScale, 0.0001f);
	TestEqual(TEXT("held at max above full speed"), R::TargetScale(Full + 800.f, Walk, Full, MaxScale, false), MaxScale, 0.0001f);

	const float MidNormal = R::TargetScale(1100.f, Walk, Full, MaxScale, false);
	const float MidReduced = R::TargetScale(1100.f, Walk, Full, MaxScale, true);
	TestEqual(TEXT("reduce motion is a quarter mid-range"), MidReduced - 1.f, (MidNormal - 1.f) * 0.25f, 0.0001f);
	const float FullReduced = R::TargetScale(Full, Walk, Full, MaxScale, true);
	TestEqual(TEXT("reduce motion is a quarter at full speed"), FullReduced - 1.f, (MaxScale - 1.f) * 0.25f, 0.0001f);
	TestEqual(TEXT("reduce motion held above full speed"), R::TargetScale(Full + 500.f, Walk, Full, MaxScale, true), FullReduced, 0.0001f);

	TestEqual(TEXT("equal walk and full speed is safe"), R::TargetScale(1000.f, 600.f, 600.f, MaxScale, false), 1.f);
	TestEqual(TEXT("full speed below walk speed is safe"), R::TargetScale(1000.f, 600.f, 400.f, MaxScale, false), 1.f);
	TestEqual(TEXT("max scale at or below 1 is safe"), R::TargetScale(Full, Walk, Full, 0.8f, false), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpeedFOVApply, "Pressure.Camera.SpeedFOV.Apply", SpeedFOVFlags)
bool FSpeedFOVApply::RunTest(const FString&)
{
	using R = FPressureSpeedFOVRules;
	TestEqual(TEXT("scale 1 leaves base 90 exact"), R::ApplyScale(90.f, 1.f), 90.f);
	TestEqual(TEXT("a punch adds to the speed widening"), R::Combine(90.f, 105.f, 4.f), 109.f);
	TestEqual(TEXT("but together they stop at the limit"), R::Combine(120.f, 132.f, 5.f), R::MaxFOV);
	TestEqual(TEXT("a wider setting of your own is kept, not widened"), R::Combine(150.f, 156.f, 5.f), 150.f);
	TestEqual(TEXT("and a charge can still tighten it"), R::Combine(150.f, 150.f, -4.f), 146.f);
	TestEqual(TEXT("scale 1 leaves base 120 exact"), R::ApplyScale(120.f, 1.f), 120.f);
	TestEqual(TEXT("scale 1 leaves base 150 exact"), R::ApplyScale(150.f, 1.f), 150.f);

	// 2 * atan(tan(45 deg) * 1.3) = ~104.86 deg; 2 * atan(tan(60 deg) * 1.3) = ~132.11 deg.
	TestEqual(TEXT("base 90 at 1.3 widens to ~104.9"), R::ApplyScale(90.f, 1.3f), 104.86f, 0.05f);
	TestEqual(TEXT("base 120 at 1.3 widens to ~132.1"), R::ApplyScale(120.f, 1.3f), 132.11f, 0.05f);

	const float Wide150 = R::ApplyScale(150.f, 1.3f);
	TestTrue(TEXT("base 150 widens but stays under 180"), Wide150 > 150.f && Wide150 < 180.f && FMath::IsFinite(Wide150));
	return true;
}

#endif
