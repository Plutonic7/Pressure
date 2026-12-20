// The pressure gauge that replaced health (Plan.md section 4).

#include "Misc/AutomationTest.h"
#include "Combat/PressureGauge.h"
#include "Combat/PressureRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags GaugeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using FGauge = FPressureGauge;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeDamage, "Pressure.Gauge.RisesWithDamage", GaugeFlags)
bool FGaugeDamage::RunTest(const FString&)
{
	TestEqual(TEXT("35 damage is 10%"), FGauge::Raise(0.f, 35.f), 10.f, 0.001f);
	TestEqual(TEXT("twice the damage, twice the pressure"), FGauge::Raise(20.f, 70.f), 40.f, 0.001f);
	TestEqual(TEXT("it stops at 100%"), FGauge::Raise(90.f, 100000.f), 100.f);
	TestEqual(TEXT("venting stops at 0%"), FGauge::Raise(5.f, -350.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeFinish, "Pressure.Gauge.WhoCanFinish", GaugeFlags)
bool FGaugeFinish::RunTest(const FString&)
{
	// From every starting pressure, a finishing hit must really reach the top and a held one must not.
	for (int32 i = 0; i <= 999; ++i)
	{
		const float Start = i * 0.1f;
		const float Finished = FGauge::Raise(Start, FPressureRules::Landed(Start, 100000.f, 3, false));
		const float Kept = FGauge::Raise(Start, FPressureRules::Landed(Start, 100000.f, 2, false));
		if (!FGauge::IsFull(Finished) || FGauge::IsFull(Kept) || Kept < Start)
		{
			AddError(FString::Printf(TEXT("from %.1f%%: A reached %f, B reached %f"), Start, Finished, Kept));
			return false;
		}
	}
	TestEqual(TEXT("a small hit lands in full"), FPressureRules::Landed(50.f, 8.f, 2, false), 8.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeDrain, "Pressure.Gauge.DrainsWhenQuiet", GaugeFlags)
bool FGaugeDrain::RunTest(const FString&)
{
	TestEqual(TEXT("holds during a fight"), FGauge::Drain(60.f, 3.9f, 1.f), 60.f);
	TestEqual(TEXT("then falls 10% a second"), FGauge::Drain(60.f, 4.f, 1.f), 50.f, 0.001f);
	TestEqual(TEXT("and stops at empty"), FGauge::Drain(3.f, 10.f, 1.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeBurst, "Pressure.Gauge.ExplosionAddsTen", GaugeFlags)
bool FGaugeBurst::RunTest(const FString&)
{
	TestEqual(TEXT("nearby players gain 10%"), FGauge::AfterBurst(30.f), 40.f, 0.001f);
	TestFalse(TEXT("but it never sets off another explosion"), FGauge::IsFull(FGauge::AfterBurst(95.f)));
	TestEqual(TEXT("and never lowers the gauge"), FGauge::AfterBurst(99.9f), 99.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaugeShown, "Pressure.Gauge.ShownNumber", GaugeFlags)
bool FGaugeShown::RunTest(const FString&)
{
	TestEqual(TEXT("empty"), FGauge::Shown(0.f), 0);
	TestEqual(TEXT("a scratch shows"), FGauge::Shown(0.3f), 1);
	TestEqual(TEXT("held just short of the top is 99"), FGauge::Shown(FGauge::Held()), 99);
	TestEqual(TEXT("100 is the explosion"), FGauge::Shown(100.f), 100);
	return true;
}

#endif
