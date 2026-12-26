// PRESSURE - the HUD panels the match and the ship share (layout: PressureHUD.h).

#include "PressureHUD.h"
#include "PressureHUDStyle.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureMovementComponent.h"
#include "Rendering/SlateRenderer.h"
#include "UI/PressureFont.h"
#include "Weapons/PressureStation.h"
#include "Combat/PressureComboComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureMeatHook.h"
#include "Weapons/PressureChainHookComponent.h"
#include "Weapons/PressureTarget.h"

using namespace PressureHUDStyle;

// ======================================================================== text and plates

#include "UI/PressurePaintGlyphs.h"

namespace
{
	constexpr float PaintTight = 0.86f; // letters sit close, like the painted BURSTING
	int32 PaintIndex(TCHAR C)
	{
		const TCHAR U = C == TCHAR(0xB7) ? TEXT('~') : FChar::ToUpper(C); // the middle dot is drawn as ~ in the atlas
		for (int32 i = 0; PressurePaintGlyphs::Chars[i]; ++i)
		{
			if (TCHAR(PressurePaintGlyphs::Chars[i]) == U) { return i; }
		}
		return -1;
	}
	float PaintAdvance(TCHAR C, float H)
	{
		const int32 I = PaintIndex(C);
		if (I < 0) { return H * 0.3f; }
		return (PressurePaintGlyphs::Range[I][1] - PressurePaintGlyphs::Range[I][0]) * H / PressurePaintGlyphs::AtlasH * PaintTight;
	}
	float PaintWidth(const FString& T, float H)
	{
		float W = 0.f;
		for (TCHAR C : T) { W += PaintAdvance(C, H); }
		return W;
	}
}

void APressureHUD::DrawPainted(const FString& InText, float Left, float Top, float H, const FLinearColor& Color, float ShadowOffset)
{
	if (!HudPaint) { HudPaint = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudPaint.T_HudPaint")); }
	if (!HudPaint || !HudPaint->GetResource()) { return; }
	for (int32 Pass = ShadowOffset > 0.f ? 0 : 1; Pass < 2; ++Pass)
	{
		float X = Left + (Pass == 0 ? ShadowOffset : 0.f);
		const float Y = Top + (Pass == 0 ? ShadowOffset : 0.f);
		const FLinearColor Tint = Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.45f * Color.A) : Color;
		for (TCHAR C : InText)
		{
			const int32 I = PaintIndex(C);
			const float Adv = PaintAdvance(C, H);
			if (I >= 0)
			{
				const float U0 = float(PressurePaintGlyphs::Range[I][0]) / PressurePaintGlyphs::AtlasW, U1 = float(PressurePaintGlyphs::Range[I][1]) / PressurePaintGlyphs::AtlasW;
				DrawTexture(HudPaint, X, Y, Adv / PaintTight, H, U0, 0.f, U1 - U0, 1.f, Tint, BLEND_Translucent);
			}
			X += Adv;
		}
	}
}

void APressureHUD::Text(const FString& InText, float X, float Y, float Size, const FLinearColor& Color, int32 Align, bool bTitle)
{
	if (!Canvas || InText.IsEmpty() || Color.A <= 0.01f)
	{
		return;
	}
	if (Align != 0)
	{
		const float W = Measure(InText, Size, bTitle).X;
		X -= Align == 1 ? W * 0.5f : W;
	}
	if (BrushLevel >= 0)
	{
		DrawPainted(InText, X, Y, Size * 1.05f, Color, FMath::Min(S(3.f), FMath::Max(1.f, Size * 0.02f))); // a big offset shadow read as blur on the huge first letters
		return;
	}
	FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X), FMath::RoundToFloat(Y)), FText::FromString(InText), PressureFont(Size, bTitle), Color);
	// A hard drop shadow, not a soft one: it scales with the text so it stays visible at 4K.
	const float Offset = FMath::Max(1.f, FMath::RoundToFloat(Size * (bTitle ? 0.05f : 0.07f)));
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.85f * Color.A), FVector2D(Offset, Offset));
	Canvas->DrawItem(Item);
}

FVector2D APressureHUD::Measure(const FString& InText, float Size, bool bTitle) const
{
	if (BrushLevel >= 0)
	{
		return FVector2D(PaintWidth(InText, Size * 1.05f), Size * 1.05f);
	}
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return FVector2D(InText.Len() * Size * 0.5f, Size * 1.3f);
	}
	return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(InText, PressureFont(Size, bTitle));
}

void APressureHUD::BigText(const FString& InText, float X, float Y, float Size, const FLinearColor& Color, int32 Align, float Scale, float ShadowOffset, bool bSolid)
{
	// Y is the text's vertical centre, so a scale pop grows evenly around it.
	if (!Canvas || InText.IsEmpty() || Color.A <= 0.01f)
	{
		return;
	}
	const FVector2D Box = Measure(InText, Size, !bSolid) * Scale;
	const float Left = X - (Align == 1 ? Box.X * 0.5f : Align == 2 ? Box.X : 0.f);
	if (BrushLevel >= 0)
	{
		DrawPainted(InText, Left, Y - Box.Y * 0.5f, Box.Y, Color, ShadowOffset * Scale);
		return;
	}
	FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(Left), FMath::RoundToFloat(Y - Box.Y * 0.5f)), FText::FromString(InText), PressureFont(Size, !bSolid), Color);
	Item.Scale = FVector2D(Scale, Scale);
	if (ShadowOffset > 0.f)
	{
		Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.9f * Color.A), FVector2D(ShadowOffset, ShadowOffset));
	}
	Canvas->DrawItem(Item);
}

void APressureHUD::Panel(float X, float Y, float W, float H, const FLinearColor& Fill, const FLinearColor& Accent)
{
	DrawRect(Fill, X, Y, W, H);
	DrawRect(Accent, X, Y, FMath::Max(2.f, S(4.f)), H);
}

// ======================================================================== centre

void APressureHUD::DrawMovementInfo(const FVector2D& Center)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	const UPressureMovementComponent* Move = Character ? Cast<UPressureMovementComponent>(Character->GetCharacterMovement()) : nullptr;
	if (!Move)
	{
		return;
	}
	// Square corner brackets around the crosshair when the grapple is out, ready and has an anchor in range.
	FHitResult GrappleHit;
	const bool bGrappleOut = Character->GetArsenal() && Character->GetArsenal()->GetCurrent() == EPressureWeapon::Grapple;
	if (bGrappleOut && Move->GetGrappleCooldownRemaining() <= 0.f && !Move->IsGrappling() && Move->FindGrappleTarget(GrappleHit))
	{
		const float R = S(18.f);
		const float L = S(7.f);
		const float T = FMath::Max(2.f, FMath::RoundToFloat(S(2.f)));
		for (const FVector2D& Corner : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1)})
		{
			const FVector2D P = Center + Corner * R;
			DrawRect(HudCyan, Corner.X < 0 ? P.X : P.X - L, Corner.Y < 0 ? P.Y : P.Y - T, L, T);
			DrawRect(HudCyan, Corner.X < 0 ? P.X : P.X - T, Corner.Y < 0 ? P.Y : P.Y - L, T, L);
		}
	}
	DrawMeatHookInfo(*Character, *Move, Center);
	DrawGauntletInfo(*Character, Center);
}

void APressureHUD::DrawGauntletInfo(const APressureCharacter& Me, const FVector2D& Center)
{
	const UPressureArsenalComponent* Arsenal = Me.GetArsenal();
	if (!Arsenal || Me.IsDead() || Arsenal->GetCurrent() != EPressureWeapon::Gauntlets) { return; }
	using EMove = FPressureGauntletRules::EMove;
	const float T = FMath::Max(2.f, FMath::RoundToFloat(S(2.f)));
	const float W = S(56.f), X = Center.X - W * 0.5f;
	if (const float Charge = Arsenal->GetGauntletCharge(); Charge > 0.f)
	{
		DrawRect(HudWithAlpha(HudWhite, 0.2f), X, Center.Y + S(30.f), W, T * 2.f);
		DrawRect(Charge >= 1.f ? HudWhite : HudHeatOrange, X, Center.Y + S(30.f), W * Charge, T * 2.f);
	}
	// Each bar shows only while its move recovers, always in the same place: ram, uppercut, ground pound.
	const TPair<EMove, const TCHAR*> Rows[] = { { EMove::Ram, TEXT("RAM") }, { EMove::Uppercut, TEXT("UPPERCUT") }, { EMove::Slam, TEXT("POUND") } };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Rows); ++i)
	{
		const float Left = Arsenal->GetGauntletCooldown(static_cast<int32>(Rows[i].Key));
		if (Left <= 0.f) { continue; }
		const float Y = Center.Y + S(42.f + 13.f * i);
		DrawRect(HudWithAlpha(HudWhite, 0.2f), X, Y, W, T);
		DrawRect(HudHeatOrange, X, Y, W * (1.f - Left), T);
		Text(Rows[i].Value, X + W + S(8.f), Y - S(6.f), S(11.f), HudLabel);
	}
}

void APressureHUD::DrawMeatHookInfo(const APressureCharacter& Me, const UPressureMovementComponent& Move, const FVector2D& Center)
{
	using H = FPressureMeatHookRules;
	const UPressureArsenalComponent* Arsenal = Me.GetArsenal();
	if (!Arsenal || Me.IsDead() || Arsenal->GetCurrent() != EPressureWeapon::ChainHook)
	{
		return;
	}
	const float T = FMath::Max(2.f, FMath::RoundToFloat(S(2.f)));
	// The chain hook's own throw recharging: a white bar under the meat hook's.
	if (const UPressureChainHookComponent* Chain = Me.GetChainHook(); Chain && Chain->GetReadyAlpha() < 1.f)
	{
		const float W = S(40.f);
		DrawRect(HudWithAlpha(HudWhite, 0.2f), Center.X - W * 0.5f, Center.Y + S(36.f), W, T);
		DrawRect(HudWhite, Center.X - W * 0.5f, Center.Y + S(36.f), W * Chain->GetReadyAlpha(), T);
	}
	// Recharging: a short bar under the crosshair fills back up.
	if (!Move.IsMeatHooked() && Move.GetMeatHookCooldownRemaining() > 0.f)
	{
		const float W = S(40.f);
		const float Fill = 1.f - FMath::Clamp(Move.GetMeatHookCooldownRemaining() / H::Cooldown, 0.f, 1.f);
		DrawRect(HudWithAlpha(HudWhite, 0.25f), Center.X - W * 0.5f, Center.Y + S(30.f), W, T);
		DrawRect(HudHeatOrange, Center.X - W * 0.5f, Center.Y + S(30.f), W * Fill, T);
		return;
	}
	// Ready (or hooked): a lock marker on whoever right click would latch onto, from this frame's actor lists.
	FVector Eye;
	FRotator Look;
	GetOwningPlayerController()->GetPlayerViewPoint(Eye, Look);
	const AActor* Lock = Move.GetMeatHookTarget();
	if (!Lock)
	{
		float BestDot = FMath::Cos(FMath::DegreesToRadians(H::LockDegrees));
		auto Consider = [&](const AActor* Who)
		{
			const FVector To = UPressureMovementComponent::MeatHookPoint(Who) - Eye;
			const float Dot = FVector::DotProduct(To.GetSafeNormal(), Look.Vector());
			if (Who != &Me && Dot > BestDot && To.Size() <= H::Range && PressureCombat::IsAlive(Who) && PressureCombat::IsEnemy(&Me, Who) && SightCached(Who, Eye))
			{
				Lock = Who;
				BestDot = Dot;
			}
		};
		for (const APressureCharacter* Who : FrameCharacters) { Consider(Who); }
		for (const APressureTarget* Who : FrameTargets) { Consider(Who); }
	}
	if (!Lock)
	{
		return;
	}
	// Four inward ticks round their middle, red once the hook is in.
	if (FVector::DotProduct(UPressureMovementComponent::MeatHookPoint(Lock) - Eye, Look.Vector()) <= 0.f)
	{
		return; // behind the camera (you swung past them)
	}
	const FVector P = Project(UPressureMovementComponent::MeatHookPoint(Lock), false);
	const FLinearColor Ink = Move.IsMeatHooked() ? HudRed : HudHeatOrange;
	const float Gap = S(Move.IsMeatHooked() ? 18.f : 24.f);
	const float L = S(12.f);
	DrawRect(Ink, P.X - T * 0.5f, P.Y - Gap - L, T, L);
	DrawRect(Ink, P.X - T * 0.5f, P.Y + Gap, T, L);
	DrawRect(Ink, P.X - Gap - L, P.Y - T * 0.5f, L, T);
	DrawRect(Ink, P.X + Gap, P.Y - T * 0.5f, L, T);
}

void APressureHUD::ShowNotice(const FString& InText)
{
	Notice = InText;
	NoticeEnd = Time + 2.2f;
}

void APressureHUD::DrawPrompts(const FVector2D& Center)
{
	if (Time < NoticeEnd)
	{
		TGuardValue<int32> Painted(BrushLevel, 2); // the painted lettering
		Text(Notice, Center.X, Center.Y + S(64.f), S(20.f), HudWithAlpha(HudHeatOrange, FMath::Min(1.f, (NoticeEnd - Time) / 0.4f)), 1);
	}

	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	const APressureStation* Station = Character ? APressureStation::FindInReach(Character) : nullptr;
	if (!Station || Station->Kind != EPressureStationKind::Storage)
	{
		bStorageOpen = false; // walking away shuts the locker
	}
	if (bStorageOpen)
	{
		DrawStorage(Center);
		return;
	}
	if (Station && !Character->IsDead())
	{
		const FString Prompt = Station->Prompt(*Character);
		const float W = Measure(Prompt, S(20.f)).X + S(40.f);
		DrawRect(HudWithAlpha(FLinearColor::Black, 0.75f), Center.X - W * 0.5f, Center.Y + S(120.f), W, S(40.f));
		DrawRect(HudRed, Center.X - W * 0.5f, Center.Y + S(120.f), W, S(3.f));
		Text(Prompt, Center.X, Center.Y + S(128.f), S(20.f), HudWhite, 1);
	}
}

void APressureHUD::DrawStorage(const FVector2D& Center)
{
	// shortcut: a view-only list; placing furniture and lights comes when ship decorating exists.
	static const TCHAR* Furniture[] = { TEXT("CREW BUNK"), TEXT("GALLEY TABLE"), TEXT("BRIDGE CHAIR"), TEXT("WEAPON RACK"), TEXT("SUPPLY CRATE") };
	static const TCHAR* Lighting[] = { TEXT("STRIP LIGHT  COOL"), TEXT("STRIP LIGHT  RED"), TEXT("FLOOR LAMP"), TEXT("HAZARD BEACON"), TEXT("HOLO PANEL") };

	const float W = S(640.f);
	const float H = S(300.f);
	const float X = Center.X - W * 0.5f;
	const float Y = Center.Y - H * 0.5f;
	Panel(X, Y, W, H, HudWithAlpha(HudPanelBg, 0.92f), HudRed);
	Text(TEXT("STORAGE"), X + S(24.f), Y + S(14.f), S(30.f), HudWhite, 0, true);
	Text(TEXT("[E]  CLOSE"), X + W - S(24.f), Y + S(24.f), S(14.f), HudLabel, 2);
	const TCHAR* const* Columns[] = { Furniture, Lighting };
	const TCHAR* Titles[] = { TEXT("FURNITURE"), TEXT("LIGHTING") };
	for (int32 c = 0; c < 2; ++c)
	{
		const float CX = X + S(24.f) + c * W * 0.5f;
		Text(Titles[c], CX, Y + S(70.f), S(14.f), HudHeatOrange);
		for (int32 i = 0; i < 5; ++i)
		{
			const float RowY = Y + S(98.f) + i * S(36.f);
			DrawRect(HudDim, CX, RowY, W * 0.5f - S(48.f), S(30.f));
			Text(Columns[c][i], CX + S(10.f), RowY + S(6.f), S(14.f), HudWhite);
		}
	}
}

// ======================================================================== top left (testing aids)

void APressureHUD::DrawReadouts(const UPressureGameUserSettings& Settings)
{
	const float Left = S(16.f);
	float Y = S(10.f);

	if (Settings.bShowFPS)
	{
		const float DeltaTime = FApp::GetDeltaTime();
		if (DeltaTime > KINDA_SMALL_NUMBER)
		{
			SmoothedFPS = SmoothedFPS <= 0.f ? 1.f / DeltaTime : FMath::Lerp(SmoothedFPS, 1.f / DeltaTime, 0.1f);
		}
		Text(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(SmoothedFPS)), Left, Y, S(13.f), HudLabel);
		Y += S(20.f);
	}

	const ACharacter* Character = Cast<ACharacter>(GetOwningPawn());
	const UPressureMovementComponent* Move = Character ? Cast<UPressureMovementComponent>(Character->GetCharacterMovement()) : nullptr;
	if (Settings.bShowSpeedometer && Move)
	{
		const float Speed = Move->Velocity.Size2D();
		constexpr float Top = 2000.f; // full scale of the bar, u/s
		const TCHAR* State = Move->IsGrappling() ? TEXT("GRAPPLE") : Move->IsMantling() ? TEXT("MANTLE") : Move->IsSliding() ? TEXT("SLIDE")
			: Move->IsWallRunning() ? TEXT("WALL RUN") : Move->IsOnMonkeyBar() ? TEXT("BAR") : Move->IsDashing() ? TEXT("DASH") : TEXT("");
		const FString Line = FString::Printf(TEXT("%s%s%d U/S"), State, *State ? TEXT("  ") : TEXT(""), FMath::RoundToInt(Speed));
		Text(Line, Left, Y, S(15.f), HudWhite);
		const float BarW = S(140.f);
		const float BarY = Y + S(22.f);
		DrawRect(HudDim, Left, BarY, BarW, S(3.f));
		DrawRect(Speed > Top * 0.6f ? HudHeatOrange : HudWhite, Left, BarY, BarW * FMath::Min(1.f, Speed / Top), S(3.f));
	}
}

// ======================================================================== local pressure

void APressureHUD::DrawDamageFlash(float Pressure)
{
	if (!GaugeEdge) { return; }
	const bool bReduced = UPressureGameUserSettings::Get()->bReduceMotion;
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	FLinearColor Ink;
	if (FPressureGauge::IsFull(Pressure))
	{
		const float Alpha = PressureHUDGauge::DeathOpacity(Pressure, Time - GaugeStepTime, bReduced);
		DrawRect(HudWithAlpha(FLinearColor::FromSRGBColor(FColor(131, 0, 18)), .18f * Alpha), 0.f, 0.f, W, H);
		Ink = HudWithAlpha(FLinearColor::FromSRGBColor(FColor(163, 0, 22)), .16f * Alpha);
	}
	else
	{
		const float Pulse = PressureHUDGauge::Pulse(Pressure, BeatPhase, HighFor, bReduced);
		const float Flash = PressureHUDGauge::HitFlash(Time - DamageFlashTime);
		Ink = Flash > Pulse ? HudRed : FLinearColor::FromSRGBColor(FColor(221, 4, 31));
		Ink.A = FMath::Max(Flash, Pulse);
	}
	if (Ink.A > 0.f)
	{
		DrawTexture(GaugeEdge, 0.f, 0.f, W, H, 0.f, 0.f, 1.f, 1.f, Ink, BLEND_Translucent);
	}
}
