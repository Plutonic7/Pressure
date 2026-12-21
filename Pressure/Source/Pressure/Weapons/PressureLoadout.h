// PRESSURE - the universal loadout (4 light weapons, 2 intermediates, 1 heavy) and the punch chain. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/PressureArsenal.h"

struct PRESSURE_API FPressureLoadoutRules
{

	// ---- universal loadout (2026-12-11): any 4 of the light weapons, no duplicates. Seven since 2026-12-16 (Saw -> Assault Rifle, + Lightning Gun, + Trick Cleaver),
	// twelve since 2026-12-20 (+ Grapple, which left the Q key to become a weapon, + Sawed-Off, Bone Die, Sniper Rifle, Chain Hook).
	// Seven slots since 2026-12-21: 5 and 6 (intermediates, once earned) and 7 (a heavy, once found) are chosen like the rest.
	static constexpr int32 LightSlots = 4;
	static constexpr int32 LoadoutSize = FPressureArsenalRules::NumSlots;
	/** The weapons that may go in this slot (0-based): light in 0-3, intermediates in 4 and 5, heavies in 6. */
	static TArrayView<const EPressureWeapon> Choices(int32 SlotIndex);
	/** Assault Rifle, Shotgun, Knives, Chain Whip, Flame Arm, Lightning Gun, Trick Cleaver, Grapple, Sawed-Off, Bone Die, Sniper Rifle or Chain Hook. */
	static bool IsLight(EPressureWeapon W);
	/** Assault Rifle, Shotgun, Knives, Chain Whip, Super Shotgun, Rocket Arm, Greatsword. */
	static void DefaultLoadout(EPressureWeapon (&Out)[LoadoutSize]);
	/** Every weapon fits its slot, no duplicates. */
	static bool IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize]);
	/** Anything invalid becomes the default. */
	static void Sanitize(EPressureWeapon (&InOut)[LoadoutSize]);
	/** For the RPC and the config: a 4-weapon list (saved before slots 5-7) gets the default 5-7, any other wrong count
	 *  becomes the default, then Sanitize. */
	static void FromArray(const TArray<EPressureWeapon>& In, EPressureWeapon (&Out)[LoadoutSize]);
	/** The next of the slot's Choices after Loadout[SlotIndex], wrapping, skipping those in the other slots. */
	static EPressureWeapon NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex);
	/** Every light weapon in pick order (the pause menu's LOADOUT grid). The first LoadoutSize are the default. */
	static TArrayView<const EPressureWeapon> LightWeapons();
	/**
	 *  Puts W in Loadout[SlotIndex]. If another slot already holds W, the two slots swap, so the loadout stays valid.
	 *  Returns false, changing nothing, for a weapon the slot can't hold or a slot out of range.
	 */
	static bool Assign(EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex, EPressureWeapon W);
	/** A new loadout applies at once only outside a combo: rank D. Otherwise at respawn or when the combo ends. */
	static bool CanApplyNow(int32 Rank) { return Rank == 0; }
	/** A loadout picked mid-combo applies as soon as the combo is over (or at respawn, whichever comes first). */
	static bool ShouldApplyPending(bool bPending, int32 Rank) { return bPending && CanApplyNow(Rank); }
	/** True when the carried slots hold the pick (a weapon taken from a rack or the map makes this false). */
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
