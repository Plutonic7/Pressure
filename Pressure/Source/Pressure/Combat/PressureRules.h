// PRESSURE - the combo system's rules (design/gdd/combo-system.md). Pure, unit-tested (Tests/PressureRulesTest.cpp).

#pragma once

#include "CoreMinimal.h"
#include "Combat/PressureGauge.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"

/** Tricks (2026-12-16 added): Grenade and Orb are your own grenade or reactor orb shot out of the air (rank jumps, like Rocket);
 *  Pin is a stake that nails someone to a wall and Transform a trick cleaver flip that lands (bonuses, like AxeSmack and Coin). */
enum class EPressureTrick : uint8 { PerfectParry, Rocket, Greatsword, Parry, AxeSmack, Coin, Grenade, Orb, Pin, Transform, Count };
/** WallRun, Slide and Grapple are held (points per second); DoubleJump to SlideHop and JumpPad are one-off bursts; Momentum is paid by speed. */
enum class EPressureMoveKind : uint8 { WallRun, Slide, Grapple, DoubleJump, Dash, Mantle, WallBounce, SlideHop, Momentum, JumpPad, Count };

struct FPressureRules
{
	/** Ranks: 0 D, 1 C, 2 B, 3 A, then S, SS and SSS (2026-12-19). S no longer ends the combo: you hold it and climb on. */
	static constexpr int32 RankS = 4;
	static constexpr int32 RankSS = 5;
	static constexpr int32 RankSSS = 6;
	static constexpr int32 MaxRank = RankSSS;
	static constexpr float ARankDecay = 1.05f; // A and up drain 5% faster (A: Quinn 2026-12-12)
	static constexpr float ComboTime = 4.5f; // 3.3 -> 4.5 (Quinn 2026-12-11): decays slower
	static constexpr float HitPenalty = 1.f;

	static constexpr float MovePointsPerSecond = 15.f;
	static constexpr float LongRange = 2000.f;
	static constexpr float GrappleStepRange = 1500.f;
	static constexpr float GrappleAimDegrees = 15.f;
	static constexpr float PerfectParry = 0.1f;
	static constexpr float ParryPrompt = 0.5f; // 0.8 -> 0.5 (2026-12-11, user)
	/** Enemy shots slow to ShotSlowSpeed once within ShotSlowRange of you (see APressureProjectile::SlowNearTargets). */
	static constexpr float ShotSlowRange = 600.f;
	static constexpr float ShotSlowSpeed = 700.f;
	/** Seconds until a shot at Distance (centre to centre) reaches you, counting the slow-down that is coming. It only ever falls. */
	static float SecondsToReach(float Distance, float Speed)
	{
		const float Left = FMath::Max(0.f, Distance - 60.f);
		if (Speed <= ShotSlowSpeed)
		{
			return Left / FMath::Max(Speed, 1.f);
		}
		const float Fast = FMath::Min(Left, FMath::Max(0.f, Distance - ShotSlowRange));
		return Fast / Speed + (Left - Fast) / ShotSlowSpeed;
	}
	/** Perfect parries in a row: a normal parry breaks the chain (-1), so does 6 s of quiet (back to step 0). Each step raises the chime one note of a major scale, up to 5 steps. */
	static constexpr int32 MaxParryChain = 5;
	static constexpr float ParryChainGap = 6.f;
	static int32 NextParryChain(bool bPerfect, int32 Chain, float SecondsSinceLast)
	{
		return !bPerfect ? -1 : (Chain >= 0 && SecondsSinceLast <= ParryChainGap) ? FMath::Min(Chain + 1, MaxParryChain) : 0;
	}
	static float ParryChainPitch(int32 Chain)
	{
		static const int32 Semitones[] = { 0, 2, 4, 5, 7, 9 };
		return FMath::Pow(2.f, Semitones[FMath::Clamp(Chain, 0, MaxParryChain)] / 12.f);
	}
	static constexpr int32 PicksEvery = 5; // S combos per intermediate pick

	static uint32 Bit(EPressureWeapon W) { return 1u << static_cast<int32>(W); }

	static int32 Tier(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::HandCannon: case EPressureWeapon::SuperShotgun: case EPressureWeapon::Nailgun:
		case EPressureWeapon::RocketArm: case EPressureWeapon::Axe: case EPressureWeapon::Coin:
		case EPressureWeapon::GrenadeLauncher: case EPressureWeapon::StakeGun: return 2;
		case EPressureWeapon::Railcannon: case EPressureWeapon::Greatsword: case EPressureWeapon::ReactorOrb: return 6;
		default: return 1;
		}
	}

	static float Damage(int32 Rank)
	{
		static const float ByRank[] = { 1.f, 2.f, 8.f, 30.f, 30.f, 30.f, 30.f }; // SS and SSS hit like S until the rank damage bonus replaces this table
		return ByRank[FMath::Clamp(Rank, 0, MaxRank)];
	}

	/** How much of a hit lands on someone at this pressure. Below A you can't fill anyone's gauge to the top, unless a kill trick at C or B. */
	static float Landed(float Pressure, float Amount, int32 Rank, bool bKillTrick)
	{
		return FPressureGauge::Landed(Pressure, Amount, Rank >= 3 || (bKillTrick && Rank >= 1));
	}

	static float BarSize(int32 Rank)
	{
		// C, B and A +20% (Quinn 2026-12-11): slightly harder to charge. D stays: D to C is movement.
		// Every rank another +15% (Quinn 2026-12-12): 45 / 60 / 72 / 90 x 1.15.
		// S and SS: about a fifth more each (2026-12-19, a proposal to tune). Nothing to charge at SSS.
		static const float Bars[] = { 51.75f, 69.f, 82.8f, 144.9f, 175.f, 210.f };
		return Bars[FMath::Clamp(Rank, 0, MaxRank - 1)];
	}

	/** The rank the landed-hit guarantee promises after this many hits. It stops at S: SS and SSS are earned by points alone. */
	static int32 MarkRank(int32 OpeningTier, int32 Hits)
	{
		// Each threshold +2 hits (Quinn 2026-12-11), so the bigger bars still matter.
		const int32 S = OpeningTier >= 6 ? 15 : OpeningTier == 2 ? 16 : 17;
		const int32 A = OpeningTier >= 6 ? 10 : 11;
		return Hits >= S ? 4 : Hits >= A ? 3 : Hits >= 6 ? 2 : 0;
	}
	/** The fewest hits that promise this rank (0 for D and C, which nothing promises). */
	static int32 MarkHitsFor(int32 OpeningTier, int32 Rank)
	{
		int32 Hits = 0;
		while (Rank >= 2 && MarkRank(OpeningTier, Hits) < FMath::Min(Rank, RankS)) { ++Hits; }
		return Hits;
	}

	/** Whether a target is in sight. bTraceHit: the eye-to-target trace hit something (the target itself is ignored).
	 *  Any blocker, a wall or another player, hides the target. bHitIsOtherPawn is kept for callers' readability. */
	static bool SightIsClear(bool bTraceHit, bool bHitIsOtherPawn) { return !bTraceHit && !bHitIsOtherPawn; }

	static float AttackRepeat(int32 TimesUsed) { return FMath::Max(0.5f, 1.f / (1 + TimesUsed)); }
	static float MoveRepeat(int32 TimesUsed) { return TimesUsed <= 0 ? 1.f : TimesUsed == 1 ? 0.5f : 0.25f; }
	/** Skill moves pay more than basic ones (2026-12-11): seconds of wall-run value per burst. Held moves and Momentum pay per second instead. */
	static constexpr int32 NumHeldMoves = 3;
	static float BurstSeconds(EPressureMoveKind Kind)
	{
		switch (Kind)
		{
		case EPressureMoveKind::DoubleJump: return 20.f / MovePointsPerSecond; // +20 score
		case EPressureMoveKind::Dash:
		case EPressureMoveKind::JumpPad:
		case EPressureMoveKind::Mantle:     return 1.f;
		case EPressureMoveKind::WallBounce: return 1.5f;
		case EPressureMoveKind::SlideHop:   return 2.f;
		default:                            return 0.f;
		}
	}
	static const TCHAR* MoveWord(EPressureMoveKind Kind)
	{
		static const TCHAR* Words[] = { TEXT("WALL RUN"), TEXT("SLIDE"), TEXT("GRAPPLE"), TEXT("DOUBLE JUMP (+20)"), TEXT("DASH"), TEXT("MANTLE"), TEXT("WALL BOUNCE"), TEXT("SLIDE HOP"), TEXT("MOMENTUM"), TEXT("JUMP PAD") };
		return Words[static_cast<int32>(Kind)];
	}
	/** Speed pays from 1000 (nothing) up to 1600 (the full wall-run rate); only horizontal speed counts. */
	static constexpr float MomentumStart = 1000.f;
	static constexpr float MomentumFull = 1600.f;
	static float MomentumFraction(float Speed2D) { return FMath::Clamp((Speed2D - MomentumStart) / (MomentumFull - MomentumStart), 0.f, 1.f); }
	/** Movement words and points are for D and C only: from B up, only the weapons talk. */
	static bool ShowsMoveWords(int32 Rank) { return Rank <= 1; }
	static float TrickRepeat(int32 TimesUsed) { return FMath::Pow(0.5f, static_cast<float>(TimesUsed)); }

	/** Extra score for the share of a blast or burst that landed: +50% at C, +25% at B, +12.5% at A. */
	static float Volley(int32 Landed, int32 Fired, int32 Rank)
	{
		return Fired > 1 ? 1.f + static_cast<float>(Landed) / Fired * FMath::Pow(0.5f, static_cast<float>(FMath::Max(1, Rank))) : 1.f;
	}

	static bool KillTrick(EPressureTrick Trick) { return Trick == EPressureTrick::PerfectParry || Trick == EPressureTrick::Rocket || Trick == EPressureTrick::Grenade; }

	static bool IsIntermediate(EPressureWeapon W) { return W != EPressureWeapon::Count && Tier(W) == 2; }

	/** Intermediate picks owed: one per 5 S combos. */
	static int32 PicksPending(int32 SCombos, int32 PicksTaken) { return FMath::Max(0, SCombos / PicksEvery - PicksTaken); }

	/** A pick fills an empty slot first, then replaces the older one. */
	static void TakePick(EPressureWeapon (&Slots)[2], EPressureWeapon Pick)
	{
		if (Slots[0] == EPressureWeapon::Count) { Slots[0] = Pick; }
		else if (Slots[1] == EPressureWeapon::Count) { Slots[1] = Pick; }
		else { Slots[0] = Slots[1]; Slots[1] = Pick; }
	}
};

/** One landed hit, as the server saw it. */
struct FPressureHitInfo
{
	EPressureWeapon Attack = EPressureWeapon::AssaultRifle;
	bool bMoving = false;       // you were wall running, sliding or grappling
	bool bTargetAirborne = false;
	bool bLongRange = false;
	float Volley = 1.f;
	/** Smacked axe or coin: trick bonus and trick repeat halving. */
	EPressureTrick Bonus = EPressureTrick::Count;
	/** A midair trick that landed: rank jump once per combo. */
	EPressureTrick Trick = EPressureTrick::Count;
};

/** One player's combo. The server owns it. */
struct FPressureComboState
{
	int32 Rank = 0;           // 0 D, 1 C, 2 B, 3 A, 4 S, 5 SS, 6 SSS
	float Bar = 0.f;          // points into the current rank
	int32 Hits = 0;
	/** Hits toward the landed-hit rank guarantee, weighted like their points: about three rifle bullets make one (2026-12-16). */
	float MarkHits = 0.f;
	int32 OpeningTier = 1;
	float TimeLeft = 0.f;
	EPressureWeapon Last = EPressureWeapon::Count;

	void Reset() { *this = FPressureComboState(); }

	float BarFraction() const { return Rank >= FPressureRules::MaxRank ? 1.f : FMath::Clamp(Bar / FPressureRules::BarSize(Rank), 0.f, 1.f); }

	/** Points a hit would be worth right now (before it is counted). */
	float Score(const FPressureHitInfo& Info) const
	{
		float Bonus = 0.f;
		Bonus += Info.bMoving ? 0.5f : 0.f;
		Bonus += Info.bTargetAirborne ? 0.5f : 0.f;
		Bonus += Info.bLongRange ? 0.5f : 0.f;
		Bonus += Info.Attack != Last ? 0.5f : 0.f; // the opening hit counts as a different attack
		const bool bTrickHit = Info.Bonus != EPressureTrick::Count;
		Bonus += bTrickHit ? 1.f : 0.f;
		const float Repeat = bTrickHit ? FPressureRules::TrickRepeat(TrickUses[static_cast<int32>(Info.Bonus)])
			: FPressureRules::AttackRepeat(AttackUses[static_cast<int32>(Info.Attack)]);
		return 10.f * FPressureRules::Tier(Info.Attack) * FMath::Min(3.f, 1.f + Bonus) * Repeat * Info.Volley
			* FPressureArsenalRules::Spec(Info.Attack).ComboScale; // the assault rifle's bullets charge less (Quinn 2026-12-16)
	}

	/** A hit on an enemy. At D it fills the bar like movement does; the first hit at C or above sets the opening tier. */
	bool Hit(const FPressureHitInfo& Info)
	{
		const bool bJump = Info.Trick != EPressureTrick::Count && !Jumped(Info.Trick);
		if (Rank < 1 && !bJump)
		{
			Add(Score(Info), Info.Attack);
			if (Rank < 1 && AttackUses[static_cast<int32>(Info.Attack)] < 255) { ++AttackUses[static_cast<int32>(Info.Attack)]; }
			if (Info.Bonus != EPressureTrick::Count) { ++TrickUses[static_cast<int32>(Info.Bonus)]; }
			Last = Info.Attack;
			return true;
		}
		const float Points = Score(Info);
		if (Hits == 0)
		{
			OpeningTier = FPressureRules::Tier(Info.Attack); // for the landed-hit rank guarantee
		}
		++Hits;
		MarkHits += FPressureArsenalRules::Spec(Info.Attack).ComboScale;
		TimeLeft = FPressureRules::ComboTime;
		if (Info.Trick != EPressureTrick::Count)
		{
			Reward(Info.Trick, Info.Attack); // replaces the hit's ordinary points
		}
		else
		{
			Add(Points, Info.Attack);
		}
		// Counted after scoring; a rank up clears the attack counts, and this hit then belongs to the old rank.
		if (AttackUses[static_cast<int32>(Info.Attack)] < 255) { ++AttackUses[static_cast<int32>(Info.Attack)]; }
		if (Info.Bonus != EPressureTrick::Count)
		{
			++TrickUses[static_cast<int32>(Info.Bonus)];
		}
		Last = Info.Attack;
		const int32 Mark = FPressureRules::MarkRank(OpeningTier, FMath::FloorToInt(MarkHits + KINDA_SMALL_NUMBER)); // a minimum, never on top of points
		while (Rank < Mark)
		{
			RankUp(Info.Attack);
		}
		return true;
	}

	/** Extra pellets or nails of a hit already counted: score only. */
	void Extra(float Points, EPressureWeapon With)
	{
		if (Rank >= 1)
		{
			Add(Points, With);
		}
	}

	/** A trick that isn't a sequence step (a perfect-parry return landing). */
	void Trick(EPressureTrick Which, EPressureWeapon With)
	{
		Reward(Which, With);
		if (Rank >= 1)
		{
			TimeLeft = FPressureRules::ComboTime;
		}
	}

	/** A normal parry: a quarter of the bar and a full timer. */
	void Parry()
	{
		const int32 I = static_cast<int32>(EPressureTrick::Parry);
		Add(0.25f * FPressureRules::BarSize(Rank) * FPressureRules::TrickRepeat(TrickUses[I]), EPressureWeapon::Shoto);
		++TrickUses[I];
		if (Rank >= 1)
		{
			TimeLeft = FPressureRules::ComboTime;
		}
	}

	/** Movement fills D to C, then keeps feeding the bar with smaller shares at higher ranks. bNewUse: you just started this slide, wall run or grapple. */
	void Move(EPressureMoveKind Kind, float Seconds, bool bNewUse)
	{
		const int32 I = static_cast<int32>(Kind);
		if (bNewUse && MoveUses[I] < 255)
		{
			++MoveUses[I];
		}
		if (Rank > 0)
		{
			// Higher up, movement still feeds the bar but pays less each rank: C half, B a quarter, A and up almost nothing (Quinn 2026-12-13).
			if (Rank < FPressureRules::MaxRank && Kind != EPressureMoveKind::Momentum)
			{
				static const float Share[] = { 1.f, 0.5f, 0.25f, 0.05f };
				Add(FPressureRules::MovePointsPerSecond * Seconds * FPressureRules::MoveRepeat(MoveUses[I] - 1) * Share[FMath::Min(Rank, 3)], EPressureWeapon::Count);
			}
			return;
		}
		Bar += FPressureRules::MovePointsPerSecond * Seconds * FPressureRules::MoveRepeat(MoveUses[I] - 1);
		if (Bar >= FPressureRules::BarSize(0) - 0.01f)
		{
			RankUp(EPressureWeapon::Count);
		}
	}

	/** You took a hit: the timer loses a second, at most once a second. */
	void TookHit()
	{
		if (Rank >= 1 && SincePenalty >= 1.f)
		{
			TimeLeft -= FPressureRules::HitPenalty;
			SincePenalty = 0.f;
		}
	}

	enum class EEnd : uint8 { None, Dropped, TimedOut };
	/** Runs the timer. Dropped: you just lost one rank and the combo goes on. The caller resets after acting on TimedOut. */
	EEnd Tick(float DeltaTime)
	{
		SincePenalty += DeltaTime;
		if (Rank >= 1)
		{
			TimeLeft -= DeltaTime * (Rank >= 3 ? FPressureRules::ARankDecay : 1.f);
			if (TimeLeft > 0.f) { return EEnd::None; }
			if (Rank <= 1) { return EEnd::TimedOut; }
			Drop();
			return EEnd::Dropped;
		}
		return EEnd::None;
	}

	bool Jumped(EPressureTrick Which) const { return (JumpedMask & (1u << static_cast<int32>(Which))) != 0; }

private:
	float SincePenalty = 100.f;
	uint8 AttackUses[static_cast<int32>(EPressureWeapon::Count)] = {}; // since the last rank change
	uint8 MoveUses[static_cast<int32>(EPressureMoveKind::Count)] = {};
	uint8 TrickUses[static_cast<int32>(EPressureTrick::Count)] = {};   // never reset within a combo
	uint32 JumpedMask = 0;

	/** Out of time: one rank down, halfway along the lower bar, with a fresh timer (Plan.md section 4). */
	void Drop()
	{
		--Rank;
		Bar = 0.5f * FPressureRules::BarSize(Rank);
		TimeLeft = FPressureRules::ComboTime;
		MarkHits = FMath::Min(MarkHits, static_cast<float>(FPressureRules::MarkHitsFor(OpeningTier, Rank))); // or the next hit would give the rank straight back
		FMemory::Memzero(AttackUses);
	}

	void RankUp(EPressureWeapon With)
	{
		if (Rank >= FPressureRules::MaxRank)
		{
			return;
		}
		++Rank;
		Bar = 0.f; // overflow does not carry
		if (Rank == 1)
		{
			TimeLeft = FPressureRules::ComboTime;
		}
		FMemory::Memzero(AttackUses);
	}

	void Add(float Points, EPressureWeapon With)
	{
		if (Rank >= FPressureRules::MaxRank)
		{
			return;
		}
		Bar += Points;
		if (Bar >= FPressureRules::BarSize(Rank) - 0.01f)
		{
			RankUp(With);
		}
	}

	void Reward(EPressureTrick Which, EPressureWeapon With)
	{
		const int32 I = static_cast<int32>(Which);
		if (!Jumped(Which))
		{
			JumpedMask |= 1u << I;
			RankUp(With);
		}
		if (Rank < FPressureRules::MaxRank)
		{
			Add(0.5f * FPressureRules::BarSize(Rank) * FPressureRules::TrickRepeat(TrickUses[I]), With);
		}
		++TrickUses[I];
	}
};

