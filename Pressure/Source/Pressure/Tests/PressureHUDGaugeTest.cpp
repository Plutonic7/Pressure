// PRESSURE - canvas gauge presentation, independent of damage and rank rules.
#include "Misc/AutomationTest.h"
#include "PressureHUDGauge.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags GaugeHUDFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeWordTest, "Pressure.HUD.Gauge.State", GaugeHUDFlags)
bool FGaugeWordTest::RunTest(const FString&)
{
	using PressureHUDGauge::State;
	TestEqual(TEXT("Empty"), FString(State(0.f, true)), TEXT("STABLE"));
	TestEqual(TEXT("Before halfway"), FString(State(49.9f, false)), TEXT("STABLE"));
	TestEqual(TEXT("Halfway"), FString(State(50.f, false)), TEXT("WARM"));
	TestEqual(TEXT("Original plate"), FString(State(75.f, false)), TEXT("HIGH"));
	TestEqual(TEXT("Draining"), FString(State(80.f, true)), TEXT("VENTING"));
	TestEqual(TEXT("Warn through drain"), FString(State(90.f, true)), TEXT("CRITICAL"));
	TestEqual(TEXT("Held alive"), FString(State(FPressureGauge::Held(), false)), TEXT("CRITICAL"));
	TestEqual(TEXT("Finishing tolerance"), FString(State(99.995f, false)), TEXT("BURST"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeGlassTest, "Pressure.HUD.Gauge.Glass", GaugeHUDFlags)
bool FGaugeGlassTest::RunTest(const FString&)
{
	using PressureHUDGauge::CrackFrame;
	TestEqual(TEXT("Before the first step"), CrackFrame(9.9f), 0);
	TestEqual(TEXT("First step"), CrackFrame(10.f), 1);
	TestEqual(TEXT("Before original glass"), CrackFrame(69.9f), 6);
	TestEqual(TEXT("Original glass"), CrackFrame(70.f), 7);
	TestEqual(TEXT("Still alive"), CrackFrame(99.9f), 9);
	TestEqual(TEXT("Impact"), CrackFrame(100.f), 10);
	TestEqual(TEXT("Multi-step hit"), CrackFrame(94.f), 9);
	TestEqual(TEXT("Join with gauge"), CrackFrame(89.9f), 8);
	for (int32 I = 1; I <= 1000; ++I)
	{
		const int32 Step = CrackFrame(I / 10.f) - CrackFrame((I - 1) / 10.f);
		TestTrue(TEXT("No skips or reversals"), Step >= 0 && Step <= 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeSlotsTest, "Pressure.HUD.Gauge.Slots", GaugeHUDFlags)
bool FGaugeSlotsTest::RunTest(const FString&)
{
	using namespace PressureHUDGauge;
	using W = EPressureWeapon;
	TestTrue(TEXT("Vacant light slot"), Slot(2, W::Count, W::Count) == ESlot::Empty);
	TestTrue(TEXT("Earned pair"), Slot(4, W::Count, W::Count) == ESlot::Locked && Slot(5, W::Count, W::Count) == ESlot::Locked);
	TestTrue(TEXT("Pickup available"), Slot(6, W::Count, W::Shotgun) == ESlot::Empty);
	TestTrue(TEXT("Earned"), Slot(5, W::Railcannon, W::Shotgun) == ESlot::Filled);
	TestTrue(TEXT("Pickup selected"), Slot(6, W::Greatsword, W::Greatsword) == ESlot::Selected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeTitleProgressTest, "Pressure.HUD.Gauge.TitleProgress", GaugeHUDFlags)
bool FGaugeTitleProgressTest::RunTest(const FString&)
{
	using PressureHUDGauge::TitleProgress;
	TestEqual(TEXT("Impact"), TitleProgress(0.f, false), 0.f);
	TestEqual(TEXT("Halfway"), TitleProgress(.06f, false), .5f);
	TestEqual(TEXT("Hold until reset"), TitleProgress(3.f, false), 1.f);
	TestEqual(TEXT("Immediate with reduced motion"), TitleProgress(0.f, true), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeTitleImpactTest, "Pressure.HUD.Gauge.TitleImpact", GaugeHUDFlags)
bool FGaugeTitleImpactTest::RunTest(const FString&)
{
	using namespace PressureHUDGauge;
	TestEqual(TEXT("Lands large"), TitleScale(0.f, false), 1.065f);
	TestEqual(TEXT("Settled at 200 ms"), TitleScale(.2f, false), 1.f);
	TestTrue(TEXT("Settles monotonically"), TitleScale(.05f, false) > TitleScale(.1f, false));
	TestEqual(TEXT("Reduced motion is final size"), TitleScale(0.f, true), 1.f);
	TestEqual(TEXT("Flash peak"), TitleFlash(0.f, false), .68f);
	TestEqual(TEXT("Flash halfway"), TitleFlash(.06f, false), .34f);
	TestEqual(TEXT("Flash over"), TitleFlash(.12f, false), 0.f);
	TestEqual(TEXT("No flash with reduced motion"), TitleFlash(0.f, true), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeDrainTest, "Pressure.HUD.Gauge.Drain", GaugeHUDFlags)
bool FGaugeDrainTest::RunTest(const FString&)
{
	using namespace PressureHUDGauge;
	FGlass G = Advance({}, 0.f, .016f, false);
	G = Advance(G, 75.f, .016f, false);
	TestEqual(TEXT("Hit snaps"), G.Value, 70.f);
	G = Advance(G, 74.f, .1f, false);
	TestEqual(TEXT("Immediate drain from a mid-step hit"), G.Value, 70.f * (74.f / 75.f));
	for (int32 I = 73; I >= 67; --I)
	{
		G = Advance(G, I, .1f, false);
		TestEqual(TEXT("Linear across a threshold"), G.Value, 70.f * (I / 75.f));
	}
	const float Before = G.Value;
	G = Advance(G, 69.f, .016f, false);
	TestEqual(TEXT("Hit cannot shorten the cracks"), G.Value, Before);
	G = Advance(G, 85.f, .016f, false);
	TestEqual(TEXT("Hit during drain"), G.Value, 80.f);
	G = Advance(G, 84.f, .1f, true);
	TestEqual(TEXT("Second drain re-anchors even in reduced motion"), G.Value, 80.f * (84.f / 85.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeVentTest, "Pressure.HUD.Gauge.Vent", GaugeHUDFlags)
bool FGaugeVentTest::RunTest(const FString&)
{
	using namespace PressureHUDGauge;
	FGlass G = Advance({}, 95.f, .016f, false);
	TestEqual(TEXT("Join"), G.Value, 90.f);
	TestEqual(TEXT("Instant reduced vent"), Advance(G, 0.f, .016f, true).Value, 0.f);
	G = Advance(G, 0.f, .1f, false);
	TestEqual(TEXT("Fast vent midpoint"), G.Value, 45.f);
	TestEqual(TEXT("Vent complete"), Advance(G, 0.f, .1f, false).Value, 0.f);
	G = Advance(G, 100.f, .016f, false);
	TestEqual(TEXT("Finishing hit interrupts vent"), G.Value, 100.f);
	TestEqual(TEXT("Respawn clears immediately"), Advance(G, 0.f, .016f, false).Value, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugePulseTest, "Pressure.HUD.Gauge.Pulse", GaugeHUDFlags)
bool FGaugePulseTest::RunTest(const FString&)
{
	using namespace PressureHUDGauge;
	TestEqual(TEXT("No glow below critical"), Pulse(74.99f, .5f, 1.f, false), 0.f);
	TestEqual(TEXT("No pop on crossing"), Pulse(75.f, .5f, 0.f, false), 0.f);
	TestEqual(TEXT("One beat at critical"), BeatRate(75.f), 1.f);
	TestTrue(TEXT("Rate climbs"), BeatRate(95.f) > BeatRate(75.f) && BeatRate(99.9f) <= 1.6f);
	const float Low = Pulse(95.f, 0.f, 1.f, false);
	const float High = Pulse(95.f, .5f, 1.f, false);
	TestTrue(TEXT("Pressure raises peak"), High > Pulse(79.f, .5f, 1.f, false) &&
		Pulse(79.f, .5f, 1.f, false) > Pulse(75.f, .5f, 1.f, false));
	TestTrue(TEXT("Peak capped"), High > Low && Pulse(99.9f, .5f, 1.f, false) <= .367f);
	TestTrue(TEXT("Steady midpoint"), FMath::IsNearlyEqual(Pulse(95.f, 0.f, 1.f, true), (Low + High) * .5f));
	TestEqual(TEXT("No motion"), Pulse(95.f, .5f, 1.f, true), Pulse(95.f, 0.f, 1.f, true));
	TestEqual(TEXT("Pulse stops at death"), Pulse(100.f, .5f, 1.f, false), 0.f);
	TestEqual(TEXT("No overshoot"), BeatRate(110.f), 0.f);
	TestEqual(TEXT("Original flash"), HitFlash(0.f), .4f);
	TestEqual(TEXT("Flash ends"), HitFlash(.45f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeTintTest, "Pressure.HUD.Gauge.Tint", GaugeHUDFlags)
bool FGaugeTintTest::RunTest(const FString&)
{
	using PressureHUDGauge::DeathOpacity;
	TestEqual(TEXT("Death onset"), DeathOpacity(100.f, 0.f, false), 0.f);
	TestEqual(TEXT("Reduced motion instant"), DeathOpacity(100.f, 0.f, true), 1.f);
	TestEqual(TEXT("Follows title"), DeathOpacity(100.f, .06f, false), .875f);
	TestEqual(TEXT("Hold for choice"), DeathOpacity(100.f, 20.f, false), 1.f);
	TestEqual(TEXT("Respawn clears tint"), DeathOpacity(0.f, 20.f, false), 0.f);
	return true;
}

#endif
