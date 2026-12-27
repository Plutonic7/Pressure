// PRESSURE - the universal loadout: any seven different weapons, in any slots. Pure rules, unit-tested.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/PressureArsenal.h"

struct PRESSURE_API FPressureLoadoutRules
{

	// Any weapon goes in any slot, never twice (2026-12-22). Until then slots 1-4 took light weapons, 5 and 6 intermediates and 7 a heavy.
	static constexpr int32 LoadoutSize = FPressureArsenalRules::NumSlots;
	/** Loadouts saved before 2026-12-21 hold this many weapons. */
	static constexpr int32 OldLoadoutSize = 4;
	/** Every weapon you can pick, in the order of the LOADOUT grid. Not the melee attack: everyone has it on its own key. */
	static TArrayView<const EPressureWeapon> Weapons();
	static bool CanPick(EPressureWeapon W) { return Weapons().Contains(W); }
	/** Whether one of the slots holds W. */
	static bool Holds(const EPressureWeapon (&Slots)[LoadoutSize], EPressureWeapon W) { return MakeArrayView(Slots).Contains(W); }
	/** Assault Rifle, Shotgun, Knives, Chain Whip, Super Shotgun, Rocket Arm, Greatsword. */
	static void DefaultLoadout(EPressureWeapon (&Out)[LoadoutSize]);
	/** Seven weapons you can pick, no duplicates. */
	static bool IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize]);
	/** Anything invalid becomes the default. */
	static void Sanitize(EPressureWeapon (&InOut)[LoadoutSize]);
	/** For the RPC and the config: a 4-weapon list (saved before slots 5-7) gets the default 5-7, any other wrong count
	 *  becomes the default, then Sanitize. */
	static void FromArray(const TArray<EPressureWeapon>& In, EPressureWeapon (&Out)[LoadoutSize]);
	/** The next of Weapons() after Loadout[SlotIndex], wrapping, skipping those in the other slots. */
	static EPressureWeapon NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex);
	/**
	 *  Puts W in Loadout[SlotIndex]. If another slot already holds W, the two slots swap, so the loadout stays valid.
	 *  Returns false, changing nothing, for a weapon you can't pick or a slot out of range.
	 */
	static bool Assign(EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex, EPressureWeapon W);
	/** A new loadout applies at once when you play alone or are outside a combo (rank D). In multiplayer a mid-combo
	 *  pick waits for respawn or the end of the combo. */
	static bool CanApplyNow(int32 Rank, bool bAlone) { return bAlone || Rank == 0; }
	/** A loadout picked mid-combo applies as soon as the combo is over (or at respawn, whichever comes first). */
	static bool ShouldApplyPending(bool bPending, int32 Rank) { return bPending && CanApplyNow(Rank, false); }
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
