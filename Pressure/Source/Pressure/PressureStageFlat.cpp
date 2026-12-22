#include "PressureStageFlat.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	bool IsMarketTurn(float Time)
	{
		return FMath::Fmod(Time, 2.f * APressureStageFlat::Interval) < APressureStageFlat::Interval;
	}
}

APressureStageFlat::APressureStageFlat()
{
	PrimaryActorTick.bCanEverTick = true;
	GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(true);

	Cue = CreateDefaultSubobject<UPointLightComponent>(TEXT("Cue"));
	Cue->SetupAttachment(GetStaticMeshComponent());
	Cue->SetRelativeLocation(FVector(0, 0, 300));
	Cue->SetIntensityUnits(ELightUnits::Candelas);
	Cue->SetAttenuationRadius(900.f);
	Cue->SetLightColor(FLinearColor(1.f, 0.46f, 0.09f));
	Cue->SetCastShadows(false);
	Cue->SetIntensity(0.f);
	static ConstructorHelpers::FObjectFinder<USoundBase> Sound(TEXT("/Game/Pressure/Audio/Movement/S_GrappleHit"));
	Knock = Sound.Object;
}

bool APressureStageFlat::WantsOpen(float Elapsed, bool bFirst)
{
	// Give the opposite door time to fully clear before dropping this one.
	return IsMarketTurn(Elapsed) == bFirst ||
		(Elapsed >= Interval && FMath::Fmod(Elapsed, Interval) < TravelTime + 0.35f);
}

bool APressureStageFlat::IsCalling(float Elapsed, bool bFirst)
{
	return IsMarketTurn(Elapsed) != bFirst && FMath::Fmod(Elapsed, Interval) >= Interval - Warning;
}

void APressureStageFlat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World->GetGameState();
	const float Time = State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	const bool bCalling = IsCalling(Time, bStartsRaised);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (bCalling || bWasCalling)
		{
			Cue->SetIntensity(bCalling ? 650.f * (1.f + FMath::Sin(Time * 6.f)) : 0.f);
		}
		if (bCalling && !bWasCalling)
		{
			UGameplayStatics::PlaySoundAtLocation(this, Knock, GetActorLocation(), .65f, .58f);
			SecondKnock = Time + .33f;
		}
		if (SecondKnock > 0.f && Time >= SecondKnock)
		{
			UGameplayStatics::PlaySoundAtLocation(this, Knock, GetActorLocation(), .65f, .58f);
			SecondKnock = 0.f;
		}
		bWasCalling = bCalling;
	}

	if (!HasAuthority()) { return; }

	FVector Location = GetActorLocation();
	bool bLift = WantsOpen(Time, bStartsRaised);
	if (!bLift && Location.Z > 0.0)
	{
		// The frame and its trim fit inside a 6 x 2.8 m footprint. Reopen if anyone enters mid-descent.
		bLift = World->OverlapAnyTestByObjectType(FVector(Location.X, Location.Y, 250), FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(FVector(318, 165, 252)));
	}
	const double Target = bLift ? Rise : 0.0;
	if (Location.Z != Target)
	{
		Location.Z = FMath::FInterpConstantTo(Location.Z, Target, DeltaSeconds, Rise / TravelTime);
		SetActorLocation(Location);
	}
}
