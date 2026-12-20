// PRESSURE - preloads gameplay assets asynchronously so fights never stall on disk reads.

#include "PressurePreloadSubsystem.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Modules/ModuleManager.h"
#include "Pressure.h"

const TArray<FName>& UPressurePreloadSubsystem::GetPreloadFolders()
{
	static const TArray<FName> Folders = {
		FName(TEXT("/Game/Pressure/Audio")),
		FName(TEXT("/Game/Pressure/Effects")),
		FName(TEXT("/Game/Pressure/Blood")),
		FName(TEXT("/Game/Pressure/Arsenal")),
		FName(TEXT("/Game/Pressure/Weapons")),
		FName(TEXT("/Game/Pressure/Animations")),
		FName(TEXT("/Game/Pressure/UI")),
	};
	return Folders;
}

void UPressurePreloadSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bDeinitialized = false;

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(AssetRegistryConstants::ModuleName);
	IAssetRegistry* AssetRegistry = AssetRegistryModule.TryGet();
	if (!AssetRegistry)
	{
		UE_LOG(LogPressure, Warning, TEXT("Preload skipped: Asset Registry is unavailable."));
		return;
	}

	const TArray<FName>& Folders = GetPreloadFolders();

	// Uncooked -game runs do not scan /Game at startup, so scan these folders before querying.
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

	TArray<FAssetData> Assets;
	AssetRegistry->GetAssetsByPaths(Folders, Assets, /*bRecursive=*/true);

	TSet<FSoftObjectPath> UniquePaths;
	UniquePaths.Reserve(Assets.Num());
	for (const FAssetData& Asset : Assets)
	{
		const FSoftObjectPath Path = Asset.GetSoftObjectPath();
		if (Path.IsValid())
		{
			UniquePaths.Add(Path);
		}
	}

	if (UniquePaths.Num() == 0)
	{
		UE_LOG(LogPressure, Warning, TEXT("Preload found no assets in the Asset Registry under the preload folders."));
		return;
	}

	TArray<FSoftObjectPath> TargetsToStream = UniquePaths.Array();
	RequestedAssetCount = TargetsToStream.Num();
	LoadStartTime = FPlatformTime::Seconds();

	StreamableManager = MakeUnique<FStreamableManager>();
	StreamableManager->SetManagerName(TEXT("PressurePreloadSubsystem"));

	FStreamableAsyncLoadParams Params;
	Params.TargetsToStream = MoveTemp(TargetsToStream);
	Params.OnComplete = FStreamableDelegateWithHandle::CreateUObject(this, &UPressurePreloadSubsystem::OnPreloadComplete);
	Params.Priority = FStreamableManager::DefaultAsyncLoadPriority;
	Params.bManageActiveHandle = false;

	PreloadHandle = StreamableManager->RequestAsyncLoad(MoveTemp(Params), TEXT("PressurePreload"));
}

void UPressurePreloadSubsystem::Deinitialize()
{
	bDeinitialized = true;

	if (PreloadHandle.IsValid())
	{
		// Cancel if still loading so the completion callback cannot fire during teardown.
		if (PreloadHandle->IsLoadingInProgress())
		{
			PreloadHandle->CancelHandle();
		}
		else
		{
			PreloadHandle->ReleaseHandle();
		}
		PreloadHandle.Reset();
	}

	StreamableManager.Reset();

	Super::Deinitialize();
}

void UPressurePreloadSubsystem::OnPreloadComplete(TSharedPtr<FStreamableHandle> CompletedHandle)
{
	if (bDeinitialized)
	{
		return;
	}

	const double ElapsedSeconds = FPlatformTime::Seconds() - LoadStartTime;
	int32 LoadedCount = RequestedAssetCount;
	int32 RequestedCount = RequestedAssetCount;
	if (CompletedHandle.IsValid())
	{
		CompletedHandle->GetLoadedCount(LoadedCount, RequestedCount);
	}

	UE_LOG(LogPressure, Log, TEXT("Preloaded %d/%d assets in %.2f s."), LoadedCount, RequestedCount, ElapsedSeconds);
}
