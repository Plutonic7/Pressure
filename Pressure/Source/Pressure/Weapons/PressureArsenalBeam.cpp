// PRESSURE - the held beams on UPressureArsenalComponent (2026-12-21): the one trace that both the server's damage and the
// picture use, and the beam drawn from it every frame: the lightning gun's jagged bolt, or the freeze ray's steady frost line. Shape and on/off rules: Weapons/PressureBeam.h.

#include "PressureArsenalComponent.h"
#include "Camera/CameraComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureTracer.h"
#include "Weapons/PressureBeam.h"

bool UPressureArsenalComponent::TraceBeam(const FVector& Origin, const FVector& Dir, FVector& OutEnd, FHitResult& OutVictim, EPressureWeapon W, FHitResult* OutWall) const
{
	const APressureCharacter* Owner = Character();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureBeam), false, GetOwner());
	OutEnd = Origin + Dir * FPressureArsenalRules::Spec(W).Range;
	FHitResult Wall;
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Origin, OutEnd, ECC_Visibility, Params);
	if (bWall)
	{
		OutEnd = Wall.ImpactPoint;
	}
	if (OutWall) { *OutWall = Wall; }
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
	const bool bHolding = bTriggerHeld && Switch.CanFire(Now) && Owner->GetCombo()->CanUse(Switch.Weapon);
	const UStaticMeshComponent* Block = bLocal ? ViewBlock.Get() : BodyBlock.Get();
	const bool bFrost = Switch.Weapon == EPressureWeapon::FreezeRay;
	const bool bOn = Block && !Owner->IsDead() && (bFrost || Switch.Weapon == EPressureWeapon::LightningGun)
		&& FPressureBeamRules::IsOn(bLocal, bHolding, Now - BeamSeenAt);
	// Each beam has its own meshes; only the held one's show.
	for (UInstancedStaticMeshComponent* Mesh : { BeamGlow.Get(), BeamCore.Get() }) { if (Mesh && (!bOn || bFrost)) { Mesh->SetVisibility(false); } }
	for (UInstancedStaticMeshComponent* Mesh : { FrostGlow.Get(), FrostCore.Get() }) { if (Mesh && (!bOn || !bFrost)) { Mesh->SetVisibility(false); } }
	if (!bOn)
	{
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
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	const bool bCalm = Settings && Settings->bReduceMotion;
	// The freeze ray's are round shafts in their own soft material (Scripts/make_frost_beam_material.py).
	auto MakeFrost = [this, &Make](TObjectPtr<UInstancedStaticMeshComponent>& Mesh, const FLinearColor& Colour, float Opacity)
	{
		if (Mesh) { return; }
		Make(Mesh, Colour, Opacity);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		if (UMaterialInterface* Soft = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Effects/M_FrostBeam.M_FrostBeam")))
		{
			UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Soft, Mesh);
			Paint->SetVectorParameterValue(TEXT("Colour"), Colour);
			Paint->SetScalarParameterValue(TEXT("Opacity"), Opacity);
			Mesh->SetMaterial(0, Paint);
		}
	};
	// The freeze ray: a white core in a wide, faint frost mist, so it never reads like the lightning gun's electric blue.
	UInstancedStaticMeshComponent* Glow = nullptr;
	UInstancedStaticMeshComponent* Core = nullptr;
	if (bFrost)
	{
		MakeFrost(FrostGlow, FLinearColor(0.12f, 0.6f, 1.f), 0.18f);
		MakeFrost(FrostCore, FLinearColor(0.85f, 0.97f, 1.f), 0.8f);
		Glow = FrostGlow;
		Core = FrostCore;
		for (UInstancedStaticMeshComponent* Mesh : { Glow, Core }) // the streaks hold still under Reduce motion, even if it is switched mid-game
		{
			if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0))) { Paint->SetScalarParameterValue(TEXT("Motion"), bCalm ? 0.f : 1.f); }
		}
	}
	else
	{
		Make(BeamGlow, FLinearColor(0.04f, 0.22f, 1.f), 0.5f);
		Make(BeamCore, FLinearColor(0.3f, 0.65f, 1.f), 0.7f);
		Glow = BeamGlow;
		Core = BeamCore;
	}

	// Traced here every frame from the aim as it is now, so the bolt is on the crosshair however fast you turn.
	const FVector Aim = (bLocal ? Owner->GetControlRotation() : Owner->GetBaseAimRotation()).Vector();
	FVector End;
	FHitResult Victim;
	const bool bTouching = TraceBeam(Owner->GetPawnViewLocation(), Aim, End, Victim, Switch.Weapon);
	// A new shape JagRate times a second; with reduce motion it stays one straight, still line.
	FRandomStream Random(bCalm ? 0 : FMath::FloorToInt(Now * FPressureBeamRules::JagRate));

	FVector Start = Block->GetComponentLocation();
	if (bFrost)
	{
		Start = Block->GetComponentTransform().TransformPosition(FPressureBeamRules::FrostLens());
		if (UCameraComponent* Camera = bLocal ? Owner->GetFirstPersonCameraComponent() : nullptr)
		{
			// Your own gun is drawn with a narrower view and a smaller scale than the world the beam is in, so move the
			// start to where the lens appears on screen.
			FMinimalViewInfo View;
			Camera->GetCameraView(0.f, View);
			Start = View.TransformWorldToFirstPerson(Start, false);
		}
	}
	auto Segment = [](const FVector& From, const FVector& To, float Width)
	{
		const FVector Along = To - From;
		return FTransform(Along.Rotation(), From + Along * 0.5f, FVector(Along.Size() / 100.f, Width / 100.f, Width / 100.f));
	};
	TArray<FVector> Points;
	TArray<FTransform> GlowParts, CoreParts;
	auto Strand = [&](TArray<FTransform>& Into, float Amplitude, float Width)
	{
		FPressureBeamRules::Bolt(Start, End, bCalm ? 0.f : Amplitude, Random, Points);
		for (int32 i = 1; i < Points.Num(); ++i) { Into.Add(Segment(Points[i - 1], Points[i], Width)); }
	};
	if (bFrost)
	{
		// Straight and steady, breathing slowly (still with reduce motion).
		const float Breath = bCalm ? 1.f : 0.94f + 0.06f * FMath::Sin(Now * 5.f);
		GlowParts.Add(FPressureBeamRules::Shaft(Start, End, 9.f * Breath));
		CoreParts.Add(FPressureBeamRules::Shaft(Start, End, 1.2f * Breath));
	}
	else
	{
		Strand(GlowParts, 26.f, 2.2f); // two loose blue arcs that fork away from the line
		Strand(GlowParts, 16.f, 1.6f);
		Strand(CoreParts, 7.f, 1.4f);  // the bright one, close enough to the line to show where it hits
	}
	if (bTouching && !bCalm && !bFrost) // sparks thrown back off whatever it lands on
	{
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector Spark = (Random.VRand() - Aim).GetSafeNormal();
			CoreParts.Add(Segment(End, End + Spark * Random.FRandRange(10.f, 34.f), 1.4f));
		}
	}
	auto Draw = [](UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Instances)
	{
		Mesh->ClearInstances();
		Mesh->AddInstances(Instances, false, true);
		Mesh->SetVisibility(true);
	};
	Draw(Glow, GlowParts);
	Draw(Core, CoreParts);
}
