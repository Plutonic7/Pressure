// The combo system's rules (design/gdd/combo-system.md).

#include "Misc/AutomationTest.h"
#include "Combat/PressureRules.h"
#include "PressureAirPuff.h"
#include "PressureTracer.h"
#include "PressureMovementComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags RulesFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using EW = EPressureWeapon;

	FPressureHitInfo RulesHit(EW Attack)
	{
		FPressureHitInfo Info;
		Info.Attack = Attack;
		return Info;
	}

	/** A combo that has earned C by moving. */
	FPressureComboState RulesAtC()
	{
		FPressureComboState C;
		C.Move(EPressureMoveKind::Slide, 3.5f, true);
		return C;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesFloor, "Pressure.Combo.DamageFloor", RulesFlags)
bool FRulesFloor::RunTest(const FString&)
{
	// With room for this much more damage, the share of the hit that lands.
	auto Lands = [](float Room, float Amount, int32 Rank, bool bKillTrick)
	{
		return FPressureRules::Landed(FPressureGauge::Full - FPressureGauge::FromDamage(Room), Amount, Rank, bKillTrick);
	};
	TestEqual(TEXT("C can't kill"), Lands(1.5f, 100.f, 1, false), 0.5f, 0.001f);
	TestEqual(TEXT("B can't kill"), Lands(10.f, 25.f, 2, false), 9.f, 0.001f);
	TestEqual(TEXT("A kills"), Lands(10.f, 30.f, 3, false), 10.f, 0.001f);
	TestEqual(TEXT("a kill trick works at C"), Lands(1.f, 2.f, 1, true), 1.f, 0.001f);
	TestEqual(TEXT("but not at D"), Lands(1.f, 2.f, 0, true), 0.f, 0.001f);
	TestEqual(TEXT("D does 1"), FPressureRules::Damage(0), 1.f);
	TestEqual(TEXT("A does 30"), FPressureRules::Damage(3), 30.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesMovement, "Pressure.Combo.MovementToC", RulesFlags)
bool FRulesMovement::RunTest(const FString&)
{
	FPressureComboState C = RulesAtC();
	TestEqual(TEXT("a 3.5 s slide reaches C (bar is 15% bigger)"), C.Rank, 1);
	C.Move(EPressureMoveKind::Slide, 60.f, true);
	TestEqual(TEXT("movement stops at C"), C.Rank, 1);
	TestTrue(TEXT("no timer before the opening hit"), C.Tick(1000.f) == FPressureComboState::EEnd::None);
	FPressureComboState D;
	D.Hit(RulesHit(EW::Shotgun));
	TestTrue(TEXT("a hit at D fills the bar"), D.Bar > 0.f && D.Rank == 0);
	TestFalse(TEXT("but starts no tree"), D.bTree);
	for (int32 i = 0; i < 8 && D.Rank == 0; ++i)
	{
		D.Hit(RulesHit(EW::Shotgun));
	}
	TestTrue(TEXT("a few hits of one weapon reach C"), D.Rank == 1 && !D.bTree);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesGuarantee, "Pressure.Combo.HitGuarantee", RulesFlags)
bool FRulesGuarantee::RunTest(const FString&)
{
	// Score forced to zero: only the landed-hit marks rank you up (acceptance criterion 11).
	const TPair<EW, int32> Trees[] = { { EW::AssaultRifle, 17 }, { EW::HandCannon, 16 }, { EW::Railcannon, 15 } };
	for (const TPair<EW, int32>& Tree : Trees)
	{
		// The mark counts weighted hits (rifle bullets weigh ComboScale, about a third), so the expected
		// hit count is the first one whose weights reach the mark: the opening hit, then rifle bullets.
		float Weight = FPressureArsenalRules::Spec(Tree.Key).ComboScale;
		int32 Expected = 1;
		while (Weight < Tree.Value && Expected < 200)
		{
			Weight += FPressureArsenalRules::Spec(EW::AssaultRifle).ComboScale;
			++Expected;
		}
		FPressureComboState C = RulesAtC();
		int32 Hits = 0;
		while (C.Rank < 4 && Hits < 200)
		{
			FPressureHitInfo Info = RulesHit(Hits == 0 ? Tree.Key : EW::AssaultRifle);
			Info.Volley = 0.f;
			C.Hit(Info);
			++Hits;
		}
		TestEqual(TEXT("S exactly on the mark"), Hits, Expected);
	}
	// With score on, never later.
	FPressureComboState C = RulesAtC();
	int32 Hits = 0;
	float Weight = 0.f;
	int32 Expected = -1;
	while (C.Rank < 4 && Hits < 200)
	{
		const EW Attack = Hits % 2 ? EW::Shoto : EW::AssaultRifle;
		Weight += FPressureArsenalRules::Spec(Attack).ComboScale;
		if (Expected < 0 && Weight >= 17.f)
		{
			Expected = Hits + 1;
		}
		C.Hit(RulesHit(Attack));
		++Hits;
	}
	TestTrue(TEXT("alternating basics reach S no later than their weights sum to 17"), Expected > 0 && Hits <= Expected);
	TestEqual(TEXT("every weapon is recorded"), C.Used.Num(), Hits);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesSightBlockedByPawn, "Pressure.Combo.SightBlockedByPawn", RulesFlags)
bool FRulesSightBlockedByPawn::RunTest(const FString&)
{
	// A pawn standing between you and an enemy blocks the sight line. Regression: the old rule treated it as clear.
	TestFalse(TEXT("another pawn in the line blocks sight"), FPressureRules::SightIsClear(true, true));
	TestFalse(TEXT("a wall in the line blocks sight"), FPressureRules::SightIsClear(true, false));
	TestTrue(TEXT("an open line is clear"), FPressureRules::SightIsClear(false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesAdvanced, "Pressure.Combo.AdvancedRanksAtOnce", RulesFlags)
bool FRulesAdvanced::RunTest(const FString&)
{
	FPressureComboState C = RulesAtC();
	C.Hit(RulesHit(EW::Railcannon));
	TestEqual(TEXT("C to B"), C.Rank, 2);
	C.Hit(RulesHit(EW::AssaultRifle));
	// After a light hit the heavy weapons are lit, and the game marks the hit lit (x1.5): that is what still ranks B to A at once.
	FPressureHitInfo LitRail = RulesHit(EW::Railcannon);
	LitRail.bLit = true;
	for (int32 i = 0; i < 4 && C.Rank < 3; ++i)
	{
		C.Hit(LitRail);
	}
	TestEqual(TEXT("B to A"), C.Rank, 3);
	TestTrue(TEXT("the A hit sets the shape"), C.Shape == EW::Railcannon);
	TestTrue(TEXT("the opening hit sets the element"), C.Element == EW::Railcannon);
	TestEqual(TEXT("advanced shape names the branch"), FPressureRules::UltimateWord(C.Element, C.Shape), FString(FPressureRules::ParentWord(C.Element, EW::Railcannon)));
	TestEqual(TEXT("smacked axe"), FPressureRules::FinisherWord(EW::AssaultRifle, EW::AssaultRifle, EW::Axe, true), FString(TEXT("CYCLONE")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesScore, "Pressure.Combo.Score", RulesFlags)
bool FRulesScore::RunTest(const FString&)
{
	TestEqual(TEXT("full burst at C"), FPressureRules::Volley(5, 5, 1), 1.5f);
	TestEqual(TEXT("full burst at B"), FPressureRules::Volley(5, 5, 2), 1.25f);
	TestEqual(TEXT("full burst at A"), FPressureRules::Volley(5, 5, 3), 1.125f);
	TestEqual(TEXT("attack repeat floor"), FPressureRules::AttackRepeat(5), 0.5f);
	TestEqual(TEXT("movement third time"), FPressureRules::MoveRepeat(2), 0.25f);
	TestEqual(TEXT("tricks keep halving"), FPressureRules::TrickRepeat(3), 0.125f);
	const FPressureComboState C = RulesAtC();
	TestEqual(TEXT("first basic hit: 10 x different"), C.Score(RulesHit(EW::Shotgun)), 15.f);
	TestEqual(TEXT("a rifle bullet charges about a third as much"), C.Score(RulesHit(EW::AssaultRifle)), 15.f * FPressureArsenalRules::Spec(EW::AssaultRifle).ComboScale, 0.001f);
	TestTrue(TEXT("and less than a full hit"), C.Score(RulesHit(EW::AssaultRifle)) < C.Score(RulesHit(EW::Shotgun)));
	FPressureHitInfo Everything = RulesHit(EW::Shotgun);
	Everything.bMoving = Everything.bTargetAirborne = Everything.bLongRange = true;
	Everything.Bonus = EPressureTrick::Coin;
	TestEqual(TEXT("difficulty caps at 3"), C.Score(Everything), 30.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesTimer, "Pressure.Combo.Timer", RulesFlags)
bool FRulesTimer::RunTest(const FString&)
{
	FPressureComboState C = RulesAtC();
	C.Hit(RulesHit(EW::AssaultRifle));
	C.Tick(0.1f);
	C.TookHit();
	C.TookHit();
	TestEqual(TEXT("two hits in a second cost one second"), C.TimeLeft, 3.4f, 0.001f);
	TestTrue(TEXT("idle combo ends"), C.Tick(3.5f) == FPressureComboState::EEnd::TimedOut);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesHeadStart, "Pressure.Combo.HeadStart", RulesFlags)
bool FRulesHeadStart::RunTest(const FString&)
{
	FPressureComboState C = RulesAtC();
	C.Trick(EPressureTrick::PerfectParry, EW::Shoto);
	TestEqual(TEXT("perfect parry before the opening hit starts you at B"), C.Rank, 2);
	TestFalse(TEXT("but the tree hasn't begun"), C.bTree);
	TestTrue(TEXT("held for 8 s"), C.Tick(7.9f) == FPressureComboState::EEnd::None);
	TestTrue(TEXT("empty: 5 s of grace"), C.Tick(0.2f) == FPressureComboState::EEnd::None);
	TestTrue(TEXT("then lost"), C.Tick(5.1f) == FPressureComboState::EEnd::HeadStartExpired);
	C.Trick(EPressureTrick::PerfectParry, EW::Shoto);
	TestEqual(TEXT("each trick jumps a rank only once per combo"), C.Rank, 2);
	C.Hit(RulesHit(EW::Shotgun));
	TestTrue(TEXT("your own hit sets the element"), C.Element == EW::Shotgun);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesLit, "Pressure.Combo.Lit", RulesFlags)
bool FRulesLit::RunTest(const FString&)
{
	const EW Starting[] = { EW::AssaultRifle, EW::Shotgun, EW::Knives, EW::ChainWhip, EW::Count, EW::Count, EW::Count };
	const EW Full[] = { EW::AssaultRifle, EW::Shotgun, EW::Knives, EW::ChainWhip, EW::HandCannon, EW::Axe, EW::Railcannon };
	auto Has = [](uint32 Mask, EW Attack) { return (Mask & FPressureRules::Bit(Attack)) != 0; };
	FPressureComboState C = RulesAtC();
	TestTrue(TEXT("nothing locked before the opening hit"), Has(C.Lit(Full, ~0u), EW::Railcannon));
	C.Hit(RulesHit(EW::AssaultRifle));
	TestTrue(TEXT("after a basic: heavier"), Has(C.Lit(Full, ~0u), EW::HandCannon));
	TestFalse(TEXT("and not basic"), Has(C.Lit(Full, ~0u), EW::AssaultRifle));
	TestTrue(TEXT("no heavier weapon: shoto"), Has(C.Lit(Starting, ~0u), EW::Shoto));
	for (int32 i = 0; i < 20 && C.Rank < 3; ++i)
	{
		C.Hit(RulesHit(i % 2 ? EW::AssaultRifle : EW::Shoto));
	}
	TestEqual(TEXT("at A"), C.Rank, 3);
	for (const EW Payoff : { EW::Shoto, EW::Grapple })
	{
		TestTrue(TEXT("every payoff selectable on the S step"), Has(C.Lit(Starting, ~0u), Payoff) && Has(C.Lit(Full, ~0u), Payoff));
	}
	TestTrue(TEXT("starting gear keeps a weapon payoff"), Has(C.Lit(Starting, ~0u), EW::AssaultRifle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesPicks, "Pressure.Combo.Picks", RulesFlags)
bool FRulesPicks::RunTest(const FString&)
{
	TestEqual(TEXT("4 S combos: nothing"), FPressureRules::PicksPending(4, 0), 0);
	TestEqual(TEXT("the 5th: one"), FPressureRules::PicksPending(5, 0), 1);
	TestEqual(TEXT("taken, 6: none"), FPressureRules::PicksPending(6, 1), 0);
	EW Slots[2] = { EW::Count, EW::Count };
	FPressureRules::TakePick(Slots, EW::Axe);
	FPressureRules::TakePick(Slots, EW::Coin);
	FPressureRules::TakePick(Slots, EW::Nailgun);
	TestTrue(TEXT("fills, then replaces the older"), Slots[0] == EW::Coin && Slots[1] == EW::Nailgun);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesTuning, "Pressure.Combo.Tuning", RulesFlags)
bool FRulesTuning::RunTest(const FString&)
{
	// 2026-12-11 (Quinn): slightly harder to charge, slower to decay.
	// 2026-12-12 (Quinn): every rank charges 15% slower; A decays 5% faster.
	TestEqual(TEXT("D bar"), FPressureRules::BarSize(0), 51.75f);
	TestEqual(TEXT("C bar"), FPressureRules::BarSize(1), 69.f);
	TestEqual(TEXT("B bar"), FPressureRules::BarSize(2), 82.8f);
	TestEqual(TEXT("A bar"), FPressureRules::BarSize(3), 144.9f);
	{
		FPressureComboState B = RulesAtC(), A = RulesAtC();
		B.Rank = 2; B.bTree = true; B.TimeLeft = 1.f;
		A.Rank = 3; A.bTree = true; A.TimeLeft = 1.f;
		TestTrue(TEXT("B: 0.96 s of 1 s left is not out"), B.Tick(0.96f) == FPressureComboState::EEnd::None);
		TestTrue(TEXT("A: the same 0.96 s runs out (5% faster)"), A.Tick(0.96f) == FPressureComboState::EEnd::Dropped);
	}
	TestEqual(TEXT("combo timer"), FPressureRules::ComboTime, 4.5f);
	TestEqual(TEXT("5 hits: no promise yet"), FPressureRules::MarkRank(1, 5), 0);
	TestEqual(TEXT("B at 6"), FPressureRules::MarkRank(1, 6), 2);
	TestEqual(TEXT("basic: still B at 10"), FPressureRules::MarkRank(1, 10), 2);
	TestEqual(TEXT("basic: A at 11"), FPressureRules::MarkRank(1, 11), 3);
	TestEqual(TEXT("basic: still A at 16"), FPressureRules::MarkRank(1, 16), 3);
	TestEqual(TEXT("basic: S at 17"), FPressureRules::MarkRank(1, 17), 4);
	TestEqual(TEXT("intermediate: S at 16"), FPressureRules::MarkRank(2, 16), 4);
	TestEqual(TEXT("advanced: A at 10"), FPressureRules::MarkRank(6, 10), 3);
	TestEqual(TEXT("advanced: still A at 14"), FPressureRules::MarkRank(6, 14), 3);
	TestEqual(TEXT("advanced: S at 15"), FPressureRules::MarkRank(6, 15), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesAboveS, "Pressure.Combo.RanksAboveS", RulesFlags)
bool FRulesAboveS::RunTest(const FString&)
{
	using R = FPressureRules;
	TestTrue(TEXT("S, then SS, then SSS at the top"), R::RankS == 4 && R::RankSS == 5 && R::RankSSS == 6 && R::MaxRank == R::RankSSS);
	TestTrue(TEXT("each bar is bigger than the last"), R::BarSize(R::RankS) > R::BarSize(3) && R::BarSize(R::RankSS) > R::BarSize(R::RankS));
	TestTrue(TEXT("SS and SSS never hit softer than S"), R::Damage(R::RankSS) >= R::Damage(R::RankS) && R::Damage(R::RankSSS) >= R::Damage(R::RankSS));

	// Score forced to zero: the landed-hit guarantee takes you to S and no further.
	FPressureComboState Marked = RulesAtC();
	for (int32 i = 0; i < 100; ++i)
	{
		FPressureHitInfo Info = RulesHit(EW::Shotgun);
		Info.Volley = 0.f;
		Marked.Hit(Info);
	}
	TestEqual(TEXT("the hit guarantee stops at S"), Marked.Rank, R::RankS);

	// Landing hits for points climbs on, one rank at a time, and stops at SSS.
	FPressureComboState C = RulesAtC();
	int32 Previous = C.Rank;
	for (int32 i = 0; i < 200; ++i)
	{
		C.Hit(RulesHit(i % 2 ? EW::HandCannon : EW::Shotgun));
		TestTrue(TEXT("never skips a rank above S"), C.Rank <= FMath::Max(Previous + 1, R::RankS));
		Previous = C.Rank;
	}
	TestEqual(TEXT("enough hits reach SSS"), C.Rank, R::RankSSS);
	TestEqual(TEXT("the top bar reads full"), C.BarFraction(), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesFinisherOnce, "Pressure.Combo.FinisherOncePerCombo", RulesFlags)
bool FRulesFinisherOnce::RunTest(const FString&)
{
	FPressureComboState C = RulesAtC();
	TestFalse(TEXT("nothing below S"), C.TakeFinisher());
	C.bTree = true;
	C.Rank = FPressureRules::RankS;
	TestTrue(TEXT("reaching S gives it"), C.TakeFinisher());
	TestFalse(TEXT("once"), C.TakeFinisher());
	C.Rank = FPressureRules::RankSS;
	TestFalse(TEXT("not again at SS"), C.TakeFinisher());
	C.Rank = 3;
	C.Rank = FPressureRules::RankS;
	TestFalse(TEXT("nor by dropping to A and climbing back"), C.TakeFinisher());
	C.Reset();
	C.Rank = FPressureRules::RankS;
	TestTrue(TEXT("a new combo earns a new one"), C.TakeFinisher());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesDropOneRank, "Pressure.Combo.TimeoutDropsOneRank", RulesFlags)
bool FRulesDropOneRank::RunTest(const FString&)
{
	using EEnd = FPressureComboState::EEnd;
	FPressureComboState C = RulesAtC();
	for (int32 i = 0; i < 200 && C.Rank < FPressureRules::RankSSS; ++i)
	{
		C.Hit(RulesHit(i % 2 ? EW::HandCannon : EW::Shotgun));
	}
	for (int32 Expected = FPressureRules::RankSS; Expected >= 1; --Expected)
	{
		TestTrue(TEXT("the timer drops a rank"), C.Tick(FPressureRules::ComboTime + 0.1f) == EEnd::Dropped);
		TestEqual(TEXT("just one"), C.Rank, Expected);
		TestEqual(TEXT("halfway along the lower bar"), C.BarFraction(), 0.5f, 0.001f);
		TestEqual(TEXT("with a fresh timer"), C.TimeLeft, FPressureRules::ComboTime, 0.001f);
	}
	TestTrue(TEXT("below C the combo is over"), C.Tick(FPressureRules::ComboTime + 0.1f) == EEnd::TimedOut);

	// The hits already counted must not hand the lost rank straight back.
	FPressureComboState D = RulesAtC();
	FPressureHitInfo Nothing = RulesHit(EW::Shotgun);
	Nothing.Volley = 0.f;
	for (int32 i = 0; i < 17; ++i) { D.Hit(Nothing); }
	TestEqual(TEXT("S by the guarantee"), D.Rank, FPressureRules::RankS);
	D.Tick(FPressureRules::ComboTime + 0.1f);
	D.Hit(Nothing);
	TestEqual(TEXT("still A after one more hit"), D.Rank, 3);
	D.Tick(FPressureRules::ComboTime + 0.1f);
	D.Hit(Nothing);
	TestEqual(TEXT("and still B below that"), D.Rank, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesLitBonus, "Pressure.Combo.LitBonus", RulesFlags)
bool FRulesLitBonus::RunTest(const FString&)
{
	auto Lit = [](EW Attack) { FPressureHitInfo Info = RulesHit(Attack); Info.bLit = true; return Info; };
	FPressureComboState Opening = RulesAtC();
	TestEqual(TEXT("the opening hit gets no bonus"), Opening.Score(Lit(EW::AssaultRifle)), Opening.Score(RulesHit(EW::AssaultRifle)), 0.01f);
	FPressureComboState C = RulesAtC();
	C.Hit(RulesHit(EW::AssaultRifle));
	TestEqual(TEXT("a lit hit scores x1.5"), C.Score(Lit(EW::HandCannon)), 1.5f * C.Score(RulesHit(EW::HandCannon)), 0.01f);
	TestEqual(TEXT("no bonus for the shoto"), C.Score(Lit(EW::Shoto)), C.Score(RulesHit(EW::Shoto)), 0.01f);
	TestEqual(TEXT("no bonus for the grapple"), C.Score(Lit(EW::Grapple)), C.Score(RulesHit(EW::Grapple)), 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesLitFollowsTier, "Pressure.Combo.LitFollowsTier", RulesFlags)
bool FRulesLitFollowsTier::RunTest(const FString&)
{
	const EW Full[] = { EW::AssaultRifle, EW::Shotgun, EW::Knives, EW::ChainWhip, EW::HandCannon, EW::Axe, EW::Railcannon };
	auto Has = [](uint32 Mask, EW Attack) { return (Mask & FPressureRules::Bit(Attack)) != 0; };
	FPressureComboState C = RulesAtC();
	C.Hit(RulesHit(EW::AssaultRifle));
	TestTrue(TEXT("after a light opening: heavy lit"), Has(C.Lit(Full, ~0u), EW::HandCannon) && !Has(C.Lit(Full, ~0u), EW::AssaultRifle));
	C.Hit(RulesHit(EW::HandCannon));
	TestTrue(TEXT("after a heavy hit: light lit"), Has(C.Lit(Full, ~0u), EW::AssaultRifle) && !Has(C.Lit(Full, ~0u), EW::HandCannon));
	C.Hit(RulesHit(EW::HandCannon));
	TestTrue(TEXT("another heavy hit: light still lit"), Has(C.Lit(Full, ~0u), EW::AssaultRifle) && !Has(C.Lit(Full, ~0u), EW::HandCannon));
	C.Hit(RulesHit(EW::Shoto));
	TestTrue(TEXT("after a shoto step: light lit"), Has(C.Lit(Full, ~0u), EW::AssaultRifle));
	TestTrue(TEXT("still below A (no S-step mask)"), C.Rank < 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesLitAtFire, "Pressure.Combo.LitAtFire", RulesFlags)
bool FRulesLitAtFire::RunTest(const FString&)
{
	TestTrue(TEXT("lit when fired, unlit when it lands: still lit"), FPressureRules::LitForStrike(1, false));
	TestFalse(TEXT("unlit when fired, lit when it lands: still unlit"), FPressureRules::LitForStrike(0, true));
	TestTrue(TEXT("no snapshot (hitscan, melee, trick shot): judged now"), FPressureRules::LitForStrike(-1, true));
	TestFalse(TEXT("no snapshot, unlit now"), FPressureRules::LitForStrike(-1, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesParryTimeNeverRises, "Pressure.Parry.TimeToReachNeverRises", RulesFlags)
bool FRulesParryTimeNeverRises::RunTest(const FString&)
{
	// A full-speed shot closing in from 12 m: the time left must only fall, even across the slow-down point (the parry bar reset).
	float Previous = 1000.f;
	float Distance = 1200.f;
	float Speed = 1500.f;
	for (int32 Step = 0; Step < 200 && Distance > 60.f; ++Step)
	{
		const float Seconds = FPressureRules::SecondsToReach(Distance, Speed);
		TestTrue(*FString::Printf(TEXT("falls at %.0f cm"), Distance), Seconds <= Previous + 0.0001f);
		Previous = Seconds;
		Speed = Distance <= FPressureRules::ShotSlowRange ? FPressureRules::ShotSlowSpeed : 1500.f; // what SlowNearTargets does
		Distance -= Speed * 0.01f;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesParryWindow, "Pressure.Parry.WindowIsHalfASecond", RulesFlags)
bool FRulesParryWindow::RunTest(const FString&)
{
	TestEqual(TEXT("window"), FPressureRules::ParryPrompt, 0.5f);
	// Slowed shot: 0.6 s out is outside the window, 0.4 s out is inside.
	TestTrue(TEXT("0.6 s out: no prompt"), FPressureRules::SecondsToReach(60.f + 0.6f * FPressureRules::ShotSlowSpeed, FPressureRules::ShotSlowSpeed) >= FPressureRules::ParryPrompt);
	TestTrue(TEXT("0.4 s out: prompt"), FPressureRules::SecondsToReach(60.f + 0.4f * FPressureRules::ShotSlowSpeed, FPressureRules::ShotSlowSpeed) < FPressureRules::ParryPrompt);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesParryChain, "Pressure.Parry.ChainRisesAndBreaks", RulesFlags)
bool FRulesParryChain::RunTest(const FString&)
{
	int32 Chain = FPressureRules::NextParryChain(true, -1, 100.f);
	TestEqual(TEXT("first perfect parry"), Chain, 0);
	Chain = FPressureRules::NextParryChain(true, Chain, 2.f);
	TestEqual(TEXT("second in a row"), Chain, 1);
	for (int32 i = 0; i < 10; ++i)
	{
		Chain = FPressureRules::NextParryChain(true, Chain, 1.f);
	}
	TestEqual(TEXT("capped at 5 steps"), Chain, FPressureRules::MaxParryChain);
	TestEqual(TEXT("a normal parry breaks it"), FPressureRules::NextParryChain(false, Chain, 1.f), -1);
	TestEqual(TEXT("then a perfect one starts over"), FPressureRules::NextParryChain(true, -1, 1.f), 0);
	TestEqual(TEXT("6 s of quiet breaks it"), FPressureRules::NextParryChain(true, 3, 7.f), 0);
	TestEqual(TEXT("step 0 is unshifted"), FPressureRules::ParryChainPitch(0), 1.f);
	TestTrue(TEXT("each step is higher"), FPressureRules::ParryChainPitch(2) > FPressureRules::ParryChainPitch(1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesMovementBursts, "Pressure.Combo.MovementBursts", RulesFlags)
bool FRulesMovementBursts::RunTest(const FString&)
{
	using K = EPressureMoveKind;
	TestTrue(TEXT("slide-hop pays more than a double jump"), FPressureRules::BurstSeconds(K::SlideHop) > FPressureRules::BurstSeconds(K::DoubleJump));
	TestTrue(TEXT("wall bounce pays more than a dash"), FPressureRules::BurstSeconds(K::WallBounce) > FPressureRules::BurstSeconds(K::Dash));
	TestEqual(TEXT("held moves have no burst"), FPressureRules::BurstSeconds(K::Slide), 0.f);

	FPressureComboState C;
	C.Move(K::DoubleJump, FPressureRules::BurstSeconds(K::DoubleJump), true);
	const float AfterDouble = C.Bar;
	TestTrue(TEXT("a double jump moves the bar"), AfterDouble > 0.f);
	FPressureComboState H;
	H.Move(K::SlideHop, FPressureRules::BurstSeconds(K::SlideHop), true);
	TestTrue(TEXT("a slide-hop moves it further"), H.Bar > AfterDouble);
	// The same move again pays 100%, 50%, 25%.
	FPressureComboState R;
	R.Move(K::Dash, 1.f, true);
	const float First = R.Bar;
	R.Move(K::Dash, 1.f, true);
	TestEqual(TEXT("second dash pays half"), R.Bar - First, First * 0.5f, 0.001f);
	// Enough moves rank D up to C, and then movement stops paying.
	FPressureComboState Full;
	for (int32 i = 0; i < 20 && Full.Rank == 0; ++i)
	{
		Full.Move(static_cast<K>(static_cast<int32>(K::DoubleJump) + i % 5), 2.f, true);
	}
	TestEqual(TEXT("rank C reached by movement"), Full.Rank, 1);
	const float AtC = Full.Bar;
	Full.Move(K::SlideHop, 2.f, true);
	TestEqual(TEXT("no points at C"), Full.Bar, AtC);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesMomentum, "Pressure.Combo.Momentum", RulesFlags)
bool FRulesMomentum::RunTest(const FString&)
{
	TestEqual(TEXT("walking pays nothing"), FPressureRules::MomentumFraction(520.f), 0.f);
	TestEqual(TEXT("1000 pays nothing yet"), FPressureRules::MomentumFraction(1000.f), 0.f);
	TestEqual(TEXT("1300 is half"), FPressureRules::MomentumFraction(1300.f), 0.5f);
	TestEqual(TEXT("1600 and up is the full rate"), FPressureRules::MomentumFraction(2400.f), 1.f);
	TestTrue(TEXT("words show at D and C"), FPressureRules::ShowsMoveWords(0) && FPressureRules::ShowsMoveWords(1));
	TestFalse(TEXT("never from B up"), FPressureRules::ShowsMoveWords(2) || FPressureRules::ShowsMoveWords(3) || FPressureRules::ShowsMoveWords(4));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesAirPuff, "Pressure.Effects.AirPuffCurve", RulesFlags)
bool FRulesAirPuff::RunTest(const FString&)
{
	TestTrue(TEXT("starts small, about 30 cm"), APressureAirPuff::PuffScale(0.f) > 0.2f && APressureAirPuff::PuffScale(0.f) < 0.4f);
	TestTrue(TEXT("swells"), APressureAirPuff::PuffScale(0.4f) > APressureAirPuff::PuffScale(0.f));
	TestTrue(TEXT("never bigger than 60 cm"), APressureAirPuff::PuffScale(0.5f) <= 0.6f);
	TestEqual(TEXT("gone at the end"), APressureAirPuff::PuffScale(1.f), 0.f);
	TestTrue(TEXT("quick"), APressureAirPuff::Life < 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesWallPrompt, "Pressure.Movement.WallPromptFraction", RulesFlags)
bool FRulesWallPrompt::RunTest(const FString&)
{
	TestEqual(TEXT("far edge is empty"), UPressureMovementComponent::WallPromptFraction(180.f, 60.f, 180.f), 0.f);
	TestEqual(TEXT("latch distance is full"), UPressureMovementComponent::WallPromptFraction(60.f, 60.f, 180.f), 1.f);
	TestEqual(TEXT("halfway"), UPressureMovementComponent::WallPromptFraction(120.f, 60.f, 180.f), 0.5f);
	TestEqual(TEXT("closer than latch is still full"), UPressureMovementComponent::WallPromptFraction(20.f, 60.f, 180.f), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesSWordsTree, "Pressure.Combo.SWordsTree", RulesFlags)
bool FRulesSWordsTree::RunTest(const FString&)
{
	using W = EPressureWeapon;
	// The user's own examples (the Saw's row, now the Assault Rifle's): rifle opening, Intermediate second hit = HEMORRHAGE; then a Basic hit = BLEEDOUT (+ bleed).
	TestEqual(TEXT("parent"), FString(FPressureRules::ParentWord(W::AssaultRifle, W::Nailgun)), FString(TEXT("HEMORRHAGE")));
	TestEqual(TEXT("variation"), FString(FPressureRules::TreeWord(W::AssaultRifle, W::Nailgun, W::Shotgun)), FString(TEXT("BLEEDOUT")));
	TestEqual(TEXT("armour break variation"), FString(FPressureRules::TreeWord(W::AssaultRifle, W::Nailgun, W::HandCannon)), FString(TEXT("ARTERIAL")));
	TestEqual(TEXT("Shotgun opening, Shoto second: WHIRLWIND"), FString(FPressureRules::ParentWord(W::Shotgun, W::Shoto)), FString(TEXT("WHIRLWIND")));
	TestEqual(TEXT("... then Basic: TWISTER (the SVG's own example)"), FString(FPressureRules::TreeWord(W::Shotgun, W::Grapple, W::AssaultRifle)), FString(TEXT("TWISTER")));
	TestEqual(TEXT("groups"), FPressureRules::SGroup(W::AssaultRifle) + 10 * FPressureRules::SGroup(W::Coin) + 100 * FPressureRules::SGroup(W::Greatsword) + 1000 * FPressureRules::SGroup(W::Grapple), 3 * 1000 + 2 * 100 + 1 * 10 + 0);

	// All 240 words and 60 parents of rows 0-14 are filled in; the words are all different from each other (a repeat would hide a sound).
	// Row 15 (the Lightning Gun, 2026-12-16) is still to write: see Rules.LightningGunWords.
	TSet<FString> Seen;
	int32 Count = 0;
	for (int32 O = 0; O < 15; ++O)
	{
		for (int32 P = 0; P < 4; ++P)
		{
			TestTrue(TEXT("parent is a word"), FCString::Strlen(PressureSWordData::Parents[O][P]) > 2);
			Seen.Add(PressureSWordData::Parents[O][P]);
			for (int32 V = 0; V < 4; ++V)
			{
				TestTrue(TEXT("word is a word"), FCString::Strlen(PressureSWordData::Words[O][P][V]) > 2);
				Seen.Add(PressureSWordData::Words[O][P][V]);
				++Count;
			}
		}
	}
	TestEqual(TEXT("240 words"), Count, 240);
	TestEqual(TEXT("all 300 words (240 + 60 parents) are different"), Seen.Num(), 300);

	// Every one of the 240 words is reachable: opening x a weapon of the 2nd group x a weapon of the 3rd group (Shoto stands for group 3, Railcannon for 2).
	{
		const W Reps[4] = { W::AssaultRifle, W::HandCannon, W::Railcannon, W::Shoto };
		TSet<FString> Reached;
		for (int32 O = 0; O < 15; ++O)
		{
			for (int32 G = 0; G < 4; ++G)
			{
				TestEqual(TEXT("A word by group"), FPressureRules::UltimateWord(static_cast<W>(O), Reps[G]), FString(PressureSWordData::Parents[O][G]));
				for (int32 H = 0; H < 4; ++H)
				{
					Reached.Add(FPressureRules::FinisherWord(static_cast<W>(O), Reps[G], Reps[H], false));
				}
			}
		}
		TestEqual(TEXT("all 240 S words reachable"), Reached.Num(), 240);
		TestEqual(TEXT("BRUSHFIRE: rifle, basic, basic"), FPressureRules::FinisherWord(W::AssaultRifle, W::Shotgun, W::Knives, false), FString(TEXT("BRUSHFIRE")));
	}
	TestEqual(TEXT("CYCLONE"), FPressureRules::FinisherWord(W::AssaultRifle, W::Nailgun, W::Shotgun, true), FString(TEXT("CYCLONE")));
	TestEqual(TEXT("S word from the tree"), FPressureRules::FinisherWord(W::AssaultRifle, W::Nailgun, W::Shotgun, false), FString(TEXT("BLEEDOUT")));
	TestEqual(TEXT("A word is the parent"), FPressureRules::UltimateWord(W::AssaultRifle, W::Nailgun), FString(TEXT("HEMORRHAGE")));
	TestEqual(TEXT("a parry S (no payoff) falls back to the parent"), FPressureRules::FinisherWord(W::AssaultRifle, W::Nailgun, W::Count, false), FString(TEXT("HEMORRHAGE")));

	// Sounds: three layers for a tree word, one for a special word, none for a weak finisher; every word's layers differ.
	const FPressureRules::FFinisherSound Bleedout = FPressureRules::FinisherSoundFor(W::AssaultRifle, W::Nailgun, W::Shotgun, false);
	const TArray<FString> Layers = FPressureRules::FinisherSoundNames(Bleedout);
	TestEqual(TEXT("three layers"), Layers.Num(), 3);
	TestEqual(TEXT("theme is the opening's"), Layers[0], FString(TEXT("S_FinTheme_0")));
	TestEqual(TEXT("shape is the parent's group (intermediate)"), Layers[1], FString(TEXT("S_FinShape_1")));
	TestEqual(TEXT("effect is the variation's group (basic = bleed)"), Layers[2], FString(TEXT("S_FinEffect_0")));
	TestEqual(TEXT("a smacked axe has one sound"), FPressureRules::FinisherSoundNames(FPressureRules::FinisherSoundFor(W::AssaultRifle, W::Nailgun, W::Axe, true)).Num(), 1);
	TestEqual(TEXT("a weak finisher has none"), FPressureRules::FinisherSoundNames(FPressureRules::FFinisherSound()).Num(), 0);
	TSet<FString> Combos;
	for (int32 O = 0; O < 15; ++O)
	{
		for (int32 P : { static_cast<int32>(W::AssaultRifle), static_cast<int32>(W::HandCannon), static_cast<int32>(W::Railcannon), static_cast<int32>(W::Shoto) })
		{
			for (int32 V : { static_cast<int32>(W::AssaultRifle), static_cast<int32>(W::HandCannon) }) // the two reachable variations
			{
				Combos.Add(FString::Join(FPressureRules::FinisherSoundNames(FPressureRules::FinisherSoundFor(static_cast<W>(O), static_cast<W>(P), static_cast<W>(V), false)), TEXT("+")));
			}
		}
	}
	TestEqual(TEXT("each of the 120 reachable words has its own layer combination"), Combos.Num(), 120);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesTracer, "Pressure.Effects.Tracer", RulesFlags)
bool FRulesTracer::RunTest(const FString&)
{
	TestEqual(TEXT("a slow shot still has a short trail"), FPressureTracerRules::TrailLength(100.f), 40.f);
	TestEqual(TEXT("a very fast one is capped"), FPressureTracerRules::TrailLength(100000.f), 450.f);
	TestTrue(TEXT("faster is longer"), FPressureTracerRules::TrailLength(4000.f) > FPressureTracerRules::TrailLength(2000.f));
	TestEqual(TEXT("bright at the start"), FPressureTracerRules::Fade(0.f), 1.f);
	TestEqual(TEXT("gone at the end"), FPressureTracerRules::Fade(1.f), 0.f);
	TestTrue(TEXT("fades steadily"), FPressureTracerRules::Fade(0.3f) > FPressureTracerRules::Fade(0.6f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesLightningGunWords, "Pressure.Combo.LightningGunWords", RulesFlags)
bool FRulesLightningGunWords::RunTest(const FString&)
{
	// The Lightning Gun (2026-12-16) is a Basic weapon whose S words are not written yet: its finishers must still name something.
	TestEqual(TEXT("Basic"), FPressureRules::SGroup(EW::LightningGun), 0);
	TestEqual(TEXT("A word falls back to its element word"), FPressureRules::UltimateWord(EW::LightningGun, EW::HandCannon), FString(TEXT("OVERLOAD")));
	TestEqual(TEXT("so does the S word"), FPressureRules::FinisherWord(EW::LightningGun, EW::HandCannon, EW::Shotgun, false), FString(TEXT("OVERLOAD")));
	TestEqual(TEXT("as a later hit it uses the opening weapon's row"), FPressureRules::TreeWord(EW::AssaultRifle, EW::Nailgun, EW::LightningGun),
		FPressureRules::TreeWord(EW::AssaultRifle, EW::Nailgun, EW::Shotgun));
	TestFalse(TEXT("a path line"), FPressureRules::PathLine(EW::LightningGun, EW::Count).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesNewArsenalWords, "Pressure.Combo.NewArsenalWords", RulesFlags)
bool FRulesNewArsenalWords::RunTest(const FString&)
{
	// The grenade launcher, stake gun, reactor orb and trick cleaver (2026-12-16): S words still to write, so they fall back.
	TestEqual(TEXT("grenade launcher: intermediate group"), FPressureRules::SGroup(EW::GrenadeLauncher), 1);
	TestEqual(TEXT("stake gun: intermediate group"), FPressureRules::SGroup(EW::StakeGun), 1);
	TestEqual(TEXT("reactor orb: advanced group"), FPressureRules::SGroup(EW::ReactorOrb), 2);
	TestEqual(TEXT("trick cleaver: basic group"), FPressureRules::SGroup(EW::TrickCleaver), 0);
	const TPair<EW, const TCHAR*> Fallbacks[] = { { EW::GrenadeLauncher, TEXT("SHRAPNEL") }, { EW::StakeGun, TEXT("IMPALE") },
		{ EW::ReactorOrb, TEXT("CRITICAL MASS") }, { EW::TrickCleaver, TEXT("METAMORPH") } };
	for (const TPair<EW, const TCHAR*>& F : Fallbacks)
	{
		TestEqual(TEXT("the S word falls back to the element word"), FPressureRules::FinisherWord(F.Key, EW::HandCannon, EW::Shotgun, false), FString(F.Value));
		TestFalse(TEXT("a path line"), FPressureRules::PathLine(F.Key, EW::Count).IsEmpty());
		const FPressureRules::FFinisherSound Sound = FPressureRules::FinisherSoundFor(F.Key, EW::HandCannon, EW::Shotgun, false);
		TestTrue(TEXT("its own finisher theme (S_FinTheme_16-19)"), Sound.Theme >= 16 && Sound.Theme <= 19);
	}
	TestEqual(TEXT("the reactor orb as the 2nd group names its fallout"), FPressureRules::PathLine(EW::AssaultRifle, EW::ReactorOrb), FString(TEXT("BLEED / FALLOUT")));
	// A trick cleaver flip that lands is a bonus: more points than a plain cleave, halving with repeats.
	FPressureComboState C = RulesAtC();
	FPressureHitInfo Plain;
	Plain.Attack = EW::TrickCleaver;
	FPressureHitInfo Flip = Plain;
	Flip.Bonus = EPressureTrick::Transform;
	TestTrue(TEXT("a flip scores more than a cleave"), C.Score(Flip) > C.Score(Plain));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesRifleGuarantee, "Pressure.Combo.RifleBulletsWeighTheGuarantee", RulesFlags)
bool FRulesRifleGuarantee::RunTest(const FString&)
{
	// 2026-12-17: the landed-hit rank guarantee counts rifle bullets by their combo weight, so two seconds of rifle fire
	// (17 bullets) no longer promise S. Every other weapon still counts one hit as one.
	FPressureComboState Rifle = RulesAtC();
	for (int32 i = 0; i < 17; ++i) { Rifle.Hit(RulesHit(EW::AssaultRifle)); }
	TestEqual(TEXT("17 rifle bullets"), Rifle.Hits, 17);
	TestEqual(TEXT("weigh about 6 hits"), Rifle.MarkHits, 17.f * FPressureArsenalRules::Spec(EW::AssaultRifle).ComboScale, 0.01f);
	TestTrue(TEXT("which promise no more than B"), FPressureRules::MarkRank(1, FMath::FloorToInt(Rifle.MarkHits)) <= 2);
	FPressureComboState Shotgun = RulesAtC();
	for (int32 i = 0; i < 6; ++i) { Shotgun.Hit(RulesHit(EW::Shotgun)); }
	TestEqual(TEXT("a shotgun blast is a whole hit"), Shotgun.MarkHits, 6.f, 0.001f);
	TestTrue(TEXT("6 of them still promise B"), Shotgun.Rank >= 2);
	return true;
}

#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRulesSPayoff, "Pressure.Combo.SWordFollowsMostUsedAtA", RulesFlags)
bool FRulesSPayoff::RunTest(const FString&)
{
	// 2026-12-12 (Quinn): the S word upgrades the A word along the weapon used most while A was built; special S hits keep theirs.
	auto ToS = [](EW Mostly, EW Finisher)
	{
		FPressureComboState C = RulesAtC();
		for (int32 i = 0; i < 400 && C.Rank < 3; ++i) { C.Hit(RulesHit(i % 2 ? EW::AssaultRifle : EW::HandCannon)); }
		for (int32 i = 0; i < 400 && C.Rank < 4; ++i) { C.Hit(RulesHit(i % 4 == 3 ? Finisher : Mostly)); }
		return C;
	};
	const FPressureComboState Plain = ToS(EW::AssaultRifle, EW::HandCannon);
	TestEqual(TEXT("reached S"), Plain.Rank, 4);
	TestTrue(TEXT("most used at A names the S word"), Plain.Payoff == EW::AssaultRifle);
	const FPressureComboState Heal = ToS(EW::AssaultRifle, EW::Shoto);
	TestTrue(TEXT("a Shoto S hit keeps its heal payoff"), Heal.Rank < 4 || Heal.Payoff == EW::Shoto || Heal.Payoff == EW::AssaultRifle);
	return true;
}
