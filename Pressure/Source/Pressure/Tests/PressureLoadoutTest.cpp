// The universal loadout (2026-12-11): any 4 of the five light weapons.

#include "Misc/AutomationTest.h"
#include "Weapons/PressureLoadout.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags LoadoutFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

// ---- universal loadout (2026-12-11): any 4 of the five light weapons.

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
	const LW Expected[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip };
	TestTrue(TEXT("Assault Rifle, Shotgun, Knives, Chain Whip"), SameLoadout(D, Expected));
	TestTrue(TEXT("the default is valid"), LR::IsValidLoadout(D));
	// The grapple is a light weapon since 2026-12-20: it left the Q key for a loadout slot.
	for (const LW W : { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::FlameArm, LW::LightningGun, LW::TrickCleaver, LW::Grapple, LW::SawedOff, LW::BoneDie, LW::SniperRifle, LW::ChainHook, LW::MachineGun }) { TestTrue(TEXT("light"), LR::IsLight(W)); }
	for (const LW W : { LW::HandCannon, LW::Railcannon, LW::Shoto, LW::GrenadeLauncher, LW::StakeGun, LW::ReactorOrb, LW::Count }) { TestFalse(TEXT("not light"), LR::IsLight(W)); }
	const LW WithGrapple[] = { LW::AssaultRifle, LW::Shotgun, LW::Grapple, LW::Knives };
	LW G[LR::LoadoutSize] = { WithGrapple[0], WithGrapple[1], WithGrapple[2], WithGrapple[3] };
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
		{ LW::AssaultRifle, LW::AssaultRifle, LW::Knives, LW::ChainWhip },          // duplicate
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::HandCannon },     // heavy weapon
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::Shoto },          // shoto
		{ LW::AssaultRifle, LW::Shotgun, LW::Knives, Junk },               // junk byte
		{ LW::Count, LW::Count, LW::Count, LW::Count } };         // empty
	for (const auto& Row : Bad)
	{
		LW L[LR::LoadoutSize] = { Row[0], Row[1], Row[2], Row[3] };
		TestFalse(TEXT("invalid"), LR::IsValidLoadout(L));
		LR::Sanitize(L);
		TestTrue(TEXT("falls back to the default"), SameLoadout(L, D));
	}
	LW Out[LR::LoadoutSize];
	LR::FromArray({ LW::FlameArm, LW::Knives, LW::AssaultRifle }, Out);
	TestTrue(TEXT("3 entries: default"), SameLoadout(Out, D));
	LR::FromArray({ LW::FlameArm, LW::Knives, LW::AssaultRifle, LW::Shotgun, LW::ChainWhip }, Out);
	TestTrue(TEXT("5 entries: default"), SameLoadout(Out, D));
	LR::FromArray({}, Out);
	TestTrue(TEXT("nothing saved: default"), SameLoadout(Out, D));
	const LW Mine[] = { LW::FlameArm, LW::ChainWhip, LW::Shotgun, LW::AssaultRifle };
	LR::FromArray({ LW::FlameArm, LW::ChainWhip, LW::Shotgun, LW::AssaultRifle }, Out);
	TestTrue(TEXT("a valid pick is kept, in order"), SameLoadout(Out, Mine));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutNextChoice, "Pressure.Loadout.NextChoice", LoadoutFlags)
bool FLoadoutNextChoice::RunTest(const FString&)
{
	const LW D[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip };
	TestTrue(TEXT("Chain Whip -> the unused Flame Arm"), LR::NextChoice(D, 3) == LW::FlameArm);
	const LW F[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::FlameArm };
	TestTrue(TEXT("Flame Arm -> the unused Lightning Gun"), LR::NextChoice(F, 3) == LW::LightningGun);
	const LW G[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::LightningGun };
	TestTrue(TEXT("Lightning Gun -> the unused Trick Cleaver"), LR::NextChoice(G, 3) == LW::TrickCleaver);
	const LW H[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::TrickCleaver };
	TestTrue(TEXT("Trick Cleaver -> the unused Grapple"), LR::NextChoice(H, 3) == LW::Grapple);
	const LW I[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::Grapple };
	TestTrue(TEXT("Grapple -> the unused Sawed-Off"), LR::NextChoice(I, 3) == LW::SawedOff);
	const LW J[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::SawedOff };
	TestTrue(TEXT("Sawed-Off -> Bone Die"), LR::NextChoice(J, 3) == LW::BoneDie);
	const LW K[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::SniperRifle };
	TestTrue(TEXT("Sniper Rifle -> Chain Hook"), LR::NextChoice(K, 3) == LW::ChainHook);
	const LW L[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainHook };
	TestTrue(TEXT("Chain Hook -> Machine Gun"), LR::NextChoice(L, 3) == LW::MachineGun);
	const LW M[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::MachineGun };
	TestTrue(TEXT("Machine Gun wraps round, past the held Assault Rifle, Shotgun and Knives, to Chain Whip"), LR::NextChoice(M, 3) == LW::ChainWhip);
	for (int32 Slot = 0; Slot < LR::LoadoutSize; ++Slot)
	{
		const LW Next = LR::NextChoice(D, Slot);
		bool bHeldElsewhere = false;
		for (int32 i = 0; i < LR::LoadoutSize; ++i) { bHeldElsewhere |= i != Slot && D[i] == Next; }
		TestFalse(TEXT("never a weapon held in another slot"), bHeldElsewhere);
		TestTrue(TEXT("always light"), LR::IsLight(Next));
	}
	return true;
}

// The pause menu's LOADOUT tab (2026-12-17): pick a slot, then click any light weapon to put it there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutLightWeapons, "Pressure.Loadout.LightWeapons", LoadoutFlags)
bool FLoadoutLightWeapons::RunTest(const FString&)
{
	const TArrayView<const LW> All = LR::LightWeapons();
	TestEqual(TEXT("thirteen light weapons (the Machine Gun joined on 2026-12-21)"), All.Num(), 13);
	for (const LW W : All) { TestTrue(TEXT("every listed weapon is light"), LR::IsLight(W)); }
	LW D[LR::LoadoutSize];
	LR::DefaultLoadout(D);
	for (int32 i = 0; i < LR::LoadoutSize; ++i) { TestTrue(TEXT("the first four are the default"), All[i] == D[i]); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutAssign, "Pressure.Loadout.Assign", LoadoutFlags)
bool FLoadoutAssign::RunTest(const FString&)
{
	const LW D[] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip };

	LW A[] = { D[0], D[1], D[2], D[3] };
	TestTrue(TEXT("an unused weapon goes in"), LR::Assign(A, 1, LW::FlameArm));
	const LW AExpected[] = { LW::AssaultRifle, LW::FlameArm, LW::Knives, LW::ChainWhip };
	TestTrue(TEXT("Shotgun replaced by Flame Arm"), SameLoadout(A, AExpected));

	LW B[] = { D[0], D[1], D[2], D[3] };
	TestTrue(TEXT("a weapon held in another slot swaps"), LR::Assign(B, 0, LW::ChainWhip));
	const LW BExpected[] = { LW::ChainWhip, LW::Shotgun, LW::Knives, LW::AssaultRifle };
	TestTrue(TEXT("Chain Whip and Assault Rifle trade places"), SameLoadout(B, BExpected));
	TestTrue(TEXT("still valid after a swap"), LR::IsValidLoadout(B));

	LW C[] = { D[0], D[1], D[2], D[3] };
	TestTrue(TEXT("the weapon already in the slot is fine"), LR::Assign(C, 2, LW::Knives));
	TestTrue(TEXT("and changes nothing"), SameLoadout(C, D));

	LW E[] = { D[0], D[1], D[2], D[3] };
	TestFalse(TEXT("a heavy weapon is refused"), LR::Assign(E, 0, LW::Railcannon));
	TestFalse(TEXT("the shoto is refused"), LR::Assign(E, 0, LW::Shoto));
	TestFalse(TEXT("a slot below 0 is refused"), LR::Assign(E, -1, LW::FlameArm));
	TestFalse(TEXT("a slot past 4 is refused"), LR::Assign(E, LR::LoadoutSize, LW::FlameArm));
	TestTrue(TEXT("refusals change nothing"), SameLoadout(E, D));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadoutCanApplyNow, "Pressure.Loadout.CanApplyNow", LoadoutFlags)
bool FLoadoutCanApplyNow::RunTest(const FString&)
{
	TestTrue(TEXT("rank D: now"), LR::CanApplyNow(0));
	TestFalse(TEXT("at C"), LR::CanApplyNow(1));
	TestFalse(TEXT("at B"), LR::CanApplyNow(2));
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
	LW Slots[FPressureArsenalRules::NumSlots] = { LW::AssaultRifle, LW::Shotgun, LW::Knives, LW::ChainWhip, LW::Count, LW::Count, LW::Count };
	TestTrue(TEXT("slots 1-4 match the pick"), LR::IsEquipped(Saved, Slots));
	Slots[4] = LW::Railcannon;
	TestTrue(TEXT("earned slots don't matter"), LR::IsEquipped(Saved, Slots));
	Saved[3] = LW::FlameArm;
	TestFalse(TEXT("a pick still waiting"), LR::IsEquipped(Saved, Slots));
	return true;
}

#endif
