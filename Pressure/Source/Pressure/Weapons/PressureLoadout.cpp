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
	constexpr EPressureWeapon IntermediatePicks[] = { EPressureWeapon::SuperShotgun, EPressureWeapon::RocketArm, EPressureWeapon::HandCannon,
		EPressureWeapon::Nailgun, EPressureWeapon::Axe, EPressureWeapon::Coin, EPressureWeapon::GrenadeLauncher, EPressureWeapon::StakeGun,
		EPressureWeapon::FreezeRay };
	constexpr EPressureWeapon HeavyPicks[] = { EPressureWeapon::Greatsword, EPressureWeapon::Railcannon, EPressureWeapon::ReactorOrb };
}

TArrayView<const EPressureWeapon> FPressureLoadoutRules::Choices(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= LoadoutSize) { return {}; }
	if (SlotIndex < LightSlots) { return LightPicks; }
	if (SlotIndex < LoadoutSize - 1) { return IntermediatePicks; }
	return HeavyPicks;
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
	for (int32 i = 0; i < LightSlots; ++i) { Out[i] = LightPicks[i]; }
	Out[4] = IntermediatePicks[0];
	Out[5] = IntermediatePicks[1];
	Out[6] = HeavyPicks[0];
}

bool FPressureLoadoutRules::IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize])
{
	for (int32 i = 0; i < LoadoutSize; ++i)
	{
		if (!Choices(i).Contains(In[i])) { return false; }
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
	DefaultLoadout(Out);
	if (In.Num() != LoadoutSize && In.Num() != LightSlots) { return; }
	for (int32 i = 0; i < In.Num(); ++i) { Out[i] = In[i]; }
	Sanitize(Out);
}

EPressureWeapon FPressureLoadoutRules::NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex)
{
	const int32 Slot = FMath::Clamp(SlotIndex, 0, LoadoutSize - 1);
	const TArrayView<const EPressureWeapon> Pool = Choices(Slot);
	const EPressureWeapon Current = Loadout[Slot];
	const int32 From = FMath::Max(0, Pool.Find(Current));
	for (int32 Step = 1; Step <= Pool.Num(); ++Step)
	{
		const EPressureWeapon Candidate = Pool[(From + Step) % Pool.Num()];
		bool bHeldElsewhere = false;
		for (int32 i = 0; i < LoadoutSize; ++i) { bHeldElsewhere |= i != Slot && Loadout[i] == Candidate; }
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
	if (!Choices(SlotIndex).Contains(W)) // also refuses a slot out of range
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
