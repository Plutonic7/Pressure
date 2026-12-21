// PRESSURE - the thrown bone die (2026-12-20). See PressureBoneDieActor.h and the rules in PressureBoneDie.h.
#include "Weapons/PressureBoneDieActor.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "PressureTracer.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/PressureBoneDie.h"

namespace
{
	constexpr float BustLinger = 0.3f;              // seconds a busted die stays, so you see the face it landed on
	const FLinearColor BoneColour(0.92f, 0.88f, 0.76f);
}

APressureBoneDie::APressureBoneDie()
{
	using R = FPressureBoneDieRules;
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true);
	InitialLifeSpan = R::MaxFlight + 2.f; // a die lost off the map goes in the end

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->InitSphereRadius(R::Size * 0.5f);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_WorldDynamic);
	Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	RootComponent = Sphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	// Astra's blockout (2026-12-21), built at its true size with the pips laid out as FaceNormal expects; the engine cube if it is missing.
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Model(TEXT("/Game/Pressure/Arsenal/BoneDie/SM_BoneDie_Rough"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Model.Get() ? Model.Get() : Cube.Object.Get());
	Mesh->SetRelativeScale3D(FVector(Model.Get() ? 1.f : R::Size / 100.f)); // the engine cube is 1 m
	Mesh->SetCollisionProfileName(TEXT("NoCollision"));
	Mesh->SetupAttachment(Sphere);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 0.f;
	Movement->ProjectileGravityScale = R::GravityScale;
	Movement->bShouldBounce = true;
	Movement->Bounciness = R::Bounciness;
	Movement->Friction = R::Friction;
	Movement->BounceVelocityStopSimulatingThreshold = R::StopSpeed;
	Movement->bRotationFollowsVelocity = false;
}

void APressureBoneDie::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureBoneDie, Face);
	DOREPLIFETIME(APressureBoneDie, bRerolled);
	DOREPLIFETIME(APressureBoneDie, bSettled);
	DOREPLIFETIME(APressureBoneDie, Thrower);
}

void APressureBoneDie::Throw(APressureCharacter* By, const FVector& Aim, int32 Seed)
{
	using R = FPressureBoneDieRules;
	Thrower = By;
	Random.Initialize(Seed);
	Face = R::Roll(Random);
	SetActorRotation(FRotator::ZeroRotator); // the settled face is turned up in world space (FaceUp)
	Movement->OnProjectileStop.AddDynamic(this, &APressureBoneDie::OnStop);
	Movement->Velocity = R::ThrowDir(Aim) * R::ThrowSpeed + (By ? By->GetVelocity() * 0.5f : FVector::ZeroVector);
	Movement->UpdateComponentVelocity();
}

bool APressureBoneDie::TryReroll(APressureCharacter* By, const FVector& Origin, const FVector& Dir, float Range)
{
	using R = FPressureBoneDieRules;
	if (!HasAuthority() || bResolved || !By || By != Thrower || !R::CanReroll(bRerolled, bSettled)
		|| FMath::PointDistToSegment(GetActorLocation(), Origin, Origin + Dir * Range) > R::RerollReach)
	{
		return false;
	}
	bRerolled = true;
	Face = R::Roll(Random);
	Movement->Velocity.Z = FMath::Max(Movement->Velocity.Z, 0.f) + R::RerollPop; // a hop, so the reroll is seen
	Movement->UpdateComponentVelocity();
	MulticastRerolled();
	return true;
}

void APressureBoneDie::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		APressureTracer::Paint(Mesh, BoneColour); // glows faintly bone-white, so it reads against any floor
	}
}

void APressureBoneDie::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSettled)
	{
		// Tumble while it flies (every screen; cosmetic only).
		if (Spin.IsZero())
		{
			Spin = FRotator(FMath::FRandRange(400.f, 700.f), FMath::FRandRange(-300.f, 300.f), FMath::FRandRange(300.f, 600.f));
		}
		Mesh->AddLocalRotation(Spin * DeltaSeconds);
	}
	if (HasAuthority() && !bResolved)
	{
		Age += DeltaSeconds;
		if (Age >= FPressureBoneDieRules::MaxFlight)
		{
			Resolve(); // still bouncing about: it counts where it is
		}
	}
}

void APressureBoneDie::OnStop(const FHitResult&)
{
	if (HasAuthority() && !bResolved)
	{
		Resolve();
	}
}

void APressureBoneDie::OnRep_Settled()
{
	if (bSettled)
	{
		// Turn the rolled face up; a different spin per face so two dice never sit the same.
		Mesh->SetWorldRotation(FPressureBoneDieRules::FaceUp(Face, 37.f * Face));
	}
}

void APressureBoneDie::Resolve()
{
	using R = FPressureBoneDieRules;
	bResolved = true;
	bSettled = true;
	Movement->StopMovementImmediately();
	Movement->ProjectileGravityScale = 0.f;
	OnRep_Settled();

	bool bSwapped = false;
	APressureCharacter* By = Thrower;
	if (R::Swaps(Face) && By && !By->IsDead())
	{
		const float HalfHeight = By->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector From = By->GetActorLocation();
		// TeleportTo refuses a spot with no room for you (the die in a crack, under a ledge): then it busts instead.
		if (By->TeleportTo(R::SwapSpot(GetActorLocation(), HalfHeight), By->GetActorRotation(), false, false))
		{
			bSwapped = true;
			SetActorLocation(From - FVector(0.f, 0.f, HalfHeight - R::Size * 0.5f)); // the die now sits where you stood
		}
	}
	MulticastResult(bSwapped);
	SetLifeSpan(bSwapped ? R::ShowSwap : BustLinger);
}

void APressureBoneDie::MulticastResult_Implementation(bool bSwapped)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (bSwapped)
	{
		PlayDieSound(TEXT("S_Rail"), 1.8f); // a sharp snap
	}
	else
	{
		PlayDieSound(TEXT("S_Throw"), 0.5f); // a dull clack
		Mesh->SetRelativeScale3D(Mesh->GetRelativeScale3D() * FVector(1.2f, 1.2f, 0.4f)); // cracked flat
	}
}

void APressureBoneDie::MulticastRerolled_Implementation()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayDieSound(TEXT("S_Whip"), 1.9f);
	}
}

void APressureBoneDie::PlayDieSound(const TCHAR* Name, float Pitch) const
{
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/Weapons/")) + Name)))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), 0.9f, Pitch);
	}
}
