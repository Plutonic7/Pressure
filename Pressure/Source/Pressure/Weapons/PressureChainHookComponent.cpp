// PRESSURE - the chain hook (2026-12-20). See PressureChainHookComponent.h; rules in PressureChainHook.h.

#include "Weapons/PressureChainHookComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "PressureTracer.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureTarget.h"

UPressureChainHookComponent::UPressureChainHookComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

APressureCharacter* UPressureChainHookComponent::Character() const
{
	return Cast<APressureCharacter>(GetOwner());
}

void UPressureChainHookComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPressureChainHookComponent, Net);
}

void UPressureChainHookComponent::BeginPlay()
{
	Super::BeginPlay();
	APressureCharacter* Owner = Character();
	if (!Owner || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// The hook head on the end of the chain: Astra's blockout (2026-12-21), its ring at the chain's end and its point along the
	// throw. Without it, a heavy dark-orange block.
	Hook = NewObject<UStaticMeshComponent>(Owner);
	UStaticMesh* Head = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pressure/Arsenal/ChainHookHead/SM_ChainHookHead_Rough"));
	Hook->SetStaticMesh(Head ? Head : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Hook->SetCollisionProfileName(TEXT("NoCollision"));
	Hook->SetAbsolute(true, true, true);
	Hook->SetWorldScale3D(Head ? FVector::OneVector : FVector(0.22f, 0.08f, 0.22f));
	Hook->SetHiddenInGame(true);
	Hook->RegisterComponent();
	if (!Head)
	{
		APressureTracer::Paint(Hook, FLinearColor(0.9f, 0.35f, 0.08f));
	}
}

void UPressureChainHookComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Release(); // thrower gone: don't leave anyone being dragged
	}
	if (Hook)
	{
		Hook->DestroyComponent();
	}
	Super::EndPlay(Reason);
}

float UPressureChainHookComponent::GetReadyAlpha() const
{
	return FPressureChainHookRules::ReadyAlpha(Phase(), GetWorld()->GetTimeSeconds() - PhaseStart, Net.CooldownLength);
}

bool UPressureChainHookComponent::GetChainEnd(FVector& OutHook) const
{
	if (Phase() == EChainHookPhase::Flying)
	{
		OutHook = FPressureChainHookRules::HeadAt(FVector(Net.From), FVector(Net.Dir), GetWorld()->GetTimeSeconds() - PhaseStart);
		return true;
	}
	if (Phase() == EChainHookPhase::Pulling && IsValid(Net.Target))
	{
		OutHook = UPressureMovementComponent::MeatHookPoint(Net.Target); // their middle, player or dummy
		return true;
	}
	return false;
}

void UPressureChainHookComponent::Throw()
{
	const APressureCharacter* Owner = Character();
	if (Owner && !Owner->IsDead() && !Owner->IsStaggered() && Phase() == EChainHookPhase::Idle)
	{
		ServerThrow(Owner->GetControlRotation().Vector());
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/S_GrappleFire")))
		{
			UGameplayStatics::PlaySound2D(this, Sound, 0.9f, 0.7f); // the grapple's launch, lower: a heavier chain
		}
	}
}

void UPressureChainHookComponent::ServerThrow_Implementation(FVector_NetQuantizeNormal Dir)
{
	const APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || Owner->IsStaggered() || Phase() != EChainHookPhase::Idle
		|| Owner->GetArsenal()->GetCurrent() != EPressureWeapon::ChainHook || !Owner->GetCombo()->CanUse(EPressureWeapon::ChainHook))
	{
		return;
	}
	Net.From = Owner->GetPawnViewLocation();
	Net.Dir = FVector(Dir).GetSafeNormal();
	Net.Target = nullptr;
	FlownDistance = 0.f;
	FChainHookEvent Event;
	Event.bFire = true;
	Advance(Event);
}

void UPressureChainHookComponent::Advance(const FChainHookEvent& Event)
{
	const EChainHookPhase Next = FPressureChainHookRules::Next(Phase(), Event);
	if (Next == Phase())
	{
		return;
	}
	if (Next == EChainHookPhase::Cooldown)
	{
		Net.CooldownLength = FPressureChainHookRules::CooldownFor(Phase() == EChainHookPhase::Pulling);
		Release();
	}
	Net.Phase = static_cast<uint8>(Next);
	OnRep_Net();
}

void UPressureChainHookComponent::OnRep_Net()
{
	if (Net.Phase != LastDrawnPhase)
	{
		LastDrawnPhase = Net.Phase;
		PhaseStart = GetWorld()->GetTimeSeconds();
	}
}

void UPressureChainHookComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority())
	{
		ServerTick(DeltaTime);
	}
	Draw();
}

void UPressureChainHookComponent::ServerTick(float DeltaTime)
{
	const APressureCharacter* Owner = Character();
	if (!Owner)
	{
		return;
	}
	switch (Phase())
	{
	case EChainHookPhase::Flying:
		if (Owner->IsDead())
		{
			FChainHookEvent Event; // you died with the hook in the air: it drops
			Event.bMissed = true;
			Advance(Event);
		}
		else
		{
			ServerFly(DeltaTime);
		}
		break;
	case EChainHookPhase::Pulling:
		ServerPull(DeltaTime);
		break;
	case EChainHookPhase::Cooldown:
		if (GetWorld()->GetTimeSeconds() - PhaseStart >= Net.CooldownLength)
		{
			FChainHookEvent Event;
			Event.bCooldownDone = true;
			Advance(Event);
		}
		break;
	default:
		break;
	}
}

void UPressureChainHookComponent::ServerFly(float DeltaTime)
{
	using R = FPressureChainHookRules;
	const float Step = FMath::Min(R::FlightSpeed * DeltaTime, R::Range - FlownDistance);
	const FVector Start = FVector(Net.From) + FVector(Net.Dir) * FlownDistance;
	FVector End = Start + FVector(Net.Dir) * Step;
	FlownDistance += Step;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureChainHook), false, GetOwner());
	FHitResult Wall;
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Start, End, ECC_Visibility, Params);
	if (bWall)
	{
		End = Wall.ImpactPoint;
	}
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(R::HookRadius), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Other = Hit.GetActor();
		if (Other && PressureCombat::IsEnemy(GetOwner(), Other) && PressureCombat::IsAlive(Other))
		{
			Catch(Other, Hit.ImpactPoint);
			return;
		}
	}
	if (bWall || FlownDistance >= R::Range)
	{
		FChainHookEvent Event;
		Event.bMissed = true;
		Advance(Event);
	}
}

void UPressureChainHookComponent::Catch(AActor* Victim, const FVector& Point)
{
	APressureCharacter* Owner = Character();
	Net.Target = Victim;
	FChainHookEvent Event;
	Event.bCaught = true;
	Advance(Event);

	// The catch is a hit (judged at your rank, like any other weapon's).
	FPressureStrike Hit;
	Hit.Victim = Victim;
	Hit.Attack = EPressureWeapon::ChainHook;
	Hit.Point = Point;
	Hit.Dir = FVector(Net.Dir);
	Owner->GetCombo()->ServerStrike(Hit);

	APressureCharacter* Player = Cast<APressureCharacter>(Victim);
	if (Player && !Player->IsDead())
	{
		// Their own movement drags them, predicted on their machine (the same reel the harpoon uses on you).
		Reeled = Player;
		Reeled->ServerStartReel(Owner, FPressureChainHookRules::PullSpeed);
	}
}

void UPressureChainHookComponent::ServerPull(float DeltaTime)
{
	using R = FPressureChainHookRules;
	APressureCharacter* Owner = Character();
	AActor* Victim = Net.Target;
	FChainHookEvent Event;
	if (!IsValid(Victim) || !PressureCombat::IsAlive(Victim) || Owner->IsDead())
	{
		Event.bTargetLost = true;
	}
	else if (R::HasArrived(FVector::Dist2D(Owner->GetActorLocation(), Victim->GetActorLocation())))
	{
		Event.bArrived = true;
	}
	else if (GetWorld()->GetTimeSeconds() - PhaseStart >= R::MaxPull)
	{
		Event.bTimedOut = true;
	}
	else
	{
		// A wall between you snaps the chain.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureChainHookLine), false, Owner);
		Params.AddIgnoredActor(Victim);
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByChannel(Wall, Owner->GetPawnViewLocation(), UPressureMovementComponent::MeatHookPoint(Victim), ECC_Visibility, Params))
		{
			Event.bBlocked = true;
		}
	}
	if (Event.bTargetLost || Event.bArrived || Event.bTimedOut || Event.bBlocked)
	{
		Advance(Event);
		return;
	}
	if (!Cast<APressureCharacter>(Victim))
	{
		// A training dummy has no movement of its own: slide it along the floor towards you (it replicates its movement).
		FVector To = Owner->GetActorLocation() - Victim->GetActorLocation();
		To.Z = 0.f;
		const float Step = FMath::Min(R::PullSpeed * DeltaTime, FMath::Max(0.f, To.Size() - R::ArriveDistance));
		Victim->SetActorLocation(Victim->GetActorLocation() + To.GetSafeNormal() * Step); // no sweep: its base sits on the floor (the line check above stops pulls through walls)
	}
}

void UPressureChainHookComponent::Release()
{
	if (IsValid(Reeled))
	{
		Reeled->ServerStopReel();
	}
	Reeled = nullptr;
}

void UPressureChainHookComponent::Draw()
{
	if (!Hook)
	{
		return;
	}
	FVector At;
	const bool bOut = GetChainEnd(At);
	Hook->SetHiddenInGame(!bOut);
	if (bOut)
	{
		Hook->SetWorldLocationAndRotation(At, FVector(Net.Dir).Rotation());
	}
}
