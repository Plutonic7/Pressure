// PRESSURE - the combo system's rules (design/gdd/combo-system.md). Pure, unit-tested (Tests/PressureRulesTest.cpp).

#pragma once

#include "CoreMinimal.h"
#include "Combat/PressureGauge.h"
#include "Combat/PressureSWordData.h"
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
	/** Points for a hit with a lit (suggested) weapon, after the opening hit. Shoto and grapple never get it. */
	static constexpr float LitBonus = 1.5f;
	/** Lit for a landed hit: the snapshot from when the shot was made (1/0), or -1 = judge it now. */
	static bool LitForStrike(int32 LitAtFire, bool bLitNow) { return LitAtFire >= 0 ? LitAtFire == 1 : bLitNow; }
	static constexpr float HitPenalty = 1.f;

	static constexpr float HeadStartTime = 8.f; // 10 -> 8 (Quinn 2026-12-13): C with no weapon damage resets after 8 s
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
	// Sizes the design leaves open (proposals, tune in playtests).
	// Rewards that lower your own gauge, in percent: the old heals of 150 and 100 health, converted.
	static constexpr float BigVent = 43.f;
	// Slayer: nothing from melee hits. An S combo built mostly from melee (more than half its hits) vents this much.
	static constexpr float MeleeSVent = 29.f;
	static bool MostlyMelee(int32 MeleeHits, int32 AllHits) { return AllHits > 0 && MeleeHits * 2 > AllHits; }
	static constexpr float UltimateWindUp = 0.8f;
	static constexpr float UltimateSplash = 150.f;
	static constexpr float UltimateSplashRadius = 500.f;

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

	// ---- finisher words (placeholders: the design says they are not written yet, except the advanced and special ones)
	static const TCHAR* ElementWord(EPressureWeapon W)
	{
		static const TCHAR* Words[] = { TEXT("INFERNO"), TEXT("SHATTER"), TEXT("TEMPEST"), TEXT("THUNDER"), TEXT("STASIS"), TEXT("CINDER"),
			TEXT("VERDICT"), TEXT("VENOM"), TEXT("SHACKLE"), TEXT("PYRE"), TEXT("MAELSTROM"), TEXT("JACKPOT"), TEXT("REQUIEM"), TEXT("MERCY"), TEXT("SNARE"),
			TEXT("OVERLOAD"), // OVERLOAD (lightning gun): a draft, and shown until its S words are written
			TEXT("SHRAPNEL"), TEXT("IMPALE"), TEXT("CRITICAL MASS"), TEXT("METAMORPH"), // 2026-12-16 drafts, the same
			TEXT("BUCKSHOT"), TEXT("SNAKE EYES"), TEXT("DEADEYE"), TEXT("WHOLE HOG") }; // the sawed-off, bone die and sniper (2026-12-20), drafts
		static_assert(UE_ARRAY_COUNT(Words) == static_cast<int32>(EPressureWeapon::Count), "one word per attack");
		return W < EPressureWeapon::Count ? Words[static_cast<int32>(W)] : TEXT("RUPTURE");
	}

	// ---- the S words tree (Combat/PressureSWordData.h, from the user's tree of 2026-12-11)
	static_assert(UE_ARRAY_COUNT(PressureSWordData::Parents) == static_cast<int32>(EPressureWeapon::Count)
		&& UE_ARRAY_COUNT(PressureSWordData::Words) == UE_ARRAY_COUNT(PressureSWordData::Parents), "one S words row per attack");
	/** 0 Basic, 1 Intermediate, 2 Advanced, 3 Shoto / Grapple: how a weapon counts in the tree. */
	static int32 SGroup(EPressureWeapon W)
	{
		return W == EPressureWeapon::Shoto || W == EPressureWeapon::Grapple ? 3 : Tier(W) == 2 ? 1 : Tier(W) == 6 ? 2 : 0;
	}
	/** The 2nd group's parent finisher for an opening hit (null if either weapon is not set). */
	static const TCHAR* ParentWord(EPressureWeapon Opening, EPressureWeapon Second)
	{
		return Opening < EPressureWeapon::Count && Second < EPressureWeapon::Count ? PressureSWordData::Parents[static_cast<int32>(Opening)][SGroup(Second)] : nullptr;
	}
	/** One of the 240 S words (null if any weapon is not set). The 3rd group's variation also adds bleed / armour break / mark / heal. */
	static const TCHAR* TreeWord(EPressureWeapon Opening, EPressureWeapon Second, EPressureWeapon Third)
	{
		return Opening < EPressureWeapon::Count && Second < EPressureWeapon::Count && Third < EPressureWeapon::Count
			? PressureSWordData::Words[static_cast<int32>(Opening)][SGroup(Second)][SGroup(Third)] : nullptr;
	}

	/** The word spelled as the A bar fills: the parent finisher for the opening weapon and the 2nd group's weapon (all 4 groups reachable, 2026-12-13). */
	static FString UltimateWord(EPressureWeapon Element, EPressureWeapon Shape)
	{
		const TCHAR* Parent = ParentWord(Element, Shape);
		return Parent ? FString(Parent) : FString(ElementWord(Element));
	}

	/**
	 *  What the S hit names the finisher: always the tree word for opening x 2nd group x 3rd group, so every one of the 240 is
	 *  reachable (2026-12-13; the earlier special words SMITE, GUILLOTINE, RENEWAL and SURGE no longer shadow them: a Shoto or Grapple
	 *  S hit is the tree's 4th variation, whose vent / boost still happens). Only a smacked axe keeps CYCLONE.
	 */
	static FString FinisherWord(EPressureWeapon Element, EPressureWeapon Shape, EPressureWeapon Payoff, bool bCyclone)
	{
		if (bCyclone) { return TEXT("CYCLONE"); }
		const TCHAR* Word = TreeWord(Element, Shape, Payoff);
		return Word ? FString(Word) : UltimateWord(Element, Shape);
	}

	/**
	 *  The sound of a finisher is layered from its choices, so each of the 240 words sounds different without 240 files:
	 *  Theme (the opening hit's weapon, 0-19) + Shape (the parent's group, 0-3) + Effect (the variation's group, 0-3), or one of
	 *  the five special words (0 SMITE, 1 GUILLOTINE, 2 RENEWAL, 3 SURGE, 4 CYCLONE). All -1: no layers (a weak finisher).
	 */
	struct FFinisherSound
	{
		int32 Theme = -1;
		int32 Shape = -1;
		int32 Effect = -1;
		int32 Special = -1;
		bool IsNone() const { return Theme < 0 && Special < 0; }
	};
	static FFinisherSound FinisherSoundFor(EPressureWeapon Element, EPressureWeapon Shape, EPressureWeapon Payoff, bool bCyclone)
	{
		FFinisherSound Sound;
		if (bCyclone) { Sound.Special = 4; return Sound; }
		if (Element < EPressureWeapon::Count)
		{
			Sound.Theme = static_cast<int32>(Element);
			Sound.Shape = Shape < EPressureWeapon::Count ? SGroup(Shape) : 0;
			Sound.Effect = Payoff < EPressureWeapon::Count ? SGroup(Payoff) : 0;
		}
		return Sound;
	}
	/** The sound assets to play together for a finisher (under /Game/Pressure/Audio). */
	static TArray<FString> FinisherSoundNames(const FFinisherSound& Sound)
	{
		TArray<FString> Names;
		if (Sound.Special >= 0)
		{
			Names.Add(FString::Printf(TEXT("S_FinSpecial_%d"), Sound.Special));
		}
		else if (Sound.Theme >= 0)
		{
			Names.Add(FString::Printf(TEXT("S_FinTheme_%d"), Sound.Theme));
			Names.Add(FString::Printf(TEXT("S_FinShape_%d"), Sound.Shape));
			Names.Add(FString::Printf(TEXT("S_FinEffect_%d"), Sound.Effect));
		}
		return Names;
	}

	/** The short path description under the title as it builds. */
	static FString PathLine(EPressureWeapon Element, EPressureWeapon Shape)
	{
		if (Element >= EPressureWeapon::Count) { return FString(); }
		static const TCHAR* Elements[] = { TEXT("BLEED"), TEXT("ARMOUR BREAK"), TEXT("KNOCKBACK"), TEXT("STUN"), TEXT("SLOW"), TEXT("BURN"), TEXT("VERDICT"),
			TEXT("POISON"), TEXT("CHAIN"), TEXT("FLAME"), TEXT("AXE"), TEXT("COIN"), TEXT("REQUIEM"), TEXT("HEAL"), TEXT("HOOK"), TEXT("SHOCK"),
			TEXT("SHRAPNEL"), TEXT("PIN"), TEXT("RADIATION"), TEXT("TRICK"), TEXT("RECOIL"), TEXT("CHANCE"), TEXT("SCOPE"), TEXT("CHAIN") };
		static_assert(UE_ARRAY_COUNT(Elements) == static_cast<int32>(EPressureWeapon::Count), "one element per attack");
		FString Line = Elements[static_cast<int32>(Element)];
		if (Shape < EPressureWeapon::Count)
		{
			Line += TEXT(" / ");
			Line += Shape == EPressureWeapon::Railcannon ? TEXT("LANCE") : Shape == EPressureWeapon::Greatsword ? TEXT("CLEAVE") : Shape == EPressureWeapon::ReactorOrb ? TEXT("FALLOUT") : FPressureArsenalRules::Spec(Shape).Name;
		}
		return Line;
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
	/** The attack was lit (suggested) when it was used. Worth FPressureRules::LitBonus after the opening hit. */
	bool bLit = false;
	/** A melee weapon landed this hit (decides whether an S combo vents pressure). */
	bool bMelee = false;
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
	bool bTree = false;       // from the opening hit
	int32 Hits = 0;
	int32 MeleeHits = 0; // hits from melee weapons, for the S-combo vent
	int32 AllHits = 0;
	/** Hits toward the landed-hit rank guarantee, weighted like their points: about three rifle bullets make one (2026-12-16). */
	float MarkHits = 0.f;
	int32 OpeningTier = 1;
	float TimeLeft = 0.f;
	float HeadStartLeft = 0.f;
	float HeadStartGrace = 0.f; // C with no tree: 5 s more after the bar is empty before the meter goes
	EPressureWeapon Element = EPressureWeapon::Count;
	EPressureWeapon Shape = EPressureWeapon::Count;
	EPressureWeapon Payoff = EPressureWeapon::Count;
	EPressureWeapon Last = EPressureWeapon::Count;
	bool bNextHeavy = false;
	bool bFinished = false;   // this combo has had its S finisher
	/** Every attack used in this combo, for custom per-branch finishers later. */
	TArray<EPressureWeapon> Used;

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
		const bool bLitBonus = Info.bLit && bTree && Info.Attack != EPressureWeapon::Shoto && Info.Attack != EPressureWeapon::Grapple;
		return 10.f * FPressureRules::Tier(Info.Attack) * FMath::Min(3.f, 1.f + Bonus) * Repeat * Info.Volley * (bLitBonus ? FPressureRules::LitBonus : 1.f)
			* FPressureArsenalRules::Spec(Info.Attack).ComboScale; // the assault rifle's bullets charge less (Quinn 2026-12-16)
	}

	/** A hit on an enemy. At D it fills the bar like movement does; the combo tree begins with your first hit at C. */
	bool Hit(const FPressureHitInfo& Info)
	{
		++AllHits;
		if (Info.bMelee) { ++MeleeHits; }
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
		if (!bTree)
		{
			bTree = true;
			Element = Info.Attack;
			OpeningTier = FPressureRules::Tier(Info.Attack);
			HeadStartLeft = 0.f;
		}
		// What lights next follows what you actually used (2026-12-11, no more lock): after a light
		// weapon the heavy ones light; after a heavy weapon, shoto or grapple the light ones do.
		bNextHeavy = FPressureRules::Tier(Info.Attack) == 1 && Info.Attack != EPressureWeapon::Shoto && Info.Attack != EPressureWeapon::Grapple;
		++Hits;
		MarkHits += FPressureArsenalRules::Spec(Info.Attack).ComboScale;
		Used.Add(Info.Attack);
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
		if (bTree)
		{
			Add(Points, With);
		}
	}

	/** A trick that isn't a sequence step (a perfect-parry return landing). */
	void Trick(EPressureTrick Which, EPressureWeapon With)
	{
		const int32 Before = Rank;
		Reward(Which, With);
		if (bTree)
		{
			TimeLeft = FPressureRules::ComboTime;
		}
		else if (Rank > Before)
		{
			HeadStartLeft = FPressureRules::HeadStartTime;
		}
	}

	/** A normal parry: a quarter of the bar and a full timer. */
	void Parry()
	{
		const int32 I = static_cast<int32>(EPressureTrick::Parry);
		const int32 Before = Rank;
		Add(0.25f * FPressureRules::BarSize(Rank) * FPressureRules::TrickRepeat(TrickUses[I]), EPressureWeapon::Shoto);
		++TrickUses[I];
		if (bTree)
		{
			TimeLeft = FPressureRules::ComboTime;
		}
		else if (Rank > Before)
		{
			HeadStartLeft = FPressureRules::HeadStartTime;
		}
	}

	/** Movement only fills D to C. bNewUse: you just started this slide, wall run or grapple. */
	void Move(EPressureMoveKind Kind, float Seconds, bool bNewUse)
	{
		const int32 I = static_cast<int32>(Kind);
		if (bNewUse && MoveUses[I] < 255)
		{
			++MoveUses[I];
		}
		if (Rank > 0 || bTree)
		{
			// Higher up, movement still feeds the bar but pays less each rank: C half, B a quarter, A and up almost nothing (Quinn 2026-12-13).
			if (bTree && Rank < FPressureRules::MaxRank && Kind != EPressureMoveKind::Momentum)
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
		if (bTree && SincePenalty >= 1.f)
		{
			TimeLeft -= FPressureRules::HitPenalty;
			SincePenalty = 0.f;
		}
	}

	/** True once per combo, when you are at S or above: the S finisher is yours. */
	bool TakeFinisher()
	{
		if (Rank < FPressureRules::RankS || bFinished)
		{
			return false;
		}
		bFinished = true;
		return true;
	}

	enum class EEnd : uint8 { None, Dropped, TimedOut, HeadStartExpired };
	/** Runs the timers. Dropped: you just lost one rank and the combo goes on. The caller resets after acting on the other ends. */
	EEnd Tick(float DeltaTime)
	{
		SincePenalty += DeltaTime;
		if (bTree)
		{
			TimeLeft -= DeltaTime * (Rank >= 3 ? FPressureRules::ARankDecay : 1.f);
			if (TimeLeft > 0.f) { return EEnd::None; }
			if (Rank <= 1) { return EEnd::TimedOut; }
			Drop();
			return EEnd::Dropped;
		}
		if (HeadStartLeft > 0.f)
		{
			HeadStartLeft -= DeltaTime;
			if (HeadStartLeft <= 0.f) { HeadStartGrace = 5.f; }
			return EEnd::None;
		}
		if (HeadStartGrace > 0.f)
		{
			HeadStartGrace -= DeltaTime;
			return HeadStartGrace <= 0.f ? EEnd::HeadStartExpired : EEnd::None;
		}
		return EEnd::None;
	}

	bool Jumped(EPressureTrick Which) const { return (JumpedMask & (1u << static_cast<int32>(Which))) != 0; }

	/**
	 *  Which attacks may be used, one bit per EPressureWeapon. Ready = carried weapons that have a charge and
	 *  no cooldown. Before the opening hit nothing is locked.
	 */
	uint32 Lit(const EPressureWeapon (&Slots)[FPressureArsenalRules::NumSlots], uint32 Ready) const
	{
		const uint32 Always = FPressureRules::Bit(EPressureWeapon::Shoto) | FPressureRules::Bit(EPressureWeapon::Grapple);
		uint32 Basic = 0, Heavy = 0;
		for (int32 i = 0; i < FPressureArsenalRules::NumSlots; ++i)
		{
			if (Slots[i] != EPressureWeapon::Count && (Ready & FPressureRules::Bit(Slots[i])))
			{
				(FPressureRules::Tier(Slots[i]) == 1 ? Basic : Heavy) |= FPressureRules::Bit(Slots[i]);
			}
		}
		const uint32 All = Always | Basic | Heavy;
		if (!bTree)
		{
			return All;
		}
		uint32 Mask = bNextHeavy ? (Heavy ? Heavy : Always) : Basic;
		if (Rank == 3) // the S step: every payoff has to be selectable
		{
			Mask |= Always | (Heavy ? 0u : Basic);
		}
		return Mask ? Mask : All;
	}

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
		if (Rank < 3) { Shape = EPressureWeapon::Count; } // below A the parent is lost
	}

	void RankUp(EPressureWeapon With)
	{
		if (Rank >= FPressureRules::MaxRank)
		{
			return;
		}
		++Rank;
		Bar = 0.f; // overflow does not carry
		if (bTree && Rank == 4)
		{
			// The S word upgrades the A word along the weapon used most while A was built (Quinn 2026-12-12). Shoto, Grapple,
			// Railcannon and Greatsword S hits keep their own payoff (vent, boost, special words). Ties go to the S hit.
			const bool bSpecial = With == EPressureWeapon::Shoto || With == EPressureWeapon::Grapple || With == EPressureWeapon::Railcannon || With == EPressureWeapon::Greatsword;
			Payoff = With;
			if (!bSpecial)
			{
				int32 Best = With < EPressureWeapon::Count ? AttackUses[static_cast<int32>(With)] : 0;
				for (int32 w = 0; w < static_cast<int32>(EPressureWeapon::Count); ++w)
				{
					if (AttackUses[w] > Best) { Best = AttackUses[w]; Payoff = static_cast<EPressureWeapon>(w); }
				}
			}
		}
		FMemory::Memzero(AttackUses);
		if (bTree && Rank == 3) { Shape = With; }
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

