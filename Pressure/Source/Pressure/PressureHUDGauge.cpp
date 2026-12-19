// PRESSURE - round 5 gauge. The glass is a separate pass under the entire HUD.
#include "PressureHUD.h"
#include "PressureHUDGauge.h"
#include "PressureGameUserSettings.h"
#include "PressureCharacter.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"

FVector2D APressureHUD::GaugeOrigin() const
{
	return FVector2D(S(128.f + (MinimapTarget ? MinimapScreenSize + 44.f : 0.f)), Canvas->ClipY - S(145.f));
}

void APressureHUD::DrawGaugeGlass()
{
	if (GaugeStep < 0 || !GaugeGlass || !GaugeReach || !GaugeBreak) { return; }
	const bool bReduced = UPressureGameUserSettings::Get()->bReduceMotion;
	const float Age = Time - GaugeStepTime;
	const FVector2D Origin = GaugeOrigin();
	if (GaugeStep == 10)
	{
		// The original fan is extended out to 21:9. Crop at native height for narrower displays.
		// During the 310 ms impact only, reveal horizontal slices up to the circular wavefront.
		const float Progress = PressureHUDGauge::Spread(Age, bReduced);
		const float Radius = Progress * FVector2D::Distance(Origin, FVector2D(Canvas->ClipX, 0.f));
		const float Band = Progress < 1.f ? S(8.f) : Canvas->ClipY;
		for (float Y = 0.f; Y < Canvas->ClipY; Y += Band)
		{
			const float H = FMath::Min(Band, Canvas->ClipY - Y);
			const float DY = Y + H * .5f - Origin.Y;
			if (FMath::Abs(DY) >= Radius) { continue; }
			const float DX = FMath::Sqrt(Radius * Radius - DY * DY);
			const float X = FMath::Max(0.f, Origin.X - DX);
			const float W = FMath::Min(Canvas->ClipX, Origin.X + DX) - X;
			DrawTexture(GaugeBreak, X, Y, W, H, (X - Origin.X + S(512.f)) / S(3072.f), (Y - Origin.Y + S(960.f)) / S(1152.f),
				W / S(3072.f), H / S(1152.f), FLinearColor::White, BLEND_Translucent);
		}
	}

	// Upper halves are fixed poses. Lower halves contain just the new silver edges.
	auto Layer = [&](int32 Step, bool bGlint, float Alpha)
	{
		if (Step <= 0) { return; }
		const FLinearColor Ink(1.f, 1.f, 1.f, Alpha);
		if (!bGlint || Step <= 7)
		{
			const int32 I = FMath::Min(Step, 7) - 1;
			DrawTexture(GaugeGlass, Origin.X - S(136.f), Origin.Y - S(332.f), S(480.f), S(480.f),
				I % 4 * .25f, I / 4 * .25f + (bGlint ? .5f : 0.f), .25f, .25f, Ink, BLEND_Translucent);
		}
		if (Step == 8 || Step == 9)
		{
			DrawTexture(GaugeReach, Origin.X - S(128.f), Origin.Y - S(660.f), S(800.f), S(840.f),
				(Step - 8) * .5f, bGlint ? .5f : 0.f, .5f, .5f, Ink, BLEND_Translucent);
		}
	};
	if (!bReduced && PreviousGaugeStep > GaugeStep && Age < .2f)
	{
		Layer(PreviousGaugeStep, false, 1.f - Age / .2f);
	}
	Layer(GaugeStep, false, 1.f);
	if (!bReduced && GaugeStep < 10 && Age < .12f)
	{
		for (int32 I = PreviousGaugeStep + 1; I <= GaugeStep; ++I)
		{
			Layer(I, true, 1.f - Age / .12f);
		}
	}
}

// Panel coordinates are centred in the 1080p design space, UVs in atlas pixels.
void APressureHUD::GaugeSprite(float X, float Y, float W, float H, float U, float V, float UW, float VH, float Degrees, FLinearColor Ink)
{
	const FVector2D O = GaugeOrigin();
	DrawTexture(GaugePanel, O.X + S(X - W * .5f), O.Y + S(Y - H * .5f), S(W), S(H),
		U / 1024.f, V / 1024.f, UW / 1024.f, VH / 1024.f, Ink, BLEND_Translucent, 1.f, false, Degrees, FVector2D(.5f, .5f));
}

void APressureHUD::GaugeLabel(const FString& Label, float X, float Y, float Size, float Width, float Degrees, FLinearColor Ink)
{
	// Advances from export.cjs, in tenths of a pixel at 25 px. Keep native text for non-ASCII bindings.
	static constexpr int32 Advances[] = {
		41, 72, 86, 138, 128, 225, 151, 44, 67, 67, 81, 153, 58, 80, 54, 94, 128, 95, 113,
		103, 123, 102, 116, 110, 116, 116, 54, 54, 144, 147, 144, 114, 218, 153, 136, 118, 148, 128,
		119, 140, 163, 82, 80, 148, 121, 204, 157, 143, 134, 144, 142, 113, 131, 157, 148, 221, 148,
		138, 123, 66, 80, 66, 132, 114, 51, 118, 117, 92, 119, 106, 73, 111, 122, 63, 59, 117,
		61, 179, 124, 119, 119, 116, 86, 95, 79, 123, 108, 166, 112, 108, 101, 78, 56, 78, 146
	};
	float Length = 0.f;
	for (TCHAR Ch : Label)
	{
		if (Ch < 32 || Ch > 126)
		{
			const FVector2D O = GaugeOrigin();
			Text(Label, O.X + S(X), O.Y + S(Y - Size * .5f), S(Size), Ink, 1);
			return;
		}
		Length += Advances[Ch - 32] * .1f + 1.f;
	}
	if (Length <= 0.f) { return; }
	const float SY = Size / 25.f, SX = FMath::Min(SY, Width / Length);
	float Pen = -Length * .5f;
	for (TCHAR Ch : Label)
	{
		const int32 I = Ch - 32;
		const float Advance = Advances[I] * .1f + 1.f;
		if (Ch != ' ')
		{
			const FVector2D D = FVector2D(SX * (Pen + Advance * .5f), 0.f).GetRotated(Degrees);
			GaugeSprite(X + D.X, Y + D.Y, 40.f * SX, 40.f * SY, 256 + I % 19 * 40, I / 19 * 40, 40, 40, Degrees, Ink);
		}
		Pen += Advance;
	}
}

void APressureHUD::DrawGaugeFace(float Pressure, float Dash, int32 MaxDash, float Grapple, float Shoto)
{
	constexpr float Tilt = -2.00535f;
	const FVector2D O = GaugeOrigin();
	auto Point = [&](float X, float Y) { return O + FVector2D(S(X), S(Y)).GetRotated(Tilt); };
	auto Strip = [&](float X, float Y, float W, float H)
	{
		if (W <= 0.f) { return; }
		const FVector2D P = FVector2D(X + W * .5f, Y + H * .5f).GetRotated(Tilt);
		GaugeSprite(P.X, P.Y, W, H, X, 376.f + Y, W, H, Tilt);
	};
	// The lower atlas row is the lit version of the upper row. Crop each well independently.
	GaugeSprite(256.f * FMath::Cos(.035f), -256.f * FMath::Sin(.035f), 512, 80, 0, 256, 512, 80, Tilt);
	const float Value = Pressure / FPressureGauge::Full;
	Strip(76, -27, 400.f * Value, 15);
	Strip(64, 1, 202.f * Dash / MaxDash, 22);
	Strip(281, 4, 107.f * Grapple, 11);
	Strip(403, 4, 99.f * Shoto, 11);
	for (int32 I = 1; I < MaxDash; ++I)
	{
		const float X = 64.f + 195.f * I / MaxDash;
		const FVector2D A = Point(X + 7.f, 1.f), B = Point(X, 23.f);
		DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor::Black, S(2.f));
	}
	if (PressureTrail < Pressure && GaugeStep != 10)
	{
		constexpr float Pitch = 393.f / 14.f;
		for (int32 I = 0; I < 14; ++I)
		{
			const float Start = FMath::Clamp(14.f * PressureTrail / 100.f - I, 0.f, 1.f);
			const float End = FMath::Clamp(14.f * Value - I, 0.f, 1.f);
			if (End <= Start) { continue; }
			const float X = 76.f + Pitch * I;
			const float A = X + Start * (Pitch - 2.f), B = X + End * (Pitch - 2.f);
			Quad(Point(A + 7.f, -27.f), Point(B + 7.f, -27.f), Point(B, -12.f), Point(A, -12.f), FLinearColor(1.f, .94f, .78f));
		}
	}
	GaugeSprite(0, 0, 256, 256, 0, 0, 256, 256, Tilt);
	for (int32 I = 0; I <= 32; ++I)
	{
		const float Angle = FMath::RadiansToDegrees(2.53f + 4.36f * I / 32.f);
		const FVector2D D = FVector2D(1, 0).GetRotated(Angle);
		const float L = I % 4 ? 43.f : 45.f;
		const FVector2D A = Point(-2.f + 40.f * D.X, 40.f * D.Y), B = Point(-2.f + L * D.X, L * D.Y);
		DrawLine(A.X, A.Y, B.X, B.Y, I < 32.f * Value ? FLinearColor(.99f,.037f,.086f) : FLinearColor(.08f,.12f,.19f), S(I % 4 ? 1.6f : 2.4f));
	}
	const float Angle = Tilt + FMath::RadiansToDegrees(2.53f + 4.36f * NeedlePressure / 100.f);
	const FVector2D Needle = FVector2D(38, 0).GetRotated(Angle);
	GaugeSprite(Needle.X - 2, Needle.Y, 20, 12, 948, 310, 20, 12, Angle);
	if (GaugeStep == 10) { GaugeSprite(0, 0, 96, 96, 742, 928, 96, 96, Tilt); }
	const int32 Number = FPressureGauge::Shown(Pressure);
	GaugeSprite(-2, 0, 72, 64, Number % 12 * 72, 416 + Number / 12 * 64, 72, 64, Tilt);
	GaugeLabel(TEXT("PRESSURE"), 153, -56, 25, 152, Tilt);
	const FLinearColor Tone = Pressure >= 90.f ? FLinearColor(1.f,.8f,.44f) : Pressure >= 50.f ? FLinearColor(1.f,.69f,.4f) : FLinearColor(.55f,.78f,.94f);
	GaugeLabel(PressureHUDGauge::State(Pressure, Time - VentTime < .15f), 408, -66, 24, 154, Tilt, Tone);
}
