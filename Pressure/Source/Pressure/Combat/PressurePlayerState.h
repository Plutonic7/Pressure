// PRESSURE - what a player keeps across respawns: their team.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "PressurePlayerState.generated.h"

UCLASS()
class PRESSURE_API APressurePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	UPROPERTY(Replicated) uint8 Team = 0;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override
	{
		Super::GetLifetimeReplicatedProps(OutLifetimeProps);
		DOREPLIFETIME(APressurePlayerState, Team);
	}
};
