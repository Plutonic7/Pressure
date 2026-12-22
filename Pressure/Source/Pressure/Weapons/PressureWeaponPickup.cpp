// PRESSURE - weapon pickups.

#include "Weapons/PressureWeaponPickup.h"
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
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureLoadout.h"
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
	// Level-placed map spots use the same refill timer as the game mode's spawned spots.
	bSpot |= ActorHasTag(TEXT("Pressure.Refill"));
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
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	Character.GetArsenal()->GetSlots(Slots);
	if (FPressureLoadoutRules::Holds(Slots, Weapon)) // in any slot: a weapon is never carried twice
	{
		return TEXT("ALREADY CARRIED");
	}
	if (FPressureRules::IsIntermediate(Weapon))
	{
		const EPressureWeapon First = Slots[4], Second = Slots[5];
		const FString Take = FString::Printf(TEXT("[E]  TAKE %s"), FPressureArsenalRules::Spec(Weapon).Name);
		return First < EPressureWeapon::Count && Second < EPressureWeapon::Count
			? Take + FString::Printf(TEXT("  (REPLACES %s)"), FPressureArsenalRules::Spec(First).Name) : Take;
	}
	const EPressureWeapon Last = Character.GetAdvanced();
	const FString Take = FString::Printf(TEXT("[E]  TAKE %s"), FPressureArsenalRules::Spec(Weapon).Name);
	return Last < EPressureWeapon::Count ? Take + FString::Printf(TEXT("  (REPLACES %s)"), FPressureArsenalRules::Spec(Last).Name) : Take;
}

void APressureWeaponPickup::Use(APressureCharacter& Character)
{
	// A weapon taken from the rack or the map stays until you respawn or pick a new loadout.
	if (!Character.HasAuthority() || bTaken || Weapon >= EPressureWeapon::Count)
	{
		return;
	}
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	Character.GetArsenal()->GetSlots(Slots);
	if (FPressureLoadoutRules::Holds(Slots, Weapon))
	{
		return;
	}
	if (FPressureRules::IsIntermediate(Weapon))
	{
		EPressureWeapon Pair[2] = { Slots[4], Slots[5] };
		FPressureRules::TakePick(Pair, Weapon);
		Slots[4] = Pair[0];
		Slots[5] = Pair[1];
		Character.GetArsenal()->ServerSetSlots(Slots);
		return;
	}
	Character.SetAdvanced(Weapon);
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
