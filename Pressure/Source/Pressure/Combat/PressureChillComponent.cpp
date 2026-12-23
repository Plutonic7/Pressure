// PRESSURE - Chill on a player or a training dummy.

#include "Combat/PressureChillComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

UPressureChillComponent::UPressureChillComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // on only while there is Chill to drain
	SetIsReplicatedByDefault(true);
}

void UPressureChillComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPressureChillComponent, Chill);
}

float UPressureChillComponent::ChillOf(const AActor* Actor)
{
	const UPressureChillComponent* C = Actor ? Actor->FindComponentByClass<UPressureChillComponent>() : nullptr;
	return C ? C->GetChill() : 0.f;
}

void UPressureChillComponent::ServerPublish()
{
	Chill = State.Value;
	if (const UWorld* World = GetWorld()) { History.Note(Chill, World->GetTimeSeconds()); }
}

uint8 UPressureChillComponent::ServerAccept(uint8 Claimed) const
{
	const UWorld* World = GetWorld();
	return World ? History.Accept(Claimed, World->GetTimeSeconds()) : FPressureChillHistory::Pack(Chill);
}

void UPressureChillComponent::ServerHit()
{
	State.Hit();
	ServerPublish();
	SetComponentTickEnabled(true);
}

void UPressureChillComponent::ServerReset()
{
	State.Reset();
	ServerPublish();
	SetComponentTickEnabled(false);
}

void UPressureChillComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		SetComponentTickEnabled(false);
		return;
	}
	State.Tick(DeltaTime);
	ServerPublish();
	if (State.Value <= 0.f)
	{
		SetComponentTickEnabled(false);
	}
}
