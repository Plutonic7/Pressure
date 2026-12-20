// PRESSURE - weapon pickups.

#include "Weapons/PressureWeaponPickup.h"
#include "Combat/PressurePlayerState.h"
#include "Combat/PressureRules.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float RefillTime = 20.f;
}

APressureWeaponPickup::APressureWeaponPickup()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Pressure/Fonts/F_PressureSolid"));
	Block = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Block"));
	Block->SetupAttachment(RootComponent);
	Block->SetStaticMesh(Cube.Object);
	Block->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	Block->SetRelativeScale3D(FVector(0.9f, 0.12f, 0.18f));
	Block->SetCollisionProfileName(TEXT("NoCollision"));

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(RootComponent);
	Label->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	Label->SetFont(Font.Object);
	Label->SetWorldSize(32.f);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetTextRenderColor(FColor(255, 150, 40));
}

void APressureWeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	OnRep_State();
}

void APressureWeaponPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsHidden())
	{
		return;
	}
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector Eye;
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		Label->SetWorldRotation(FRotator(0.f, (Eye - Label->GetComponentLocation()).Rotation().Yaw, 0.f));
	}
}

void APressureWeaponPickup::Drop(UWorld* World, const FVector& At, EPressureWeapon Weapon, bool bMapSpot)
{
	if (APressureWeaponPickup* Pickup = World->SpawnActor<APressureWeaponPickup>(At, FRotator::ZeroRotator))
	{
		Pickup->Weapon = Weapon;
		Pickup->bSpot = bMapSpot;
		Pickup->OnRep_State();
	}
}

void APressureWeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureWeaponPickup, Weapon);
	DOREPLIFETIME(APressureWeaponPickup, bTaken);
}

void APressureWeaponPickup::OnRep_State()
{
	if (Weapon < EPressureWeapon::Count)
	{
		// The weapon's own Blender model (2026-12-19), lying along the rack and centred over the spot; the cube stays only if
		// the model is not imported.
		const FString Name = StaticEnum<EPressureWeapon>()->GetNameStringByValue(static_cast<int64>(Weapon));
		const FString ModelPath = FString::Printf(TEXT("/Game/Pressure/Arsenal/%s/SM_%s_Rough"), *Name, *Name);
		if (UStaticMesh* Model = FPackageName::DoesPackageExist(ModelPath) ? LoadObject<UStaticMesh>(nullptr, *ModelPath) : nullptr)
		{
			const float Size = Weapon == EPressureWeapon::Coin ? 2.5f : 1.f; // the coin is small next to the guns
			Block->SetStaticMesh(Model);
			Block->SetRelativeScale3D(FVector(Size));
			Block->SetRelativeLocation(FVector(0.f, 0.f, 75.f) - Model->GetBounds().Origin * Size);
			Label->SetRelativeLocation(FVector(0.f, 0.f, 75.f + Model->GetBounds().BoxExtent.Z * Size + 25.f));
		}
		Label->SetText(FText::FromString(FPressureArsenalRules::Spec(Weapon).Name));
		Label->SetWorldSize(FPressureRules::IsIntermediate(Weapon) ? 22.f : 32.f); // rack names sit side by side
	}
	SetActorHiddenInGame(bTaken);
}

bool APressureWeaponPickup::IsInReach(const APawn* Pawn) const
{
	return !bTaken && Weapon < EPressureWeapon::Count && Super::IsInReach(Pawn);
}

FString APressureWeaponPickup::Prompt(const APressureCharacter& Character) const
{
	if (Weapon >= EPressureWeapon::Count)
	{
		return FString();
	}
	const APressurePlayerState* State = Character.GetPlayerState<APressurePlayerState>();
	if (State && FPressureRules::IsIntermediate(Weapon))
	{
		if (State->Intermediate0 == Weapon || State->Intermediate1 == Weapon)
		{
			return TEXT("ALREADY CARRIED");
		}
		const FString Take = FString::Printf(TEXT("[E]  TAKE %s"), FPressureArsenalRules::Spec(Weapon).Name);
		return State->Intermediate1 < EPressureWeapon::Count
			? Take + FString::Printf(TEXT("  (REPLACES %s)"), FPressureArsenalRules::Spec(State->Intermediate0).Name) : Take;
	}
	return Character.GetAdvanced() == Weapon ? FString(TEXT("ALREADY CARRIED"))
		: FString::Printf(TEXT("[E]  TAKE %s"), FPressureArsenalRules::Spec(Weapon).Name);
}

void APressureWeaponPickup::Use(APressureCharacter& Character)
{
	APressurePlayerState* State = Character.GetPlayerState<APressurePlayerState>();
	if (Character.HasAuthority() && State && FPressureRules::IsIntermediate(Weapon))
	{
		if (State->Intermediate0 != Weapon && State->Intermediate1 != Weapon)
		{
			EPressureWeapon Slots[2] = { State->Intermediate0, State->Intermediate1 };
			FPressureRules::TakePick(Slots, Weapon);
			State->Intermediate0 = Slots[0];
			State->Intermediate1 = Slots[1];
			Character.SetAdvanced(Character.GetAdvanced()); // rebuilds the six slots
		}
		return;
	}
	const EPressureWeapon Old = Character.GetAdvanced();
	if (!Character.HasAuthority() || bTaken || Weapon >= EPressureWeapon::Count || Old == Weapon)
	{
		return;
	}
	Character.SetAdvanced(Weapon);
	if (Old < EPressureWeapon::Count)
	{
		Drop(GetWorld(), GetActorLocation() + FVector(0.f, 120.f, 0.f), Old);
	}
	bTaken = true;
	OnRep_State();
	if (!bSpot)
	{
		Destroy();
		return;
	}
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this] { bTaken = false; OnRep_State(); }), RefillTime, false);
}
