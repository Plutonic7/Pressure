// PRESSURE - vents (they were health packs).

#include "Weapons/PressureHealthPack.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "UObject/ConstructorHelpers.h"

APressureHealthPack::APressureHealthPack()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(90.f);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Trigger;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> White(TEXT("/Game/Pressure/Arena/Materials/MI_AR_E_White"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Pressure/Fonts/F_PressureSolid"));
	auto Arm = [&](const TCHAR* Name, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Cube.Object);
		Part->SetMaterial(0, White.Object);
		Part->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionProfileName(TEXT("NoCollision"));
		Part->SetCastShadow(false);
		return Part;
	};
	Bar = Arm(TEXT("CrossBar"), FVector(0.14f, 0.5f, 0.14f));
	Cross = Arm(TEXT("CrossPost"), FVector(0.14f, 0.14f, 0.5f));

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(RootComponent);
	Label->SetRelativeLocation(FVector(0.f, 0.f, 85.f));
	Label->SetFont(Font.Object);
	Label->SetWorldSize(26.f);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetTextRenderColor(FColor(255, 255, 255));
	Label->SetText(FText::FromString(FString::Printf(TEXT("VENT %.0f%%"), VentAmount)));
}

void APressureHealthPack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureHealthPack, bTaken);
}

void APressureHealthPack::OnRep_Taken()
{
	Remaining = bTaken ? CooldownTime : 0.f;
	Bar->SetHiddenInGame(bTaken);
	Cross->SetHiddenInGame(bTaken);
	Label->SetTextRenderColor(bTaken ? FColor(150, 150, 150) : FColor(255, 255, 255));
	if (bTaken)
	{
		ShownSecond = FMath::Max(0, FMath::CeilToInt(Remaining));
		Label->SetText(FText::FromString(FString::Printf(TEXT("0:%02d"), ShownSecond)));
	}
	else
	{
		ShownSecond = INDEX_NONE;
		Label->SetText(FText::FromString(FString::Printf(TEXT("VENT %.0f%%"), VentAmount)));
	}
}

void APressureHealthPack::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector Eye;
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		Label->SetWorldRotation(FRotator(0.f, (Eye - Label->GetComponentLocation()).Rotation().Yaw, 0.f));
	}
	if (!bTaken)
	{
		AddActorWorldRotation(FRotator(0.f, 90.f * DeltaSeconds, 0.f));
		// Check the engine's overlap list first so empty vents skip allocating Near and gathering overlapping actors.
		if (HasAuthority() && Trigger->GetOverlapInfos().Num() > 0)
		{
			TArray<AActor*> Near;
			Trigger->GetOverlappingActors(Near, APressureCharacter::StaticClass());
			for (AActor* Actor : Near)
			{
				APressureCharacter* Who = Cast<APressureCharacter>(Actor);
				if (Who && !Who->IsDead() && Who->GetPressure() > 0.f)
				{
					Who->ServerVent(VentAmount);
					bTaken = true;
					OnRep_Taken(); // the server is a client of itself too
					break;
				}
			}
		}
		return;
	}
	Remaining -= DeltaSeconds;
	if (HasAuthority() && Remaining <= 0.f)
	{
		bTaken = false;
		OnRep_Taken();
		return;
	}
	const int32 Seconds = FMath::Max(0, FMath::CeilToInt(Remaining));
	if (Seconds != ShownSecond)
	{
		ShownSecond = Seconds;
		Label->SetText(FText::FromString(FString::Printf(TEXT("0:%02d"), Seconds)));
	}
}
