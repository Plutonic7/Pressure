// PRESSURE - tests for the preload folder list.

#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/PlatformProperties.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "PressurePreloadSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPressurePreloadFoldersTest, "Pressure.Preload.Folders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPressurePreloadFoldersTest::RunTest(const FString& Parameters)
{
	const TArray<FName>& Folders = UPressurePreloadSubsystem::GetPreloadFolders();
	if (!TestTrue(TEXT("preload folder list is not empty"), Folders.Num() > 0))
	{
		return false;
	}

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(AssetRegistryConstants::ModuleName);
	IAssetRegistry* AssetRegistry = AssetRegistryModule.TryGet();
	if (!TestNotNull(TEXT("asset registry is available"), AssetRegistry))
	{
		return false;
	}

	// Uncooked runs may not have scanned these paths yet when the test runs.
	if (!FPlatformProperties::RequiresCookedData())
	{
		TArray<FString> ScanPaths;
		ScanPaths.Reserve(Folders.Num());
		for (const FName& Folder : Folders)
		{
			ScanPaths.Add(Folder.ToString());
		}
		AssetRegistry->ScanPathsSynchronous(ScanPaths);
	}

	TSet<FName> Seen;
	for (const FName& Folder : Folders)
	{
		const FString FolderString = Folder.ToString();
		TestTrue(FString::Printf(TEXT("%s starts with /Game/Pressure/"), *FolderString),
			FolderString.StartsWith(TEXT("/Game/Pressure/"), ESearchCase::CaseSensitive));
		TestFalse(FString::Printf(TEXT("%s has no duplicate"), *FolderString),
			Seen.Contains(Folder));
		Seen.Add(Folder);

		TestTrue(FString::Printf(TEXT("%s contains at least one asset"), *FolderString),
			AssetRegistry->HasAssets(Folder, /*bRecursive=*/true));
	}

	return true;
}

#endif
