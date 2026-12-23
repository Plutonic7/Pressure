// PRESSURE - the live patches of Freeze Ray ice.

#include "Weapons/PressureIceSubsystem.h"
#include "Weapons/PressureIce.h"
#include "Weapons/PressureIcePatch.h"
#include "Engine/World.h"

UPressureIceSubsystem* UPressureIceSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPressureIceSubsystem>() : nullptr;
}

void UPressureIceSubsystem::Register(APressureIcePatch* Patch)
{
	Patches.AddUnique(Patch);
}

void UPressureIceSubsystem::Unregister(APressureIcePatch* Patch)
{
	Patches.RemoveAll([Patch](const TWeakObjectPtr<APressureIcePatch>& P) { return !P.IsValid() || P.Get() == Patch; });
}

bool UPressureIceSubsystem::IsOnPatch(const APressureIcePatch& Patch, const FVector& Point) const
{
	const FVector Centre = Patch.GetActorLocation(), Up = Patch.GetActorUpVector();
	return FPressureIceRules::IsOnPatch(Point, Centre, Up) && FPressureIceRules::HasFloor(Point, Centre, Up, Patch.GetReach());
}

bool UPressureIceSubsystem::IsOnIce(const FVector& Foot) const
{
	for (const TWeakObjectPtr<APressureIcePatch>& P : Patches)
	{
		// Not a wall's: your feet are within a patch's HalfHeight of any wall you stand beside.
		if (const APressureIcePatch* Patch = P.Get(); Patch && !FPressureIceRules::IsWall(Patch->GetActorUpVector()) && IsOnPatch(*Patch, Foot)) { return true; }
	}
	return false;
}

bool UPressureIceSubsystem::IsOnWallIce(const FVector& Point, const FVector& Normal) const
{
	for (const TWeakObjectPtr<APressureIcePatch>& P : Patches)
	{
		if (const APressureIcePatch* Patch = P.Get(); Patch && FPressureIceRules::SameFace(Patch->GetActorUpVector(), Normal) && IsOnPatch(*Patch, Point)) { return true; }
	}
	return false;
}

void UPressureIceSubsystem::ServerPaint(AActor* Painter, const FVector& At, const FVector& Normal, float WalkableFloorZ)
{
	if (!FPressureIceRules::TakesIce(Normal, WalkableFloorZ))
	{
		return;
	}
	TArray<FVector> Centres;             // of those facing the same way: in a corner, the floor's ice isn't the wall's
	TArray<APressureIcePatch*> Facing;   // the same ones
	TArray<APressureIcePatch*> Live;
	int32 Own = 0;
	for (const TWeakObjectPtr<APressureIcePatch>& P : Patches)
	{
		if (APressureIcePatch* Patch = P.Get(); Patch && !Patch->IsActorBeingDestroyed())
		{
			Live.Add(Patch);
			if (FPressureIceRules::SameFace(Patch->GetActorUpVector(), Normal))
			{
				Facing.Add(Patch);
				Centres.Add(Patch->GetActorLocation());
			}
			Own += Patch->GetPainter() == Painter ? 1 : 0;
		}
	}
	if (const int32 Near = FPressureIceRules::FindRefresh(Centres, At); Near != INDEX_NONE)
	{
		if (FPressureIceRules::ShouldRefresh(Facing[Near]->GetAge())) // not on every tick of a beam held still
		{
			Facing[Near]->ServerRefresh();
			Patches.Remove(Facing[Near]);
			Patches.Add(Facing[Near]); // freshest last, so the oldest is always found first
		}
		return;
	}
	if (FPressureIceRules::MustRemoveOldest(Own))
	{
		for (APressureIcePatch* Patch : Live)
		{
			if (Patch->GetPainter() == Painter) { Patch->Destroy(); break; } // Live is oldest first
		}
	}
	APressureIcePatch::ServerSpawn(GetWorld(), At, Normal, Painter);
}
