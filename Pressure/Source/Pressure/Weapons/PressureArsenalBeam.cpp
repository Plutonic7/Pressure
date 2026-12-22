// PRESSURE - the lightning gun's beam on UPressureArsenalComponent (2026-12-21): the one trace that both the server's damage
// and the picture use, and the jagged bolt drawn from it every frame. Shape and on/off rules: Weapons/PressureBeam.h.

#include "PressureArsenalComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureTracer.h"
#include "Weapons/PressureBeam.h"

bool UPressureArsenalComponent::TraceBeam(const FVector& Origin, const FVector& Dir, FVector& OutEnd, FHitResult& OutVictim) const
{
	const APressureCharacter* Owner = Character();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureBeam), false, GetOwner());
	OutEnd = Origin + Dir * FPressureArsenalRules::Spec(EPressureWeapon::LightningGun).Range;
	FHitResult Wall;
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Origin, OutEnd, ECC_Visibility, Params);
	if (bWall)
	{
		OutEnd = Wall.ImpactPoint;
	}
	TArray<FHitResult> Hits; // object query: every pawn along the line, nearest first
	GetWorld()->LineTraceMultiByObjectType(Hits, Origin, OutEnd, FCollisionObjectQueryParams(ECC_Pawn), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		if (Victim && PressureCombat::IsEnemy(Owner, Victim) && PressureCombat::IsAlive(Victim))
		{
			OutVictim = Hit;
			OutEnd = Hit.ImpactPoint; // it never pierces
			return true;
		}
	}
	return bWall;
}

void UPressureArsenalComponent::UpdateBeam()
{
	UWorld* World = GetWorld();
	const APressureCharacter* Owner = Character();
	if (!World || !Owner || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	const bool bLocal = Owner->IsLocallyControlled();
	const bool bHolding = bTriggerHeld && Switch.CanFire(Now) && Owner->GetCombo()->CanUse(EPressureWeapon::LightningGun);
	const UStaticMeshComponent* Block = bLocal ? ViewBlock.Get() : BodyBlock.Get();
	if (!Block || Owner->IsDead() || Switch.Weapon != EPressureWeapon::LightningGun || !FPressureBeamRules::IsOn(bLocal, bHolding, Now - BeamSeenAt))
	{
		if (BeamGlow) { BeamGlow->SetVisibility(false); }
		if (BeamCore) { BeamCore->SetVisibility(false); }
		return;
	}
	auto Make = [this](TObjectPtr<UInstancedStaticMeshComponent>& Mesh, const FLinearColor& Colour, float Opacity)
	{
		if (Mesh) { return; }
		Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionProfileName(TEXT("NoCollision"));
		Mesh->SetCastShadow(false);
		Mesh->SetUsingAbsoluteLocation(true); // the instances are placed in the world
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		if (UMaterialInstanceDynamic* Paint = APressureTracer::Paint(Mesh, Colour))
		{
			Paint->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		}
	};
	Make(BeamGlow, FLinearColor(0.04f, 0.22f, 1.f), 0.5f);
	Make(BeamCore, FLinearColor(0.3f, 0.65f, 1.f), 0.7f);

	// Traced here every frame from the aim as it is now, so the bolt is on the crosshair however fast you turn.
	const FVector Aim = (bLocal ? Owner->GetControlRotation() : Owner->GetBaseAimRotation()).Vector();
	FVector End;
	FHitResult Victim;
	const bool bTouching = TraceBeam(Owner->GetPawnViewLocation(), Aim, End, Victim);
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	const bool bCalm = Settings && Settings->bReduceMotion;
	// A new shape JagRate times a second; with reduce motion it stays one straight, still line.
	FRandomStream Random(bCalm ? 0 : FMath::FloorToInt(Now * FPressureBeamRules::JagRate));

	const FVector Start = Block->GetComponentLocation();
	auto Segment = [](const FVector& From, const FVector& To, float Width)
	{
		const FVector Along = To - From;
		return FTransform(Along.Rotation(), From + Along * 0.5f, FVector(Along.Size() / 100.f, Width / 100.f, Width / 100.f));
	};
	TArray<FVector> Points;
	TArray<FTransform> Glow, Core;
	auto Strand = [&](TArray<FTransform>& Into, float Amplitude, float Width)
	{
		FPressureBeamRules::Bolt(Start, End, bCalm ? 0.f : Amplitude, Random, Points);
		for (int32 i = 1; i < Points.Num(); ++i) { Into.Add(Segment(Points[i - 1], Points[i], Width)); }
	};
	Strand(Glow, 26.f, 2.2f); // two loose blue arcs that fork away from the line
	Strand(Glow, 16.f, 1.6f);
	Strand(Core, 7.f, 1.4f);  // the bright one, close enough to the line to show where it hits
	if (bTouching && !bCalm) // sparks thrown back off whatever it lands on
	{
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector Spark = (Random.VRand() - Aim).GetSafeNormal();
			Core.Add(Segment(End, End + Spark * Random.FRandRange(10.f, 34.f), 1.4f));
		}
	}
	auto Draw = [](UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Instances)
	{
		Mesh->ClearInstances();
		Mesh->AddInstances(Instances, false, true);
		Mesh->SetVisibility(true);
	};
	Draw(BeamGlow, Glow);
	Draw(BeamCore, Core);
}
