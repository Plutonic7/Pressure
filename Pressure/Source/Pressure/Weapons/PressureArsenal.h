// PRESSURE - the built-in arsenal: weapon table and power-weapon charges. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"
#include "Combat/PressureGauge.h"
#include "PressureGripPose.h"
#include "Weapons/PressureGauntlets.h"
#include "Weapons/PressureGreatsword.h"
#include "PressureArsenal.generated.h"

/**
 *  Every attack in the game. The first seven keep their old values (the Assault Rifle took the Saw's, 2026-12-16); Melee (V)
 *  and Grapple (Q) use no slot but are attacks for the combo. New weapons go on the end, before Count.
 */
UENUM(BlueprintType)
enum class EPressureWeapon : uint8
{
	AssaultRifle, HandCannon, Shotgun, SuperShotgun, Nailgun, RocketArm, Railcannon,
	Knives, ChainWhip, FlameArm, Axe, Coin, Greatsword, Melee, Grapple, LightningGun,
	GrenadeLauncher, StakeGun, ReactorOrb, TrickCleaver, // 2026-12-16: Quake's grenades, Painkiller's stakes, DOOM's BFG, Bloodborne's trick weapons
	SawedOff, // 2026-12-20: huge point-blank damage and a shove back along your aim (Weapons/PressureSawedOff.h)
	BoneDie, // 2026-12-20: a thrown die; land odd and you swap places with it (Weapons/PressureBoneDie.h, PressureBoneDieActor)
	SniperRifle, // 2026-12-20: a scoped bolt-action rifle (Weapons/PressureSniper.h)
	ChainHook, // 2026-12-20: a thrown hook that drags the enemy to you; alt fire is the meat hook (Weapons/PressureChainHookComponent)
	MachineGun, // 2026-12-21: a belt-fed machine gun, held down for a long, loose stream of fire
	FreezeRay, // 2026-12-21: a held beam that chills enemies (Combat/PressureChill.h) and ices the floor (Weapons/PressureIce.h)
	Gauntlets, // 2026-12-23: a pair of fists that shove, ram, uppercut and ground-pound (Weapons/PressureGauntlets.h)
	Count UMETA(Hidden)
};

/** Beam: held down, it traces every Interval like a short hitscan, but counts as a combo hit only every BeamHitEvery seconds. */
enum class EPressureFireMode : uint8 { Melee, Hitscan, Projectile, Burst, Axe, Coin, Harpoon, None, Beam };

struct FPressureWeaponSpec
{
	const TCHAR* Name;
	const TCHAR* Short;
	EPressureFireMode Mode;
	int32 Pellets;         // pellets per blast, or nails per burst
	float SpreadDeg;       // cone half angle
	float Interval;        // seconds between shots
	float Range;           // cm
	bool bPierces;
	bool bPerPress;        // one shot per click
	int32 MaxCharges;      // 0 = unlimited
	float ChargeUpTime;    // seconds held before the shot leaves
	float SelfSplash;      // damage your own blast does to you (before the 1/4 scale)
	float SplashRadius;
	float ProjectileSpeed; // cm/s
	float DamageScale = 1.f; // of the rank's damage per hit: fast-firing guns deal less per shot
	float ComboScale = 1.f;  // of a hit's combo points: fast-firing guns charge the meter less per hit
};

struct PRESSURE_API FPressureArsenalRules
{
	static constexpr float SwitchTime = 0.2f;
	/**
	 * The pullout: each weapon has its own draw motion, like a knife flick or a heavy drop, easing out with a small overshoot.
	 * It plays over PulloutTime (longer than SwitchTime, so the flourish reads); firing is allowed from FireAllowedAfter as before.
	 */
	static constexpr float PulloutTime = 0.45f;
	/** Where the weapon starts relative to rest (From, cm), how it is turned (Tilt, degrees), how many extra turns it spins on
	 *  its long axis (Roll) and end over end (Flip), and how springy it settles (Overshoot, ~0.8 slow to ~2.2 snappy). */
	struct FPulloutStyle { FVector From; FRotator Tilt; float RollTurns; float FlipTurns; float Overshoot; };
	/** What the combo feed shouts when this weapon lands a hit: a plain verb at low rank, a nastier one once the combo is hot (rank 2+). */
	static const TCHAR* HitWord(EPressureWeapon W, int32 Rank)
	{
		static const TCHAR* Plain[] = { TEXT("RIDDLED"), TEXT("SHOT DOWN"), TEXT("BLASTED"), TEXT("OBLITERATED"), TEXT("NAILED"), TEXT("DETONATED"), TEXT("PIERCED"),
			TEXT("SHREDDED"), TEXT("LASHED"), TEXT("SCORCHED"), TEXT("CLEAVED"), TEXT("BANKED"), TEXT("CARVED"), TEXT("PUNCHED"), TEXT("HOOKED"), TEXT("SHOCKED"),
			TEXT("BOMBED"), TEXT("STAKED"), TEXT("IRRADIATED"), TEXT("HACKED"), TEXT("PEPPERED"), TEXT("ROLLED"), TEXT("SNIPED"), TEXT("HOOKED"), TEXT("MOWED"), TEXT("CHILLED"), TEXT("RUNG") };
		static const TCHAR* Hot[] = { TEXT("SWISS CHEESED"), TEXT("GUNNED DOWN"), TEXT("POINT BLANK"), TEXT("ANNIHILATED"), TEXT("PINNED TO THE WALL"), TEXT("VAPORIZED"), TEXT("SKEWERED"),
			TEXT("BUTCHERED"), TEXT("FLAYED"), TEXT("INCINERATED"), TEXT("SPLIT OPEN"), TEXT("JACKPOT"), TEXT("CUT IN TWO"), TEXT("DECKED"), TEXT("YANKED"), TEXT("FRIED"),
			TEXT("BLOWN APART"), TEXT("IMPALED"), TEXT("MELTED DOWN"), TEXT("CARVED UP"), TEXT("SPLATTERED"), TEXT("SNAKE-EYED"), TEXT("DROPPED"), TEXT("REELED IN"), TEXT("MOWED DOWN"), TEXT("FROSTBITTEN"), TEXT("HAMMERED") };
		static_assert(UE_ARRAY_COUNT(Plain) == static_cast<int32>(EPressureWeapon::Count) && UE_ARRAY_COUNT(Hot) == UE_ARRAY_COUNT(Plain), "one word per weapon");
		const int32 I = FMath::Min(static_cast<int32>(W), static_cast<int32>(EPressureWeapon::Count) - 1);
		return Rank >= 2 ? Hot[I] : Plain[I];
	}
	struct FPulloutPose { FVector Offset; FRotator Rotation; };
	/** How a weapon rests in your view, on top of the pullout and firing motion. Blades (2026-12-17) are held in the longsword's
	 *  vom Tag, "from the roof": the fist low at the side, the blade up and leaning back toward the shoulder with the edge
	 *  forward, so little of the screen is covered and every swing starts from a wind-up. A pitch past 90 leans the blade back
	 *  (the models run along X with the edge on -Z, so the edge then faces forward); a swing's pitch adds to it, so a chop
	 *  goes from over the shoulder down to the front. The greatsword is the same in both hands, its flat edges turned to
	 *  front and back. */
	static FPulloutPose HeldPose(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::BoneDie:
		case EPressureWeapon::Coin:         return { FVector(-8.f, -6.f, 9.f), FRotator::ZeroRotator }; // raised and drawn in, so the coin on the finger is in view
		case EPressureWeapon::ChainWhip:    return { FVector(0.f, -4.f, 4.f), FRotator::ZeroRotator }; // a little raised and drawn in so the coil in the left hand is in view
		case EPressureWeapon::Greatsword:   return { FVector(4.f, 8.f, 6.f), FRotator(100.f, 0.f, 90.f) };
		case EPressureWeapon::TrickCleaver: return { FVector(6.f, -2.f, 6.f), FRotator(105.f, 0.f, 0.f) };
		case EPressureWeapon::Axe:          return { FVector(6.f, -2.f, 6.f), FRotator(100.f, 0.f, 0.f) };
		case EPressureWeapon::ReactorOrb:   return { FVector(0.f, 10.f, -2.f), FRotator::ZeroRotator }; // moved right, off the middle of the view (2026-12-19); the body others see is unchanged
		default:                            return { FVector::ZeroVector, FRotator::ZeroRotator };
		}
	}
	/** Size of the weapon in your own view, as a fraction of its model (2026-12-17). The Ashen Forge models are true to life,
	 *  which fills the screen at 55 cm from the eye for the bulkier guns; other players still see them at full size. */
	static float ViewScale(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::AssaultRifle:
		case EPressureWeapon::StakeGun:        return 0.72f;
		case EPressureWeapon::LightningGun:
		case EPressureWeapon::FreezeRay:
		case EPressureWeapon::GrenadeLauncher:
		case EPressureWeapon::ReactorOrb:      return 0.65f;
		case EPressureWeapon::BoneDie:         return 0.5f; // the model is a true 14 cm die; in the fist it reads at the old 7 cm
		case EPressureWeapon::HandCannon:
		case EPressureWeapon::Nailgun:
		case EPressureWeapon::Shotgun:
		case EPressureWeapon::SuperShotgun:
		case EPressureWeapon::SawedOff:
		case EPressureWeapon::SniperRifle:
		case EPressureWeapon::MachineGun:
		case EPressureWeapon::Railcannon:
		case EPressureWeapon::Greatsword:      return 0.8f; // keep the grip in proportion to the view gloves
		case EPressureWeapon::RocketArm:
		case EPressureWeapon::Gauntlets:
		case EPressureWeapon::FlameArm:        return 0.7f;
		case EPressureWeapon::Coin:            return 1.125f; // the 8 cm medallion model, 2.5x the old 0.45 (Declan 2026-12-19): a big coin that reads on the finger
		default:                               return 1.f;
		}
	}
	/** Ashen Forge handles. The gun grips lean back from the receiver. The shotguns have a solid stock
	 *  instead, so the right hand cups its lower edge just behind the trigger. */
	static FPressureGrip Grip(EPressureWeapon W)
	{
		const FVector Down(0, 0, -1), Along(-1, 0, 0);
		auto Pistol = [](float X, float Z, float Slope, float Depth, float Width)
		{
			return FPressureGrip{ {X, 0, Z}, FVector::ForwardVector, {-Slope, 0, -1}, Depth, Width };
		};
		switch (W)
		{
		case EPressureWeapon::AssaultRifle:
		case EPressureWeapon::MachineGun:      // the machine gun's grip is the rifle's too (Astra's 2026-12-21 blockout, origin at the top of its grip; unfitted)
		case EPressureWeapon::SniperRifle:     return Pistol(-1.6f, -5.7f, 0.325f, 2.6f, 2.3f); // the sniper's grip is the rifle's (a guess: Astra's 2026-12-20 blockout, unfitted)
		case EPressureWeapon::HandCannon:      return Pistol(-2.6f, -5.7f, 0.364f, 2.5f, 2.5f);
		case EPressureWeapon::Nailgun:         return Pistol(-2.5f, -5.8f, 0.268f, 2.5f, 2.5f);
		case EPressureWeapon::Railcannon:      return Pistol(-6.6f, -5.2f, 0.268f, 2.5f, 2.5f);
		case EPressureWeapon::LightningGun:    return Pistol(-1.7f, -6.2f, 0.287f, 2.9f, 2.5f);
		case EPressureWeapon::FreezeRay:       return Pistol(-1.8f, -6.2f, 0.287f, 2.8f, 2.4f); // Astra's 2026-12-21 blockout: leans back 16 degrees (unfitted)
		case EPressureWeapon::GrenadeLauncher: return Pistol(-3.8f, -8.8f, 0.445f, 3.f, 2.5f);
		case EPressureWeapon::StakeGun:        return Pistol(-2.4f, -7.4f, 0.344f, 2.7f, 2.4f);
		case EPressureWeapon::ReactorOrb:      return Pistol(-3.4f, -9.5f, 0.364f, 3.2f, 2.7f);
		case EPressureWeapon::Shotgun:         return { {-6, 0, -2.2}, {0, -1, 0}, {-1, 0, -0.14}, 2.5f, 0.f };
		case EPressureWeapon::SuperShotgun:
		case EPressureWeapon::SawedOff:        return { {-8, 0, -2.7}, {0, -1, 0}, {-1, 0, -0.14}, 3.5f, 0.f }; // the sawed-off borrows the super shotgun's model for now
		case EPressureWeapon::Knives:          return { {1, 0, 0}, {0, 1, 0}, Along, 2.4f, 1.f };
		case EPressureWeapon::Greatsword:      return { {3.9, 0, 0}, {0, 1, -0.4}, Along, 1.8f, 1.8f };
		case EPressureWeapon::TrickCleaver:    return { {-3, 0, 0}, Down, Along, 2.35f, 2.35f };
		case EPressureWeapon::Axe:             return { {3, 0, 0}, Down, Along, 1.8f, 1.8f };
		case EPressureWeapon::ChainWhip:       return { {-3, 0, 0}, {0, 0, 1}, Along, 2.5f, 2.5f };
		case EPressureWeapon::Coin:
		case EPressureWeapon::BoneDie:         return { FVector::ZeroVector, {1, -0.3, 0}, Down, 0.f, 0.f }; // the die sits on the fingers like the coin
		default:                               return { FVector::ZeroVector, FVector::ForwardVector, Down, 0.f, 0.f };
		}
	}

	/** The left palm supports the underside of a fore-end, or wraps the greatsword below the right fist. */
	static FPressureGrip SupportGrip(EPressureWeapon W)
	{
		const FVector Across(-1, 0, 0), UpGrip(0, 1, 0);
		switch (W)
		{
		case EPressureWeapon::SuperShotgun: return { {12, 0, -2}, UpGrip, Across, 4.5f, 0.f };
		case EPressureWeapon::Railcannon:   return { {11, 0, -1}, UpGrip, Across, 4.f, 0.f };
		case EPressureWeapon::SniperRifle:  return { {30, 0, 1}, UpGrip, Across, 4.f, 0.f }; // under the fore-end, ahead of the magazine (unfitted)
		case EPressureWeapon::MachineGun:   return { {28, 0, 2}, UpGrip, Across, 4.f, 0.f };  // under the shroud, ahead of the ammo box (unfitted)
		case EPressureWeapon::StakeGun:     return { {14, 0, -1.2}, UpGrip, Across, 4.2f, 0.f };
		case EPressureWeapon::ReactorOrb:   return { {23, 0, -11.4}, UpGrip, Across, 4.2f, 0.f };
		case EPressureWeapon::Greatsword:   return { {-4.7, 0, 0}, {0, 1, 0.4}, Across, 1.8f, 1.8f };
		case EPressureWeapon::ChainWhip:    return { KusaCoilCentre() + FVector(1, 0, -6), {0, 0, 1}, {0, 1, 0}, 1.5f, 1.5f };
		default:                            return {};
		}
	}
	/** F inspect (2026-12-19): where the free hand takes hold while the weapon is turned over, in model centimetres like SupportGrip.
	 *  The guns are cupped under the fore-end, palm up; two-handed weapons
	 *  keep their support grip. The axe and cleaver are held below the main fist. HalfDepth 0: no free hand on it (the coin, the knives, the kusarigama's ball toss). */
	static FPressureGrip InspectGrip(EPressureWeapon W)
	{
		const FVector Across(-1, 0, 0), UpGrip(0, 1, 0), Down(0, 0, -1), Along(-1, 0, 0);
		if (Hand(W) == 0) { return SupportGrip(W); }
		switch (W)
		{
		case EPressureWeapon::AssaultRifle:    return { {29, 0, 1.5}, UpGrip, Across, 3.6f, 0.f };
		case EPressureWeapon::HandCannon:      return { {18, 0, -0.2}, UpGrip, Across, 4.f, 0.f };
		case EPressureWeapon::Shotgun:         return { {24, 0, 1.6}, UpGrip, Across, 4.4f, 0.f };
		case EPressureWeapon::SawedOff:        return { {12, 0, -2}, UpGrip, Across, 4.5f, 0.f }; // the super shotgun's fore-end, whose model it borrows
		case EPressureWeapon::ChainHook:       return { {8, 0, 0}, UpGrip, Across, 3.f, 0.f }; // the chain coiled ahead of the grip (no model yet)
		case EPressureWeapon::Nailgun:         return { {28, 0, 2.2}, UpGrip, Across, 3.f, 0.f };
		case EPressureWeapon::LightningGun:    return { {26, 0, -2.8}, UpGrip, Across, 8.6f, 0.f };
		case EPressureWeapon::FreezeRay:       return { {26, 0, -3}, UpGrip, Across, 4.f, 0.f }; // under the condenser barrel (unfitted)
		case EPressureWeapon::GrenadeLauncher: return { {45, 0, -1.6}, UpGrip, Across, 9.f, 0.f };
		case EPressureWeapon::RocketArm:
		case EPressureWeapon::FlameArm:        return { {30, 0, -8}, UpGrip, Across, 6.f, 0.f };
		// Below the main fist, toward the pommel: the arm comes in low, not across the face.
		case EPressureWeapon::Axe:             return { {-6, 0, 0}, Down, Along, 2.2f, 2.2f };
		case EPressureWeapon::TrickCleaver:    return { {-11, 0, 0}, Down, Along, 3.3f, 3.3f };
		default:                               return {};
		}
	}
	/** The coin flick (2026-12-19): how far the thumb is kicked up off the index finger, Seconds after the click. It snaps up
	 *  through the coin's edge and eases back to rest under the finger. */
	static constexpr float CoinThumbUpTime = 0.05f;
	static constexpr float CoinThumbBackTime = 0.2f;
	static float CoinThumbLift(float Seconds)
	{
		if (Seconds < 0.f) { return 0.f; }
		if (Seconds < CoinThumbUpTime) { return FMath::SmoothStep(0.f, 1.f, Seconds / CoinThumbUpTime); }
		return 1.f - FMath::SmoothStep(0.f, 1.f, (Seconds - CoinThumbUpTime) / CoinThumbBackTime);
	}
	/** On the body others see: where the holding fist is, from the holding shoulder, in the aim (cm; X forward, Y out from the body,
	 *  Z up). A gun is held out at chest height, a two-handed one in toward the middle; a blade up at the shoulder (vom Tag); the
	 *  sickle lower, so the chain hand on its coil stays at the chest. */
	static FVector BodyHoldAt(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::Greatsword:   return FVector(26.f, 2.f, -14.f);
		case EPressureWeapon::TrickCleaver:
		case EPressureWeapon::Axe:          return FVector(30.f, 2.f, -12.f);
		case EPressureWeapon::ChainWhip:    return FVector(30.f, -4.f, -30.f);
		case EPressureWeapon::Coin:
		case EPressureWeapon::BoneDie:      return FVector(38.f, -4.f, -16.f);
		// Long stocks (measured: 17-23 cm behind the grip) are held far enough out that the butt meets the chest rather than going into it.
		case EPressureWeapon::AssaultRifle:
		case EPressureWeapon::Shotgun:      return FVector(48.f, 0.f, -18.f);
		case EPressureWeapon::SuperShotgun: return FVector(34.f, -10.f, -14.f);
		case EPressureWeapon::StakeGun:     return FVector(30.f, -10.f, -14.f);
		default:                            return Hand(W) == 0 ? FVector(28.f, -14.f, -14.f) : FVector(36.f, -6.f, -18.f);
		}
	}
	/** In your own view a held blade also leans out to the side of its hand (degrees about the view's forward axis), so it rises
	 *  up the edge of the screen and off its corner rather than through the middle. */
	static float HeldTilt(EPressureWeapon W)
	{
		return W == EPressureWeapon::TrickCleaver || W == EPressureWeapon::Axe || W == EPressureWeapon::Greatsword ? 15.f : 0.f;
	}
	/** How a blade is held on the body others see, turned in the player's aim (2026-12-17): the same vom Tag (or upright sickle) as in
	 *  your own view (HeldPose), instead of pointing it like a gun barrel. Guns and the coin: zero, along the aim. */
	static FRotator BodyHold(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::Greatsword:
		case EPressureWeapon::TrickCleaver:
		case EPressureWeapon::Axe:          return HeldPose(W).Rotation; // the same hold as in your own view
		case EPressureWeapon::ChainWhip:    return FRotator(70.f, 0.f, 180.f); // the sickle upright, blade on top pointing forward (first person keeps its own framing for now)
		default:                            return FRotator::ZeroRotator;
		}
	}
	/** The coin (2026-12-17). It rests flat on the curled index finger, CoinSeat cm above the middle of the fist. A click flicks it:
	 *  the thumb strikes its near edge so it tumbles end over end, rises and drops back onto the finger CoinAirTime later
	 *  (the window to shoot it). A real toss tumbles 20+ times a second, too fast to read at 60 fps, so it turns
	 *  CoinFlips times over the flight, a whole number so it lands flat, and wobbles a little like a real coin. */
	static constexpr float CoinAirTime = 1.f;
	static constexpr float CoinSeat = 5.5f;
	static constexpr float CoinRise = 16.f;  // cm above the hand at the top of the toss: kept in view
	static constexpr int32 CoinFlips = 5;
	static constexpr int32 CoinTwirlTurns = 2; // F inspect: whole turns the coin spins on its edge in the fingers
	/** The coin's flight at T (0..1 of CoinAirTime), from where it rests: Offset in the view (cm, X forward, Y toward the
	 *  middle of the screen for Side 1, Z up) and Spin, its end-over-end turn about the side axis in degrees. */
	static FPulloutPose CoinToss(float T, float Side)
	{
		const float A = FMath::Clamp(T, 0.f, 1.f);
		const float Arc = 4.f * A * (1.f - A); // a thrown body's parabola: 0 at the flick and the catch, 1 at the top
		FPulloutPose Out;
		Out.Offset = FVector(2.f * Arc, -3.f * Side * Arc, CoinRise * Arc);
		// Fast off the thumb, easing as it comes down onto the finger; a whole number of turns, so it lands flat.
		const float Turn = 1.f - FMath::Pow(1.f - A, 1.3f);
		Out.Rotation = FRotator(-360.f * CoinFlips * Turn, 0.f, 10.f * FMath::Sin(A * 3.f * PI) * Arc); // pitch: the tumble; roll: the wobble
		return Out;
	}
	static FPulloutStyle PulloutStyle(EPressureWeapon W)
	{
		static const FPulloutStyle Styles[] = {
			{ {-20, 25, -50}, {-50, -20, 0}, 0.f, 0.f, 1.8f },   // AssaultRifle: brought up from the hip and shouldered
			{ {-20, 20, -45}, {-60, 0, 15}, 0.f, 1.f, 1.5f },    // HandCannon: a gunslinger twirl
			{ {-25, 15, -55}, {-80, 0, 0}, 0.f, 0.f, 2.2f },     // Shotgun: cocked up with a kick
			{ {-30, 25, -60}, {-90, 10, 0}, 0.f, 0.f, 2.2f },    // SuperShotgun: heavier cock and kick
			{ {-15, 30, -40}, {-30, -40, 30}, 0.f, 0.f, 1.5f },  // Nailgun: swung in from the right
			{ {-10, 0, 60}, {60, 0, 0}, 0.f, 0.f, 2.2f },        // RocketArm: dropped from above, bounces
			{ {-40, 0, -20}, {0, -50, 0}, 0.f, 0.f, 0.8f },      // Railcannon: a slow, smooth slide in
			{ {-10, 15, -55}, {-30, 0, 0}, 2.f, 0.f, 1.5f },     // Knives: two quick flicks
			{ {-10, 60, -20}, {0, -90, 0}, 0.f, 0.f, 2.0f },     // ChainWhip: whipped in from the side
			{ {-10, 10, 50}, {50, 0, -30}, 0.f, 0.f, 1.5f },     // FlameArm: swung down from above
			{ {-20, 30, -30}, {0, 0, 0}, 0.f, 0.5f, 1.8f },      // Axe: half flip up into the hand
			{ {0, 10, -60}, {0, 0, 0}, 0.f, 2.f, 1.0f },         // Coin: tossed up, spinning
			{ {-40, 50, -50}, {-20, -70, 40}, 0.25f, 0.f, 1.5f },// Greatsword: a wide sweep
			{ {-10, 15, -50}, {0, -30, 0}, 1.f, 0.f, 1.5f },     // Melee: never held
			{ {0, 40, -30}, {0, -60, 0}, 0.5f, 0.f, 1.8f },      // Grapple: thrown in with a half turn
			{ {-25, 0, -55}, {-70, 0, 0}, 0.f, 0.f, 1.2f },      // LightningGun: hoisted up from below, heavy
			{ {-15, 20, -50}, {-60, 0, -20}, 0.f, 0.f, 2.0f },   // GrenadeLauncher: snapped shut, a hard click
			{ {-30, 10, -45}, {-40, -15, 0}, 0.f, 0.f, 1.6f },   // StakeGun: levered up, a stake slid in
			{ {-20, 0, -65}, {-50, 0, 0}, 0.f, 0.f, 0.9f },      // ReactorOrb: heaved up, slow and heavy
			{ {-15, 35, -40}, {0, -40, 45}, 0.75f, 0.f, 1.8f },  // TrickCleaver: spun up into a reverse grip, then flipped forward
			{ {-20, 20, -50}, {-70, 15, 10}, 0.f, 1.f, 2.0f },   // SawedOff: flipped end over end and caught, coach-gun style
			{ {0, 10, -40}, {0, 0, 0}, 0.f, 0.f, 1.5f },          // BoneDie: tossed up from below and caught
			{ {-10, 10, -45}, {-25, 0, 20}, 0.f, 0.f, 1.2f },     // SniperRifle: hauled up, heavy
			{ {0, 15, -40}, {0, 0, -60}, 0.f, 0.f, 1.6f },        // ChainHook: swung up on its chain
			{ {-25, 15, -60}, {-60, 0, 10}, 0.f, 0.f, 1.1f },     // MachineGun: heaved up from the hip, heavy
			{ {-20, 10, -50}, {-60, 10, 0}, 0.f, 0.f, 1.4f },     // FreezeRay: swung up from below, the coolant tank sloshing
			{ {-25, 10, -45}, {-40, 0, 0}, 0.f, 0.f, 2.0f },      // Gauntlets: both fists brought up into a guard
		};
		static_assert(UE_ARRAY_COUNT(Styles) == static_cast<int32>(EPressureWeapon::Count), "one style per attack");
		return Styles[FMath::Min<int32>(static_cast<int32>(W), static_cast<int32>(EPressureWeapon::Count) - 1)];
	}
	/** 0 at the start of the draw, 1 once settled; overshoots a little past 1 on the way. Alpha 0..1. */
	static float PulloutEase(float Alpha, float Overshoot)
	{
		const float T = FMath::Clamp(Alpha, 0.f, 1.f) - 1.f;
		return 1.f + (Overshoot + 1.f) * T * T * T + Overshoot * T * T;
	}
	/** The weapon's offset and rotation (relative to its rest pose) Alpha of the way through its pullout. Zero at Alpha 1. */
	static FPulloutPose PulloutPose(EPressureWeapon W, float Alpha)
	{
		const FPulloutStyle S = PulloutStyle(W);
		const float Left = 1.f - PulloutEase(Alpha, S.Overshoot);
		return { S.From * Left, FRotator(S.Tilt.Pitch * Left - 360.f * S.FlipTurns * Left, S.Tilt.Yaw * Left, S.Tilt.Roll * Left + 360.f * S.RollTurns * Left) };
	}
	/** One point on a firing swing: at T (0..1) the weapon is Off cm and Rot degrees from its rest pose. */
	struct FFireKey { float T; FVector Off; FRotator Rot; };
	static TArrayView<const FFireKey> FireKeys(EPressureWeapon W, int32 Variant = 0)
	{
		// The whip's three-hit string: 0 a right swing, 1 a left swing, 2 a backhand that rises across the body.
		static const FFireKey WhipLeft[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.22f, {-15, -45, 30}, {25, 60, -35}}, {0.45f, {50, 10, 5}, {-10, -25, 35}},
			{0.65f, {65, 50, -10}, {0, -70, 50}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey WhipBackhand[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.22f, {-15, -40, -25}, {-20, 55, -50}}, {0.45f, {50, 5, 10}, {10, -20, 40}},
			{0.65f, {70, 55, 45}, {30, -60, 70}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		if (W == EPressureWeapon::ChainWhip && Variant == 1) { return WhipLeft; }
		if (W == EPressureWeapon::ChainWhip && Variant == 2) { return WhipBackhand; }
		static const FFireKey Whip[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.22f, {-15, 45, 30}, {25, -60, 35}}, {0.45f, {50, -10, 5}, {-10, 25, -35}},
			{0.65f, {65, -50, -10}, {0, 70, -50}}, {1.f, {0, 0, 0}, {0, 0, 0}} };                    // a flail: wound up high, cracked out, swept across
		// The greatsword (after Vendetta, 2026-12-21): a swing right to left, a swing back, then the stab: drawn back to
		// the shoulder and driven straight out along the view, held through the dash. The beats follow FPressureGreatswordRules::Attack: a landed hit freezes the motion for
		// a moment, so the blade is mid-view when it can first hit. The whirlwind: laid
		// flat and swept round twice.
		// The swings lay the blade over from its upright hold (HeldPose) and cut it right across the view: from off one side of
		// the screen, high, to off the other, low (Quinn, 2026-12-27). Yaw alone only slid the upright blade from side to side.
		static const FFireKey SwordSlash[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.2f, {-11, 55, 8}, {-50, 62, -8}}, {0.6f, {-11, -86, -8}, {-73, -65, -15}},
			{0.8f, {-11, -80, -8}, {-70, -60, -15}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey SwordBackslash[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.1f, {-11, -86, 8}, {-50, -62, 8}}, {0.42f, {-11, 55, -8}, {-73, 65, 15}},
			{0.75f, {-11, 52, -8}, {-70, 60, 15}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Stab[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.14f, {-30, -6, 6}, {8, 4, 0}}, {0.25f, {28, -8, 3}, {-70, 0, 0}},
			{0.68f, {28, -8, 3}, {-70, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Whirl[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.1f, {10, 30, -10}, {0, -60, 80}}, {0.35f, {10, -30, -10}, {0, 120, 80}},
			{0.6f, {10, 30, -10}, {0, 300, 80}}, {0.85f, {10, -30, -10}, {0, 480, 80}}, {1.f, {0, 0, 0}, {0, 720, 0}} };
		if (W == EPressureWeapon::Greatsword)
		{
			switch (Variant)
			{
			case FPressureGreatswordRules::WhirlwindMove: return Whirl;
			case FPressureGreatswordRules::StabMove:      return Stab;
			case FPressureGreatswordRules::BackslashMove: return SwordBackslash;
			default:                                      return SwordSlash;
			}
		}
		// The gauntlets (2026-12-23), for the right fist; the left plays its own part mirrored (GauntletLeftPart). GauntletTurn does the turning.
		static const FFireKey Punch[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.22f, {32, -12, 6}, {0, 0, 0}}, {0.45f, {32, -12, 6}, {0, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Rush[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.1f, {40, -14, 8}, {0, 0, 0}}, {0.75f, {40, -14, 8}, {0, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Upper[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.12f, {8, -8, -12}, {0, 0, 0}}, {0.38f, {14, -12, 34}, {0, 0, 0}}, {0.6f, {14, -12, 34}, {0, 0, 0}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Pound[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.25f, {4, -6, 22}, {0, 0, 0}}, {0.5f, {26, -8, -8}, {0, 0, 0}}, {0.8f, {26, -8, -8}, {0, 0, 0}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Guard[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.3f, {-5, 2, 2}, {0, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		if (W == EPressureWeapon::Gauntlets)
		{
			switch (Variant)
			{
			case static_cast<int32>(FPressureGauntletRules::EMove::Shove):    return Punch;
			case static_cast<int32>(FPressureGauntletRules::EMove::Ram):      return Rush;
			case static_cast<int32>(FPressureGauntletRules::EMove::Uppercut): return Upper;
			case static_cast<int32>(FPressureGauntletRules::EMove::Slam):     return Pound;
			default:                                                          return Guard; // the other fist's turn
			}
		}
		static const FFireKey Chop[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.3f, {-10, 10, 45}, {60, 0, 0}}, {0.55f, {40, 0, -25}, {-55, 0, 0}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };                                                           // Axe: raised, then brought down
		static const FFireKey Flick[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.3f, {-8, 10, -5}, {5, 0, 30}}, {0.55f, {25, 0, 5}, {-3, 0, -30}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };                                                           // Knives: a wrist flick
		static const FFireKey Recoil[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.25f, {-6, 0, 1}, {4, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Kick[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.2f, {-14, 0, 4}, {12, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} }; // heavy launchers buck harder
		// The hand cannon: the muzzle flips high and comes down slowly, as the Deagle's does.
		static const FFireKey Buck[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.1f, {-11, 0, 5}, {38, 0, 0}}, {0.35f, {-6, 0, 2}, {14, 0, 0}},
			{0.65f, {1, 0, -1}, {-4, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		// The super shotgun (2026-12-20): a hard kick up, then the break-open reload. The barrels tip down and roll out to show
		// the breech, hold while two shells go in, and snap shut with a flick back up before settling.
		static const FFireKey Reload[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.08f, {-10, 0, 4}, {16, 0, 0}}, {0.25f, {-5, -2, -8}, {-25, 0, -20}},
			{0.48f, {-4, -2, -9}, {-28, 0, -24}}, {0.62f, {-2, 0, -2}, {7, 0, -4}}, {0.8f, {0, 0, 0}, {0, 0, 0}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		// The trick cleaver: a short overhead cleave; the long form's wide flat sweep; and the flip, a snap out and round as it changes form.
		static const FFireKey Cleave[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.28f, {-12, 15, 40}, {55, -10, 15}}, {0.55f, {45, -5, -30}, {-60, 10, -10}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Sweep[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.3f, {-20, 55, 10}, {5, -75, 20}}, {0.6f, {60, -55, -5}, {-5, 85, -25}},
			{0.8f, {40, -45, -5}, {0, 65, -20}}, {1.f, {0, 0, 0}, {0, 0, 0}} };
		static const FFireKey Flip[] = { {0.f, {0, 0, 0}, {0, 0, 0}}, {0.25f, {-10, 20, -10}, {0, -30, 180}}, {0.5f, {55, 0, 0}, {-20, 0, 360}},
			{1.f, {0, 0, 0}, {0, 0, 0}} };
		if (W == EPressureWeapon::TrickCleaver)
		{
			return Variant == CleaverFlip ? TArrayView<const FFireKey>(Flip) : Variant == CleaverLong ? TArrayView<const FFireKey>(Sweep) : TArrayView<const FFireKey>(Cleave);
		}
		switch (W)
		{
		case EPressureWeapon::ChainWhip:   return Whip;
		case EPressureWeapon::Axe:         return Chop;
		case EPressureWeapon::Knives:      return Flick;
		case EPressureWeapon::GrenadeLauncher:
		case EPressureWeapon::StakeGun:
		case EPressureWeapon::SawedOff:
		case EPressureWeapon::SniperRifle:
		case EPressureWeapon::ReactorOrb:  return Kick;
		case EPressureWeapon::SuperShotgun: return Reload;
		case EPressureWeapon::HandCannon:  return Buck;
		default:                           return Recoil;
		}
	}
	/** A gauntlet moved By from its rest turns about its elbow, so the forearm always fills the cuff. */
	static FRotator GauntletTurn(const FVector& By) { return (FVector(40.f, 0.f, 0.f) + By).Rotation(); }
	/** Gauntlet variants past EMove: a shove with the left fist. */
	static constexpr int32 GauntletLeftShove = 4;
	/** What the left fist plays while the right plays Variant (mirrored): both pound; the shoves take turns; else it guards. */
	static int32 GauntletLeftPart(int32 Variant)
	{
		return Variant == GauntletLeftShove ? static_cast<int32>(FPressureGauntletRules::EMove::Shove)
			: Variant == static_cast<int32>(FPressureGauntletRules::EMove::Slam) ? Variant : GauntletLeftShove;
	}
	/** Which hand holds it: -1 left, 1 right, 0 both (heavy weapons are held in two hands, centred). */
	static int32 Hand(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::Knives:        return -1; // thrown from the left (2026-12-12)
		case EPressureWeapon::Greatsword:
		case EPressureWeapon::Railcannon:
		case EPressureWeapon::SuperShotgun:
		case EPressureWeapon::ReactorOrb:
		case EPressureWeapon::SniperRifle:
		case EPressureWeapon::MachineGun:
		case EPressureWeapon::StakeGun:      return 0;
		default:                             return 1;
		}
	}
	/** Seconds the firing motion takes. */
	static float FireSwingTime(EPressureWeapon W, int32 Variant = 0)
	{
		switch (W)
		{
		case EPressureWeapon::ChainWhip:   return Variant == 2 ? 0.5f : 0.34f; // quick swings, a longer finisher
		case EPressureWeapon::Axe:         return 0.5f;
		case EPressureWeapon::Greatsword:  return Variant == FPressureGreatswordRules::WhirlwindMove ? FPressureGreatswordRules::SpinWindUp + FPressureGreatswordRules::WhirlwindTime + 0.1f
			: FPressureGreatswordRules::Attack(Variant).Cycle();
		case EPressureWeapon::Knives:      return 0.22f;
		case EPressureWeapon::Gauntlets:   return Variant == static_cast<int32>(FPressureGauntletRules::EMove::Slam) ? 0.7f
			: Variant == static_cast<int32>(FPressureGauntletRules::EMove::Shove) || Variant == GauntletLeftShove ? 0.4f : 0.5f;
		case EPressureWeapon::TrickCleaver: return Variant == CleaverLong ? 0.6f : Variant == CleaverFlip ? 0.4f : 0.32f;
		case EPressureWeapon::GrenadeLauncher:
		case EPressureWeapon::StakeGun:
		case EPressureWeapon::SawedOff:
		case EPressureWeapon::SniperRifle:
		case EPressureWeapon::ReactorOrb:  return 0.3f;
		case EPressureWeapon::HandCannon:  return 0.55f;
		case EPressureWeapon::SuperShotgun: return 0.95f; // kick and break-open reload, inside its 1.05 s between shots
		default:                           return 0.14f;
		}
	}
	/** Where the weapon is Alpha (0..1) of the way through its firing motion, relative to rest. Zero at 0 and at 1. */
	static FPulloutPose FireSwingPose(EPressureWeapon W, float Alpha, int32 Variant = 0)
	{
		const TArrayView<const FFireKey> Keys = FireKeys(W, Variant);
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		for (int32 i = 0; i + 1 < Keys.Num(); ++i)
		{
			if (A <= Keys[i + 1].T)
			{
				const float F = FMath::SmoothStep(0.f, 1.f, (A - Keys[i].T) / FMath::Max(Keys[i + 1].T - Keys[i].T, KINDA_SMALL_NUMBER));
				return { FMath::Lerp(Keys[i].Off, Keys[i + 1].Off, F),
					FRotator(FMath::Lerp(Keys[i].Rot.Pitch, Keys[i + 1].Rot.Pitch, F), FMath::Lerp(Keys[i].Rot.Yaw, Keys[i + 1].Rot.Yaw, F),
						FMath::Lerp(Keys[i].Rot.Roll, Keys[i + 1].Rot.Roll, F)) };
			}
		}
		return { FVector::ZeroVector, FRotator::ZeroRotator };
	}
	/** F: look the weapon over. Cosmetic; any shot or switch ends it at once. */
	static constexpr float InspectTime = 2.4f;
	/** Where the free hand rests in your view (camera space) when it comes up for an inspect. The crosshair is the line Z = 0. */
	static FVector InspectHandRest() { return FVector(48.f, -22.f, -15.f); }
	/** The kusarigama's 30-link chain in the weapon mesh's space (cm; Blender's Y mirrored): 8 links from the pommel to a coil, 16 in the coil held loosely
	 *  in the left hand, 6 hanging to the ball. Repeats kusa_chain_points() in ArtSource/Weapons/build_weapon_blockouts.py: keep the two in step. */
	enum { KusaConnector = 8, KusaCoil = 16, KusaHang = 6 };
	static_assert(KusaConnector + KusaCoil + KusaHang == 30, "the kusarigama chain is 30 links");
	static FVector KusaPommel() { return FVector(-13.5f, 0.f, -1.2f); }
	/** The kusarigama at rest in your view (2026-12-17), put together from its pieces: where the right fist is (camera space), how the
	 *  weapon stands in it (handle near upright, the sickle blade forward and turned a little in), where the sickle head sits on the
	 *  handle (mesh space, from the full model), the left fist holding the chain low, and how far the ball hangs under it. */
	static FVector KusaRestFist() { return FVector(52.f, 20.f, -19.f); }
	static FRotator KusaRestTurn() { return FRotator(80.f, -25.f, 180.f); }
	static FVector KusaSickleSeat() { return FVector(26.f, -6.1f, 0.f); } // beside the handle's end cap, as in the full model
	static FVector KusaRestChainHand() { return FVector(46.f, 2.f, -16.f); }
	static constexpr float KusaRestHang = 9.f;
	/** The kusarigama inspect (2026-12-19): the free hand palm up under the ball, fingers forward, in the view (or the body's aim);
	 *  the point is the ball's seat, so the palm sits just under it. How closed the hand is comes from FInspectPose::HandClosed. */
	static FPressureGrip KusaBallHand() { return { FVector(0.f, 0.f, -3.f), FVector(1.f, 0.3f, 0.f), FVector(0.f, 1.f, 0.f), 3.5f, 0.f }; }
	/** How far the ball hand curls: nearly flat when open, cupped round the ball when closed. */
	static float KusaBallCurl(float HandClosed) { return FMath::Lerp(0.15f, 1.8f, FMath::Clamp(HandClosed, 0.f, 1.f)); }
	/** On the body others see: where the ball hand is, from the left shoulder in the aim's yaw (cm; X forward, Y toward the middle, Z up). */
	static FVector KusaBodyBallHand() { return FVector(30.f, 14.f, -24.f); }
	static FVector KusaCoilCentre() { return FVector(20.f, -8.f, -7.f); }
	static FVector KusaCoilLink(int32 K)
	{
		const float Theta = HALF_PI + K * 2.8f / 6.f; // 2.8 cm between links round a 6 cm radius
		const FVector C = KusaCoilCentre();
		return FVector(C.X - 1.f + 4.f * K / (KusaCoil - 1), C.Y - 6.f * FMath::Cos(Theta), C.Z + 6.f * FMath::Sin(Theta));
	}
	/** The kusarigama's ball: how high above the free hand it is tossed at most. Kept under the crosshair (user, 2026-12-12). */
	static constexpr float InspectBallApex = 10.f; // 8 -> 9.2 -> 10 (Quinn 2026-12-13)
	static constexpr float InspectBallSeat = 4.f; // resting on the palm
	struct FInspectPose
	{
		FVector Offset = FVector::ZeroVector;      // the weapon, added to its rest pose like FireSwingPose
		FRotator Rotation = FRotator::ZeroRotator;
		float Hand = 0.f;                          // 0..1: the free hand is up (0 = out of view)
		FVector HandOffset = FVector::ZeroVector;  // from InspectHandRest
		float Ball = -1.f;                         // the kusarigama ball's centre above the free hand; below 0 = no ball
		float Lift = 0.f;                          // 0..1: the weapon brought up to the eyes (third person raises the forearm)
		float HandClosed = 1.f;                    // 0..1: the free hand open (0, the ball in the air) or closed on it (1)
	};
	/** The inspect Alpha (0..1) of the way through. Equals rest at 0 and at 1, so an interrupt never pops. */
	static FInspectPose InspectPose(EPressureWeapon W, float Alpha)
	{
		FInspectPose P;
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		const float E = FMath::SmoothStep(0.f, 0.15f, A) * (1.f - FMath::SmoothStep(0.85f, 1.f, A)); // in, hold, out
		const float U = FMath::Clamp((A - 0.2f) / 0.6f, 0.f, 1.f);                                    // the middle part
		P.Lift = E;
		switch (W)
		{
		case EPressureWeapon::Knives:
		case EPressureWeapon::BoneDie: // rolled over the knuckles the same way
			// A little twirl on the finger: one full turn, then a tilt to show the edge.
			P.Offset = FVector(-4.f, 0.f, 4.f) * E;
			P.Rotation = FRotator(10.f * E, 360.f * FMath::SmoothStep(0.15f, 0.15f + 0.45f / 1.35f, A), 20.f * E * FMath::Sin(PI * U)); // spin 35% quicker
			break;
		case EPressureWeapon::ChainWhip:
		{
			// The free hand tosses the ball up, no higher than the crosshair, and catches it.
			P.Offset = FVector(-4.f, -3.f, -2.f) * E;
			P.Rotation = FRotator(0.f, -12.f * E, 10.f * E);
			P.Hand = E;
			P.HandOffset = FVector(0.f, 14.f, 2.f) * E; // in from the edge, clear of the vitals panel
			const float V = FMath::Clamp((A - 0.3f) / 0.45f, 0.f, 1.f);
			P.Ball = InspectBallSeat + 4.f * InspectBallApex * V * (1.f - V);
			// The palm (up, under the ball) opens as it lets the ball go and stays open to catch it, closing on the catch (2026-12-19).
			// A light throw: the hand pops up a little as it tosses, and gives a little as it catches.
			P.HandClosed = 1.f - FMath::SmoothStep(0.3f, 2.5f, P.Ball - InspectBallSeat);
			P.HandOffset.Z += 3.f * FMath::Sin(PI * FMath::Clamp(V / 0.15f, 0.f, 1.f)) * E - 2.f * FMath::Sin(PI * FMath::Clamp((A - 0.72f) / 0.18f, 0.f, 1.f)) * E;
			break;
		}
		case EPressureWeapon::Coin:
		{
			// Twirled in the fingers for about a second (2026-12-19): the coin is stood up on its edge on the fingertips and spun two
			// turns, bobbing a little, then laid flat again. The roll undoes the coin lying flat; the yaw is the spin.
			const float Twirl = FMath::SmoothStep(0.2f, 0.65f, A);
			const float Stand = FMath::SmoothStep(0.1f, 0.2f, A) * (1.f - FMath::SmoothStep(0.65f, 0.78f, A));
			P.Offset = FVector(-6.f, -2.f, 4.f) * E + FVector(0.f, 0.f, 1.5f * Stand * FMath::Abs(FMath::Sin(4.f * PI * Twirl)));
			P.Rotation = FRotator(0.f, CoinTwirlTurns * 360.f * Twirl, -90.f * Stand);
			break;
		}
		case EPressureWeapon::Gauntlets:
			// The right fist turned over; the left has its own gauntlet and stays down.
			P.Offset = FVector(-6.f, -6.f, 5.f) * E;
			P.Rotation = FRotator(20.f * E, -25.f * E, 50.f * E * FMath::Sin(2.f * PI * U));
			break;
		default:
			// Turn it toward you and roll it over; the free hand comes in to hold the far side (InspectGrip).
			P.Offset = FVector(-8.f, -6.f, 6.f) * E;
			P.Rotation = FRotator(8.f * E, -30.f * E, 35.f * E * FMath::Cos(PI * U));
			P.Hand = E;
			P.HandOffset = FVector(4.f, 16.f, 2.f) * E;
			break;
		}
		return P;
	}
	/** Swing commitment: the chain whip slows you while it winds up and while it recovers, not while the cut is live. 1 = full speed. */
	static float SwingSpeedScale(EPressureWeapon W, float Alpha, int32 Variant = 0)
	{
		if (W == EPressureWeapon::TrickCleaver && Variant == CleaverLong && Alpha > 0.f && Alpha < 1.f)
		{
			return 0.8f; // the long form's sweep is heavy: you slow for the whole swing
		}
		if (W != EPressureWeapon::ChainWhip || Alpha <= 0.f || Alpha >= 1.f)
		{
			return 1.f;
		}
		return Alpha < 0.22f ? 0.75f : Alpha < 0.65f ? 1.f : 0.85f; // the same beats as its firing motion (FireKeys)
	}
	/** The whip's string of three: a click within this long of the last swing carries on, otherwise it starts over. */
	static constexpr float WhipComboWindow = 0.9f;
	/** Cooldown after the third swing (the backhand) before the string can start again. */
	static constexpr float WhipFinisherCooldown = 0.8f;
	static int32 NextWhipStep(int32 Previous, float SecondsSince) { return SecondsSince < WhipComboWindow ? (Previous + 1) % 3 : 0; }
	/** How long a landed hit freezes your weapon, in seconds. */
	/** A landed hit freezes your weapon's motion this long: longer for heavier blows (2026-12-17). Variant: the cleaver's form. */
	static float HitStopSeconds(EPressureWeapon W, int32 Variant = 0)
	{
		switch (W)
		{
		case EPressureWeapon::ChainWhip:    return 0.08f;
		case EPressureWeapon::TrickCleaver: return Variant == 1 ? 0.11f : 0.07f; // CleaverLong
		case EPressureWeapon::Greatsword:   return 0.1f;
		case EPressureWeapon::Gauntlets:    return 0.08f;
		case EPressureWeapon::Axe:          return 0.08f;
		case EPressureWeapon::SuperShotgun: return 0.06f;
		case EPressureWeapon::SawedOff:     return 0.06f;
		case EPressureWeapon::SniperRifle:  return 0.08f;
		case EPressureWeapon::StakeGun:     return 0.07f;
		case EPressureWeapon::Railcannon:   return 0.06f;
		default:                            return 0.f;
		}
	}
	static constexpr float FireAllowedAfter = 0.12f;
	/** The lightning gun's beam deals damage every Interval, but counts as a combo hit only this often (Quinn 2026-12-16). */
	static constexpr float BeamHitEvery = 0.5f;
	/** True when a beam tick at Now should count as a combo hit; LastCounted is the last one that did. */
	static bool BeamCountsHit(float& LastCounted, float Now)
	{
		if (Now - LastCounted < BeamHitEvery - KINDA_SMALL_NUMBER)
		{
			return false;
		}
		LastCounted = Now;
		return true;
	}

	// ---- the 2026-12-16 arsenal: grenade launcher, stake gun, reactor orb, trick cleaver (docs/plans/weapon-roadmap.md)
	/** Grenades fall, bounce off walls and go off after GrenadeFuse, or at once on an enemy. Shooting one in the air with your
	 *  own hitscan sets it off early in a bigger blast: a trick, like the rocket redirect. */
	static constexpr float GrenadeFuse = 1.6f;
	static constexpr float GrenadeBounciness = 0.45f;
	static constexpr float GrenadeGravity = 1.f;
	/** A grenade or reactor orb set off by your own shot blasts this much wider. */
	static constexpr float ShotDetonationRadius = 1.5f;
	/** How close to your aim line your own grenade or orb has to be for a shot to set it off (cm). */
	static constexpr float ShotDetonationReach = 70.f;
	/** The stake knocks its victim back along the shot; with a wall this close behind them, they are pinned to it. */
	static constexpr float StakeKnockback = 900.f;
	/** cm/s your own blast throws you at its centre, less further out: the rocket jump. The rocket's is the strongest (Quinn 2026-12-27; it was 900 too). */
	static float SelfBlastPush(EPressureWeapon W) { return W == EPressureWeapon::RocketArm ? 1300.f : 900.f; }
	static constexpr float StakePinWallDistance = 300.f;
	static constexpr float StakePinTime = 0.7f;
	static bool StakePins(bool bWallBehind, float WallDistance) { return bWallBehind && WallDistance <= StakePinWallDistance; }
	/** The reactor orb arcs to the nearest few enemies around it as it flies, then bursts where it lands. */
	static constexpr float OrbZapEvery = 0.25f;
	static constexpr float OrbZapRange = 700.f;
	static constexpr int32 OrbZapMax = 3;
	static constexpr float OrbZapDamageScale = 0.2f;
	/** Who the orb zaps this pulse: the indices of the nearest OrbZapMax enemies within OrbZapRange, nearest first. */
	static TArray<int32> OrbZapTargets(const FVector& Orb, TArrayView<const FVector> Enemies)
	{
		TArray<int32> In;
		for (int32 i = 0; i < Enemies.Num(); ++i)
		{
			if (FVector::DistSquared(Orb, Enemies[i]) <= FMath::Square(OrbZapRange)) { In.Add(i); }
		}
		In.Sort([&](int32 A, int32 B) { return FVector::DistSquared(Orb, Enemies[A]) < FVector::DistSquared(Orb, Enemies[B]); });
		if (In.Num() > OrbZapMax) { In.SetNum(OrbZapMax); }
		return In;
	}
	/** The trick cleaver's two forms: short is a quick cleave, long a slow, wide sweep. Alt-fire flips between them, and the
	 *  flip itself is an attack in the new form (Bloodborne's trick weapons). */
	static float CleaverReach(bool bLong) { return bLong ? 450.f : 250.f; }
	static float CleaverInterval(bool bLong) { return bLong ? 0.75f : 0.4f; }
	static constexpr float CleaverTransformCooldown = 0.8f;
	static constexpr float CleaverLongDamage = 1.5f; // the long form's sweep hits harder, as it is slower
	/** The shotgun's alt fire (2026-12-17, after ULTRAKILL's core eject): a lobbed core that bursts on whatever it touches, or
	 * after CoreFuse. Shoot it in the air for a 1.5x blast (the Grenade trick, like a grenade). */
	static constexpr float CoreCooldown = 3.f;
	static constexpr float CoreSpeed = 1800.f;
	static constexpr float CoreLift = 0.2f;      // added to the aim's up, so it arcs
	static constexpr float CoreFuse = 1.2f;
	static constexpr float CoreGravity = 1.2f;
	static constexpr float CoreRadius = 260.f;
	static constexpr float CoreSelfSplash = 40.f; // before the 1/4 self scale: a core jump costs about 10
	/** FireKeys / FireSwingTime variants for the cleaver. */
	enum { CleaverShort = 0, CleaverLong = 1, CleaverFlip = 2 };
	static constexpr float DamagePerCharge = 100.f;
	/** A charge comes back this often, so empty weapons recover even without landing damage. */
	static constexpr float ChargeRegenTime = 8.f;

	static const FPressureWeaponSpec& Spec(EPressureWeapon W);
	static constexpr int32 NumSlots = 7;
	/** The next slot (0..6) holding a usable weapon. UsableMask has one bit per EPressureWeapon. */
	static int32 CycleSlot(const EPressureWeapon (&Slots)[NumSlots], int32 From, int32 Dir, uint32 UsableMask)
	{
		for (int32 i = 1; i <= NumSlots; ++i)
		{
			const int32 S = ((From + Dir * i) % NumSlots + NumSlots) % NumSlots;
			if (Slots[S] != EPressureWeapon::Count && (UsableMask & (1u << static_cast<int32>(Slots[S]))))
			{
				return S;
			}
		}
		return From;
	}

	/** Your own rocket: a quarter damage, and it always leaves you room for 15 more damage (about 96% pressure) if you had it. */
	static float SelfDamage(float Raw, float Pressure)
	{
		const float Hurt = Raw * 0.25f;
		const float Room = FPressureGauge::ToDamage(FPressureGauge::Full - Pressure);
		return Room > 15.f ? FMath::Min(Hurt, Room - 15.f) : Hurt;
	}

	/** Server rate limit. A shot may arrive half an interval early (network jitter), but early shots don't add up. */
	static bool TakeShot(float& NextShot, float Now, float Interval)
	{
		if (Now < NextShot - Interval * 0.5f)
		{
			return false;
		}
		NextShot = FMath::Max(NextShot, Now) + Interval;
		return true;
	}
};

/** What is on the arm and since when. Switching drops anything that was about to fire. */
struct FPressureSwitchState
{
	EPressureWeapon Weapon = EPressureWeapon::AssaultRifle;
	float StartTime = -100.f;
	bool bChargeUpPending = false;

	void Start(EPressureWeapon W, float Now)
	{
		Weapon = W;
		StartTime = Now;
		bChargeUpPending = false;
	}
	bool CanFire(float Now) const { return Now - StartTime >= FPressureArsenalRules::FireAllowedAfter - KINDA_SMALL_NUMBER; }
};

/** Charges for the power weapons. Starts full; damage dealt and kills refill. */
struct PRESSURE_API FPressureCharges
{
	FPressureCharges() { RefillAll(); }
	int32 Get(EPressureWeapon W) const { return Left[static_cast<int32>(W)]; }
	/** False when a power weapon is empty. Unlimited weapons always succeed. */
	bool TrySpend(EPressureWeapon W);
	void AddDamage(float Dealt);
	/** A kill with the assault rifle (the Saw's perk until 2026-12-16) refills every power weapon. */
	void OnKill(bool bStyleRankSOrHigher, bool bRifleKill);
	void RefillAll();
	/** One more of every power weapon. */
	void AddToAll();
	/** The replicated copy (server -> owner). */
	void Set(EPressureWeapon W, int32 Value) { Left[static_cast<int32>(W)] = Value; }

private:
	int32 Left[static_cast<int32>(EPressureWeapon::Count)] = {};
	float DamageBank = 0.f;
};
