// PRESSURE - draws planar mirrors only while the local player can see into them.

#include "PressureMirrorSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PlanarReflectionComponent.h"
#include "Engine/PlanarReflection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

bool FPressureMirrorRules::ShouldDraw(const FVector& Eye, const FVector& Look, float FieldOfView, const FTransform& Glass, bool bWasDrawing)
{
	const FVector To = Glass.GetLocation() - Eye;
	if (FVector::DotProduct(To, Glass.GetUnitAxis(EAxis::Z)) >= 0.f)
	{
		return false; // behind the glass
	}
	const float Distance = To.Size();
	if (Distance > Range + (bWasDrawing ? RangeSlack : 0.f))
	{
		return false;
	}
	if (Distance <= CloseUp)
	{
		return true;
	}
	// On screen if the middle, an edge or a corner of the glass is inside the cone around the view.
	const float HalfView = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FMath::Min(FieldOfView, 170.f) * 0.5f)) * CornerScale));
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(HalfView + AngleSlack));
	const FVector AcrossX = Glass.GetUnitAxis(EAxis::X) * HalfX;
	const FVector AcrossY = Glass.GetUnitAxis(EAxis::Y) * HalfY;
	for (int32 X = -1; X <= 1; ++X)
	{
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			if (FVector::DotProduct(Look, (To + AcrossX * X + AcrossY * Y).GetSafeNormal()) >= MinDot)
			{
				return true;
			}
		}
	}
	return false;
}

void UPressureMirrorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (TActorIterator<APlanarReflection> It(&InWorld); It; ++It)
	{
		if (UPlanarReflectionComponent* Mirror = It->GetPlanarReflectionComponent())
		{
			Mirrors.Add(Mirror);
		}
	}
}

void UPressureMirrorSubsystem::Tick(float DeltaTime)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager)
	{
		return;
	}
	FVector Eye;
	FRotator Look;
	Player->GetPlayerViewPoint(Eye, Look);
	const FVector Facing = Look.Vector();
	const float FieldOfView = Player->PlayerCameraManager->GetFOVAngle();
	for (const TWeakObjectPtr<UPlanarReflectionComponent>& Weak : Mirrors)
	{
		if (UPlanarReflectionComponent* Mirror = Weak.Get())
		{
			const bool bDrawing = Mirror->GetVisibleFlag();
			const bool bDraw = FPressureMirrorRules::ShouldDraw(Eye, Facing, FieldOfView, Mirror->GetComponentTransform(), bDrawing);
			if (bDraw != bDrawing)
			{
				Mirror->SetVisibility(bDraw);
			}
		}
	}
}

TStatId UPressureMirrorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPressureMirrorSubsystem, STATGROUP_Tickables);
}
