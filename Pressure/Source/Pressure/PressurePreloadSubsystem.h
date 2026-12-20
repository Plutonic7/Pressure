// PRESSURE - preloads gameplay assets asynchronously so fights never stall on disk reads.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PressurePreloadSubsystem.generated.h"

/**
 *  Many combat call sites resolve sounds, materials and meshes with LoadObject on first use
 *  without holding a reference afterwards, letting garbage collection unload them and causing
 *  the next fight to hitch on disk I/O again. This subsystem scans the gameplay folders via
 *  the Asset Registry at startup, streams all discovered assets in one async request, and keeps
 *  the handle alive for the lifetime of the game instance so LoadObject stays a memory lookup.
 */
UCLASS()
class PRESSURE_API UPressurePreloadSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Folders whose assets are preloaded recursively for the lifetime of the game instance. */
	static const TArray<FName>& GetPreloadFolders();

private:
	void OnPreloadComplete(TSharedPtr<FStreamableHandle> CompletedHandle);

	/** Owns the preload request; created in Initialize so the CDO never registers with GC. */
	TUniquePtr<FStreamableManager> StreamableManager;

	/** Keeps all preloaded assets referenced until Deinitialize. */
	TSharedPtr<FStreamableHandle> PreloadHandle;

	double LoadStartTime = 0.0;
	int32 RequestedAssetCount = 0;
	bool bDeinitialized = false;
};
