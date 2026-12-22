// PRESSURE - the Zweihander harpoon.

#include "PressureHarpoonComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "PressureMovementComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureArsenalSockets.h"
#include "Weapons/PressureLoadout.h"
#include "Weapons/PressureTarget.h"

namespace
{
	constexpr float BladeRadius = 30.f;
	constexpr float ReelSpeed = 2000.f; // covers the full 20 m well inside MaxAttached
}

UPressureHarpoonComponent::UPressureHarpoonComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

APressureCharacter* UPressureHarpoonComponent::Character() const
{
	return Cast<APressureCharacter>(GetOwner());
}

void UPressureHarpoonComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPressureHarpoonComponent, Net);
}

void UPressureHarpoonComponent::BeginPlay()
{
	Super::BeginPlay();
	APressureCharacter* Owner = Character();
	if (!Owner || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Placeholders until the art plan's SM_Zweihander: a long flat bar and a thin cable.
	auto Make = [&](const TCHAR* MeshPath)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
		Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, MeshPath));
		Part->SetCollisionProfileName(TEXT("NoCollision"));
		Part->SetupAttachment(Owner->GetMesh(), PressureSockets::OrBone(Owner->GetMesh(), PressureSockets::BackBlade, TEXT("spine_05")));
		Part->RegisterComponent();
		return Part;
	};
	Blade = Make(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cable = Make(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Cable->SetAbsolute(true, true, true);
}

void UPressureHarpoonComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Release(); // thrower gone: don't leave anyone being dragged
	}
	Super::EndPlay(Reason);
}

bool UPressureHarpoonComponent::IsAttachedTo(const APressureCharacter* Who) const
{
	return Phase() == EHarpoonPhase::Attached && Net.Target == Who;
}

float UPressureHarpoonComponent::GetReadyAlpha() const
{
	if (Phase() == EHarpoonPhase::Idle)
	{
		return 1.f;
	}
	if (Phase() != EHarpoonPhase::Cooldown || Net.CooldownLength <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - PhaseStart) / Net.CooldownLength, 0.f, 1.f);
}

void UPressureHarpoonComponent::Throw()
{
	const APressureCharacter* Owner = Character();
	if (Owner && !Owner->IsDead() && !Owner->IsStaggered() && Phase() == EHarpoonPhase::Idle)
	{
		ServerThrow(Owner->GetControlRotation().Vector());
	}
}

void UPressureHarpoonComponent::ServerThrow_Implementation(FVector_NetQuantizeNormal Dir)
{
	const APressureCharacter* Owner = Character();
	if (!Owner || Owner->IsDead() || Owner->IsStaggered() || Phase() != EHarpoonPhase::Idle
		|| Owner->GetArsenal()->GetCurrent() != EPressureWeapon::Greatsword || !Owner->GetCombo()->CanUse(EPressureWeapon::Greatsword))
	{
		return;
	}
	bTrickShot = false;
	Net.From = Owner->GetPawnViewLocation();
	Net.Dir = FVector(Dir).GetSafeNormal();
	Net.Target = nullptr;
	FlownDistance = 0.f;
	FHarpoonEvent Event;
	Event.bFire = true;
	Advance(Event);
}

void UPressureHarpoonComponent::Advance(const FHarpoonEvent& Event)
{
	const EHarpoonPhase Next = FPressureHarpoonRules::Next(Phase(), Event);
	if (Next == Phase())
	{
		return;
	}
	if (Next == EHarpoonPhase::Cooldown)
	{
		// A throw that hit nothing recovers faster than one that connected.
		Net.CooldownLength = Phase() == EHarpoonPhase::Flying ? FPressureHarpoonRules::MissCooldown : FPressureHarpoonRules::Cooldown;
		if (Event.bTargetDashed && IsValid(Reeled) && Reeled == Net.Target)
		{
			Reeled->GetPressureMovement()->StopReel(); // they're the one being pulled: their dash works at once
		}
		Release();
	}
	Net.Phase = static_cast<uint8>(Next);
	OnRep_Net();
}

void UPressureHarpoonComponent::OnRep_Net()
{
	if (Net.Phase != LastDrawnPhase || Net.Redirects != LastRedirects)
	{
		LastDrawnPhase = Net.Phase;
		LastRedirects = Net.Redirects;
		PhaseStart = GetWorld()->GetTimeSeconds();
	}
}

void UPressureHarpoonComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority())
	{
		ServerTick(DeltaTime);
	}
	Draw();
}

void UPressureHarpoonComponent::ServerTick(float DeltaTime)
{
	const APressureCharacter* Owner = Character();
	if (!Owner)
	{
		return;
	}
	if (Phase() == EHarpoonPhase::Flying && Owner->IsDead())
	{
		FHarpoonEvent Event; // you died with the blade in the air: it drops
		Event.bHitWorldOrNothing = true;
		Advance(Event);
	}
	else if (Phase() == EHarpoonPhase::Flying)
	{
		ServerFly(DeltaTime);
	}
	else if (Phase() == EHarpoonPhase::Attached)
	{
		ServerAttached();
	}
	else if (Phase() == EHarpoonPhase::Cooldown && GetWorld()->GetTimeSeconds() - PhaseStart >= Net.CooldownLength)
	{
		FHarpoonEvent Event;
		Event.bCooldownDone = true;
		Advance(Event);
	}
}

void UPressureHarpoonComponent::ServerFly(float DeltaTime)
{
	const float Step = FMath::Min(FPressureHarpoonRules::FlightSpeed * DeltaTime, FPressureHarpoonRules::Range - FlownDistance);
	const FVector Start = FVector(Net.From) + FVector(Net.Dir) * FlownDistance;
	FVector End = Start + FVector(Net.Dir) * Step;
	FlownDistance += Step;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureHarpoon), false, GetOwner());
	FHitResult Wall;
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Start, End, ECC_Visibility, Params);
	if (bWall)
	{
		End = Wall.ImpactPoint;
	}
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(BladeRadius), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Other = Hit.GetActor();
		if (!Other || !PressureCombat::IsEnemy(GetOwner(), Other) || !PressureCombat::IsAlive(Other))
		{
			continue;
		}
		if (APressureCharacter* Victim = Cast<APressureCharacter>(Other))
		{
			Attach(Victim);
			return;
		}
		// A training target: the hit counts, there is nothing to reel.
		Strike(Other, Other->GetActorLocation() + FVector(0.f, 0.f, 100.f));
		FHarpoonEvent Event;
		Event.bHitWorldOrNothing = true;
		Advance(Event);
		Net.CooldownLength = FPressureHarpoonRules::Cooldown;
		return;
	}
	if (bWall || FlownDistance >= FPressureHarpoonRules::Range)
	{
		FHarpoonEvent Event;
		Event.bHitWorldOrNothing = true;
		Advance(Event);
	}
}

void UPressureHarpoonComponent::Attach(APressureCharacter* Victim)
{
	APressureCharacter* Owner = Character();
	const bool bHeHasMe = Victim->GetHarpoon()->IsAttachedTo(Owner);
	FHarpoonEvent Event;
	if (!FPressureHarpoonRules::ResolveAttach(bHeHasMe))
	{
		Event.bHitWorldOrNothing = true;
		Advance(Event);
		return;
	}
	Net.Target = Victim;
	Event.bHitPlayer = true;
	Advance(Event);
	Strike(Victim, Victim->GetActorLocation());
	if (Victim->IsDead())
	{
		return; // next tick drops the cable
	}
	// The harpoon always reels you in (Loom's pull went with the classes, 2026-12-11).
	Reeled = Owner;
	Reeled->ServerStartReel(Victim, ReelSpeed);
}

void UPressureHarpoonComponent::Strike(AActor* Victim, const FVector& Point)
{
	FPressureStrike Hit;
	Hit.Victim = Victim;
	Hit.Attack = EPressureWeapon::Greatsword;
	Hit.Point = Point;
	Hit.Dir = FVector(Net.Dir);
	if (bTrickShot)
	{
		Hit.Trick = EPressureTrick::Greatsword;
	}
	Character()->GetCombo()->ServerStrike(Hit);
}

void UPressureHarpoonComponent::TryTrickShot(const FVector& Origin, const FVector& Dir, float Range)
{
	const FVector Tip = FVector(Net.From) + FVector(Net.Dir) * FlownDistance;
	if (Phase() != EHarpoonPhase::Flying || bTrickShot || FMath::PointDistToSegment(Tip, Origin, Origin + Dir * Range) > 90.f)
	{
		return;
	}
	bTrickShot = true;
	const AActor* Target = PressureCombat::AimedEnemy(Character(), Origin, Dir, 20.f, 6000.f);
	Net.From = Tip;
	Net.Dir = Target ? (Target->GetActorLocation() - Tip).GetSafeNormal() : Dir;
	FlownDistance = 0.f;
	++Net.Redirects;
	OnRep_Net();
}

void UPressureHarpoonComponent::ServerAttached()
{
	APressureCharacter* Owner = Character();
	APressureCharacter* Victim = Net.Target;
	FHarpoonEvent Event;
	if (!IsValid(Victim) || Victim->IsDead() || Owner->IsDead())
	{
		Event.bTargetLost = true;
	}
	else if (Victim->GetPressureMovement()->IsDashing())
	{
		Event.bTargetDashed = true; // the counter: dash to snap the cable
	}
	else if (FVector::Dist(Owner->GetActorLocation(), Victim->GetActorLocation()) <= FPressureHarpoonRules::ArriveDistance)
	{
		Event.bArrived = true;
	}
	else if (GetWorld()->GetTimeSeconds() - PhaseStart >= FPressureHarpoonRules::MaxAttached)
	{
		Event.bTimedOut = true;
	}
	else
	{
		return;
	}
	Advance(Event);
	if (Phase() == EHarpoonPhase::Kicking)
	{
		Kick(Victim);
		Advance(FHarpoonEvent()); // the kick is instant: straight to cooldown
	}
}

void UPressureHarpoonComponent::Kick(APressureCharacter* Victim)
{
	APressureCharacter* Owner = Character();
	Reeled = nullptr; // the launch ends your reel, at the same point in your moves on both machines
	Owner->GetPressureMovement()->FreezeReel(); // before the victim flies off
	const FVector Forward = Owner->GetControlRotation().Vector();
	Victim->ServerLaunch(Forward * FPressureHarpoonRules::KickKnockback);
	Owner->ServerLaunch(-Forward.GetSafeNormal2D() * FPressureHarpoonRules::SelfLaunchBack
		+ FVector::UpVector * FPressureHarpoonRules::SelfLaunchUp);
}

void UPressureHarpoonComponent::Release()
{
	if (IsValid(Reeled))
	{
		Reeled->ServerStopReel();
	}
	Reeled = nullptr;
}

void UPressureHarpoonComponent::Draw()
{
	APressureCharacter* Owner = Character();
	if (!Blade || !Owner)
	{
		return;
	}
	const bool bFlying = Phase() == EHarpoonPhase::Flying;
	const bool bStuck = Phase() == EHarpoonPhase::Attached && IsValid(Net.Target);
	const bool bOut = bFlying || bStuck;
	Cable->SetHiddenInGame(!bOut);
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	Owner->GetArsenal()->GetSlots(Slots);
	Blade->SetHiddenInGame(!FPressureLoadoutRules::Holds(Slots, EPressureWeapon::Greatsword) && !bOut);
	if (!bOut)
	{
		// Strapped across the back. Your own body is hidden from you, so you don't see it.
		Blade->SetAbsolute(false, false, false);
		Blade->SetOwnerNoSee(true);
		Blade->SetRelativeLocationAndRotation(FVector(0.f, 14.f, 0.f), FRotator(35.f, 0.f, 0.f));
		Blade->SetRelativeScale3D(FVector(1.3f, 0.03f, 0.1f));
		return;
	}
	const float Flown = FMath::Min((GetWorld()->GetTimeSeconds() - PhaseStart) * FPressureHarpoonRules::FlightSpeed, FPressureHarpoonRules::Range);
	const FVector Tip = bStuck ? Net.Target->GetActorLocation() : FVector(Net.From) + FVector(Net.Dir) * Flown;
	Blade->SetAbsolute(true, true, true);
	Blade->SetOwnerNoSee(false);
	Blade->SetWorldLocationAndRotation(Tip, FVector(Net.Dir).Rotation());
	Blade->SetWorldScale3D(FVector(1.3f, 0.03f, 0.1f));

	// From just below your eyes, so you can see your own cable.
	const FVector Spool = Owner->GetActorLocation() + FVector(0.f, 0.f, 30.f);
	const FVector Line = Tip - Spool;
	Cable->SetWorldLocationAndRotation(Spool + Line * 0.5f, FRotationMatrix::MakeFromZ(Line.GetSafeNormal()).ToQuat());
	Cable->SetWorldScale3D(FVector(0.02f, 0.02f, Line.Size() / 100.f));
}
