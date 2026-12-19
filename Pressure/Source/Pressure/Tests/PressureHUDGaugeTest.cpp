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
	TestEqual(TEXT("Multi-step hit"), CrackFrame(94.f, 2), 9);
	TestEqual(TEXT("Drain slack"), CrackFrame(69.f, 7), 7);
	TestEqual(TEXT("Drop one step"), CrackFrame(68.9f, 7), 6);
	TestEqual(TEXT("No flicker on return"), CrackFrame(69.9f, 6), 6);
	TestEqual(TEXT("Respawn clear"), CrackFrame(0.f, 10), 0);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeSpreadTest, "Pressure.HUD.Gauge.Spread", GaugeHUDFlags)
bool FGaugeSpreadTest::RunTest(const FString&)
{
	using PressureHUDGauge::Spread;
	TestEqual(TEXT("Impact"), Spread(0.f, false), 0.f);
	TestEqual(TEXT("Halfway"), Spread(.155f, false), .5f);
	TestEqual(TEXT("Hold until reset"), Spread(3.f, false), 1.f);
	TestEqual(TEXT("Immediate with reduced motion"), Spread(0.f, true), 1.f);
	return true;
}

#endif
