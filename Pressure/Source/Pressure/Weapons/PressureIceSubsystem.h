// PRESSURE - every live patch of Freeze Ray ice in the world (2026-12-21), so movement can ask "is this point on ice?"
// without searching the level. On every machine: each patch registers itself as it begins play. The server also paints
// here: it refreshes a patch close by, or lays a new one, removing the painter's oldest past the limit (Weapons/PressureIce.h).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PressureIceSubsystem.generated.h"

class APressureIcePatch;

UCLASS()
class PRESSURE_API UPressureIceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UPressureIceSubsystem* Get(const UWorld* World);

	/** Is this floor point (the bottom of a capsule) on a patch? */
	bool IsOnIce(const FVector& Foot) const;
	/** Server: the beam landed on a floor at At (Normal: the floor's, unit). Floors steeper than WalkableFloorZ take none. */
	void ServerPaint(AActor* Painter, const FVector& At, const FVector& Normal, float WalkableFloorZ);

	void Register(APressureIcePatch* Patch);
	void Unregister(APressureIcePatch* Patch);
	int32 Num() const { return Patches.Num(); }

private:
	/** Oldest first: patches are added as they are laid and moved to the end when refreshed. */
	TArray<TWeakObjectPtr<APressureIcePatch>> Patches;
};
