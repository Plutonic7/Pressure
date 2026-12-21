// The weapon keys are rebindable like every other action.

#include "Misc/AutomationTest.h"
#include "PressureGameUserSettings.h"
#include "Weapons/PressureLoadout.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSettingsWeaponBinds, "Pressure.Settings.WeaponBinds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSettingsWeaponBinds::RunTest(const FString&)
{
	using S = UPressureGameUserSettings;
	const TArray<FName>& Actions = S::GetRebindableActions();
	const FName Expected[] = { S::ActionWeapon1, S::ActionWeapon2, S::ActionWeapon3, S::ActionWeapon4,
		S::ActionWeapon5, S::ActionWeapon6, S::ActionWeapon7, S::ActionWeaponNext, S::ActionWeaponPrev };
	const int32 Last = Actions.IndexOfByKey(S::ActionMelee);
	for (int32 i = 0; i < UE_ARRAY_COUNT(Expected); ++i)
	{
		TestTrue(TEXT("weapon actions follow Punch, in order"), Actions.IsValidIndex(Last + 1 + i) && Actions[Last + 1 + i] == Expected[i]);
	}
	TestTrue(TEXT("slot 1"), S::GetDefaultKey(S::ActionWeapon1) == EKeys::One);
	TestTrue(TEXT("slot 6"), S::GetDefaultKey(S::ActionWeapon6) == EKeys::Six);
	TestTrue(TEXT("slot 7"), S::GetDefaultKey(S::ActionWeapon7) == EKeys::Seven);
	TestTrue(TEXT("wheel"), S::GetDefaultKey(S::ActionWeaponNext) == EKeys::MouseScrollUp);

	S* Settings = NewObject<S>();
	Settings->SetKey(S::ActionWeapon3, EKeys::Z);
	TestTrue(TEXT("rebinds"), Settings->GetKey(S::ActionWeapon3) == EKeys::Z);
	// A save from before these actions existed has no entry for them.
	Settings->KeyBindings.RemoveAll([&](const FPressureKeyBinding& B) { return B.Action == S::ActionWeapon6; });
	Settings->KeyBindings.RemoveAll([&](const FPressureKeyBinding& B) { return B.Action == S::ActionWeapon7; });
	TestTrue(TEXT("old saves get the default"), Settings->GetKey(S::ActionWeapon6) == EKeys::Six);
	TestTrue(TEXT("old saves get key 7"), Settings->GetKey(S::ActionWeapon7) == EKeys::Seven);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSettingsLoadout, "Pressure.Settings.Loadout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSettingsLoadout::RunTest(const FString&)
{
	using W = EPressureWeapon;
	UPressureGameUserSettings* Settings = NewObject<UPressureGameUserSettings>();
	W Got[FPressureLoadoutRules::LoadoutSize];
	Settings->Loadout.Empty(); // the object starts with the machine's saved ini; this case is "nothing saved"
	Settings->GetLoadout(Got);
	TestTrue(TEXT("nothing saved: the default"), Got[0] == W::AssaultRifle && Got[1] == W::Shotgun && Got[2] == W::Knives && Got[3] == W::ChainWhip);
	Settings->Loadout = { W::FlameArm, W::Knives, W::AssaultRifle, W::Shotgun };
	Settings->GetLoadout(Got);
	TestTrue(TEXT("a saved pick comes back"), Got[0] == W::FlameArm && Got[1] == W::Knives && Got[2] == W::AssaultRifle && Got[3] == W::Shotgun);
	TestTrue(TEXT("with the default 5-7"), Got[4] == W::SuperShotgun && Got[5] == W::RocketArm && Got[6] == W::Greatsword);
	Settings->Loadout = { W::AssaultRifle, W::AssaultRifle };
	Settings->GetLoadout(Got);
	TestTrue(TEXT("a broken save: the default"), Got[0] == W::AssaultRifle && Got[1] == W::Shotgun && Got[2] == W::Knives && Got[3] == W::ChainWhip);
	return true;
}

#endif
