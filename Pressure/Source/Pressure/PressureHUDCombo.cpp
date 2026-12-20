// PRESSURE - the combo meter, top right: a steel letter that fills with heat, in glass that breaks further with each rank.
// Three canvas batches at rest (glass, loose shards, text) plus the letter; two more while a rank changes.
#include "PressureHUDCombo.h"
#include "PressureHUD.h"
#include "PressureHUDStyle.h"
#include "CanvasItem.h"
#include "Combat/PressureComboComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"

using namespace PressureHUDStyle;
using namespace PressureHUDCombo;

namespace
{
	constexpr float ComboFeedLinger = 3.f; // the feed lingers this long after a combo ends
	constexpr float FinisherHold = 2.f;
	const FLinearColor ComboGold(1.f, .5f, .07f);

	/** Textured quads collected into one draw call. */
	struct FSprites
	{
		TArray<FCanvasUVTri> Tris;

		void Tri(const FVector2D (&P)[3], const FVector2D (&UV)[3], const FLinearColor (&Ink)[3])
		{
			FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
			T.V0_Pos = P[0]; T.V1_Pos = P[1]; T.V2_Pos = P[2];
			T.V0_UV = UV[0]; T.V1_UV = UV[1]; T.V2_UV = UV[2];
			T.V0_Color = Ink[0]; T.V1_Color = Ink[1]; T.V2_Color = Ink[2];
		}
		/** A quad from its top left corner and its two sides. UV: left, top, right, bottom. */
		void Quad(const FVector2D& At, const FVector2D& Right, const FVector2D& Down, const FVector4f& UV, const FLinearColor& Ink)
		{
			const FVector2D A = At, B = At + Right, C = At + Right + Down, D = At + Down;
			const FVector2D Ua(UV.X, UV.Y), Ub(UV.Z, UV.Y), Uc(UV.Z, UV.W), Ud(UV.X, UV.W);
			Tri({ A, B, C }, { Ua, Ub, Uc }, { Ink, Ink, Ink });
			Tri({ A, C, D }, { Ua, Uc, Ud }, { Ink, Ink, Ink });
		}
		void Draw(UCanvas& Canvas, const UTexture2D* Texture)
		{
			if (Tris.Num() == 0 || !Texture || !Texture->GetResource()) { return; }
			FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, Texture->GetResource());
			Item.TriangleList = MoveTemp(Tris);
			Item.BlendMode = SE_BLEND_Translucent;
			Canvas.DrawItem(Item);
		}
		void Draw(UCanvas& Canvas, const UMaterialInstanceDynamic* Material)
		{
			if (Tris.Num() == 0 || !Material) { return; }
			FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, nullptr);
			Item.TriangleList = MoveTemp(Tris);
			Item.MaterialRenderProxy = Material->GetRenderProxy();
			Canvas.DrawItem(Item);
		}
	};

	// ---- T_ComboParts, 1024 x 512: the feed's letters, then the loose pieces
	FVector4f Part(float X, float Y, float W, float H) { return FVector4f(X / 1024.f, Y / 512.f, (X + W) / 1024.f, (Y + H) / 512.f); }

	/** A shard of glass by its centre. Its art is 24 x 48 for a 7.36 x 32 shard. */
	void AddShard(FSprites& Out, const FVector2D& At, float Angle, float W, float H, bool bHot, float Alpha)
	{
		const FVector2D Right(FMath::Cos(Angle), FMath::Sin(Angle)), Down(-Right.Y, Right.X);
		const float SW = 24.f * W / 7.36f, SH = 1.5f * H;
		Out.Quad(At - Right * (.5f * SW) - Down * (.583f * SH), Right * SW, Down * SH, Part(bHot ? 48.f : 0.f, 344.f, 48.f, 96.f), FLinearColor(1.f, 1.f, 1.f, Alpha));
	}
	void AddLine(FSprites& Out, const FVector2D& A, const FVector2D& B, float Width, const FLinearColor& Ink)
	{
		const FVector2D Side = FVector2D(A.Y - B.Y, B.X - A.X).GetSafeNormal() * Width;
		Out.Quad(A - Side * .5f, B - A, Side, Part(252.f, 356.f, 8.f, 8.f), Ink);
	}

	// Advances from export.cjs, in tenths of a pixel at 40 px, for ASCII 32 to 126.
	constexpr int32 ComboFontAdvances[] = {
		65, 115, 138, 221, 205, 360, 241, 71, 108, 108, 130, 245, 93, 128, 87, 150, 205, 153, 181, 166, 196, 163, 186, 176, 185, 186, 87, 87,
		230, 235, 230, 182, 348, 245, 218, 189, 236, 204, 190, 224, 260, 132, 128, 237, 194, 327, 251, 230, 214, 230, 228, 180, 210, 252, 238,
		353, 237, 220, 197, 106, 129, 106, 212, 183, 82, 189, 187, 147, 190, 169, 116, 178, 196, 100, 95, 188, 98, 286, 198, 191, 190, 186, 138,
		152, 126, 196, 172, 266, 179, 173, 162, 124, 89, 124, 234 };

	/** A feed line centred on a point, squeezed to fit Width. Only the first Count letters show, each in its final place. */
	void AddText(FSprites& Out, const FString& Line, const FVector2D& Centre, float Size, float Width, const FLinearColor& Ink, int32 Count = MAX_int32)
	{
		// The sheet holds ASCII only. The feed's one other sign is a middle dot, which the sheet's dash stands in for.
		auto Index = [](TCHAR Ch) { return Ch >= 32 && Ch <= 126 ? Ch - 32 : '-' - 32; };
		const float SY = Size / 40.f, Spacing = 1.6f;
		float Length = 0.f;
		for (TCHAR Ch : Line) { Length += ComboFontAdvances[Index(Ch)] * .1f + Spacing; }
		if (Length <= 0.f) { return; }
		const float SX = FMath::Min(SY, Width / Length);
		float Pen = Centre.X - .5f * Length * SX;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const int32 Cell = Index(Line[i]);
			const float Advance = (ComboFontAdvances[Cell] * .1f + Spacing) * SX;
			if (Line[i] != ' ' && i < Count)
			{
				Out.Quad(FVector2D(Pen + .5f * Advance - 32.f * SX, Centre.Y - 28.f * SY), FVector2D(64.f * SX, 0.f), FVector2D(0.f, 56.f * SY),
					Part(Cell % 16 * 64.f, Cell / 16 * 56.f, 64.f, 56.f), Ink);
			}
			Pen += Advance;
		}
	}
}

void APressureHUD::LoadComboArt()
{
	ComboWords = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/Combo/T_ComboWords.T_ComboWords"));
	ComboParts = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/Combo/T_ComboParts.T_ComboParts"));
	ComboPanels.Reset();
	for (int32 i = 0; i < Ranks; ++i)
	{
		ComboPanels.Add(LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pressure/UI/Combo/T_ComboGlass%d.T_ComboGlass%d"), i, i)));
	}
	if (UMaterial* Steel = LoadObject<UMaterial>(nullptr, TEXT("/Game/Pressure/UI/Combo/M_ComboLetter.M_ComboLetter")))
	{
		ComboFace = UMaterialInstanceDynamic::Create(Steel, this);
		ComboBroken = UMaterialInstanceDynamic::Create(Steel, this);
	}
	if (UMaterial* Cracks = LoadObject<UMaterial>(nullptr, TEXT("/Game/Pressure/UI/Combo/M_ComboGlass.M_ComboGlass")))
	{
		ComboGlass = UMaterialInstanceDynamic::Create(Cracks, this);
	}
}

void APressureHUD::NoteRank(int32 Rank)
{
	if (Rank == ComboChange.New)
	{
		return;
	}
	ComboChange.Old = bComboShown ? ComboChange.New : -1;
	ComboChange.New = Rank;
	ComboChange.Age = 0.f;
	// The old letter breaks at the height it had; going up it had just filled.
	BrokenBar = ComboChange.Up() ? 1.f : ShownCharge;
	BrokenFill = Fill(BrokenBar, ShownLeft);
	if (ComboChange.Old >= 0) { ComboChips = Cut(ComboChange.Old); }
	ComboShards = Shards(Rank);
	ShownCharge = 0.f;
}

void APressureHUD::DrawComboMeter(const FVector2D& Center, bool bAlwaysShow)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character || !Canvas || !Canvas->Canvas)
	{
		bComboShown = false;
		return;
	}
	const FPressureComboNet& Combo = Character->GetCombo()->Get();
	const bool bBoost = Character->GetCombo()->IsBoostCarried();
	const bool bFinisher = !FinisherText.IsEmpty() && Time - FinisherTime < FinisherHold;
	const bool bActive = Combo.Rank > 0 || Combo.bTree || Combo.Bar > 0.f;
	if (!bAlwaysShow && !bFinisher && !bBoost && !bActive && Feed.Num() == 0)
	{
		bComboShown = false;
		return;
	}
	const bool bCalm = UPressureGameUserSettings::Get()->bReduceMotion;
	const float Dt = GetWorld()->IsPaused() ? 0.f : GetWorld()->GetDeltaSeconds();
	const int32 Rank = FMath::Clamp<int32>(Combo.Rank, 0, Ranks - 1);
	const bool bHeadStart = Combo.HeadStart > 0.f;

	// Drain smoothly between the server's updates, and jump back up when time is added. New charge pours in quickly.
	const float Left = Combo.bTree ? Combo.TimeLeft / FPressureRules::ComboTime : bHeadStart ? Combo.HeadStart / FPressureRules::HeadStartTime : 1.f;
	const float Target = FMath::Clamp(Left, 0.f, 1.f);
	ShownLeft = Target > ShownLeft ? Target : FMath::FInterpTo(ShownLeft, Target, Dt, 12.f);
	ShownCharge = bCalm ? Combo.Bar : FMath::FInterpTo(ShownCharge, Combo.Bar, Dt, 14.f);

	// A finished combo stays up with its feed, then the whole meter fades.
	const float Fade = bActive || bFinisher || bBoost || bAlwaysShow || !bFeedEnded ? 1.f : FMath::Clamp((ComboFeedLinger - (Time - FeedEndTime)) / .6f, 0.f, 1.f);
	const FVector2D Origin(Canvas->ClipX - S(FromRight), S(FromTop));
	const float Unit = S(MeterScale);
	auto At = [&](const FVector2f& P) { return Origin + FVector2D(P) * Unit; };
	const FLinearColor White(1.f, 1.f, 1.f, Fade);
	const FChange& Change = ComboChange;
	const bool bMoving = !bCalm && Change.Running();
	const int32 Shown = VisibleRank(Change, bCalm);
	const float Arrived = Change.Up() ? Change.Age - Arrive : 10.f;
	// Slow loops, one turn in ten seconds at A and eight from S. Below A the meter rests.
	const float Phase = bCalm || Rank < 3 ? 0.f : Time * 2.f * PI / (Rank == 3 ? 10.f : 8.f);

	// ---- the glass behind the letter, and the shards hanging in front of it
	if (Shown >= 0 && ComboGlass && ComboPanels.IsValidIndex(Shown) && ComboPanels[Shown])
	{
		if (ShownPanel != Shown)
		{
			ComboGlass->SetTextureParameterValue(TEXT("Panel"), ComboPanels[Shown]);
			ShownPanel = Shown;
		}
		ComboGlass->SetScalarParameterValue(TEXT("Flash"), bCalm ? 0.f : Flash(Change));
		ComboGlass->SetScalarParameterValue(TEXT("Pulse"), !bCalm && Shown == 3 ? 260.f * FMath::Frac(Time / 10.f) - 50.f : -999.f);
		ComboGlass->SetScalarParameterValue(TEXT("Phase"), Phase);
		ComboGlass->SetScalarParameterValue(TEXT("Wobble"), !bCalm && Shown >= 4 ? .5f : 0.f);
		const float K = Letter(Shown).GlassScale * (1.f + (bCalm ? 0.f : Kick(Change)));
		FSprites Panel;
		Panel.Quad(At(FVector2f(-420.f, -360.f) * K), FVector2D(840.f * K * Unit, 0.f), FVector2D(0.f, 720.f * K * Unit), FVector4f(0.f, 0.f, 1.f, 1.f), White);
		Panel.Draw(*Canvas, ComboGlass);
	}
	if (Shown == Rank && ComboShards.Num() > 0)
	{
		FSprites Loose;
		const float K = Letter(Rank).GlassScale;
		const float In = bCalm ? 0.f : 1.f - FMath::Clamp(Arrived / .36f, 0.f, 1.f); // they arrive with the letter
		const float Drift = bCalm ? 0.f : Rank >= 4 ? 2.8f : Rank == 2 ? 1.2f : 0.f;
		for (const FShard& Q : ComboShards)
		{
			const float Spin = Phase * Q.Speed + Q.Phase;
			const float R = Q.Radius * (1.f - .57f * In * In * In) + Drift * FMath::Sin(Spin);
			const float Turn = Q.Turn + 3.f * In + (Rank >= 4 ? (.16f + .045f * (Rank - 4)) * FMath::Sin(Spin) : 0.f);
			const float Wide = Rank >= 4 ? .85f + .23f * FMath::Cos(Spin + .5f) : 1.f;
			AddShard(Loose, At(FVector2f(FMath::Cos(Q.Angle), FMath::Sin(Q.Angle)) * (R * K)), Turn, Q.W * Wide * K * Unit, Q.H * K * Unit, Rank == 3, Fade);
		}
		Loose.Draw(*Canvas, ComboParts);
	}

	// ---- the letters. Steel holds the rank; the heat inside is its charge, and sinks as the time runs out.
	auto Heat = [&](UMaterialInstanceDynamic& Face, int32 Which, float Level, float Bar)
	{
		Face.SetScalarParameterValue(TEXT("Fill"), Level);
		Face.SetScalarParameterValue(TEXT("Bar"), Bar);
		Face.SetScalarParameterValue(TEXT("Hot"), Which >= 4 ? 1.f : 0.f);
		Face.SetScalarParameterValue(TEXT("Phase"), Phase);
	};
	if (ComboFace)
	{
		const FLetter& L = Letter(Rank);
		const float K = bCalm ? 1.f : LetterScale(Change);
		float Glint = -9999.f;
		if (!bCalm && Rank >= 3 && !Change.Running())
		{
			// A flash of light crosses the steel every ten seconds at A, and every four from S.
			const float Cross = Rank == 3 ? FMath::Fmod(Time, 10.f) / 1.8f : FMath::Fmod(Time, 4.f) / 1.55f;
			if (Cross < 1.f) { Glint = L.U + Cross * (L.CellW + 280.f) - 60.f; }
		}
		Heat(*ComboFace, Rank, Fill(ShownCharge, ShownLeft), ShownCharge);
		ComboFace->SetScalarParameterValue(TEXT("Glint"), Glint);
		ComboFace->SetScalarParameterValue(TEXT("Dim"), bCalm ? 0.f : .8f * (1.f - Push(Change)));
		FSprites Face;
		Face.Quad(At(FVector2f(L.X, L.Y) * K), FVector2D(L.W * K * Unit, 0.f), FVector2D(0.f, L.H * K * Unit),
			FVector4f(L.U / 2048.f, L.V / 1024.f, (L.U + L.CellW) / 2048.f, (L.V + 512.f) / 1024.f), FLinearColor(1.f, 1.f, 1.f, Fade * LetterAlpha(Change, bCalm)));
		Face.Draw(*Canvas, ComboFace);
	}

	FSprites Front; // everything from the parts sheet that sits over the letter
	if (Rank >= 4 && (bCalm || Arrived > .084f))
	{
		const FLetter& L = Letter(Rank);
		const FVector2D Half(64.f / 1.25f * Unit, 64.f / 1.25f * Unit);
		const FVector2D Tips[] = { At(FVector2f(L.RX - 4.f, -89.f)), At(FVector2f(5.f - L.RX, 84.f)) };
		for (int32 i = 0; i < 2; ++i)
		{
			const float K = i ? .77f : 1.f;
			Front.Quad(Tips[i] - Half * K, FVector2D(2.f * K * Half.X, 0.f), FVector2D(0.f, 2.f * K * Half.Y), Part(96.f, 344.f, 128.f, 128.f), HudWithAlpha(White, .74f * Fade));
		}
	}

	// ---- the rank's title
	if (Shown >= 0 && ComboWords)
	{
		const float CellW = Shown > 4 ? 512.f : 256.f; // half the sheet's pixels: it is drawn at twice this size
		const float U = Shown < 4 && Shown % 2 ? .5f : 0.f, V = (Shown < 4 ? Shown / 2 : Shown - 2) * 200.f / 1024.f;
		DrawTexture(ComboWords, Origin.X - CellW * .5f * Unit, Origin.Y + ((Shown < 5 ? 129.f : 118.f) - 50.f) * Unit, CellW * Unit, 100.f * Unit,
			U, V, CellW * 2.f / 1024.f, 200.f / 1024.f, White, BLEND_Translucent);
	}

	// ---- under it: the finisher's name, then what you have landed, newest on top
	float RowY = 186.f;
	if (bFinisher || (Rank == 3 && Combo.bTree))
	{
		// At A the finisher spells itself out as the bar fills; at S it lands, in gold.
		const FString Word = bFinisher ? FinisherText : FString(FPressureRules::UltimateWord(Combo.Element, Combo.Shape));
		const int32 Count = bFinisher || bCalm ? Word.Len() : 1 + FMath::FloorToInt(Combo.Bar * Word.Len());
		const float Age = Time - FinisherTime;
		const float Pop = bFinisher && !bCalm ? 1.f + .45f * FMath::Square(FMath::Clamp(1.f - Age / .25f, 0.f, 1.f)) : 1.f;
		const float Alpha = bFinisher ? FMath::Clamp((FinisherHold - Age) / .4f, 0.f, 1.f) : 1.f;
		AddText(Front, Word, At(FVector2f(0.f, RowY)), 27.f * Pop * Unit, 302.f * Unit, HudWithAlpha(ComboGold, Fade * Alpha), Count);
		RowY += 34.f;
	}
	auto Row = [&](const FFeedLine& Line, float Position, float Extra, float OutAlpha)
	{
		const float Down = FMath::Clamp(Position / (FeedRows - 1), 0.f, 1.f);
		const float Pop = bCalm || OutAlpha < 1.f ? 1.f : 1.f + .2f * FMath::Clamp(1.f - (Time - Line.Time) / .18f, 0.f, 1.f);
		AddText(Front, Line.Count > 1 ? FString::Printf(TEXT("%s X%d"), *Line.Name, Line.Count) : Line.Name, At(FVector2f(0.f, RowY + Position * 31.f + Extra)),
			(24.f - 4.f * Down) * Pop * Unit, 302.f * Unit, HudWithAlpha(Line.bTrick ? FLinearColor(1.f, .62f, .25f) : FLinearColor::White, Fade * OutAlpha * (1.f - .75f * Down)));
	};
	for (int32 i = 0; i < Feed.Num(); ++i)
	{
		Row(Feed[i], static_cast<float>(i), 0.f, 1.f);
	}
	constexpr float SlideOutTime = .3f;
	for (int32 i = FeedOut.Num() - 1; i >= 0; --i)
	{
		const float Age = Time - FeedOut[i].OutTime;
		if (Age >= SlideOutTime)
		{
			FeedOut.RemoveAt(i);
			continue;
		}
		Row(FeedOut[i], static_cast<float>(FeedRows - 1), bCalm ? 0.f : Age / SlideOutTime * 21.f, 1.f - Age / SlideOutTime);
	}
	Front.Draw(*Canvas, ComboParts);

	// ---- the old letter, in front of it all: it cracks, then the new one drives it apart
	if (Change.Old >= 0 && ComboBroken && Change.Age < (bCalm ? CalmFade : ChangeTime))
	{
		const FLetter& L = Letter(Change.Old);
		const FBurst B = bCalm ? FBurst() : Burst(Change);
		const float Alpha = Fade * (bCalm ? 1.f - Change.Age / CalmFade : B.Alpha);
		Heat(*ComboBroken, Change.Old, BrokenFill, BrokenBar);
		ComboBroken->SetScalarParameterValue(TEXT("Edge"), bCalm ? 0.f : B.Elapsed > 0.f ? 1.f : B.Seams);
		FSprites Pieces;
		Pieces.Tris.Reserve(ComboChips.Num());
		// The corners' colours tell M_ComboLetter where the seams are.
		const FLinearColor Corners[3] = { FLinearColor(1.f, 0.f, 0.f, Alpha), FLinearColor(0.f, 1.f, 0.f, Alpha), FLinearColor(0.f, 0.f, 0.f, Alpha) };
		for (const FChip& Chip : ComboChips)
		{
			FVector2D P[3], UV[3];
			for (int32 i = 0; i < 3; ++i)
			{
				P[i] = At(bCalm ? Chip.P[i] : Fly(Chip, i, Change.New, B));
				// The grid is a little larger than the letter's cell; its neighbours in the sheet must not show.
				UV[i].X = FMath::Clamp(L.U + (Chip.P[i].X - L.X) / L.W * L.CellW, L.U + 1.f, L.U + L.CellW - 1.f) / 2048.f;
				UV[i].Y = FMath::Clamp(L.V + (Chip.P[i].Y - L.Y) / L.H * 512.f, L.V + 1.f, L.V + 511.f) / 1024.f;
			}
			Pieces.Tri(P, UV, Corners);
		}
		Pieces.Draw(*Canvas, ComboBroken);

		if (bMoving && B.Elapsed > 0.f)
		{
			FSprites Glints;
			const float Radius = Letter(Change.New).Radius * B.Force;
			if (Change.Up() && B.Elapsed < .06f)
			{
				// A ring of light and short rays for the moment of impact.
				const float R = Radius * .646f * (.22f + .88f * B.Elapsed / .06f);
				const FLinearColor Ink(.6f, .92f, 1.f, Fade * (1.f - B.Elapsed / .06f));
				constexpr int32 Sides = 40;
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = 2.f * PI * i / Sides, A1 = 2.f * PI * (i + 1) / Sides;
					AddLine(Glints, At(FVector2f(FMath::Cos(A0), FMath::Sin(A0)) * R), At(FVector2f(FMath::Cos(A1), FMath::Sin(A1)) * R), 2.f * Unit, Ink);
				}
				const int32 Rays = 9 + 2 * Change.Old;
				for (int32 i = 0; i < Rays; ++i)
				{
					const FVector2f Dir(FMath::Cos(2.f * PI * (i + .21f) / Rays), FMath::Sin(2.f * PI * (i + .21f) / Rays));
					AddLine(Glints, At(Dir * (.77f * R)), At(Dir * (1.14f * R)), 1.4f * Unit, Ink);
				}
			}
			// Slivers of glass in opposite pairs, so the burst stays balanced around the centre.
			FRandomStream Rand(631);
			const int32 Count = FMath::RoundToInt((14.f + 6.f * Change.New) * (.8f + .054f * Change.New));
			for (int32 i = 0; i < Count; ++i)
			{
				const float Angle = PI * (i + .4f + .3f * (Rand.FRand() - .5f)) / Count;
				const float Speed = (i % 3 + .2f + .6f * Rand.FRand()) / 3.f;
				const float Flight = 1.f - FMath::Pow(1.f - B.Life, 2.5f + Speed * 4.1f + Change.New * .24f);
				const float R = Radius * (.123f + .53f * Flight * (1.12f + .48f * Speed));
				const float Length = (5.f + 19.f * FMath::Square(Rand.FRand())) * .69f;
				const float Spin = (Rand.FRand() - .5f) * (2.f + B.Travel * 5.f + B.Life * 5.f);
				for (float Side : { -1.f, 1.f })
				{
					const FVector2f Where = FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * (Side * R);
					if (Speed > .56f && B.Elapsed < .115f)
					{
						AddLine(Glints, At(Where * (1.f - .18f * (1.f - B.Elapsed / .115f))), At(Where), 1.2f * Unit, FLinearColor(.58f, .91f, 1.f, .68f * Alpha));
					}
					AddShard(Glints, At(Where), Angle + Spin, Length * .23f * Unit, Length * Unit, false, Alpha);
				}
			}
			Glints.Draw(*Canvas, ComboParts);
		}
	}
	bComboShown = true;

	const TCHAR* Reward = bBoost ? TEXT("BOOST CARRIED: +150 ON NEXT S") : bHeadStart ? TEXT("BONUS POINTS ON NEXT LANDED ATTACK") : TEXT("");
	Text(Reward, Canvas->ClipX * .5f, Canvas->ClipY * .5f + S(70.f), S(16.f), FLinearColor(1.f, .82f, .1f), 1);
}
