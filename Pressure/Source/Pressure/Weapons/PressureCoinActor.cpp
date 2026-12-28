// PRESSURE - a coin in the air (2026-12-27). See PressureCoinActor.h and the rules in PressureCoin.h.
#include "Weapons/PressureCoinActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "PressureTracer.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/PressureCoin.h"

using C = FPressureCoinRules;

namespace
{
	constexpr float CoinRadius = 5.f;       // cm, for landing
	constexpr float CoinScale = 3.f;        // the 8 cm medallion, big enough to aim at (a shot may pass 45 cm from its middle)
	constexpr float LandedLinger = 0.4f;    // seconds a landed coin lies there, dead
	const FLinearColor Gold(1.f, 0.72f, 0.18f);

	bool IsClear(const UWorld* World, const FVector& From, const FVector& To)
	{
		return !World->LineTraceTestByObjectType(From, To, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PressureCoin), false));
	}
}

APressureCoin::APressureCoin()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true);

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->InitSphereRadius(CoinRadius);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_WorldDynamic);
	Sphere->SetCollisionResponseToAllChannels(ECR_Ignore); // coins pass through players and each other
	Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	RootComponent = Sphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Model(TEXT("/Game/Pressure/Arsenal/Coin/SM_Coin_Rough"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Model.Get() ? Model.Get() : Cube.Object.Get());
	Mesh->SetRelativeScale3D(Model.Get() ? FVector(CoinScale) : FVector(0.16f, 0.03f, 0.16f));
	Mesh->SetCollisionProfileName(TEXT("NoCollision"));
	Mesh->SetCastShadow(false);
	Mesh->SetupAttachment(Sphere);

	Trail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trail"));
	Trail->SetStaticMesh(Cube.Object);
	Trail->SetCollisionProfileName(TEXT("NoCollision"));
	Trail->SetCastShadow(false);
	Trail->SetupAttachment(Sphere);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 0.f;
	Movement->bShouldBounce = false;
	Movement->bRotationFollowsVelocity = false;
}

void APressureCoin::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureCoin, bLanded);
}

void APressureCoin::BeginPlay()
{
	Super::BeginPlay();
	ThrownAt = GetWorld()->GetTimeSeconds();
	// The rules' own gravity, whatever the level's.
	Movement->ProjectileGravityScale = C::Gravity / FMath::Max(1.f, FMath::Abs(GetWorld()->GetGravityZ()));
	Movement->OnProjectileStop.AddDynamic(this, &APressureCoin::OnStop);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Glow = APressureTracer::Paint(Trail, Gold))
		{
			Mesh->SetOverlayMaterial(Glow); // so it reads against a dark or a red sky
		}
	}
}

void APressureCoin::Throw(const FVector& Velocity)
{
	Movement->Velocity = Velocity;
	Movement->UpdateComponentVelocity();
}

void APressureCoin::PostNetReceiveVelocity(const FVector& NewVelocity)
{
	Movement->Velocity = NewVelocity; // so it flies on smoothly between updates
}

float APressureCoin::Age() const
{
	return GetWorld()->GetTimeSeconds() - ThrownAt;
}

bool APressureCoin::SplitsNow(float SecondsAgo) const
{
	return C::Splits(Movement->Velocity.Z + C::Gravity * SecondsAgo, Age() - SecondsAgo);
}

bool APressureCoin::CanPunch() const
{
	return IsLive() && C::CanPunch(Movement->Velocity.Z);
}

FVector APressureCoin::PositionAgo(float SecondsAgo) const
{
	return C::Rewound(GetActorLocation(), Movement->Velocity, FMath::Clamp(SecondsAgo, 0.f, FMath::Max(0.f, Age())));
}

void APressureCoin::Spend()
{
	bSpent = true;
	Destroy();
}

void APressureCoin::Bounce(const FVector& At)
{
	SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
	ThrownAt = GetWorld()->GetTimeSeconds();
	bRising = true;
	Throw(FVector(0.0, 0.0, C::UpSpeed));
	ForceNetUpdate();
}

APressureCoin* APressureCoin::FirstAlong(const UWorld* World, const FVector& Origin, const FVector& Dir, float MaxDistance, float SecondsAgo)
{
	APressureCoin* First = nullptr;
	float Closest = MaxDistance;
	for (TActorIterator<APressureCoin> It(World); It; ++It)
	{
		if (!It->IsLive()) { continue; }
		const float Distance = C::HitDistance(Origin, Dir, Closest, It->PositionAgo(SecondsAgo));
		if (Distance >= 0.f)
		{
			Closest = Distance;
			First = *It;
		}
	}
	return First;
}

APressureCoin* APressureCoin::Nearest(const UWorld* World, const FVector& From)
{
	APressureCoin* Best = nullptr;
	float Closest = C::SeekRange;
	for (TActorIterator<APressureCoin> It(World); It; ++It)
	{
		const float Distance = FVector::Dist(From, It->GetActorLocation());
		if (It->IsLive() && Distance < Closest && IsClear(World, From, It->GetActorLocation()))
		{
			Closest = Distance;
			Best = *It;
		}
	}
	return Best;
}

void APressureCoin::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bLanded) { return; }
	if (HasAuthority() && Age() >= C::MaxAge)
	{
		Destroy();
		return;
	}
	if (GetNetMode() == NM_DedicatedServer) { return; }
	Mesh->AddLocalRotation(FRotator(-1400.f * DeltaSeconds, 0.f, 0.f)); // end over end
	const FVector Velocity = Movement->Velocity;
	const float Length = FMath::Min(Velocity.Size() * 0.03f, 35.f); // short and thin: it flies along your aim, over the crosshair
	Trail->SetWorldLocationAndRotation(GetActorLocation() - Velocity.GetSafeNormal() * Length * 0.5f, Velocity.Rotation());
	Trail->SetWorldScale3D(FVector(Length / 100.f, 0.012f, 0.012f));
	if (bRising && Velocity.Z <= C::Gravity * C::SplitWindow)
	{
		Glint();
	}
	bRising = Velocity.Z > C::Gravity * C::SplitWindow;
}

void APressureCoin::Glint()
{
	const FVector At = GetActorLocation();
	for (const FVector& Arm : { FVector(0, 0, 32), FVector(0, 22, 0), FVector(22, 0, 0) })
	{
		APressureTracer::Spawn(GetWorld(), At - Arm, At + Arm, FLinearColor(1.f, 0.9f, 0.4f), 2.5f, 0.16f);
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Shing")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, At, 0.35f, 2.f);
	}
}

void APressureCoin::OnStop(const FHitResult&)
{
	if (HasAuthority() && IsLive())
	{
		bLanded = true;
		OnRep_Landed();
		SetLifeSpan(LandedLinger);
	}
}

void APressureCoin::OnRep_Landed()
{
	if (bLanded)
	{
		Movement->StopMovementImmediately();
		Movement->ProjectileGravityScale = 0.f;
		Trail->SetVisibility(false);
		Mesh->SetWorldRotation(FRotator(0.f, 0.f, 90.f)); // flat
	}
}
