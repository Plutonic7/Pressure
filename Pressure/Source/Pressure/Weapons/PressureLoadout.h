// PRESSURE - the universal loadout (any 4 of the seven light weapons) and the punch chain. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/PressureArsenal.h"

struct PRESSURE_API FPressureLoadoutRules
{

	// ---- universal loadout (2026-12-11): any 4 of the light weapons, no duplicates. Seven since 2026-12-16 (Saw -> Assault Rifle, + Lightning Gun, + Trick Cleaver),
	// twelve since 2026-12-20 (+ Grapple, which left the Q key to become a weapon, + Sawed-Off, Bone Die, Sniper Rifle, Chain Hook).
	static constexpr int32 LoadoutSize = 4;
	/** Assault Rifle, Shotgun, Knives, Chain Whip, Flame Arm, Lightning Gun, Trick Cleaver, Grapple, Sawed-Off, Bone Die, Sniper Rifle or Chain Hook. */
	static bool IsLight(EPressureWeapon W);
	/** Assault Rifle, Shotgun, Knives, Chain Whip. */
	static void DefaultLoadout(EPressureWeapon (&Out)[LoadoutSize]);
	/** All light, no duplicates. */
	static bool IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize]);
	/** Anything invalid becomes the default. */
	static void Sanitize(EPressureWeapon (&InOut)[LoadoutSize]);
	/** For the RPC and the config: the wrong count becomes the default, then Sanitize. */
	static void FromArray(const TArray<EPressureWeapon>& In, EPressureWeapon (&Out)[LoadoutSize]);
	/** The next light weapon after Loadout[SlotIndex], wrapping, skipping those in the other slots. */
	static EPressureWeapon NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex);
	/** Every light weapon in pick order (the pause menu's LOADOUT grid). The first LoadoutSize are the default. */
	static TArrayView<const EPressureWeapon> LightWeapons();
	/**
	 *  Puts W in Loadout[SlotIndex]. If another slot already holds W, the two slots swap, so the loadout stays valid.
	 *  Returns false, changing nothing, for a weapon that is not light or a slot out of range.
	 */
	static bool Assign(EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex, EPressureWeapon W);
	/** A new loadout applies at once only outside a combo: no tree and rank D. Otherwise at respawn. */
	static bool CanApplyNow(bool bTree, int32 Rank) { return !bTree && Rank == 0; }
	/** A loadout picked mid-combo applies as soon as the combo is over (or at respawn, whichever comes first). */
	static bool ShouldApplyPending(bool bPending, bool bTree, int32 Rank) { return bPending && CanApplyNow(bTree, Rank); }
	/** True when slots 1-4 hold the pick; the earned and found slots don't count. */
	static bool IsEquipped(const EPressureWeapon (&Saved)[LoadoutSize], const EPressureWeapon (&Slots)[FPressureArsenalRules::NumSlots])
	{
		for (int32 i = 0; i < LoadoutSize; ++i)
		{
			if (Saved[i] != Slots[i]) { return false; }
		}
		return true;
	}
	/** Where Current sits in Slots, or slot 0 if the new slots dropped it. */
	static int32 KeepOrFirst(const EPressureWeapon (&Slots)[FPressureArsenalRules::NumSlots], EPressureWeapon Current);

};
