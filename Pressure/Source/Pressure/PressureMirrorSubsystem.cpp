// PRESSURE - draws planar mirrors only while the local player can see into them.

#include "PressureMirrorSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PlanarReflectionComponent.h"
#include "Engine/PlanarReflection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr float DefaultAspect = 16.f / 9.f;
	constexpr float MaxHalfAngleDegrees = 88.9f;
}

bool FPressureMirrorRules::ShouldDraw(const FVector& Eye, const FRotator& View, float FieldOfView, float Aspect, const FTransform& Glass, bool bWasDrawing)
{
	const FVector To = Glass.GetLocation() - Eye;
	const FVector Normal = Glass.GetUnitAxis(EAxis::Z);
	if (FVector::DotProduct(To, Normal) >= 0.f)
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

	const FVector AxisX = Glass.GetUnitAxis(EAxis::X);
	const FVector AxisY = Glass.GetUnitAxis(EAxis::Y);
	const FVector AcrossX = AxisX * HalfX;
	const FVector AcrossY = AxisY * HalfY;

	// Test against the real rectangular view frustum (X forward, Y right, Z up) rather than a cone,
	// so mirrors past the side or top/bottom edge do not trigger an extra full-scene render.
	const float SafeAspect = Aspect > UE_KINDA_SMALL_NUMBER ? Aspect : DefaultAspect;
	const float HalfXDeg = FMath::Clamp(FieldOfView * 0.5f, 0.f, MaxHalfAngleDegrees);
	const float TanHalfXRaw = FMath::Tan(FMath::DegreesToRadians(HalfXDeg));
	const float HalfYDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(TanHalfXRaw / SafeAspect)), 0.f, MaxHalfAngleDegrees);
	const float TanHalfX = FMath::Tan(FMath::DegreesToRadians(FMath::Min(HalfXDeg + AngleSlack, MaxHalfAngleDegrees)));
	const float TanHalfY = FMath::Tan(FMath::DegreesToRadians(FMath::Min(HalfYDeg + AngleSlack, MaxHalfAngleDegrees)));

	const FVector ToView = View.UnrotateVector(To);
	const FVector AcrossXView = View.UnrotateVector(AcrossX);
	const FVector AcrossYView = View.UnrotateVector(AcrossY);
	const auto IsOnScreen = [&](const FVector& PointView)
	{
		return PointView.X > 0.f
			&& FMath::Abs(PointView.Y) <= PointView.X * TanHalfX
			&& FMath::Abs(PointView.Z) <= PointView.X * TanHalfY;
	};
	for (int32 X = -1; X <= 1; ++X)
	{
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			if (IsOnScreen(ToView + AcrossXView * X + AcrossYView * Y))
			{
				return true;
			}
		}
	}

	// Zoomed in near an edge, no sample point may lie on screen while part of the glass still does:
	// clamp where the centre ray meets the glass plane to the rectangle and test that point.
	// A ray that hits the glass maps to itself and passes automatically.
	const FVector Look = View.Vector();
	const float Denom = FVector::DotProduct(Look, Normal);
	if (Denom < -UE_SMALL_NUMBER)
	{
		const float HitDist = FVector::DotProduct(To, Normal) / Denom;
		const FVector HitOffset = Look * HitDist - To;
		const float ClampedX = FMath::Clamp(FVector::DotProduct(HitOffset, AxisX), -HalfX, HalfX);
		const float ClampedY = FMath::Clamp(FVector::DotProduct(HitOffset, AxisY), -HalfY, HalfY);
		if (IsOnScreen(ToView + AcrossXView * (ClampedX / HalfX) + AcrossYView * (ClampedY / HalfY)))
		{
			return true;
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
	const float FieldOfView = Player->PlayerCameraManager->GetFOVAngle();
	int32 Width = 0;
	int32 Height = 0;
	Player->GetViewportSize(Width, Height);
	const float Aspect = (Width > 0 && Height > 0) ? static_cast<float>(Width) / static_cast<float>(Height) : DefaultAspect;
	for (const TWeakObjectPtr<UPlanarReflectionComponent>& Weak : Mirrors)
	{
		if (UPlanarReflectionComponent* Mirror = Weak.Get())
		{
			const bool bDrawing = Mirror->GetVisibleFlag();
			const bool bDraw = FPressureMirrorRules::ShouldDraw(Eye, Look, FieldOfView, Aspect, Mirror->GetComponentTransform(), bDrawing);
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
