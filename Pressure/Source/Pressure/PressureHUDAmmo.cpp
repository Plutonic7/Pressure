// PRESSURE - draws the ammo display by the crosshair, for the match and the ship. What it says and where: PressureHUDAmmo.h.

#include "PressureHUDAmmo.h"
#include "Engine/Canvas.h"
#include "HAL/IConsoleManager.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureHUD.h"
#include "PressureHUDStyle.h"
#include "PressureMovementComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureSniper.h"

using namespace PressureHUDStyle;

static TAutoConsoleVariable<int32> CVarAmmoDisplay(TEXT("pressure.AmmoDisplay"), 1,
	TEXT("Draw the ammo display by the crosshair (0 = off whatever the setting says, to measure its cost)."));

void APressureHUD::DrawAmmo(const FVector2D& Center, const UPressureGameUserSettings& Settings)
{
	const APressureCharacter* Me = Cast<APressureCharacter>(GetOwningPawn());
	const UPressureArsenalComponent* Arsenal = Me ? Me->GetArsenal() : nullptr;
	const EPressureWeapon W = Arsenal ? Arsenal->GetCurrent() : EPressureWeapon::Count;
	if (!Settings.bShowAmmo || CVarAmmoDisplay.GetValueOnGameThread() == 0 || W >= EPressureWeapon::Count || Me->IsDead() || IsTitleUp()
		|| Arsenal->GetScopeAlpha() >= FPressureSniperRules::LensAlpha)
	{
		AmmoGlint = PressureHUDAmmo::FGlint();
		return;
	}
	// The grapple recharges in the movement component. The chain hook does its own too, but DrawMeatHookInfo already shows
	// that under the crosshair; the arsenal knows no cooldown for it, so it gets no arc here.
	float Ready = 1.f - Arsenal->GetCooldownLeft(W);
	if (const UPressureMovementComponent* Move = Me->GetPressureMovement(); Move && W == EPressureWeapon::Grapple && Move->GrappleCooldown > 0.f)
	{
		Ready = 1.f - FMath::Clamp(Move->GetGrappleCooldownRemaining() / Move->GrappleCooldown, 0.f, 1.f);
	}
	const PressureHUDAmmo::FView View = PressureHUDAmmo::Of(FPressureArsenalRules::Spec(W), Arsenal->GetCharges().Get(W), Ready);
	AmmoGlint = PressureHUDAmmo::Advance(AmmoGlint, W, View.bArc, Time);

	const float Px = FMath::Max(1.f, FMath::RoundToFloat(UIScale)); // as DrawCrosshair
	const PressureHUDAmmo::FLayout Layout = PressureHUDAmmo::FLayout::Make(FPressureCrosshairShape::Make(Settings, Px, Center), UIScale);
	const FLinearColor Dark = HudWithAlpha(FLinearColor::Black, 0.6f);
	// A line through Points as joined quads: DrawLine (and so Arc and Outline) ignores transparency.
	auto Strip = [&](const TArray<FVector2D>& Points, bool bClosed, const FLinearColor& Color, float Thick)
	{
		const int32 N = Points.Num();
		auto Side = [&](int32 i)
		{
			const FVector2D& Before = bClosed ? Points[(i + N - 1) % N] : Points[FMath::Max(i - 1, 0)];
			const FVector2D& After = bClosed ? Points[(i + 1) % N] : Points[FMath::Min(i + 1, N - 1)];
			const FVector2D Way = (After - Before).GetSafeNormal();
			return FVector2D(-Way.Y, Way.X) * Thick * 0.5f;
		};
		for (int32 i = 0; i < (bClosed ? N : N - 1); ++i)
		{
			const int32 Next = (i + 1) % N;
			Quad(Points[i] - Side(i), Points[Next] - Side(Next), Points[Next] + Side(Next), Points[i] + Side(i), Color);
		}
	};
	auto Along = [&](float Fill, const FLinearColor& Color, float Thick)
	{
		constexpr int32 Steps = 12;
		TArray<FVector2D> Points;
		for (int32 i = 0; i <= Steps; ++i) { Points.Add(PressureHUDAmmo::OnArc(Center, Layout.Radius, Fill * i / Steps)); }
		Strip(Points, false, Color, Thick);
	};
	if (View.bArc)
	{
		Along(1.f, Dark, Layout.Thick + 2.f);
		Along(1.f, View.bEmpty ? HudHostile : HudWithAlpha(HudWhite, 0.15f), Layout.Thick);
		if (View.Fill > 0.f) { Along(View.Fill, HudHeatOrange, Layout.Thick); }
	}
	else if (const float Glint = PressureHUDAmmo::GlintAlpha(AmmoGlint, Time, Settings.bReduceMotion); Glint > 0.f)
	{
		Along(1.f, HudWithAlpha(HudWhite, Glint), Layout.Thick);
	}

	const FVector2D Corner = Center + Layout.Corner;
	if (View.bUnlimited)
	{
		const TArray<FVector2D> Mark = PressureHUDAmmo::UnlimitedMark(Corner, S(PressureHUDAmmo::MarkWidth));
		const float Line = FMath::Max(1.5f, S(2.f));
		Strip(Mark, true, HudWithAlpha(FLinearColor::Black, 0.6f), Line + 2.f);
		Strip(Mark, true, HudWithAlpha(HudWhite, 0.7f), Line);
		return;
	}
	const FString Label = View.Label();
	const float Size = S(20.f);
	const FVector2D Box = Measure(Label, Size);
	const float Left = Corner.X + S(4.f);
	const float Top = Corner.Y - Box.Y + S(4.f); // the line's box has room under the digits
	if (View.bEmpty) // red on a dark plate: in a red arena the colour alone gets lost
	{
		DrawRect(HudWithAlpha(FLinearColor::Black, 0.8f), Corner.X, Corner.Y - S(22.f), Box.X + S(8.f), S(22.f));
	}
	const float Edge = FMath::Max(1.f, FMath::RoundToFloat(S(1.f)));
	for (const FVector2D& Side : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
	{
		Text(Label, Left + Side.X * Edge, Top + Side.Y * Edge, Size, HudShadow); // a dark edge all round, for bright scenes
	}
	Text(Label, Left, Top, Size, View.bEmpty ? HudHostile : HudWhite);
}
