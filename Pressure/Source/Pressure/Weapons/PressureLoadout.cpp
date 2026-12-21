// PRESSURE - the universal loadout.

#include "Weapons/PressureLoadout.h"

namespace
{
	// The pick order of the LOADOUT tab. The first four are the default loadout. The grapple joined on 2026-12-20: it is a
	// weapon you hold and fire with the attack button now, no longer the Q key.
	constexpr EPressureWeapon LightPicks[] = { EPressureWeapon::AssaultRifle, EPressureWeapon::Shotgun, EPressureWeapon::Knives,
		EPressureWeapon::ChainWhip, EPressureWeapon::FlameArm, EPressureWeapon::LightningGun, EPressureWeapon::TrickCleaver, EPressureWeapon::Grapple,
		EPressureWeapon::SawedOff, EPressureWeapon::BoneDie, EPressureWeapon::SniperRifle,
		EPressureWeapon::ChainHook, // 2026-12-20
		EPressureWeapon::MachineGun }; // 2026-12-21
}

bool FPressureLoadoutRules::IsLight(EPressureWeapon W)
{
	for (const EPressureWeapon L : LightPicks)
	{
		if (W == L) { return true; }
	}
	return false;
}

void FPressureLoadoutRules::DefaultLoadout(EPressureWeapon (&Out)[LoadoutSize])
{
	for (int32 i = 0; i < LoadoutSize; ++i) { Out[i] = LightPicks[i]; }
}

bool FPressureLoadoutRules::IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize])
{
	for (int32 i = 0; i < LoadoutSize; ++i)
	{
		if (!IsLight(In[i])) { return false; }
		for (int32 j = 0; j < i; ++j)
		{
			if (In[j] == In[i]) { return false; }
		}
	}
	return true;
}

void FPressureLoadoutRules::Sanitize(EPressureWeapon (&InOut)[LoadoutSize])
{
	if (!IsValidLoadout(InOut)) { DefaultLoadout(InOut); }
}

void FPressureLoadoutRules::FromArray(const TArray<EPressureWeapon>& In, EPressureWeapon (&Out)[LoadoutSize])
{
	if (In.Num() != LoadoutSize)
	{
		DefaultLoadout(Out);
		return;
	}
	for (int32 i = 0; i < LoadoutSize; ++i) { Out[i] = In[i]; }
	Sanitize(Out);
}

EPressureWeapon FPressureLoadoutRules::NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex)
{
	constexpr int32 NumLight = UE_ARRAY_COUNT(LightPicks);
	const EPressureWeapon Current = Loadout[FMath::Clamp(SlotIndex, 0, LoadoutSize - 1)];
	int32 From = 0;
	for (int32 i = 0; i < NumLight; ++i) { if (LightPicks[i] == Current) { From = i; } }
	for (int32 Step = 1; Step <= NumLight; ++Step)
	{
		const EPressureWeapon Candidate = LightPicks[(From + Step) % NumLight];
		bool bHeldElsewhere = false;
		for (int32 i = 0; i < LoadoutSize; ++i) { bHeldElsewhere |= i != SlotIndex && Loadout[i] == Candidate; }
		if (!bHeldElsewhere) { return Candidate; }
	}
	return Current;
}

int32 FPressureLoadoutRules::KeepOrFirst(const EPressureWeapon (&Slots)[FPressureArsenalRules::NumSlots], EPressureWeapon Current)
{
	for (int32 i = 0; i < FPressureArsenalRules::NumSlots; ++i)
	{
		if (Current != EPressureWeapon::Count && Slots[i] == Current) { return i; }
	}
	return 0;
}

TArrayView<const EPressureWeapon> FPressureLoadoutRules::LightWeapons()
{
	return LightPicks;
}

bool FPressureLoadoutRules::Assign(EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex, EPressureWeapon W)
{
	if (!IsLight(W) || SlotIndex < 0 || SlotIndex >= LoadoutSize)
	{
		return false;
	}
	for (int32 i = 0; i < LoadoutSize; ++i)
	{
		if (i != SlotIndex && Loadout[i] == W)
		{
			Loadout[i] = Loadout[SlotIndex]; // held elsewhere: the two slots trade
			break;
		}
	}
	Loadout[SlotIndex] = W;
	return true;
}
