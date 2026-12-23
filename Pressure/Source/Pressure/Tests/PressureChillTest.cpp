// Chill (Combat/PressureChill.h): the Freeze Ray's build-up, the slow it gives, the drain, and the momentum bleed-off.

#include "Misc/AutomationTest.h"
#include "Combat/PressureChill.h"
#include "PressureMovementComponent.h"
#include "Materials/Material.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ChillFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillBuildUpTest, "Pressure.Chill.BuildUp", ChillFlags)
bool FChillBuildUpTest::RunTest(const FString&)
{
	using R = FPressureChillRules;
	FPressureChill C;
	TestEqual(TEXT("starts at zero"), C.Value, 0.f);
	C.Hit();
	TestEqual(TEXT("one tick of the beam adds 2.5"), C.Value, 2.5f);
	for (int32 i = 1; i < 39; ++i) { C.Hit(); }
	TestTrue(TEXT("not full after 39 hits"), C.Value < R::Max);
	C.Hit();
	TestEqual(TEXT("full after 40 hits (2 s of beam)"), C.Value, R::Max);
	C.Hit();
	TestEqual(TEXT("and never past full"), C.Value, R::Max);
	C.Reset();
	TestEqual(TEXT("death resets it"), C.Value, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillSlowTest, "Pressure.Chill.Slow", ChillFlags)
bool FChillSlowTest::RunTest(const FString&)
{
	using R = FPressureChillRules;
	TestEqual(TEXT("no Chill, no slow"), R::SpeedScale(0.f), 1.f);
	TestEqual(TEXT("half Chill, 25% slower"), R::SpeedScale(50.f), 0.75f);
	TestEqual(TEXT("full Chill, 50% slower"), R::SpeedScale(100.f), 0.5f);
	TestEqual(TEXT("50% is the hard ceiling"), R::SpeedScale(1000.f), 0.5f);
	TestEqual(TEXT("bad values never speed you up"), R::SpeedScale(-10.f), 1.f);
	TestFalse(TEXT("no bar with no Chill"), R::ShowsBar(0.f));
	TestTrue(TEXT("the bar shows at any Chill"), R::ShowsBar(0.1f));
	TestEqual(TEXT("the bar is half full at 50"), R::BarFraction(50.f), 0.5f);
	TestEqual(TEXT("and full at the cap"), R::BarFraction(140.f), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillFrostScreenTest, "Pressure.Chill.FrostScreen", ChillFlags)
bool FChillFrostScreenTest::RunTest(const FString&)
{
	using R = FPressureChillRules;
	TestEqual(TEXT("no frost on your screen unchilled"), R::FrostReach(0.f), 0.f);
	TestEqual(TEXT("half Chill, half the reach"), R::FrostReach(50.f), R::MaxFrostReach * 0.5f);
	TestEqual(TEXT("full Chill, full reach"), R::FrostReach(100.f), R::MaxFrostReach);
	TestEqual(TEXT("and no further past the cap"), R::FrostReach(140.f), R::MaxFrostReach);
	TestTrue(TEXT("the centre of the screen always stays clear"), R::MaxFrostReach < 0.25f);
	TestTrue(TEXT("on your own screen when chilled"), R::FrostOnScreen(true, 10.f));
	TestFalse(TEXT("never on someone else's view"), R::FrostOnScreen(false, 100.f));
	TestFalse(TEXT("not without Chill"), R::FrostOnScreen(true, 0.f));
	const float OneFrame = R::FrostShown(0.f, R::MaxFrostReach, 1.f / 60.f, false);
	TestTrue(TEXT("a Chill step eases in, not jumps"), OneFrame > 0.f && OneFrame < R::MaxFrostReach);
	float Shown = 0.f;
	for (int32 i = 0; i < 60; ++i) { Shown = R::FrostShown(Shown, R::MaxFrostReach, 1.f / 60.f, false); }
	TestTrue(TEXT("and gets there within a second"), FMath::Abs(Shown - R::MaxFrostReach) < 0.001f);
	const float Thawing = R::FrostShown(0.02f, 0.f, 1.f / 60.f, false);
	TestTrue(TEXT("a thaw shrinks the last of it away, no blink"), Thawing > 0.f && Thawing < 0.02f);
	for (int32 i = 0; i < 60; ++i) { Shown = R::FrostShown(Shown, 0.f, 1.f / 60.f, false); }
	TestEqual(TEXT("and is fully gone within a second"), Shown, 0.f);
	TestEqual(TEXT("death: gone at once"), R::FrostShown(R::MaxFrostReach, 0.f, 1.f / 60.f, true), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillFrostMaterialTest, "Pressure.Chill.FrostMaterial", ChillFlags)
bool FChillFrostMaterialTest::RunTest(const FString&)
{
	// Made by Scripts/make_frost_screen_material.py; the character drives Reach on your own camera.
	const UMaterial* Frost = LoadObject<UMaterial>(nullptr, TEXT("/Game/Pressure/Effects/M_FrostScreen.M_FrostScreen"));
	if (!TestNotNull(TEXT("the frost material exists"), Frost))
	{
		return true;
	}
	TestEqual(TEXT("it is a post-process material"), (int32)Frost->MaterialDomain, (int32)MD_PostProcess);
	TestEqual(TEXT("drawn after tonemapping (no temporal jitter)"), (int32)Frost->BlendableLocation, (int32)BL_SceneColorAfterTonemapping);
	float Value = 0.f;
	TestTrue(TEXT("it has a Reach parameter"), Frost->GetScalarParameterValue(TEXT("Reach"), Value));
	TestEqual(TEXT("which starts with no frost"), Value, 0.f);
	TestFalse(TEXT("the frost is frozen: nothing in it moves (no Drift)"), Frost->GetScalarParameterValue(TEXT("Drift"), Value));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillHistoryTest, "Pressure.Chill.History", ChillFlags)
bool FChillHistoryTest::RunTest(const FString&)
{
	using H = FPressureChillHistory;
	auto Say = [](const H& History, float Claimed, double Now) { return H::Unpack(History.Accept(H::Pack(Claimed), Now)); };
	TestEqual(TEXT("a hit's 2.5 is sent exactly"), H::Unpack(H::Pack(2.5f)), 2.5f);
	TestEqual(TEXT("and a full bar"), H::Unpack(H::Pack(100.f)), 100.f);
	H History;
	TestEqual(TEXT("never chilled: claiming none is right"), Say(History, 0.f, 10.0), 0.f);
	TestEqual(TEXT("claiming Chill you never had gets none"), Say(History, 80.f, 10.0), 0.f);
	for (int32 i = 1; i <= 40; ++i) { History.Note(i * 2.5f, 10.0 + i * 0.05); } // full at 12.0
	TestEqual(TEXT("a client a tenth of a second behind is believed"), Say(History, 95.f, 12.0), 95.f);
	TestEqual(TEXT("so is an up-to-date one"), Say(History, 100.f, 12.0), 100.f);
	TestEqual(TEXT("but nobody can claim they were never chilled"), Say(History, 0.f, 12.0), 75.f, 2.5f);
	TestEqual(TEXT("0.6 s after the last change only the Chill as it is now will do"), Say(History, 50.f, 12.6), 100.f);
	History.Note(100.f, 12.6);
	TestEqual(TEXT("noting the same value changes nothing"), Say(History, 50.f, 12.6), 100.f);
	History.Note(0.f, 20.0);
	TestEqual(TEXT("just thawed: a client that hasn't heard is still believed"), Say(History, 100.f, 20.1), 100.f);
	TestEqual(TEXT("anything in between too"), Say(History, 40.f, 20.1), 40.f);
	TestEqual(TEXT("until half a second has gone"), Say(History, 100.f, 20.6), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillDrainTest, "Pressure.Chill.Drain", ChillFlags)
bool FChillDrainTest::RunTest(const FString&)
{
	FPressureChill C;
	for (int32 i = 0; i < 40; ++i) { C.Hit(); }
	for (int32 i = 0; i < 49; ++i) { C.Tick(0.1f); }
	TestEqual(TEXT("holds for 4.9 s after the last hit"), C.Value, 100.f);
	C.Tick(0.1f);
	TestEqual(TEXT("still full at exactly 5 s"), C.Value, 100.f);
	C.Tick(0.1f);
	TestEqual(TEXT("then drains at 100 a second"), C.Value, 90.f, 0.01f);
	C.Hit();
	C.Tick(1.f);
	TestEqual(TEXT("a new hit stops the drain"), C.Value, 92.5f, 0.01f);
	for (int32 i = 0; i < 40; ++i) { C.Tick(0.1f); }
	TestEqual(TEXT("and restarts the 5 s wait"), C.Value, 92.5f, 0.01f);
	C.Tick(0.5f);
	C.Tick(2.f);
	TestEqual(TEXT("gone within a second of draining, never below zero"), C.Value, 0.f);
	FPressureChill Late;
	Late.Hit();
	Late.Tick(5.05f);
	TestEqual(TEXT("a long frame drains only the part past 5 s"), Late.Value, 0.f);
	FPressureChill Edge;
	for (int32 i = 0; i < 40; ++i) { Edge.Hit(); }
	Edge.Tick(5.05f);
	TestEqual(TEXT("so a frame ending 0.05 s past the wait drains 5"), Edge.Value, 95.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillBleedTest, "Pressure.Chill.Bleed", ChillFlags)
bool FChillBleedTest::RunTest(const FString&)
{
	using R = FPressureChillRules;
	TestEqual(TEXT("under the chilled limit: untouched"), R::BleedSpeed(500.f, 950.f, 1.f / 240.f), 500.f);
	const float OneFrame = R::BleedSpeed(1900.f, 950.f, 1.f / 240.f);
	TestTrue(TEXT("over it: not cut in one frame"), OneFrame > 1850.f && OneFrame < 1900.f);
	float Speed = 1900.f;
	for (int32 i = 0; i < 120; ++i) { Speed = R::BleedSpeed(Speed, 950.f, 1.f / 240.f); }
	TestTrue(TEXT("over half a second it bleeds nearly all the way down"), Speed - 950.f < 950.f * 0.06f);
	TestTrue(TEXT("but never below the limit"), Speed >= 950.f);
	float Slow = 1900.f;
	for (int32 i = 0; i < 30; ++i) { Slow = R::BleedSpeed(Slow, 950.f, 1.f / 60.f); }
	TestEqual(TEXT("the same at 60 fps as at 240"), Slow, Speed, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillMovementLimitTest, "Pressure.Chill.MovementLimit", ChillFlags)
bool FChillMovementLimitTest::RunTest(const FString&)
{
	using M = UPressureMovementComponent;
	const float Dt = 1.f / 240.f;
	const FVector Fast(1900.f, 0.f, -300.f);
	TestEqual(TEXT("no Chill: the old hard cap, nothing bleeds"), M::ApplyChillLimit(FVector(1800.f, 0.f, 0.f), 1900.f, 1.f, Dt), FVector(1800.f, 0.f, 0.f));
	TestEqual(TEXT("no Chill: still clamped at the cap"), M::ApplyChillLimit(FVector(2500.f, 0.f, 0.f), 1900.f, 1.f, Dt).X, 1900.0, 0.01);
	const FVector Chilled = M::ApplyChillLimit(Fast, 1900.f, 0.5f, Dt);
	TestTrue(TEXT("full Chill: momentum isn't cut in a frame"), Chilled.X > 1850.f && Chilled.X < 1900.f);
	TestEqual(TEXT("falling speed untouched"), Chilled.Z, -300.0);
	const FVector Diagonal = M::ApplyChillLimit(FVector(1200.f, 1200.f, 0.f), 1900.f, 0.5f, Dt);
	TestTrue(TEXT("keeps your direction"), FMath::IsNearlyEqual(Diagonal.X, Diagonal.Y, 0.01));
	FVector V = Fast;
	for (int32 i = 0; i < 240; ++i) { V = M::ApplyChillLimit(V, 1900.f, 0.5f, Dt); }
	TestEqual(TEXT("after a second, down to the chilled limit"), V.Size2D(), 950.0, 5.0);
	TestEqual(TEXT("under the chilled limit: untouched"), M::ApplyChillLimit(FVector(600.f, 0.f, 0.f), 1900.f, 0.5f, Dt), FVector(600.f, 0.f, 0.f));
	return true;
}

#endif
