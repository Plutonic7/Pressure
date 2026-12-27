// The universal loadout: seven slots, any weapon in any of them, never twice (2026-12-22).

#include "Misc/AutomationTest.h"
#include "Combat/PressureRules.h"
#include "Weapons/PressureLoadout.h"
#include "UI/PressureWeaponCard.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags LoadoutFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

namespace
{
	using LW = EPressureWeapon;
	using LR = FPressureLoadoutRules;

	bool SameLoadout(const LW (&A)[LR::LoadoutSize], const LW (&B)[LR::LoadoutSize])
	{
		for (int32 i = 0; i < LR::LoadoutSize; ++i) { if (A[i] != B[i]) { return false; } }
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutDefault, "Pressure.Loadout.Default", LoadoutFlags)
bool FLoadoutDefault::RunTest(const FString&)
{
	LW D[LR::LoadoutSize];
	LR::DefaultLoadout(D);
	const LW Expected[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Assault Rifle, Shotgun, Knives, Chain Whip, Super Shotgun, Rocket Arm, Greatsword"), SameLoadout(D, Expected));
	TestTrue(TEXT("the default is valid"), LR::IsValidLoadout(D));
	const LW WithGrapple[] = { LW::AssaultRifle, LW::Shotgun, LW::Grapple, LW::Knives, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	LW G[LR::LoadoutSize] = { WithGrapple[0], WithGrapple[1], WithGrapple[2], WithGrapple[3], WithGrapple[4], WithGrapple[5], WithGrapple[6] };
	TestTrue(TEXT("a loadout can carry the grapple"), LR::IsValidLoadout(G));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutSanitize, "Pressure.Loadout.Sanitize", LoadoutFlags)
bool FLoadoutSanitize::RunTest(const FString&)
{
	LW D[LR::LoadoutSize];
	LR::DefaultLoadout(D);
	const LW Junk = static_cast<LW>(200);
	const LW Bad[][LR::LoadoutSize] = {
		{ LW::AssaultRifle, LW::AssaultRifle, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword },          // duplicate
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::Greatsword, LW::SuperShotgun, LW::RocketArm, LW::Greatsword },     // the same weapon in slots 4 and 7
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::Melee, LW::SuperShotgun, LW::RocketArm, LW::Greatsword },          // the melee attack
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, Junk, LW::SuperShotgun, LW::RocketArm, LW::Greatsword },               // junk byte
		{ LW::Count, LW::Count, LW::Count, LW::Count, LW::SuperShotgun, LW::RocketArm, LW::Greatsword } };         // empty
	for (const auto& Row : Bad)
	{
		LW L[LR::LoadoutSize] = { Row[0], Row[1], Row[2], Row[3], Row[4], Row[5], Row[6] };
		TestFalse(TEXT("invalid"), LR::IsValidLoadout(L));
		LR::Sanitize(L);
		TestTrue(TEXT("falls back to the default"), SameLoadout(L, D));
	}
	LW Out[LR::LoadoutSize];
	LR::FromArray({ LW::FlameArm, LW::Knives, LW::AssaultRifle }, Out);
	TestTrue(TEXT("3 entries: default"), SameLoadout(Out, D));
	LR::FromArray({ LW::FlameArm, LW::Knives, LW::AssaultRifle, LW::Shotgun, LW::ChainWhip }, Out);
	TestTrue(TEXT("5 entries: default"), SameLoadout(Out, D));
	const LW Old[] = { LW::FlameArm, LW::Knives, LW::AssaultRifle, LW::Shotgun, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	LR::FromArray({ LW::FlameArm, LW::Knives, LW::AssaultRifle, LW::Shotgun }, Out);
	TestTrue(TEXT("a 4-slot save keeps its picks and gains the default 5-7"), SameLoadout(Out, Old));
	LR::FromArray({}, Out);
	TestTrue(TEXT("nothing saved: default"), SameLoadout(Out, D));
	const LW Mine[] = { LW::FlameArm, LW::ChainWhip, LW::Shotgun, LW::AssaultRifle, LW::Nailgun, LW::Axe, LW::ReactorOrb };
	LR::FromArray({ LW::FlameArm, LW::ChainWhip, LW::Shotgun, LW::AssaultRifle, LW::Nailgun, LW::Axe, LW::ReactorOrb }, Out);
	TestTrue(TEXT("a valid pick is kept, in order"), SameLoadout(Out, Mine));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutNextChoice, "Pressure.Loadout.NextChoice", LoadoutFlags)
bool FLoadoutNextChoice::RunTest(const FString&)
{
	const LW D[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Chain Whip -> the unused Flame Arm"), LR::NextChoice(D, 3) == LW::FlameArm);
	const LW F[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::FlameArm, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Flame Arm -> the unused Lightning Gun"), LR::NextChoice(F, 3) == LW::LightningGun);
	const LW G[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::LightningGun, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Lightning Gun -> the unused Trick Cleaver"), LR::NextChoice(G, 3) == LW::TrickCleaver);
	const LW H[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::TrickCleaver, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Trick Cleaver -> the unused Grapple"), LR::NextChoice(H, 3) == LW::Grapple);
	const LW I[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::Grapple, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Grapple -> the unused Sawed-Off"), LR::NextChoice(I, 3) == LW::SawedOff);
	const LW J[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::SawedOff, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Sawed-Off -> Bone Die"), LR::NextChoice(J, 3) == LW::BoneDie);
	const LW K[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::SniperRifle, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Sniper Rifle -> Chain Hook"), LR::NextChoice(K, 3) == LW::ChainHook);
	const LW L[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainHook, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Chain Hook -> Machine Gun"), LR::NextChoice(L, 3) == LW::MachineGun);
	const LW M[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::MachineGun, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Machine Gun -> Hand Cannon, past the Super Shotgun and Rocket Arm held in 5 and 6"), LR::NextChoice(M, 3) == LW::HandCannon);
	for (int32 Slot = 0; Slot < LR::LoadoutSize; ++Slot)
	{
		const LW Next = LR::NextChoice(D, Slot);
		bool bHeldElsewhere = false;
		for (int32 i = 0; i < LR::LoadoutSize; ++i) { bHeldElsewhere |= i != Slot && D[i] == Next; }
		TestFalse(TEXT("never a weapon held in another slot"), bHeldElsewhere);
	}
	return true;
}

// The pause menu's LOADOUT grid: pick a slot, then click any weapon to put it there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutWeapons, "Pressure.Loadout.Weapons", LoadoutFlags)
bool FLoadoutWeapons::RunTest(const FString&)
{
	// Every weapon in the game is in the grid once, except the melee attack (it has its own key).
	for (int32 i = 0; i < static_cast<int32>(LW::Count); ++i)
	{
		const LW W = static_cast<LW>(i);
		int32 Times = 0;
		for (const LW Listed : LR::Weapons()) { Times += Listed == W; }
		TestEqual(FString::Printf(TEXT("%s is listed"), FPressureArsenalRules::Spec(W).Name), Times, W == LW::Melee ? 0 : 1);
	}
	TestFalse(TEXT("no weapon is not a pick"), LR::CanPick(LW::Count));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutAssign, "Pressure.Loadout.Assign", LoadoutFlags)
bool FLoadoutAssign::RunTest(const FString&)
{
	const LW D[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };

	LW A[] = { D[0], D[1], D[2], D[3], LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("an unused weapon goes in"), LR::Assign(A, 1, LW::FlameArm));
	const LW AExpected[] = { LW::AssaultRifle, LW::FlameArm, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Shotgun replaced by Flame Arm"), SameLoadout(A, AExpected));

	LW B[] = { D[0], D[1], D[2], D[3], LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("a weapon held in another slot swaps"), LR::Assign(B, 0, LW::ChainWhip));
	const LW BExpected[] = { LW::ChainWhip, LW::Shotgun, LW::Knives, LW::AssaultRifle, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("Chain Whip and Assault Rifle trade places"), SameLoadout(B, BExpected));
	TestTrue(TEXT("still valid after a swap"), LR::IsValidLoadout(B));

	LW C[] = { D[0], D[1], D[2], D[3], LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("the weapon already in the slot is fine"), LR::Assign(C, 2, LW::Knives));
	TestTrue(TEXT("and changes nothing"), SameLoadout(C, D));

	LW E[] = { D[0], D[1], D[2], D[3], LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestFalse(TEXT("the melee attack is refused"), LR::Assign(E, 0, LW::Melee));
	TestFalse(TEXT("a slot below 0 is refused"), LR::Assign(E, -1, LW::FlameArm));
	TestFalse(TEXT("a slot past 7 is refused"), LR::Assign(E, LR::LoadoutSize, LW::FlameArm));
	TestTrue(TEXT("refusals change nothing"), SameLoadout(E, D));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutAnySlot, "Pressure.Loadout.AnySlot", LoadoutFlags)
bool FLoadoutAnySlot::RunTest(const FString&)
{
	for (int32 Slot = 0; Slot < LR::LoadoutSize; ++Slot)
	{
		for (const LW W : LR::Weapons())
		{
			LW L[LR::LoadoutSize];
			LR::DefaultLoadout(L);
			const bool bCarried = LR::Holds(L, W);
			const LW Was = L[Slot];
			TestTrue(TEXT("any weapon goes in any slot"), LR::Assign(L, Slot, W) && L[Slot] == W);
			TestTrue(TEXT("and there are never two of it"), LR::IsValidLoadout(L));
			TestEqual(TEXT("one carried elsewhere trades places, so the old weapon stays"), LR::Holds(L, Was), bCarried);
		}
	}
	// Every weapon in the game is offered, with a line on its card (the freeze ray, 2026-12-21, was nearly left out).
	for (int32 w = 0; w < static_cast<int32>(LW::Count); ++w)
	{
		const LW W = static_cast<LW>(w);
		if (W == LW::Melee) { continue; } // on its own key
		TestTrue(FString::Printf(TEXT("%s offered"), FPressureArsenalRules::Spec(W).Name), LR::CanPick(W));
		TestFalse(FString::Printf(TEXT("%s has card text"), FPressureArsenalRules::Spec(W).Name), PressureWeaponCard::Blurb(W).IsEmpty());
	}
	LW L[LR::LoadoutSize];
	LR::DefaultLoadout(L);
	L[0] = L[6];
	TestFalse(TEXT("a duplicate is invalid, whatever the slots"), LR::IsValidLoadout(L));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutCanApplyNow, "Pressure.Loadout.CanApplyNow", LoadoutFlags)
bool FLoadoutCanApplyNow::RunTest(const FString&)
{
	TestTrue(TEXT("rank D: now"), LR::CanApplyNow(0, false));
	TestFalse(TEXT("at C"), LR::CanApplyNow(1, false));
	TestFalse(TEXT("at B"), LR::CanApplyNow(2, false));
	TestTrue(TEXT("playing alone: now, even mid-combo"), LR::CanApplyNow(5, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutKeepOrFirst, "Pressure.Loadout.KeepOrFirst", LoadoutFlags)
bool FLoadoutKeepOrFirst::RunTest(const FString&)
{
	const LW Slots[] = { LW::AssaultRifle, LW::Shotgun, LW::FlameArm, LW::ChainWhip, LW::Count, LW::Count, LW::Count };
	TestEqual(TEXT("a weapon that stays keeps its slot"), LR::KeepOrFirst(Slots, LW::FlameArm), 2);
	TestEqual(TEXT("a dropped weapon: slot 1"), LR::KeepOrFirst(Slots, LW::Knives), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutPendingApplies, "Pressure.Loadout.PendingApplies", LoadoutFlags)
bool FLoadoutPendingApplies::RunTest(const FString&)
{
	TestTrue(TEXT("waiting, combo over at D: apply now"), LR::ShouldApplyPending(true, 0));
	TestFalse(TEXT("waiting, still in a combo"), LR::ShouldApplyPending(true, 2));
	TestFalse(TEXT("waiting, at C"), LR::ShouldApplyPending(true, 1));
	TestFalse(TEXT("nothing waiting"), LR::ShouldApplyPending(false, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutIsEquipped, "Pressure.Loadout.IsEquipped", LoadoutFlags)
bool FLoadoutIsEquipped::RunTest(const FString&)
{
	LW Saved[LR::LoadoutSize];
	LR::DefaultLoadout(Saved);
	LW Slots[FPressureArsenalRules::NumSlots] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::SuperShotgun, LW::RocketArm, LW::Greatsword };
	TestTrue(TEXT("all seven match the pick"), LR::IsEquipped(Saved, Slots));
	Slots[4] = LW::Coin;
	TestFalse(TEXT("a rack pickup differs from the pick"), LR::IsEquipped(Saved, Slots));
	Slots[4] = LW::SuperShotgun;
	Saved[3] = LW::FlameArm;
	TestFalse(TEXT("a pick still waiting"), LR::IsEquipped(Saved, Slots));
	return true;
}

#endif
