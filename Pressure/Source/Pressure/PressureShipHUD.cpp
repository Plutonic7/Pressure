// PRESSURE - the ship hub HUD.

#include "PressureShipHUD.h"
#include "PressureHUDStyle.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureMapMarkers.h"
#include "PressureShip.h"
#include "Weapons/PressureStation.h"
#include "Weapons/PressureTarget.h"
#include "Engine/Canvas.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"

using namespace PressureHUDStyle;

void APressureShipHUD::DrawHUD()
{
	AHUD::DrawHUD(); // not Super: the match's objectives, minimap and teammates don't exist here
	if (!BeginFrame())
	{
		return;
	}
	const FVector2D Center(FMath::RoundToFloat(Canvas->ClipX * 0.5f), FMath::RoundToFloat(Canvas->ClipY * 0.5f));

	const UPressureGameUserSettings& Settings = *UPressureGameUserSettings::Get();
	const APawn* Pawn = GetOwningPawn();

	// The combo meter stands by while you're at the training dummy.
	const APressureStation* Station = Pawn ? APressureStation::FindInReach(Pawn) : nullptr;
	bool bAtDummy = false;
	for (TActorIterator<APressureTarget> It(GetWorld()); Pawn && It; ++It)
	{
		bAtDummy |= FVector::Dist2D(It->GetActorLocation(), Pawn->GetActorLocation()) < 300.f;
	}

	DrawStationMarkers();
	DrawCrosshair(Center, Settings);
	DrawAmmo(Center, Settings);
	DrawMovementInfo(Center);
	DrawComboMeter(Center, bAtDummy);
	DrawReadouts(Settings);
	DrawVitals();
	DrawCombatOverlay(Center);
	DrawHeatReserve();
	DrawAbilityStrip();
	DrawWeaponCard();

	APressureLaunchTable* Table = Pawn ? APressureLaunchTable::FindInReach(Pawn) : nullptr;
	if (!Table || !Station)
	{
		DrawPrompts(Center);
	}
	for (TActorIterator<APressureLaunchTable> It(GetWorld()); It; ++It)
	{
		if (It->IsCounting())
		{
			Text(FString::Printf(TEXT("DEPLOYING IN %d"), FMath::CeilToInt(It->GetSecondsLeft())), Center.X, S(150.f), S(46.f), HudCyan, 1, true);
		}
		else if (Table == *It)
		{
			const bool bHost = GetOwningPlayerController() && GetOwningPlayerController()->HasAuthority();
			Text(bHost ? TEXT("[E]  START MATCH") : TEXT("WAITING FOR THE HOST TO START"), Center.X, Center.Y + S(128.f), S(20.f), HudWhite, 1);
		}
	}
	DrawGaugeTitle(); // last: YOU DIED sits in front of every other HUD element
}

void APressureShipHUD::DrawStationMarkers()
{
	const APawn* Pawn = GetOwningPawn();
	if (!Pawn)
	{
		return;
	}
	for (TActorIterator<APressureObjectiveMarker> It(GetWorld()); It; ++It)
	{
		const float Metres = FVector::Dist(Pawn->GetActorLocation(), It->GetActorLocation()) / 100.f;
		const FVector Screen = Project(It->GetActorLocation());
		if (Metres < 4.f || Screen.Z <= 0.f)
		{
			continue;
		}
		const FVector2D P(Screen.X, Screen.Y);
		Diamond(P, S(13.f), HudPanelBg, It->Color);
		Text(It->Code, P.X, P.Y + S(18.f), S(12.f), HudWhite, 1);
		Text(FString::Printf(TEXT("%.0fM"), Metres), P.X, P.Y + S(34.f), S(11.f), HudLabel, 1);
	}
}
