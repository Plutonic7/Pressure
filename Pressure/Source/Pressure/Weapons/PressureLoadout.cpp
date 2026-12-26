// PRESSURE - the universal loadout.

#include "Weapons/PressureLoadout.h"

namespace
{
	// The order of the LOADOUT grid.
	constexpr EPressureWeapon Picks[] = { EPressureWeapon::AssaultRifle, EPressureWeapon::Shotgun, EPressureWeapon::Knives,
		EPressureWeapon::ChainWhip, EPressureWeapon::FlameArm, EPressureWeapon::LightningGun, EPressureWeapon::TrickCleaver, EPressureWeapon::Grapple,
		EPressureWeapon::SawedOff, EPressureWeapon::BoneDie, EPressureWeapon::SniperRifle, EPressureWeapon::ChainHook, EPressureWeapon::MachineGun,
		EPressureWeapon::SuperShotgun, EPressureWeapon::RocketArm, EPressureWeapon::HandCannon, EPressureWeapon::Nailgun, EPressureWeapon::Axe,
		EPressureWeapon::Coin, EPressureWeapon::GrenadeLauncher, EPressureWeapon::StakeGun, EPressureWeapon::FreezeRay,
		EPressureWeapon::Greatsword, EPressureWeapon::Railcannon, EPressureWeapon::ReactorOrb, EPressureWeapon::Gauntlets };
	constexpr EPressureWeapon DefaultPicks[] = { EPressureWeapon::AssaultRifle, EPressureWeapon::Shotgun, EPressureWeapon::Knives,
		EPressureWeapon::ChainWhip, EPressureWeapon::SuperShotgun, EPressureWeapon::RocketArm, EPressureWeapon::Greatsword };
	static_assert(UE_ARRAY_COUNT(DefaultPicks) == FPressureLoadoutRules::LoadoutSize);
}

TArrayView<const EPressureWeapon> FPressureLoadoutRules::Weapons()
{
	return Picks;
}

void FPressureLoadoutRules::DefaultLoadout(EPressureWeapon (&Out)[LoadoutSize])
{
	for (int32 i = 0; i < LoadoutSize; ++i) { Out[i] = DefaultPicks[i]; }
}

bool FPressureLoadoutRules::IsValidLoadout(const EPressureWeapon (&In)[LoadoutSize])
{
	for (int32 i = 0; i < LoadoutSize; ++i)
	{
		if (!CanPick(In[i])) { return false; }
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
	if (In.Num() != LoadoutSize && In.Num() != OldLoadoutSize) { return; }
	for (int32 i = 0; i < In.Num(); ++i) { Out[i] = In[i]; }
	Sanitize(Out);
}

EPressureWeapon FPressureLoadoutRules::NextChoice(const EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex)
{
	const int32 Slot = FMath::Clamp(SlotIndex, 0, LoadoutSize - 1);
	const TArrayView<const EPressureWeapon> Pool = Weapons();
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

bool FPressureLoadoutRules::Assign(EPressureWeapon (&Loadout)[LoadoutSize], int32 SlotIndex, EPressureWeapon W)
{
	if (SlotIndex < 0 || SlotIndex >= LoadoutSize || !CanPick(W))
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
