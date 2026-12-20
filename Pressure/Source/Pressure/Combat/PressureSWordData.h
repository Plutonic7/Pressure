// PRESSURE - the S words tree: opening hit x 2nd group (parent finisher) x 3rd group (variation) = 256 S words (240 written).
// Generated from "60 Projects/Pressure/S Words Tree.svg" (the user's tree, 2026-12-11; the words are drafts to rename).
// One row per EPressureWeapon, in its order: row 0 was the Saw's and is now the Assault Rifle's; rows 15-19 (Lightning Gun, Grenade Launcher,
// Stake Gun, Reactor Orb, Trick Cleaver; 2026-12-16) are still to write.
// Groups: 0 Basic (Assault Rifle, Shotgun, Knives, Chain Whip, Flame Arm, Lightning Gun, Trick Cleaver), 1 Intermediate (Hand Cannon, Super Shotgun,
// Nailgun, Rocket Arm, Axe, Coin, Grenade Launcher, Stake Gun), 2 Advanced (Railcannon, Greatsword, Reactor Orb), 3 Shoto / Grapple. The 3rd group also adds an effect:
// 0 bleed, 1 armour break, 2 mark, 3 heal (effects are NOT built as game mechanics yet; they pick the sound and the word).

#pragma once

#include "CoreMinimal.h"

namespace PressureSWordData
{
	inline const TCHAR* const Parents[24][4] = {
		{ TEXT("WILDFIRE"), TEXT("HEMORRHAGE"), TEXT("EXSANGUINATE"), TEXT("BLOODLETTING") },
		{ TEXT("FRACTURE"), TEXT("DEMOLISH"), TEXT("OBLITERATE"), TEXT("UNDOING") },
		{ TEXT("SQUALL"), TEXT("MONSOON"), TEXT("TYPHOON"), TEXT("WHIRLWIND") },
		{ TEXT("LIGHTNING"), TEXT("THUNDERCLAP"), TEXT("STORMCALL"), TEXT("VOLTAGE") },
		{ TEXT("FROSTBITE"), TEXT("GLACIER"), TEXT("PERMAFROST"), TEXT("STANDSTILL") },
		{ TEXT("ASHFALL"), TEXT("SCORCH"), TEXT("MELTDOWN"), TEXT("CREMATION") },
		{ TEXT("JUDGMENT"), TEXT("SENTENCE"), TEXT("EDICT"), TEXT("DECREE") },
		{ TEXT("TOXIN"), TEXT("VIPER"), TEXT("CONTAGION"), TEXT("PLAGUE") },
		{ TEXT("MANACLE"), TEXT("GARROTE"), TEXT("TETHER"), TEXT("LEASH") },
		{ TEXT("BONFIRE"), TEXT("BLAZE"), TEXT("INCINERATE"), TEXT("IMMOLATE") },
		{ TEXT("WHIRLPOOL"), TEXT("VORTEX"), TEXT("REAPER"), TEXT("HARVEST") },
		{ TEXT("GAMBIT"), TEXT("WINDFALL"), TEXT("BANKRUPT"), TEXT("FORTUNE") },
		{ TEXT("ELEGY"), TEXT("DIRGE"), TEXT("FUNERAL"), TEXT("EULOGY") },
		{ TEXT("GRACE"), TEXT("PENANCE"), TEXT("ABSOLUTION"), TEXT("SOLACE") },
		{ TEXT("ENTRAP"), TEXT("NOOSE"), TEXT("DRAGNET"), TEXT("ABDUCT") },
		// TODO(Quinn): the Lightning Gun's parents (added 2026-12-16, not in the tree yet). Null = the HUD falls back to ElementWord (OVERLOAD).
		{ nullptr, nullptr, nullptr, nullptr },
		// TODO(Quinn): the Grenade Launcher's, Stake Gun's, Reactor Orb's and Trick Cleaver's parents (2026-12-16). Null = ElementWord.
		{ nullptr, nullptr, nullptr, nullptr },
		{ nullptr, nullptr, nullptr, nullptr },
		{ nullptr, nullptr, nullptr, nullptr },
		{ nullptr, nullptr, nullptr, nullptr },
		// TODO(Quinn): the Sawed-Off's parents (2026-12-20). Null = ElementWord (BUCKSHOT).
		{ nullptr, nullptr, nullptr, nullptr },
		// TODO(Quinn): the Bone Die's, Sniper Rifle's and Chain Hook's parents (2026-12-20). Null = ElementWord (SNAKE EYES, DEADEYE, WHOLE HOG).
		{ nullptr, nullptr, nullptr, nullptr },
		{ nullptr, nullptr, nullptr, nullptr },
		{ nullptr, nullptr, nullptr, nullptr },
	};
	inline const TCHAR* const Words[24][4][4] = {
		{
			{ TEXT("BRUSHFIRE"), TEXT("SPARKFALL"), TEXT("FLASHOVER"), TEXT("TINDERBOX") },
			{ TEXT("BLEEDOUT"), TEXT("ARTERIAL"), TEXT("CLOTTING"), TEXT("TRANSFUSION") },
			{ TEXT("DRAINING"), TEXT("PALLOR"), TEXT("DESICCATE"), TEXT("BLOODLESS") },
			{ TEXT("LANCET"), TEXT("LEECH"), TEXT("VENESECTION"), TEXT("PHLEBOTOMY") },
		},
		{
			{ TEXT("HAIRLINE"), TEXT("COMPOUND"), TEXT("SPLINTERED"), TEXT("GREENSTICK") },
			{ TEXT("WRECKINGBALL"), TEXT("TEARDOWN"), TEXT("RAZING"), TEXT("BULLDOZE") },
			{ TEXT("ERASURE"), TEXT("VAPORIZE"), TEXT("ATOMIZE"), TEXT("EXTINCTION") },
			{ TEXT("UNRAVEL"), TEXT("UNMAKE"), TEXT("DECAY"), TEXT("DISSOLVE") },
		},
		{
			{ TEXT("GUSTING"), TEXT("FLURRY"), TEXT("BLUSTER"), TEXT("CHOP") },
			{ TEXT("DELUGE"), TEXT("DOWNPOUR"), TEXT("CLOUDBURST"), TEXT("FLOODTIDE") },
			{ TEXT("EYEWALL"), TEXT("SUPERCELL"), TEXT("TYPHONIC"), TEXT("STORMEYE") },
			{ TEXT("TWISTER"), TEXT("DUSTDEVIL"), TEXT("SPINDRIFT"), TEXT("ROTOR") },
		},
		{
			{ TEXT("FORKBOLT"), TEXT("SHEETFLASH"), TEXT("BALLBOLT"), TEXT("SKYSTRIKE") },
			{ TEXT("BOOMING"), TEXT("SONICBOOM"), TEXT("RUMBLE"), TEXT("PEALING") },
			{ TEXT("INVOKE"), TEXT("GATHERING"), TEXT("CLOUDBREAK"), TEXT("STORMBIRTH") },
			{ TEXT("AMPERAGE"), TEXT("WATTAGE"), TEXT("CAPACITOR"), TEXT("ARCWELD") },
		},
		{
			{ TEXT("CHILBLAIN"), TEXT("NUMBNESS"), TEXT("RIMEFROST"), TEXT("WINTERBITE") },
			{ TEXT("CREVASSE"), TEXT("ICEFLOE"), TEXT("MORAINE"), TEXT("BERGSHOCK") },
			{ TEXT("DEEPFREEZE"), TEXT("TUNDRAL"), TEXT("THAWLESS"), TEXT("EVERFROST") },
			{ TEXT("HALTING"), TEXT("STOPCLOCK"), TEXT("FREEZEFRAME"), TEXT("STILLNESS") },
		},
		{
			{ TEXT("CINDERCLOUD"), TEXT("SOOTFALL"), TEXT("EMBERRAIN"), TEXT("VOLCANIC") },
			{ TEXT("SEARMARK"), TEXT("SINGE"), TEXT("CHARBURN"), TEXT("HEATWAVE") },
			{ TEXT("CORESLIP"), TEXT("THERMAL"), TEXT("SLAGFLOW"), TEXT("CRITICAL") },
			{ TEXT("RETORT"), TEXT("CINERARY"), TEXT("EMBERURN"), TEXT("ASHEN") },
		},
		{
			{ TEXT("WEIGHING"), TEXT("SCALES"), TEXT("FINDING"), TEXT("RULING") },
			{ TEXT("PAROLE"), TEXT("LIFER"), TEXT("CONSECUTIVE"), TEXT("HARDTIME") },
			{ TEXT("PROCLAIM"), TEXT("MANDATE"), TEXT("FIAT"), TEXT("COMMAND") },
			{ TEXT("ORDINANCE"), TEXT("STATUTE"), TEXT("WRIT"), TEXT("PROCLAMATION") },
		},
		{
			{ TEXT("NEUROTOXIN"), TEXT("ENDOTOXIN"), TEXT("TOXEMIA"), TEXT("CYTOTOXIC") },
			{ TEXT("PITVIPER"), TEXT("RATTLER"), TEXT("COPPERHEAD"), TEXT("FERDELANCE") },
			{ TEXT("OUTBREAK"), TEXT("EPIDEMIC"), TEXT("SPREAD"), TEXT("CARRIER") },
			{ TEXT("BLACKDEATH"), TEXT("PESTILENCE"), TEXT("LOCUSTS"), TEXT("MURRAIN") },
		},
		{
			{ TEXT("WRISTLOCK"), TEXT("CUFFING"), TEXT("FETLOCK"), TEXT("ANKLEBIND") },
			{ TEXT("STRANGLE"), TEXT("CHOKEHOLD"), TEXT("WIRECUT"), TEXT("THROTTLE") },
			{ TEXT("LONGLINE"), TEXT("MOORING"), TEXT("ANCHORED"), TEXT("UMBILICAL") },
			{ TEXT("HEEL"), TEXT("MUZZLE"), TEXT("CHOKECHAIN"), TEXT("KENNEL") },
		},
		{
			{ TEXT("WOODPILE"), TEXT("HEARTH"), TEXT("CAMPFIRE"), TEXT("KEEPFLAME") },
			{ TEXT("WILDBLAZE"), TEXT("TRAILBLAZER"), TEXT("FLAREPATH"), TEXT("BLAZON") },
			{ TEXT("FURNACE"), TEXT("KILN"), TEXT("CREMATORY"), TEXT("REDUCTION") },
			{ TEXT("MARTYR"), TEXT("SACRIFICE"), TEXT("SELFBURN"), TEXT("OFFERING") },
		},
		{
			{ TEXT("DRAINSPIN"), TEXT("MAELSTREAM"), TEXT("SINKHOLE"), TEXT("CHURN") },
			{ TEXT("SINGULARITY"), TEXT("EVENTHORIZON"), TEXT("VOID"), TEXT("SPINDLE") },
			{ TEXT("SCYTHE"), TEXT("HARBINGER"), TEXT("SOULREAP"), TEXT("GRIMREAPER") },
			{ TEXT("THRESHING"), TEXT("SICKLE"), TEXT("REAPING"), TEXT("CORNFIELD") },
		},
		{
			{ TEXT("KINGSGAMBIT"), TEXT("CASTLING"), TEXT("ZUGZWANG"), TEXT("STALEMATE") },
			{ TEXT("BONANZA"), TEXT("PAYDAY"), TEXT("LUCKYDIP"), TEXT("WINNINGS") },
			{ TEXT("INSOLVENT"), TEXT("FORECLOSE"), TEXT("RECEIVER"), TEXT("CRASH") },
			{ TEXT("FORTUNA"), TEXT("FATEWHEEL"), TEXT("SOOTHSAY"), TEXT("DESTINY") },
		},
		{
			{ TEXT("LAMENT"), TEXT("ELEGIAC"), TEXT("THRENODY"), TEXT("REQUIESCAT") },
			{ TEXT("KNELL"), TEXT("TOLLING"), TEXT("MOURNFUL"), TEXT("DEADMARCH") },
			{ TEXT("CORTEGE"), TEXT("BIER"), TEXT("WAKE"), TEXT("INTERMENT") },
			{ TEXT("OBITUARY"), TEXT("EPITAPH"), TEXT("TRIBUTE"), TEXT("VALEDICTION") },
		},
		{
			{ TEXT("BLESSING"), TEXT("GRACEFALL"), TEXT("SERENITY"), TEXT("BENEDICTION") },
			{ TEXT("CONTRITION"), TEXT("ATONEMENT"), TEXT("SACKCLOTH"), TEXT("CONFESSION") },
			{ TEXT("SHRIVING"), TEXT("FORGIVEN"), TEXT("CLEANSING"), TEXT("REMISSION") },
			{ TEXT("COMFORT"), TEXT("CONSOLE"), TEXT("SANCTUARY"), TEXT("LULLABY") },
		},
		{
			{ TEXT("SNAGLINE"), TEXT("PITFALL"), TEXT("BOOBYTRAP"), TEXT("DEADFALL") },
			{ TEXT("HANGMAN"), TEXT("SLIPKNOT"), TEXT("GIBBET"), TEXT("TIGHTROPE") },
			{ TEXT("TRAWLER"), TEXT("SEINE"), TEXT("SWEEPNET"), TEXT("HAUL") },
			{ TEXT("KIDNAP"), TEXT("ABSCOND"), TEXT("SNATCH"), TEXT("RENDITION") },
		},
		{ // TODO(Quinn): the Lightning Gun's 16 S words. Null = the finisher falls back to the parent word, then ElementWord.
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		// TODO(Quinn): the S words for the Grenade Launcher, Stake Gun, Reactor Orb and Trick Cleaver, in that order (2026-12-16).
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		// TODO(Quinn): the Sawed-Off's S words (2026-12-20).
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		// TODO(Quinn): the Bone Die's S words (2026-12-20).
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		// TODO(Quinn): the Sniper Rifle's S words (2026-12-20).
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
		// TODO(Quinn): the Chain Hook's S words (2026-12-20).
		{
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
			{ nullptr, nullptr, nullptr, nullptr },
		},
	};
}
