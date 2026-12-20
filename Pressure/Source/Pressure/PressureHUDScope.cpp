// PRESSURE - HUD for the 2026-12-20 weapons: the sniper's scope lens and the face showing on each thrown bone die.
#include "PressureHUD.h"
#include "PressureHUDStyle.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "PressureCharacter.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureBoneDie.h"
#include "Weapons/PressureBoneDieActor.h"
#include "Weapons/PressureSniper.h"

using namespace PressureHUDStyle;

bool APressureHUD::DrawScope(const FVector2D& Center)
{
	const APressureCharacter* Me = Cast<APressureCharacter>(GetOwningPawn());
	const UPressureArsenalComponent* Arsenal = Me ? Me->GetArsenal() : nullptr;
	if (!Canvas || !Arsenal || Me->IsDead() || Arsenal->GetScopeAlpha() < FPressureSniperRules::LensAlpha)
	{
		return false;
	}
	// The lens is a circle sized by the screen's height, so it stays round and whole at 16:10, 16:9 and 21:9; black beyond it.
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float R = H * 0.46f;
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
	DrawRect(Black, 0.f, 0.f, Center.X - R, H);
	DrawRect(Black, Center.X + R, 0.f, W - Center.X - R, H);
	DrawRect(Black, Center.X - R, 0.f, 2.f * R, Center.Y - R);
	DrawRect(Black, Center.X - R, Center.Y + R, 2.f * R, H - Center.Y - R);
	// The corners of that square outside the circle, a band at a time; the rim below hides the steps.
	constexpr int32 Bands = 240;
	const float Band = 2.f * R / Bands;
	for (int32 i = 0; i < Bands; ++i)
	{
		const float Top = Center.Y - R + i * Band;
		const float Dy = Top + Band * 0.5f - Center.Y;
		const float Half = FMath::Sqrt(FMath::Max(0.f, R * R - Dy * Dy));
		DrawRect(Black, Center.X - R, Top, R - Half, Band + 1.f);
		DrawRect(Black, Center.X + Half, Top, R - Half, Band + 1.f);
	}
	constexpr int32 Segments = 96;
	const FLinearColor Rim(0.05f, 0.05f, 0.06f, 1.f);
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = 2.f * PI * i / Segments, A1 = 2.f * PI * (i + 1) / Segments;
		DrawLine(Center.X + R * FMath::Cos(A0), Center.Y + R * FMath::Sin(A0), Center.X + R * FMath::Cos(A1), Center.Y + R * FMath::Sin(A1), Rim, S(10.f));
	}
	// The reticle: fine cross hairs with heavy posts in from the rim, and a red point at the centre.
	const float Thin = FMath::Max(1.f, FMath::RoundToFloat(S(1.f)));
	const float Post = FMath::Max(3.f, FMath::RoundToFloat(S(5.f)));
	const float Gap = S(6.f), PostIn = R * 0.45f;
	const FLinearColor Ink(0.f, 0.f, 0.f, 0.9f);
	DrawRect(Ink, Center.X - R, Center.Y - Thin * 0.5f, R - Gap, Thin);
	DrawRect(Ink, Center.X + Gap, Center.Y - Thin * 0.5f, R - Gap, Thin);
	DrawRect(Ink, Center.X - Thin * 0.5f, Center.Y + Gap, Thin, R - Gap);
	DrawRect(Ink, Center.X - Thin * 0.5f, Center.Y - R, Thin, R - Gap);
	DrawRect(Ink, Center.X - R, Center.Y - Post * 0.5f, R - PostIn, Post);
	DrawRect(Ink, Center.X + PostIn, Center.Y - Post * 0.5f, R - PostIn, Post);
	DrawRect(Ink, Center.X - Post * 0.5f, Center.Y + PostIn, Post, R - PostIn);
	const float Dot = FMath::Max(2.f, FMath::RoundToFloat(S(3.f)));
	DrawRect(HudRed, Center.X - Dot * 0.5f, Center.Y - Dot * 0.5f, Dot, Dot);
	return true;
}

void APressureHUD::DrawDiceFaces()
{
	const APlayerController* PC = GetOwningPlayerController();
	if (!PC || !GetWorld())
	{
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	// Every die in the air or on the ground shows its face above it, for everyone: orange on an odd face (a swap), grey on even.
	for (TActorIterator<APressureBoneDie> It(GetWorld()); It; ++It)
	{
		const FVector At = It->GetActorLocation() + FVector(0.f, 0.f, FPressureBoneDieRules::Size + 10.f);
		if (FVector::DotProduct(At - Eye, Look.Vector()) <= 0.f)
		{
			continue; // behind the camera
		}
		const FVector P = Project(At, false);
		const bool bOdd = FPressureBoneDieRules::Swaps(It->GetFace());
		const FLinearColor Ink = bOdd ? HudHeatOrange : HudWithAlpha(HudWhite, 0.6f);
		Text(FString::FromInt(It->GetFace()), P.X, P.Y, S(It->IsSettled() ? 30.f : 22.f), Ink, 1);
	}
}
