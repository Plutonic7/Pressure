#include "UI/PressureCrosshairPreview.h"
#include "PressureHUDAmmo.h"
#include "PressureHUDStyle.h"
#include "UI/PressureCrosshairShape.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	class SPressureCrosshairPreview : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPressureCrosshairPreview) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(200.f, 140.f); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
		{
			const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
			if (!Settings) { return Layer; }
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const FVector2D Size = Geo.GetLocalSize();
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.12f, 0.1f, 0.1f, 1.f));
			auto Rect = [&](const FVector2D& Min, const FVector2D& Extent, const FLinearColor& Color, int32 L)
			{
				FSlateDrawElement::MakeBox(Out, L, Geo.ToPaintGeometry(Extent, FSlateLayoutTransform(Min)), White, ESlateDrawEffect::None, Color);
			};
			const FLinearColor Color = Settings->GetCrosshairColor();
			const FLinearColor Outline(0.f, 0.f, 0.f, Color.A);
			const FPressureCrosshairShape Shape = FPressureCrosshairShape::Make(*Settings, 1.f, Size * 0.5f);
			if (Settings->bShowAmmo)
			{
				// The ammo display as it looks on an unlimited weapon part way through a cooldown.
				const PressureHUDAmmo::FLayout Ammo = PressureHUDAmmo::FLayout::Make(Shape, 1.f);
				TArray<FVector2D> Track, Fill;
				for (int32 i = 0; i <= 10; ++i)
				{
					Track.Add(PressureHUDAmmo::OnArc(Size * 0.5f, Ammo.Radius, i / 10.f));
					Fill.Add(PressureHUDAmmo::OnArc(Size * 0.5f, Ammo.Radius, 0.6f * i / 10.f));
				}
				TArray<FVector2D> Mark = PressureHUDAmmo::UnlimitedMark(Size * 0.5f + Ammo.Corner, PressureHUDAmmo::MarkWidth);
				Mark.Add(FVector2D(Mark[0])); // closed
				using namespace PressureHUDStyle;
				FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Track, ESlateDrawEffect::None, HudWithAlpha(HudWhite, 0.2f), true, Ammo.Thick);
				FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Fill, ESlateDrawEffect::None, HudHeatOrange, true, Ammo.Thick);
				FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Mark, ESlateDrawEffect::None, HudWithAlpha(HudWhite, 0.65f), true, 2.f);
			}
			if (Shape.bCircle)
			{
				TArray<FVector2D> Ring;
				for (int32 i = 0; i <= 32; ++i)
				{
					const float A = 2.f * PI * i / 32.f;
					Ring.Add(Size * 0.5f + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Shape.Radius);
				}
				if (Settings->bCrosshairOutline) { FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Ring, ESlateDrawEffect::None, Outline, true, Shape.Thick + 2.f); }
				FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Ring, ESlateDrawEffect::None, Color, true, Shape.Thick);
				return Layer + 3;
			}
			if (Settings->bCrosshairOutline)
			{
				for (const FBox2D& R : Shape.Rects) { Rect(R.Min - FVector2D(1.f, 1.f), R.GetSize() + FVector2D(2.f, 2.f), Outline, Layer + 1); }
			}
			for (const FBox2D& R : Shape.Rects) { Rect(R.Min, R.GetSize(), Color, Layer + 2); }
			return Layer + 3;
		}
	};
}

TSharedRef<SWidget> UPressureCrosshairPreview::RebuildWidget()
{
	return SNew(SPressureCrosshairPreview);
}
