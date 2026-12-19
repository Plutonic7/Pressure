#include "PressureSlideDust.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

UPressureSlideDust::UPressureSlideDust()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	SetStaticMesh(Sphere.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Puff(TEXT("/Game/Pressure/Effects/M_AirPuff.M_AirPuff"));
	if (Puff.Succeeded()) { SetMaterial(0, Puff.Object); }
	SetCollisionProfileName(TEXT("NoCollision"));
	SetCastShadow(false);
	// The grains are placed in the world, not on the character, so they stay where they were kicked up.
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

void UPressureSlideDust::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	using R = FPressureSlideDustRules;
	const APressureCharacter* Owner = Cast<APressureCharacter>(GetOwner());
	if (!Owner || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!GetComponentTransform().Equals(FTransform::Identity)) { SetWorldTransform(FTransform::Identity); }

	// Kick up a little dust from beside the feet while the slide lasts.
	const UPressureMovementComponent* Move = Owner->GetPressureMovement();
	SinceKick += DeltaTime;
	if (Move && Move->IsSliding() && SinceKick >= R::EmitEvery)
	{
		SinceKick = 0.f;
		const FVector Velocity = Owner->GetVelocity();
		const FVector Ahead = Velocity.GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Ahead);
		const FVector Feet = Owner->GetActorLocation() - FVector(0.f, 0.f, Owner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 2.f);
		for (int32 i = 0; i < R::PerKick && Grains.Num() < R::MaxGrains; ++i)
		{
			const float Out = (i % 2 == 0 ? 1.f : -1.f) * FMath::FRandRange(0.6f, 1.f);
			FGrain Grain;
			Grain.At = Feet + Side * Out * 14.f - Ahead * 10.f;
			// Left behind and spraying out to the side, barely off the floor.
			Grain.Velocity = Velocity * 0.12f + Side * Out * FMath::FRandRange(40.f, 90.f) + FVector(0.f, 0.f, FMath::FRandRange(25.f, 60.f));
			Grain.Age = 0.f;
			Grains.Add(Grain);
		}
	}

	ClearInstances();
	for (int32 i = Grains.Num() - 1; i >= 0; --i)
	{
		FGrain& G = Grains[i];
		G.Age += DeltaTime;
		if (G.Age >= R::Life) { Grains.RemoveAtSwap(i); continue; }
		G.Velocity.Z -= 400.f * DeltaTime;   // settles back down
		G.Velocity *= FMath::Max(0.f, 1.f - 3.f * DeltaTime); // and slows in the air
		G.At += G.Velocity * DeltaTime;
		AddInstance(FTransform(FQuat::Identity, G.At, FVector(R::GrainSize * R::GrainScale(G.Age / R::Life))), true);
	}
}
