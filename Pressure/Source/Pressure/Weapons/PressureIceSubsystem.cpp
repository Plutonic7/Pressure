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

bool UPressureIceSubsystem::IsOnIce(const FVector& Foot) const
{
	for (const TWeakObjectPtr<APressureIcePatch>& P : Patches)
	{
		if (const APressureIcePatch* Patch = P.Get(); Patch && FPressureIceRules::IsOnPatch(Foot, Patch->GetActorLocation(), Patch->GetActorUpVector())
			&& FPressureIceRules::HasFloor(Foot, Patch->GetActorLocation(), Patch->GetActorUpVector(), Patch->GetReach()))
		{
			return true;
		}
	}
	return false;
}

void UPressureIceSubsystem::ServerPaint(AActor* Painter, const FVector& At, const FVector& Normal, float WalkableFloorZ)
{
	if (!FPressureIceRules::TakesIce(Normal, WalkableFloorZ))
	{
		return;
	}
	TArray<FVector> Centres;
	TArray<APressureIcePatch*> Live;
	int32 Own = 0;
	for (const TWeakObjectPtr<APressureIcePatch>& P : Patches)
	{
		if (APressureIcePatch* Patch = P.Get(); Patch && !Patch->IsActorBeingDestroyed())
		{
			Live.Add(Patch);
			Centres.Add(Patch->GetActorLocation());
			Own += Patch->GetPainter() == Painter ? 1 : 0;
		}
	}
	if (const int32 Near = FPressureIceRules::FindRefresh(Centres, At); Near != INDEX_NONE)
	{
		if (FPressureIceRules::ShouldRefresh(Live[Near]->GetAge())) // not on every tick of a beam held still
		{
			Live[Near]->ServerRefresh();
			Patches.Remove(Live[Near]);
			Patches.Add(Live[Near]); // freshest last, so the oldest is always found first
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
