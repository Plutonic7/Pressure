// PRESSURE - what the pause menu's LOADOUT tab shows about a weapon: its picture, a line of type, two stat bars and a few
// words. The numbers come from the weapon table (FPressureArsenalRules::Spec); only the words live here.

#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Weapons/PressureArsenal.h"

namespace PressureWeaponCard
{
	/**
	 *  The weapon's picture: a PNG rendered by ArtSource/UI/build_loadout_icons.py into Content/Pressure/UI/LoadoutIcons,
	 *  loaded at runtime like the fonts (DefaultGame.ini stages the folder). Null if the file is missing.
	 */
	inline UTexture2D* Icon(EPressureWeapon W)
	{
		static TMap<EPressureWeapon, TObjectPtr<UTexture2D>> Cache;
		if (const TObjectPtr<UTexture2D>* Found = Cache.Find(W))
		{
			return *Found;
		}
		const FString Name = StaticEnum<EPressureWeapon>()->GetNameStringByValue(static_cast<int64>(W));
		const FString File = FPaths::ProjectContentDir() / TEXT("Pressure/UI/LoadoutIcons") / (Name + TEXT(".png"));
		UTexture2D* Texture = FPaths::FileExists(File) ? FImageUtils::ImportFileAsTexture2D(File) : nullptr;
		if (Texture)
		{
			Texture->AddToRoot(); // shared by every menu for the whole run
		}
		Cache.Add(W, Texture);
		return Texture;
	}

	/** A few words on how it plays, from docs/plans/weapon-roadmap.md. */
	inline FText Blurb(EPressureWeapon W)
	{
		switch (W)
		{
		case EPressureWeapon::AssaultRifle: return NSLOCTEXT("PressureWeaponCard", "AssaultRifle",
			"Hitscan, about nine rounds a second. Each bullet charges the combo meter a little. A rifle kill refills every power weapon's charges.");
		case EPressureWeapon::Shotgun: return NSLOCTEXT("PressureWeaponCard", "Shotgun",
			"Ten instant pellets in a narrow cone: keep the group tight for more combo score. Alt fire lobs a core that bursts on contact. Shoot it in the air for a wider blast.");
		case EPressureWeapon::Knives: return NSLOCTEXT("PressureWeaponCard", "Knives",
			"Thrown from the left hand, one per click. Every knife is its own projectile, and counts as a ranged hit even at arm's length.");
		case EPressureWeapon::ChainWhip: return NSLOCTEXT("PressureWeaponCard", "ChainWhip",
			"Casts the sickle out to 5 m. Click again within 0.9 s for a right cut, a left cut and a rising backhand. The third hit deals double damage, then cools down.");
		case EPressureWeapon::FlameArm: return NSLOCTEXT("PressureWeaponCard", "FlameArm",
			"Eight short traces through the widest cone in the loadout, out to 5 m. One pulse per press.");
		case EPressureWeapon::LightningGun: return NSLOCTEXT("PressureWeaponCard", "LightningGun",
			"Hold for a beam about 19 m long. It damages 20 times a second, but counts as a combo hit only every half second.");
		case EPressureWeapon::TrickCleaver: return NSLOCTEXT("PressureWeaponCard", "TrickCleaver",
			"Alt fire flips between a quick short cleaver and a slow long sweep that hits 1.5x harder. The flip is itself a swing: land it for the Transform bonus.");
		case EPressureWeapon::Grapple: return NSLOCTEXT("PressureWeaponCard", "Grapple",
			"Fires a hook up to 22 m and pulls you to it; sideways speed turns into a swing. Click again, jump or look away to let go. Hook an enemy to bounce off them. Recharges in 6 s.");
		case EPressureWeapon::SawedOff: return NSLOCTEXT("PressureWeaponCard", "SawedOff",
			"Twelve pellets in a wide cone, one blast per click. Two and a half times a normal hit within 2.5 m, next to nothing past 9 m. Every shot shoves you back along your aim: shoot the floor to jump with it.");
		case EPressureWeapon::BoneDie: return NSLOCTEXT("PressureWeaponCard", "BoneDie",
			"Throw a die. Odd face up and you swap places with it; even and it busts. Shoot it in the air to reroll it, once.");
		case EPressureWeapon::SniperRifle: return NSLOCTEXT("PressureWeaponCard", "SniperRifle",
			"Hold alt fire to raise the scope; each shot lowers it. A scoped shot goes dead straight, pierces and hits two and a half times as hard; from the hip it wanders.");
		case EPressureWeapon::MachineGun: return NSLOCTEXT("PressureWeaponCard", "MachineGun",
			"A belt-fed machine gun: hold the trigger for 12.5 rounds a second. Looser than the assault rifle, but it hits a little harder over time.");
		case EPressureWeapon::ChainHook: return NSLOCTEXT("PressureWeaponCard", "ChainHook",
			"Throw a hook on a chain up to 20 m: the first enemy it catches takes a hit and is dragged to your feet. A wall between you snaps it. Recharges in 6 s (3 s after a miss). Right click: the meat hook, which pulls you to them.");
		case EPressureWeapon::SuperShotgun: return NSLOCTEXT("PressureWeaponCard", "SuperShotgun",
			"Both barrels at once: sixteen pellets in a flat oval, then a break-open reload, about a second a shot.");
		case EPressureWeapon::RocketArm: return NSLOCTEXT("PressureWeaponCard", "RocketArm",
			"Fires a rocket with a wide blast. Your own blast hurts a little and throws you, so it works as a rocket jump. Shoot your rocket in the air to send it where you aim.");
		case EPressureWeapon::HandCannon: return NSLOCTEXT("PressureWeaponCard", "HandCannon",
			"One heavy instant shot a click that pierces everyone in a line, every 0.8 s. Stand still to shoot straight: it sprays while you run or jump.");
		case EPressureWeapon::Nailgun: return NSLOCTEXT("PressureWeaponCard", "Nailgun",
			"A burst of five fast nails. Each one is its own projectile.");
		case EPressureWeapon::Axe: return NSLOCTEXT("PressureWeaponCard", "Axe",
			"Thrown, then comes back to you, passing through walls on the way.");
		case EPressureWeapon::Coin: return NSLOCTEXT("PressureWeaponCard", "Coin",
			"Switching to it throws a coin; so does each click after. Shoot it in the air with a rifle, machine gun, hand cannon, sniper or railcannon: the shot bends through every coin to the nearest enemy, one hit harder a coin. Hit it at the top of its arc to split the shot. Four coins, one back every 4 s.");
		case EPressureWeapon::GrenadeLauncher: return NSLOCTEXT("PressureWeaponCard", "GrenadeLauncher",
			"A grenade that bounces and goes off after its fuse. Shoot it in the air for an early, wider blast.");
		case EPressureWeapon::StakeGun: return NSLOCTEXT("PressureWeaponCard", "StakeGun",
			"A fast, heavy stake that knocks back. With a wall close behind them, it pins them to it.");
		case EPressureWeapon::FreezeRay: return NSLOCTEXT("PressureWeaponCard", "FreezeRay",
			"A held beam that chills: targets slow down, up to half speed. It leaves ice: on floors it keeps your speed, on walls it stops you sinking as you run.");
		case EPressureWeapon::Greatsword: return NSLOCTEXT("PressureWeaponCard", "Greatsword",
			"Hold to swing twice, then dash forward with a stab. Hold alt fire for a whirlwind you can steer, up to 3 s.");
		case EPressureWeapon::Gauntlets: return NSLOCTEXT("PressureWeaponCard", "Gauntlets",
			"Tap to shove, hold and let go to ram them into a wall. Alt fire: an uppercut, or look down for a ground pound.");
		case EPressureWeapon::Railcannon: return NSLOCTEXT("PressureWeaponCard", "Railcannon",
			"One charge. A short wind-up, then a shot that pierces everything in its line.");
		case EPressureWeapon::ReactorOrb: return NSLOCTEXT("PressureWeaponCard", "ReactorOrb",
			"One charge. A slow orb that zaps enemies near it, then a huge blast. Shoot it for an early one.");
		default: return FText::GetEmpty();
		}
	}

	/** "HITSCAN  /  AUTOMATIC" and the like. */
	inline FText TypeLine(EPressureWeapon W)
	{
		const FPressureWeaponSpec& S = FPressureArsenalRules::Spec(W);
		FString Mode;
		switch (S.Mode)
		{
		case EPressureFireMode::Hitscan:    Mode = S.Pellets > 1 ? TEXT("SPREAD") : TEXT("HITSCAN"); break;
		case EPressureFireMode::Projectile: Mode = TEXT("PROJECTILE"); break;
		case EPressureFireMode::Beam:       Mode = TEXT("BEAM"); break;
		case EPressureFireMode::Melee:      Mode = TEXT("MELEE"); break;
		default:                            Mode = TEXT("SPECIAL"); break;
		}
		const TCHAR* Trigger = S.Mode == EPressureFireMode::Beam ? TEXT("HOLD") : S.bPerPress ? TEXT("PER PRESS") : TEXT("AUTOMATIC");
		return FText::FromString(FString::Printf(TEXT("%s  /  %s"), *Mode, Trigger));
	}

	/** Attacks a second, from the table's interval. */
	inline float Rate(EPressureWeapon W) { return 1.f / FMath::Max(FPressureArsenalRules::Spec(W).Interval, 0.01f); }
	/** Reach in metres (the table is in cm). */
	inline float RangeMetres(EPressureWeapon W) { return FPressureArsenalRules::Spec(W).Range / 100.f; }

	/** The stat bars are logarithmic, so a 0.9 s shotgun and a 9/s rifle both read, and 2.5 m and 100 m both fit.
	 *  0.08 (never empty) up to 1 at 20 attacks a second / 100 m. */
	inline float RateBar(EPressureWeapon W) { return FMath::Clamp(FMath::Loge(Rate(W)) / FMath::Loge(20.f), 0.08f, 1.f); }
	inline float RangeBar(EPressureWeapon W) { return FMath::Clamp(FMath::Loge(FMath::Max(RangeMetres(W), 1.f)) / FMath::Loge(100.f), 0.08f, 1.f); }
}
