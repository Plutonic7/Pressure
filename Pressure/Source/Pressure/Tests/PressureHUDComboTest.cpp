// PRESSURE - the combo meter's layout and motion, without a canvas.
#include "Misc/AutomationTest.h"
#include "Combat/PressureRules.h"
#include "PressureHUDCombo.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ComboHUDFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using namespace PressureHUDCombo;

	FChange ChangeAt(int32 Old, int32 New, float Age)
	{
		FChange C;
		C.Old = Old;
		C.New = New;
		C.Age = Age;
		return C;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboLetterTest, "Pressure.HUD.Combo.Letters", ComboHUDFlags)
bool FComboLetterTest::RunTest(const FString&)
{
	TestEqual(TEXT("a letter for every rank"), Ranks, FPressureRules::MaxRank + 1);
	for (int32 Rank = 0; Rank < Ranks; ++Rank)
	{
		const FLetter& L = Letter(Rank);
		TestTrue(TEXT("the cell is inside the sheet"), L.U + L.CellW <= 2048.f && L.V + 512.f <= 1024.f);
		TestTrue(TEXT("not stretched"), FMath::IsNearlyEqual(L.W / L.H, L.CellW / 512.f, .002f));
		TestTrue(TEXT("the steel is inside its cell"), L.X <= -L.RX && L.Y <= -L.RY && L.X + L.W >= L.RX && L.Y + L.H >= L.RY);
		TestTrue(TEXT("and on the screen"), L.RX * MeterScale < FromRight && L.RY * MeterScale < FromTop);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboChangeTest, "Pressure.HUD.Combo.Breakthrough", ComboHUDFlags)
bool FComboChangeTest::RunTest(const FString&)
{
	TestEqual(TEXT("the old rank holds"), VisibleRank(ChangeAt(3, 4, .14f), false), 3);
	TestEqual(TEXT("until the new letter lands"), VisibleRank(ChangeAt(3, 4, .15f), false), 4);
	TestEqual(TEXT("losing a rank shows at once"), VisibleRank(ChangeAt(4, 3, 0.f), false), 3);
	TestEqual(TEXT("so does Reduce motion"), VisibleRank(ChangeAt(3, 4, 0.f), true), 4);
	TestEqual(TEXT("nothing before the first rank"), VisibleRank(ChangeAt(-1, 1, 0.f), false), -1);

	float Last = 0.f;
	for (float Age = 0.f; Age < ChangeTime; Age += .005f)
	{
		const float Scale = LetterScale(ChangeAt(3, 4, Age));
		TestTrue(TEXT("the letter only comes forward, and never past the surface"), Scale >= Last && Scale <= 1.f + KINDA_SMALL_NUMBER);
		Last = Scale;
	}
	TestEqual(TEXT("it ends at full size"), Last, 1.f, .001f);
	TestEqual(TEXT("and solid"), LetterAlpha(ChangeAt(3, 4, ChangeTime), false), 1.f, .001f);
	TestEqual(TEXT("no flash before impact"), Flash(ChangeAt(3, 4, .1f)), 0.f);
	TestTrue(TEXT("a flash on impact"), Flash(ChangeAt(3, 4, .15f)) > .5f);
	TestEqual(TEXT("none when you lose a rank"), Flash(ChangeAt(4, 3, .15f)), 0.f);
	TestEqual(TEXT("no kick at rest"), Kick(ChangeAt(3, 4, 5.f)), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboBurstTest, "Pressure.HUD.Combo.Burst", ComboHUDFlags)
bool FComboBurstTest::RunTest(const FString&)
{
	for (int32 Old = 0; Old + 1 < Ranks; ++Old)
	{
		const TArray<FChip> Chips = Cut(Old);
		const FLetter& L = Letter(Old);
		FVector2f Lo(0.f, 0.f), Hi(0.f, 0.f);
		for (const FChip& Chip : Chips)
		{
			for (const FVector2f& P : Chip.P) { Lo = FVector2f::Min(Lo, P); Hi = FVector2f::Max(Hi, P); }
		}
		TestTrue(TEXT("the pieces cover the whole letter"), Lo.X <= -L.RX && Lo.Y <= -L.RY && Hi.X >= L.RX && Hi.Y >= L.RY);

		const FBurst Whole = Burst(ChangeAt(Old, Old + 1, 0.f)), Open = Burst(ChangeAt(Old, Old + 1, .25f)), Gone = Burst(ChangeAt(Old, Old + 1, ChangeTime));
		TestEqual(TEXT("whole at the start"), Whole.Life, 0.f);
		TestEqual(TEXT("gone at the end"), Gone.Alpha, 0.f, .001f);
		FVector2f Drift(0.f, 0.f);
		for (const FChip& Chip : Chips)
		{
			TestTrue(TEXT("pieces start exactly in place"), Fly(Chip, 0, Old + 1, Whole).Equals(Chip.P[0], .001f));
			const FVector2f Middle = (Fly(Chip, 0, Old + 1, Open) + Fly(Chip, 1, Old + 1, Open) + Fly(Chip, 2, Old + 1, Open)) / 3.f;
			TestTrue(TEXT("outwards, never inwards"), Middle.Size() >= Chip.Middle.Size() - .01f);
			TestTrue(TEXT("in a straight line from the centre"), FMath::Abs(FVector2f::CrossProduct(Middle.GetSafeNormal(), Chip.Middle.GetSafeNormal())) < .01f);
			Drift += Middle / Chips.Num();
		}
		TestTrue(TEXT("no falling: the burst stays centred"), Drift.Size() < 6.f);
	}
	const FBurst Up = Burst(ChangeAt(3, 4, .3f)), Down = Burst(ChangeAt(4, 3, .2f));
	TestTrue(TEXT("losing a rank is a smaller break"), Down.Force < Up.Force);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboShardTest, "Pressure.HUD.Combo.Shards", ComboHUDFlags)
bool FComboShardTest::RunTest(const FString&)
{
	TestEqual(TEXT("D and C have none"), Shards(0).Num() + Shards(1).Num(), 0);
	for (int32 Rank = 2; Rank < Ranks; ++Rank)
	{
		TestTrue(TEXT("some from B up"), Shards(Rank).Num() > 10);
		TestTrue(TEXT("never enough to matter for the frame rate"), Shards(Rank).Num() <= 83);
	}
	TestEqual(TEXT("the heat is charge times time left"), Fill(.5f, .5f), .25f);
	TestEqual(TEXT("clamped"), Fill(2.f, 1.5f), 1.f);
	return true;
}

#endif
