// PRESSURE - the combat HUD: combo meter, weapon slots and the pressure gauge, enemy bar, parry prompt, homing brackets,
// finisher warning and the earned-weapon choice. Every word goes through Text/BigText (PressureTech).

#include "PressureHUD.h"
#include "PressureHUDStyle.h"
#include "CanvasTypes.h"
#include "Camera/CameraComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressurePlayerState.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PressureCameraManager.h"
#include "PressureShake.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureMovementComponent.h"
#include "Sound/SoundBase.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureProjectile.h"
#include "Weapons/PressureTarget.h"

using namespace PressureHUDStyle;

namespace
{
	constexpr float IncomingCueRange = 750.f; // about 0.9 s out at the slowed speed
	constexpr float FeedAfterCombo = 3.f; // the feed lingers this long after a combo ends
	constexpr int32 FeedRows = 7;
	constexpr float FinisherHold = 2.f;
	constexpr float ShatterTime = 0.25f;
	constexpr float EnemyRange = 2500.f;
	constexpr float MeterTilt = 11.f;    // degrees, rising to the right: word, underline bar and feed share it (Quinn 2026-12-12)
	constexpr float TrailHold = 1.0f;    // pressure just added stays marked this long
	constexpr float TrailCatchUp = 43.f; // then the mark closes by this many points per second
	constexpr float HitStep = 0.15f;     // a rise this big is a hit (half a point of damage)
	constexpr float VentStep = 5.f;      // a drop this big is a vent; draining falls far less between two updates
	const FLinearColor TrailColor(1.f, 0.62f, 0.3f, 0.95f); // hot: the part a hit just added

	const TCHAR* RankWord(int32 Rank)
	{
		static const TCHAR* Words[] = { TEXT("DENTED"), TEXT("CRACKING"), TEXT("BURSTING"), TEXT("ABLAZE"), TEXT("SUPERHEATED") };
		return Words[FMath::Clamp(Rank, 0, 4)];
	}
	FLinearColor TierColor(int32 Tier)
	{
		return Tier >= 6 ? HudPurple : Tier == 2 ? HudHeatOrange : HudCyan;
	}
	bool Calm()
	{
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		return Settings && Settings->bReduceMotion;
	}
	FString KeyName(FName Action)
	{
		const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
		FString Name = Settings ? Settings->GetKey(Action).GetDisplayName(false).ToString().ToUpper() : FString();
		Name.RemoveFromStart(TEXT("LEFT ")); // "LEFT SHIFT" reads as [SHIFT]
		return Name;
	}
	/** The player's key for weapon slot i (0-based), so prompts and the slot boxes follow rebinds. */
	FString SlotKey(int32 i)
	{
		static const FName Names[] = { UPressureGameUserSettings::ActionWeapon1, UPressureGameUserSettings::ActionWeapon2, UPressureGameUserSettings::ActionWeapon3,
			UPressureGameUserSettings::ActionWeapon4, UPressureGameUserSettings::ActionWeapon5, UPressureGameUserSettings::ActionWeapon6, UPressureGameUserSettings::ActionWeapon7 };
		return i >= 0 && i < UE_ARRAY_COUNT(Names) ? KeyName(Names[i]) : FString::FromInt(i + 1);
	}
	FVector MiddleOf(const AActor* Who)
	{
		return Who->GetActorLocation() + FVector(0.f, 0.f, Who->IsA<APressureTarget>() ? 100.f : 0.f);
	}
}

// ======================================================================== events

void APressureHUD::ShowHitMarker(bool bKill)
{
	HitMarkerTime = Time;
	bHitMarkerKill = bKill;
	PlayCombatSound(bKill ? TEXT("Combat/S_Kill") : TEXT("Combat/S_HitMarker"));
	if (bKill) { PlayCombatSound(TEXT("Weapons/S_Gore"), 0.9f); } // gore is always on
}

// The trail of a melee blade: it comes strictly off the weapon, ribbon by ribbon, from where the blade's base and tip have been.
void APressureHUD::DrawBladeTrail(const FVector2D& Center)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character || !Character->GetArsenal() || !Character->GetFirstPersonCameraComponent() || !GetWorld())
	{
		return;
	}
	const TArray<UPressureArsenalComponent::FBladeSample>& Trail = Character->GetArsenal()->GetBladeTrail();
	if (Trail.Num() < 2)
	{
		return;
	}
	const EPressureWeapon W = Character->GetArsenal()->GetTrailWeapon();
	const FLinearColor Color = W == EPressureWeapon::ChainWhip ? FLinearColor(1.f, 0.62f, 0.08f) : // the kusarigama's trail is all gold
		 W == EPressureWeapon::Greatsword ? HudRed : W == EPressureWeapon::Axe ? HudCyan : HudParryGreen;
	const float Life = W == EPressureWeapon::Greatsword ? 0.5f : 0.35f;
	const float Now = GetWorld()->GetTimeSeconds();
	const float Focal = Canvas->ClipX * 0.5f / FMath::Tan(FMath::DegreesToRadians(Character->GetFirstPersonCameraComponent()->FirstPersonFieldOfView * 0.5f));
	auto Project = [&](const FVector& P, FVector2D& Out)
	{
		if (P.X < 20.f) { return false; }
		Out = Center + FVector2D(P.Y, -P.Z) / P.X * Focal;
		return true;
	};
	// Three passes: a wide faint ghost, the coloured body, and a white-hot edge along the tip.
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		for (int32 i = 0; i + 1 < Trail.Num(); ++i)
		{
			const auto& A = Trail[i];
			const auto& B = Trail[i + 1];
			const float Age = FMath::Clamp((Now - 0.5f * (A.Time + B.Time)) / Life, 0.f, 1.f);
			const float Alpha = FMath::Square(1.f - Age);
			if (Alpha <= 0.01f) { continue; }
			const float Grow = Pass == 0 ? 0.45f : 0.f; // the ghost reaches past the blade on both sides
			FVector2D P0, P1, P2, P3;
			const FVector DA = (A.Tip - A.Base) * Grow, DB = (B.Tip - B.Base) * Grow;
			if (!Project(A.Base - DA, P0) || !Project(A.Tip + DA, P1) || !Project(B.Tip + DB, P2) || !Project(B.Base - DB, P3))
			{
				continue;
			}
			if (Pass == 2)
			{
				if (W == EPressureWeapon::ChainWhip) { continue; } // the kusarigama's trail is all gold
				DrawLine(P1.X, P1.Y, P2.X, P2.Y, HudWithAlpha(HudWhite, Alpha), FMath::Max(2.f, S(5.f)));
			}
			else
			{
				Quad(P0, P1, P2, P3, HudWithAlpha(Pass == 0 ? (W == EPressureWeapon::ChainWhip ? FLinearColor(1.f, 0.62f, 0.08f) : HudRed) : Color, Alpha * (Pass == 0 ? (W == EPressureWeapon::ChainWhip ? 0.25f : 0.35f) : 0.9f)));
			}
		}
	}
}

void APressureHUD::PlayCombatSound(const TCHAR* Name, float Volume)
{
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/")) + Name)))
	{
		UGameplayStatics::PlaySound2D(this, Sound, Volume);
	}
}

void APressureHUD::AddFeed(const FString& Label, int32 Count, bool bTrick)
{
	if (bFeedEnded)
	{
		Feed.Reset();
		FeedOut.Reset();
		bFeedEnded = false;
	}
	FFeedLine Line{ Label, 0, Time, bTrick };
	const int32 At = Feed.IndexOfByPredicate([&Label](const FFeedLine& Other) { return Other.Name == Label; });
	if (At != INDEX_NONE)
	{
		Line.Count = Feed[At].Count;
		Line.bTrick |= Feed[At].bTrick;
		Feed.RemoveAt(At);
	}
	Line.Count += Count;
	Feed.Insert(Line, 0);
	while (Feed.Num() > FeedRows)
	{
		FFeedLine Gone = Feed.Pop();
		Gone.OutTime = Time;
		FeedOut.Add(Gone);
	}
}

void APressureHUD::SetMomentum(int32 Past, bool bEnded)
{
	const FString Label = FString::Printf(TEXT("MOMENTUM (+%d)"), Past);
	const int32 At = bFeedEnded ? INDEX_NONE : Feed.IndexOfByPredicate([](const FFeedLine& L) { return L.Name.StartsWith(TEXT("MOMENTUM")) && L.Count == 0; });
	if (At == INDEX_NONE)
	{
		if (!bEnded) { AddFeed(Label, 0, true); } // Count 0 marks it live
		return;
	}
	FFeedLine& Line = Feed[At];
	Line.Name = bEnded ? Label + TEXT(" ·  RACKED UP") : Label;
	Line.Count = bEnded ? 1 : 0; // 1 = finished, no longer updated
	if (bEnded) { Line.Time = Time; } // pops once more as it locks
}

void APressureHUD::ShowFinisher(const FString& Word, bool bShatter, const FPressureRules::FFinisherSound& Sound)
{
	FinisherText = Word;
	FinisherTime = Time;
	bFinisherShatter = bShatter;
	bFeedEnded = true;
	FeedEndTime = Time;
	// The finisher sound is layered from the choices that made the word (theme + shape + effect), or one of the special words'.
	// A weak finisher has none of those and stays silent: the combo-failed sound covers it.
	const TArray<FString> Names = FPressureRules::FinisherSoundNames(Sound);
	for (const FString& Name : Names)
	{
		if (USoundBase* Layer = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/")) + Name)))
		{
			UGameplayStatics::PlaySound2D(this, Layer);
		}
	}
}

void APressureHUD::ShowWarning(const FString& Word, float Seconds)
{
	WarningWord = Word;
	WarningEnd = Time + Seconds;
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/S_GrappleFire")))
	{
		UGameplayStatics::PlaySound2D(this, Sound, 1.f, 0.45f); // shortcut: reused sound, give ultimates their own
	}
}

void APressureHUD::UpdateCombat(float DeltaTime)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character)
	{
		LastPressure = -1.f;
		return;
	}
	const FPressureComboNet& Combo = Character->GetCombo()->Get();
	if (Combo.Rank > ShownRank)
	{
		RankUpTime = Time;
		OldRank = ShownRank;
		static const TCHAR* RankSounds[] = { TEXT(""), TEXT("S_RankUp_C"), TEXT("S_RankUp_B"), TEXT("S_RankUp_A"), TEXT("") }; // S: the finisher sound covers it
		const float Duck = Character->GetArsenal() && Character->GetArsenal()->SecondsSincePerfectCue() < 0.35f ? 0.5f : 1.f; // under a perfect parry
		const TCHAR* RankSound = RankSounds[FMath::Clamp<int32>(Combo.Rank, 0, 4)];
		if (*RankSound)
		{
			USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(FString(TEXT("/Game/Pressure/Audio/")) + RankSound));
			UGameplayStatics::PlaySound2D(this, Sound, Duck);
		}
	}
	ShownRank = Combo.Rank;
	const bool bActive = Combo.Rank > 0 || Combo.bTree;
	if (bWasInCombo && !bActive && !bFeedEnded)
	{
		bFeedEnded = true;
		FeedEndTime = Time;
	}
	bWasInCombo = bActive;
	if (bFeedEnded && Time - FeedEndTime > FeedAfterCombo)
	{
		Feed.Reset();
		FeedOut.Reset();
	}

	// A beep as each enemy shot closes in. One that turns away and comes back (a rally) beeps again.
	TArray<TWeakObjectPtr<APressureProjectile>> Incoming;
	bool bNewShot = false;
	for (APressureProjectile* It : FrameProjectiles)
	{
		if (!Character->IsDead() && It->CanBeParriedBy(Character) && It->SecondsToHit(Character) < 100.f
			&& FVector::Dist(It->GetActorLocation(), Character->GetActorLocation()) <= IncomingCueRange)
		{
			bNewShot |= !CuedShots.Contains(TWeakObjectPtr<APressureProjectile>(It));
			Incoming.Add(TWeakObjectPtr<APressureProjectile>(It));
		}
	}
	CuedShots = MoveTemp(Incoming);
	if (bNewShot && Time >= NextCueTime)
	{
		NextCueTime = Time + 0.35f; // let the riff finish: a nail burst is one warning, not five
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/S_Incoming")))
		{
			UGameplayStatics::PlaySound2D(this, Sound);
		}
	}

	const float Pressure = Character->GetPressure();
	if (LastPressure >= 0.f && Pressure > LastPressure + HitStep)
	{
		DamageFlashTime = Time;
		APressureCameraManager::ShakePawn(Character, FPressureShakeRules::HurtTrauma(FPressureGauge::ToDamage(Pressure - LastPressure))); // getting hit jolts your view
	}
	else if (LastPressure >= 0.f && Pressure < LastPressure - VentStep)
	{
		VentFrom = LastPressure;
		VentTime = Time;
	}
	// The trail holds for a moment after a hit, then climbs up to the real gauge.
	if (Pressure <= PressureTrail || PressureTrail < 0.f)
	{
		PressureTrail = Pressure;
	}
	else if (Time - DamageFlashTime > TrailHold)
	{
		PressureTrail = FMath::Min(Pressure, PressureTrail + DeltaTime * TrailCatchUp);
	}
	LastPressure = Pressure;
}

// ======================================================================== combo meter (top right)

void APressureHUD::Letters(const FString& Word, float CentreX, float CentreY, float Size, const FLinearColor& Color, int32 Count, float Scatter)
{
	// One letter at a time, so a word can be spelled out or thrown apart. Positions are those of the whole word.
	const float Left = CentreX - Measure(Word, Size, true).X * 0.5f;
	for (int32 i = 0; i < FMath::Min(Count, Word.Len()); ++i)
	{
		const float Offset = Measure(Word.Left(i), Size, true).X;
		const FVector2D Fly = Scatter > 0.f
			? FVector2D((i - Word.Len() * 0.5f) * S(30.f) * Scatter, (FMath::Sin(i * 12.9f) * S(50.f) + S(90.f) * Scatter) * Scatter)
			: FVector2D::ZeroVector;
		BigText(Word.Mid(i, 1), Left + Offset + Fly.X, CentreY + Fly.Y, Size, Color, 0, 1.f, S(3.f));
	}
}

void APressureHUD::DrawMeterOrnament(float X, float BarY, float W, float H, float FillW, float Live, const FLinearColor& Color, int32 Rank, bool bCalm)
{
	// Detail on and around the bar (colours follow the rank): a glossy fill with a sweeping glint, a hot leading edge, flame
	// wisps and rising embers off the fill, two scrolling vines along the top, feathered wings and studs at the ends, and a
	// fine double frame. Reduce motion keeps all of it but holds it still.
	const float T = bCalm ? 0.f : Time;
	const float Power = 0.4f + 0.15f * Rank;
	const FLinearColor Bright = FMath::Lerp(Color, HudWhite, 0.55f);
	auto Line = [&](const FVector2D& A, const FVector2D& B, const FLinearColor& Ink, float Thick) { DrawLine(A.X, A.Y, B.X, B.Y, Ink, Thick); };

	if (FillW > S(2.f))
	{
		// Gloss: a light band on top, a shade on the bottom.
		DrawRect(HudWithAlpha(HudWhite, 0.32f), X, BarY, FillW, H * 0.28f);
		DrawRect(HudWithAlpha(FLinearColor::Black, 0.28f), X, BarY + H * 0.72f, FillW, H * 0.28f);
		// A glint sliding across, slanted, clipped to the fill.
		const float Pos = X + FMath::Fmod(T * W * 0.45f, W * 1.5f) - W * 0.2f;
		for (int32 Row = 0; Row < 4; ++Row)
		{
			const float RowY = BarY + H * (Row + 0.5f) / 4.f;
			const float X0 = FMath::Clamp(Pos + Row * S(3.f), X, X + FillW);
			const float X1 = FMath::Clamp(Pos + Row * S(3.f) + S(22.f), X, X + FillW);
			if (X1 > X0)
			{
				Line(FVector2D(X0, RowY), FVector2D(X1, RowY), HudWithAlpha(HudWhite, 0.55f), H / 4.f);
			}
		}
		// Hot leading edge and a glow above the fill.
		DrawRect(HudWithAlpha(Bright, 0.95f), X + FillW - S(2.f), BarY - S(2.f), S(3.f), H + S(4.f));
		for (int32 Layer = 0; Layer < 3; ++Layer)
		{
			DrawRect(HudWithAlpha(Color, 0.12f * Power / (Layer + 1)), X, BarY - S(3.f) * (Layer + 1), FillW, S(3.f));
		}
		// Flame wisps off the top of the fill, taller at higher ranks.
		for (float Wx = X + S(4.f); Wx < X + FillW - S(3.f); Wx += S(9.f))
		{
			const float Flick = 0.5f + 0.5f * FMath::Sin(T * 7.f + Wx * 0.37f);
			const float Tall = S(4.f + 12.f * Power) * Flick;
			const float Lean = FMath::Sin(T * 4.f + Wx * 0.21f) * S(3.f);
			Line(FVector2D(Wx, BarY), FVector2D(Wx + Lean, BarY - Tall), HudWithAlpha(Bright, 0.3f + 0.3f * Flick), S(1.6f));
		}
		// Embers drifting up.
		const int32 Embers = 3 + 3 * Rank;
		for (int32 i = 0; i < Embers; ++i)
		{
			const float Phase = FMath::Frac(T * 0.55f + i * 0.137f);
			const float Ex = X + FillW * FMath::Frac(i * 0.618f + 0.13f);
			const float Ey = BarY - S(4.f) - Phase * S(30.f);
			DrawRect(HudWithAlpha(Bright, 1.f - Phase), Ex + FMath::Sin(T * 2.f + i) * S(3.f), Ey, S(2.f), S(2.f));
		}
	}

	// Two vines scrolling along the top edge, crossing each other.
	for (int32 Vine = 0; Vine < 2; ++Vine)
	{
		FVector2D Prev(X, BarY - S(10.f));
		for (float Vx = X + S(6.f); Vx <= X + W; Vx += S(6.f))
		{
			const float Wave = FMath::Sin((Vx - X) * 0.055f + T * 1.4f + Vine * PI);
			const FVector2D Next(Vx, BarY - S(11.f) - S(4.f) * Wave);
			Line(Prev, Next, HudWithAlpha(Vx <= X + Live ? Color : HudDim, 0.55f), S(1.4f));
			Prev = Next;
		}
	}
	// Small curls where the vines cross.
	for (float Cx = X + S(28.f); Cx < X + W - S(20.f); Cx += S(57.f))
	{
		Diamond(FVector2D(Cx, BarY - S(11.f)), S(3.5f), HudWithAlpha(Bright, 0.8f), HudWithAlpha(FLinearColor::Black, 0.6f));
	}

	// Wings at both ends: four feathers fanning out, flapping a little.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FVector2D Root(Side < 0 ? X - S(5.f) : X + W + S(5.f), BarY + H * 0.5f);
		const float Flap = 1.f + 0.08f * FMath::Sin(T * 3.f);
		for (int32 Feather = 0; Feather < 4; ++Feather)
		{
			const float Reach = S(16.f + 7.f * Feather) * Flap;
			const float Rise = S(-6.f - 9.f * Feather) * Flap;
			const FVector2D Tip(Root.X + Side * Reach, Root.Y + Rise);
			Line(Root, Tip, HudWithAlpha(Bright, 0.85f - 0.15f * Feather), S(2.2f - 0.3f * Feather));
			Line(Root, FVector2D(Tip.X, Root.Y - Rise * 0.35f), HudWithAlpha(Color, 0.5f - 0.1f * Feather), S(1.6f)); // the lower edge
		}
		Diamond(Root, S(6.f), Bright, HudWithAlpha(FLinearColor::Black, 0.7f));
	}

	// A fine double frame and studs on the corners.
	const FLinearColor Edge = HudWithAlpha(Bright, 0.7f);
	Frame(X - S(4.f), BarY - S(4.f), W + S(8.f), H + S(8.f), HudWithAlpha(Color, 0.55f), S(1.5f));
	Frame(X - S(2.f), BarY - S(2.f), W + S(4.f), H + S(4.f), Edge, S(1.f));
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		Diamond(FVector2D(X - S(4.f) + (Corner & 1) * (W + S(8.f)), BarY - S(4.f) + (Corner >> 1) * (H + S(8.f))), S(3.f), Bright, HudWithAlpha(FLinearColor::Black, 0.7f));
	}
}

void APressureHUD::DrawBrushStrokes(float TitleX, float TitleY, float W, int32 Rank, bool bCalm)
{
	// Painted look from plain polygons: each stroke is three bristle bands of ragged, tapered quads. Rows of the table are
	// ordered by the rank that unlocks them. The "boil" re-rolls the ragged edges ~10x a second, like hand-drawn animation.
	struct FStroke { float Cx, Cy, Len, Thick, Angle; int32 MinRank; int32 Ink; }; // Ink: 0 base red, 1 rank accent, 2 dark, 3 hot core
	static const FStroke Strokes[8] = {
		{ 0.00f,   4.f, 0.90f, 16.f,  -4.f, 1, 2 },
		{ 0.10f, -10.f, 0.80f, 22.f,  -9.f, 1, 0 },
		{ -0.05f, 8.f, 1.00f, 30.f, -14.f, 2, 1 },
		{ 0.20f, -22.f, 0.60f, 14.f, -20.f, 2, 0 },
		{ 0.00f,   0.f, 1.15f, 40.f, -10.f, 3, 1 },
		{ -0.30f, 26.f, 0.70f, 18.f,  -6.f, 3, 0 },
		{ 0.10f,  -4.f, 1.30f, 50.f, -12.f, 4, 3 },
		{ -0.15f, 16.f, 0.90f, 22.f,  -3.f, 4, 0 } };
	const float Fresh = FMath::Clamp(ShownLeft / 0.4f, 0.f, 1.f);
	const int32 Boil = bCalm ? 0 : FMath::FloorToInt(Time * 10.f) % 4;
	const float Dt = GetWorld()->GetDeltaSeconds();
	for (int32 i = 0; i < 8; ++i)
	{
		const FStroke& St = Strokes[i];
		const float Target = Rank >= St.MinRank ? 0.35f + 0.65f * Fresh : 0.f;
		StrokeShown[i] = bCalm ? Target : FMath::FInterpTo(StrokeShown[i], Target, Dt, 3.f);
		const float Shown = StrokeShown[i];
		if (Shown < 0.02f)
		{
			continue;
		}
		const FLinearColor Accent = HudRankColor(Rank);
		const FLinearColor Ink = St.Ink == 0 ? HudRed : St.Ink == 1 ? Accent : St.Ink == 2 ? HudBlood : FMath::Lerp(Accent, HudWhite, 0.5f);
		const float Rad = FMath::DegreesToRadians(St.Angle);
		const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
		const FVector2D Nor(-Dir.Y, Dir.X);
		const FVector2D Mid(TitleX + St.Cx * W, TitleY + S(St.Cy));
		const float Len = St.Len * W * Shown;
		constexpr int32 Segs = 10;
		for (int32 Band = 0; Band < 3; ++Band)
		{
			const float Fray = 1.f - 0.4f * (1.f - Fresh) * (0.5f + 0.5f * FMath::Sin(Band * 5.1f + i)); // dry bristles run short
			const float BandLen = Len * Fray * (0.88f + 0.12f * FMath::Sin(Band * 3.7f + i * 2.3f + Boil));
			const float V0 = (Band / 3.f - 0.5f) * 2.f + 0.03f;
			const float V1 = ((Band + 1) / 3.f - 0.5f) * 2.f - 0.03f;
			const FLinearColor Col = HudWithAlpha(Ink, (St.Ink == 2 ? 0.55f : 0.32f) * Shown * (0.75f + 0.25f * Band / 2.f));
			for (int32 k = 0; k < Segs; ++k)
			{
				const float T0 = static_cast<float>(k) / Segs, T1 = static_cast<float>(k + 1) / Segs;
				auto Profile = [&](float T, float V)
				{
					const float Taper = FMath::Pow(FMath::Sin(PI * FMath::Clamp(T, 0.f, 1.f)), 0.6f);
					const float Rag = 0.8f + 0.2f * FMath::Sin(T * 23.f + Band * 4.1f + i * 1.9f + Boil * 1.7f);
					return Mid + Dir * ((T - 0.5f) * BandLen) + Nor * (V * 0.5f * S(St.Thick) * Taper * Rag);
				};
				Quad(Profile(T0, V0), Profile(T1, V0), Profile(T1, V1), Profile(T0, V1), Col);
			}
		}
		if (St.Thick >= 22.f) // a drip or two off the lower edge
		{
			for (int32 d = 0; d < 2; ++d)
			{
				const float T = 0.3f + 0.35f * d + 0.03f * Boil;
				const FVector2D Root = Mid + Dir * ((T - 0.5f) * Len) + Nor * (0.4f * S(St.Thick));
				Quad(Root, Root + FVector2D(S(3.f), 0.f), Root + FVector2D(S(2.f), S(8.f + 6.f * d) * Shown), Root + FVector2D(S(0.5f), S(8.f + 6.f * d) * Shown), HudWithAlpha(HudBlood, 0.7f * Shown));
			}
		}
	}
}

void APressureHUD::DrawComboMeter(const FVector2D& Center, bool bAlwaysShow)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character || !Canvas || !Canvas->Canvas)
	{
		return;
	}
	TGuardValue<float> SlantGuard(TextSlant, 0.2f);
	const FPressureComboNet& Combo = Character->GetCombo()->Get();
	const bool bBoost = Character->GetCombo()->IsBoostCarried();
	const bool bFinisher = !FinisherText.IsEmpty() && Time - FinisherTime < FinisherHold;
	if (!bAlwaysShow && !bFinisher && !bBoost && Combo.Rank == 0 && !Combo.bTree && Combo.Bar <= 0.f && Feed.Num() == 0)
	{
		FMemory::Memzero(StrokeShown);
		TitlePlateShown = 0.f;
		return;
	}

	const float W = S(360.f);
	const float X = Canvas->ClipX - S(64.f) - W;
	const float Y = S(70.f);
	const FVector Pivot(X + W * 0.5f, Y + S(90.f), 0.f);
	Canvas->Canvas->PushRelativeTransform(FTranslationMatrix(-Pivot) * FRotationMatrix(FRotator(0.f, -MeterTilt, 0.f)) * FTranslationMatrix(Pivot));

	const bool bCalm = Calm();
	const int32 Rank = Combo.Rank;
	const FLinearColor Color = HudRankColor(Rank);
	const FLinearColor RestInks[] = { Color, FLinearColor(0.95f, 0.08f, 0.06f), HudRed, FLinearColor(1.f, 0.8f, 0.92f), FLinearColor(1.f, 0.5f, 0.08f) }; // the word after the first letter
	const FLinearColor RestInk = RestInks[FMath::Clamp(Rank, 0, 4)];
	const FLinearColor FirstInk = Rank == 0 ? Color : HudRankColor(2); // D: no colour at all (Quinn 2026-12-12) // every rank word starts with the violet letter of the painted BURSTING (Quinn 2026-12-12)
	const float TitleX = X + W * 0.5f;
	const float TitleY = Y + S(40.f);
	// The brush mass behind the title, cut from the mockup: bigger and denser as the rank climbs.
	{
		if (!HudGoldArt) { HudGoldArt = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudTitle.T_HudTitle")); }
		const float PlateAlpha[] = { 0.f, 0.5f, 0.7f, 0.85f, 1.f }; // nothing at D; grows in and out rather than popping
		TitlePlateShown = bCalm ? PlateAlpha[FMath::Clamp(Rank, 0, 4)] : FMath::FInterpTo(TitlePlateShown, PlateAlpha[FMath::Clamp(Rank, 0, 4)], GetWorld()->GetDeltaSeconds(), 1.4f);
		if (HudGoldArt && TitlePlateShown > 0.02f)
		{
			const float K2 = S(670.f) * (0.8f + 0.2f * TitlePlateShown) / 582.f;
			const float PlateRight = FMath::Max(Canvas->ClipX - S(244.f) + 212.f * K2, Canvas->ClipX + S(6.f)); // the title sits 212 px left of the plate edge, 100 px down
			DrawTexture(HudGoldArt, PlateRight - 582.f * K2, FMath::Min(TitleY - 100.f * K2, 0.f), 582.f * K2, 250.f * K2, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, TitlePlateShown * 0.8f), BLEND_Translucent);
		}
	}
	DrawBrushStrokes(TitleX, TitleY, W, Rank, bCalm);
	const FVector2D Shake = FVector2D::ZeroVector; // no HUD shake (Quinn 2026-12-12)

	// The word leans a little more than the meter, like the painted lettering (Quinn 2026-12-12).
	Canvas->Canvas->PushRelativeTransform(FTranslationMatrix(-FVector(TitleX, TitleY, 0.f)) * FRotationMatrix(FRotator(0.f, 0.f, 0.f)) * FTranslationMatrix(FVector(TitleX, TitleY, 0.f)));
	BrushLevel = FMath::Min(Rank, 3); // every word in the title block is set in the brush weight of its rank: more aggressive from D to A
	// Every title word is laid out like the painted BURSTING (its art box: 390 x 184, centred on the title, 6 px up): a huge first
	// letter filling the box's height, the rest about half as tall, tucked against it and rising to the right (Quinn 2026-12-12).
	auto CellFor = [](float Cap) { return Cap * 256.f / 170.f; }; // painted cell height for a cap height (T_HudPaint: 170 px caps in 256 px cells)
	auto Burst = [&](const FString& First, const FString& Rest, int32 Count, float Drop, float Grow, const FLinearColor& FInk, const FLinearColor& RInk, float Tilt, float Slam)
	{
		const float BoxL = TitleX + Shake.X - S(195.f) * Slam, BoxT = TitleY + Shake.Y - S(104.f) * Slam;
		const float CapF = S(132.f) * Slam;
		const float FirstTop = BoxT + S(18.f) * Slam - CellFor(CapF) * 44.f / 256.f;
		const float RestLeft = BoxL + Measure(First, CellFor(CapF) / 1.05f, true).X * 0.86f;
		float CapR = S(50.f) * Slam * Grow;
		const float Avail = BoxL + S(400.f) * Slam - RestLeft;
		const float RestWide = Measure(Rest, CellFor(CapR) / 1.05f, true).X;
		if (RestWide > Avail) { CapR *= Avail / RestWide; }
		const FVector Foot(RestLeft, BoxT + S(122.f) * Slam, 0.f); // the rest's baseline where it meets the big letter
		if (Drop < 1.f) // S: the first letter falls away
		{
			Text(First, BoxL + S(20.f) * Drop, FirstTop + S(260.f) * Drop * Drop, CellFor(CapF) / 1.05f, HudWithAlpha(FInk, FInk.A * (1.f - Drop)), 0);
		}
		Canvas->Canvas->PushRelativeTransform(FTranslationMatrix(-Foot) * FRotationMatrix(FRotator(0.f, -9.f - Tilt, 0.f)) * FTranslationMatrix(Foot));
		Text(Rest.Left(Count), Foot.X, Foot.Y - CapR - CellFor(CapR) * 44.f / 256.f, CellFor(CapR) / 1.05f, RInk, 0);
		Canvas->Canvas->PopTransform();
	};
	const bool bSWord = bFinisher || (Rank >= 4 && Combo.bTree);
	bSWordShown = bSWord;
	if (bSWord)
	{
		// S: the word built at A is the base; the S word is its upgrade (the finisher's name). The A falls away, the word slams in
		// 8% bigger and 3 degrees steeper, in gold (Quinn 2026-12-12).
		const FString AWord = FPressureRules::UltimateWord(Combo.Element, Combo.Shape);
		const FString SWord = !FinisherText.IsEmpty() && (bFinisher || FinisherTime >= RankUpTime - 0.5f) ? FinisherText : AWord;
		const float SAge = Time - (bFinisher ? FinisherTime : RankUpTime);
		const float Fade = Rank >= 4 ? 1.f : FMath::Clamp((FinisherHold - (Time - FinisherTime)) / 0.4f, 0.f, 1.f);
		const float Drop = bCalm ? 1.f : FMath::Clamp(SAge / 0.6f, 0.f, 1.f);
		const float Slam = bCalm ? 1.f : 1.f + 0.45f * FMath::Square(FMath::Clamp(1.f - SAge / 0.25f, 0.f, 1.f));
		const FLinearColor Gold = HudWithAlpha(bFinisherShatter ? HudLabel : HudRankColor(4), Fade);
		Burst(TEXT("A"), SWord, SWord.Len(), Drop, 1.08f, HudWithAlpha(HudRankColor(2), Fade), Gold, 3.f, Slam);
	}
	else if (Rank == 3 && Combo.bTree)
	{
		// A: a big violet A, and the finisher's base word spells itself out beside it as the A bar fills.
		BuiltWord = FPressureRules::UltimateWord(Combo.Element, Combo.Shape);
		const int32 Count = bCalm ? BuiltWord.Len() : 1 + FMath::FloorToInt(Combo.Bar * BuiltWord.Len());
		Burst(TEXT("A"), BuiltWord, Count, 0.f, 1.f, FirstInk, RestInk, 0.f, 1.f);
	}
	else
	{
		const FString Word = RankWord(Rank);
		const FString Rest = Word.RightChop(1);
		const FString First = Word.Left(1);
		const float Age = Time - RankUpTime;
		const bool bSlam = !bCalm && Age >= 0.f && Age < ShatterTime;
		if (bSlam)
		{
			const FString Old = RankWord(OldRank);
			Letters(Old, TitleX, TitleY, S(56.f), HudWithAlpha(HudRankColor(OldRank), 1.f - Age / ShatterTime), Old.Len(), Age / ShatterTime);
		}
		const float Slam = bSlam ? 1.f + (0.3f + 0.15f * Rank) * FMath::Square(1.f - Age / ShatterTime) : 1.f;
		if (Rank == 2 && !HudWordB) { HudWordB = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudWordB.T_HudWordB")); }
		if (Rank == 2 && HudWordB && HudWordB->GetResource())
		{
			// B: the user's painted BURSTING (violet B, red drips), drawn as art instead of a font.
			const float WordW = FMath::Min(W * 1.1f, S(390.f)) * Slam;
			const float WordH = WordW * 375.f / 795.f;
			DrawTexture(HudWordB, TitleX + Shake.X - WordW * 0.5f, TitleY + Shake.Y - S(6.f) - WordH * 0.5f, WordW, WordH, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		}
		else
		{
			Burst(First, Rest, Rest.Len(), 0.f, 1.f, FirstInk, RestInk, 0.f, Slam);
		}
	}

	Canvas->Canvas->PopTransform();
	BrushLevel = -1;

	// ---- one bar: the rank charge fills it, and the time (or head start) left burns it away from the right edge
	const float BarY = TitleY + S(46.f); // fixed at every rank: an underline right under the word // a thin line along the word's lower edge, where the mockup's yellow mark runs (Quinn 2026-12-12)
	const float BarH = S(12.f); // twice as thick (Quinn 2026-12-12)
	const bool bHeadStart = Combo.HeadStart > 0.f;
	const bool bTimed = Combo.bTree || bHeadStart;
	const float Target = !bTimed ? 1.f : FMath::Clamp(Combo.bTree ? Combo.TimeLeft / FPressureRules::ComboTime : Combo.HeadStart / FPressureRules::HeadStartTime, 0.f, 1.f);
	// Drain smoothly between the server's updates, and jump back up when time is added.
	ShownLeft = Target > ShownLeft ? Target : FMath::FInterpTo(ShownLeft, Target, GetWorld()->GetDeltaSeconds(), 12.f);
	// No separate line: the charge itself drains as the time runs down, and goes red when it is nearly out.
	const FLinearColor BarColor = bHeadStart ? HudCyan : bTimed && ShownLeft < 0.3f ? FMath::Lerp(HudRed, Color, ShownLeft / 0.3f) : Color;
	if (Rank < 4) // the bar is gone at S: the rank is full, nothing left to charge
	{
	// The underline is the charge meter (Quinn 2026-12-12): from below the first letter to the end of the title area, never off screen.
	// Fill = how much of the next rank is charged; the thin white line along its bottom = time left before it drops.
	// It lies along the red slash under the painted BURSTING (art x 270..790, y 300..215) and leans 8 degrees more than the title (Quinn 2026-12-12).
	const float BarX = TitleX - S(63.f), BarW = S(250.f);
	Canvas->Canvas->PushRelativeTransform(FTranslationMatrix(-FVector(BarX, BarY, 0.f)) * FRotationMatrix(FRotator(0.f, -8.f, 0.f)) * FTranslationMatrix(FVector(BarX, BarY, 0.f)));
	const float Rim = FMath::Max(1.f, S(1.5f));
	const float Charge = FMath::Clamp(Combo.Bar, 0.f, 1.f);
	const float FillW = BarW * Charge;
	if (!HudBarStroke) { HudBarStroke = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudBarStroke.T_HudBarStroke")); }
	if (HudBarStroke && HudBarStroke->GetResource())
	{
		// The stroke's body is rows 18..78 of 96: draw it so that body covers the bar, the rough edges spill past it.
		const float SH = BarH * 96.f / 60.f * 1.25f, SY = BarY + BarH * 0.5f - SH * 0.5f;
		DrawTexture(HudBarStroke, BarX - S(6.f), SY - S(1.f), BarW + S(12.f), SH + S(2.f), 0.f, 0.f, 1.f, 1.f, HudWithAlpha(FLinearColor(0.03f, 0.f, 0.f), 0.9f), BLEND_Translucent);
		if (FillW > 1.f) { DrawTexture(HudBarStroke, BarX, SY, FillW, SH, 0.f, 0.f, Charge, 1.f, BarColor, BLEND_Translucent); }
	}
	else
	{
		DrawRect(HudWithAlpha(FLinearColor(0.03f, 0.f, 0.f), 0.85f), BarX - Rim, BarY - Rim, BarW + 2.f * Rim, BarH + 2.f * Rim);
		DrawRect(BarColor, BarX, BarY, FillW, BarH);
	}
		if (bTimed) { DrawRect(HudWithAlpha(HudWhite, 0.85f), BarX, BarY + BarH - Rim, BarW * ShownLeft, Rim); }
	Canvas->Canvas->PopTransform();
	}
	FString Reward;
	if (bBoost)
	{
		Reward = TEXT("BOOST CARRIED: +150 ON NEXT S");
	}
	else if (bHeadStart)
	{
		Reward = TEXT("BONUS POINTS ON NEXT LANDED ATTACK");
	}
	ComboReward = Reward; // drawn below the crosshair, after the tilt is undone (Quinn 2026-12-12)

	// ---- the feed, newest on top
	const float Fade = bFeedEnded ? FMath::Clamp((FeedAfterCombo - (Time - FeedEndTime)) / 0.6f, 0.f, 1.f) : 1.f;
	// Rows fade and shrink toward the bottom of the list, and one that falls off slides down and fades out.
	auto DrawRow = [&](const FFeedLine& Line, float Position, float Extra, float OutAlpha)
	{
		const float Down = FMath::Clamp(Position / (FeedRows - 1), 0.f, 1.f);
		const float Alpha = Fade * OutAlpha * (1.f - 0.85f * Down);
		const float Size = S(24.f) * (1.f - 0.25f * Down);
		TGuardValue<int32> Painted(BrushLevel, 2); // the feed words in the painted BURSTING letters too (Quinn 2026-12-12)
		const float Pop = bCalm || OutAlpha < 1.f ? 1.f : 1.f + 0.2f * FMath::Clamp(1.f - (Time - Line.Time) / 0.18f, 0.f, 1.f);
		const float RowY = BarY + S(40.f) + Position * S(30.f) + Extra; // right below the underline, on the same tilt
		// A fresh line shudders as it lands.
		const float Fresh = bCalm || OutAlpha < 1.f ? 0.f : FMath::Clamp(1.f - (Time - Line.Time) / 0.25f, 0.f, 1.f);
		const float JX = 0.f * Fresh; // no HUD shake
		const FLinearColor Ink = HudWithAlpha(Line.bTrick ? HudHeatOrange : HudWhite, Alpha);
		const FString Row = Line.Count > 1 ? FString::Printf(TEXT("%s (X%d)"), *Line.Name, Line.Count) : Line.Name;
		BigText(Row, X + W + JX, RowY, Size, Ink, 2, Pop, S(2.f));
		if (Line.bTrick) // a symbol as well as the colour
		{
			Diamond(FVector2D(X + W - Measure(Row, Size, true).X * Pop - S(14.f), RowY), S(7.f), Ink, HudWithAlpha(HudWhite, Alpha));
		}
	};
	const bool bFeedHidden = bSWordShown; // S: the builder words vanish at once (Quinn 2026-12-12)
	for (int32 i = 0; i < Feed.Num() && !bFeedHidden; ++i)
	{
		DrawRow(Feed[i], static_cast<float>(i), 0.f, 1.f);
	}
	constexpr float SlideOutTime = 0.3f;
	for (int32 i = FeedOut.Num() - 1; i >= 0 && !bFeedHidden; --i)
	{
		const float Age = Time - FeedOut[i].OutTime;
		if (Age >= SlideOutTime)
		{
			FeedOut.RemoveAt(i);
			continue;
		}
		DrawRow(FeedOut[i], static_cast<float>(FeedRows - 1), bCalm ? 0.f : Age / SlideOutTime * S(26.f), 1.f - Age / SlideOutTime);
	}
	Canvas->Canvas->PopTransform();
	Text(ComboReward, Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + S(70.f), S(16.f), FLinearColor(1.f, 0.82f, 0.1f), 1);
}

// ======================================================================== around the crosshair and the world

void APressureHUD::DrawCombatOverlay(const FVector2D& Center)
{
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character)
	{
		return;
	}
	if (Character->IsDead())
	{
		DrawPickChoice(Center);
		return;
	}
	const UPressureArsenalComponent* Arsenal = Character->GetArsenal();
	const FPressureComboNet& Combo = Character->GetCombo()->Get();
	using S_ = UPressureGameUserSettings;

	DrawBladeTrail(Center);
	DrawHomingBrackets(*Character);
	DrawDashHoming(*Character);
	DrawEnemyBar(*Character);

	// What the combo suggests next (x1.5 points), right of the crosshair: one line per weapon group, only for weapons you
	// carry that are usable now, with the word that group leads to (the A word at B, the S word at A). 60% smaller (Quinn 2026-12-13).
	if (Combo.bTree)
	{
		using R_ = FPressureRules;
		const float Size = S(11.5f);
		float Y = Center.Y - S(12.f);
		struct FGroup { TArray<FString> Keys; EPressureWeapon Rep = EPressureWeapon::Count; };
		FGroup Groups[4];
		auto Add = [&](const FString& Key, EPressureWeapon W)
		{
			if (W < EPressureWeapon::Count && (Combo.Lit & R_::Bit(W)))
			{
				FGroup& G = Groups[R_::SGroup(W)];
				G.Keys.Add(Key);
				if (G.Rep == EPressureWeapon::Count) { G.Rep = W; }
			}
		};
		for (int32 i = 0; i < FPressureArsenalRules::NumSlots; ++i) { Add(SlotKey(i), Arsenal->GetSlot(i)); }
		auto WordFor = [&](int32 Group, EPressureWeapon Rep) -> FString
		{
			if (Combo.Rank == 2) { const TCHAR* P = R_::ParentWord(Combo.Element, Rep); return P ? FString(P) : FString(); }
			if (Combo.Rank == 3) { const TCHAR* T = R_::TreeWord(Combo.Element, Combo.Shape, Rep); return T ? FString(T) : FString(); }
			return FString();
		};
		auto Line = [&](const FString& Keys, const TCHAR* Name, int32 Group, EPressureWeapon Rep, const FLinearColor& Ink)
		{
			const FString Word = WordFor(Group, Rep);
			Text(Word.IsEmpty() ? FString::Printf(TEXT("[%s] %s"), *Keys, Name) : FString::Printf(TEXT("[%s] %s (%s)"), *Keys, Name, *Word), Center.X + S(90.f), Y, Size, Ink);
			Y += S(15.f);
		};
		const TCHAR* Names[] = { TEXT("BASIC"), TEXT("INTERMEDIATE"), TEXT("ADVANCED") };
		for (int32 g = 0; g < 3; ++g)
		{
			if (Groups[g].Keys.Num() > 0) { Line(FString::Join(Groups[g].Keys, TEXT(",")), Names[g], g, Groups[g].Rep, TierColor(g == 0 ? 1 : g == 1 ? 2 : 6)); }
		}
		const bool bShoto = Arsenal->GetShotoArmed() > 0.f; // only while it can be used: after a parry, smack or coin (Quinn 2026-12-13)
		const UPressureMovementComponent* GrMove = Character->GetPressureMovement();
		const bool bGrappleReady = GrMove && GrMove->GetGrappleCooldownRemaining() <= 0.f && !GrMove->IsGrappling();
		const bool bGrapple = bGrappleReady && (Combo.Lit & R_::Bit(EPressureWeapon::Grapple)) != 0; // gone while it recharges
		if (bShoto)
		{
			Line(KeyName(S_::ActionMelee), TEXT("SHOTO"), 3, EPressureWeapon::Shoto, FLinearColor(1.f, 0.82f, 0.1f));
		}
		if (bGrapple)
		{
			Line(KeyName(S_::ActionGrapple), TEXT("GRAPPLE"), 3, EPressureWeapon::Grapple, HudPurple);
		}
		// After a grapple the way on is a dash, if one is ready.
		if (GrMove && !bGrappleReady && GrMove->GetDashCharges() >= 1.f)
		{
			Text(FString::Printf(TEXT("[%s] Dash"), *KeyName(S_::ActionDash)), Center.X + S(90.f), Y, Size, HudGold);
		}
	}

	// At C from movement alone, only a weapon hit carries the combo on.
	static float HitPromptSince = -1.f; // the prompt goes after 5 s
	if (!(Combo.Rank == 1 && !Combo.bTree)) { HitPromptSince = -1.f; }
	else if (HitPromptSince < 0.f) { HitPromptSince = Time; }
	if (Combo.Rank == 1 && !Combo.bTree && Time - HitPromptSince < 5.f)
	{
		TGuardValue<int32> Painted(BrushLevel, 2); // the same lettering as the combo meter's words
		const float Pulse = Calm() ? 1.f : 0.65f + 0.35f * FMath::Sin(Time * 2.f * PI * 2.f);
		Text(TEXT("HIT AN ENEMY TO CONTINUE THE COMBO"), Center.X, Center.Y + S(95.f), S(20.f), HudWithAlpha(HudWhite, Pulse), 1, true);
	}

	// A wall run is possible: steer along the wall. Shows on the wall's side, the bar fills as you close in.
	bool bWallRight = false;
	float WallClose = 0.f;
	if (const UPressureMovementComponent* Move = Character->GetPressureMovement(); Move && Move->CouldWallRunSoon(bWallRight, WallClose))
	{
		const bool bAbout = WallClose > 0.8f;
		const FLinearColor Ink = bAbout ? HudWhite : HudCyan;
		const float WX = Center.X + (bWallRight ? S(110.f) : -S(110.f));
		Text(bWallRight ? TEXT("WALL RUN  >") : TEXT("<  WALL RUN"), WX, Center.Y - S(10.f), S(bAbout ? 26.f : 20.f), Ink, bWallRight ? 0 : 2, true);
		DrawRect(Ink, bWallRight ? WX : WX - S(120.f), Center.Y + S(22.f), S(120.f) * WallClose, S(5.f));
	}

	// What V would do, left of and below the crosshair.
	const float PromptX = Center.X - S(90.f);
	const float PromptY = Center.Y + S(50.f);
	float Seconds = 0.f;
	if (Arsenal->FindParryable(Seconds))
	{
		const bool bNow = Seconds <= FPressureRules::PerfectParry;
		Text(FString::Printf(TEXT("[%s]  %s"), *KeyName(S_::ActionMelee), bNow ? TEXT("NOW!") : TEXT("PARRY")),
			PromptX, PromptY, S(bNow ? 30.f : 22.f), bNow ? HudWhite : HudHeatOrange, 2, true);
		DrawRect(HudHeatOrange, PromptX - S(120.f), PromptY + S(36.f), S(120.f) * FMath::Clamp(Seconds / FPressureRules::ParryPrompt, 0.f, 1.f), S(5.f));
	}
	else if (Arsenal->FindSmackable())
	{
		Text(FString::Printf(TEXT("[%s]  SMACK THE AXE"), *KeyName(S_::ActionMelee)), PromptX, PromptY, S(22.f), HudHeatOrange, 2, true);
	}
	if (const float Super = Arsenal->GetSuperJumpLeft(); Super > 0.f)
	{
		Text(FString::Printf(TEXT("SUPER JUMP (%s)"), *KeyName(S_::ActionJump)), PromptX, PromptY + S(50.f), S(26.f), HudWhite, 2, true);
		DrawRect(HudWhite, PromptX - S(150.f), PromptY + S(86.f), S(150.f) * FMath::Clamp(Super / 0.9f, 0.f, 1.f), S(5.f));
	}
	const float Coin = Arsenal->GetCoinHover();
	if (Coin > 0.f)
	{
		const FVector2D At(Canvas->ClipX * 0.33f, Center.Y);
		Diamond(At, S(22.f), HudGold, HudWhite);
		DrawRect(HudGold, At.X - S(30.f), At.Y + S(30.f), S(60.f) * FMath::Min(Coin, 1.f), S(4.f));
		Text(FString::Printf(TEXT("[FIRE] SHOOT   [%s] SPLIT"), *KeyName(S_::ActionMelee)), At.X, At.Y + S(40.f), S(15.f), HudWhite, 1);
	}

	// An ultimate is coming for you.
	if (Time < WarningEnd)
	{
		const float Pulse = Calm() ? 1.f : 0.7f + 0.3f * FMath::Sin(Time * 2.f * PI * 3.f);
		Frame(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, HudWithAlpha(HudRed, Pulse), S(14.f));
		Text(WarningWord + TEXT("  INCOMING"), Center.X, Center.Y - S(190.f), S(52.f), HudWithAlpha(HudRed, Pulse), 1, true);
		Text(FString::Printf(TEXT("[%s]  DASH TO ESCAPE"), *KeyName(S_::ActionDash)), Center.X, Center.Y - S(122.f), S(24.f), HudWhite, 1, true);
	}
}

void APressureHUD::DrawHomingBrackets(const APressureCharacter& Me)
{
	for (APressureProjectile* It : FrameProjectiles)
	{
		const AActor* Target = It->GetHomingTarget();
		FVector Eye;
		FRotator Look;
		GetOwningPlayerController()->GetPlayerViewPoint(Eye, Look);
		if (It->GetSource() != &Me || !Target || !PressureCombat::IsAlive(Target) || !SightCached(Target, Eye)
			|| FVector::DotProduct(MiddleOf(Target) - Eye, Look.Vector()) <= 0.f)
		{
			continue;
		}
		const FVector P = Project(MiddleOf(Target), false);
		// Tightens as the shot closes.
		const float Gap = S(26.f) + (Calm() ? S(12.f) : S(50.f) * FMath::Clamp(FVector::Dist(It->GetActorLocation(), MiddleOf(Target)) / 2000.f, 0.f, 1.f));
		const float L = S(22.f);
		const float T = FMath::Max(2.f, S(4.f));
		DrawRect(HudHeatOrange, P.X - L * 0.5f, P.Y - Gap - T, L, T);
		DrawRect(HudHeatOrange, P.X - L * 0.5f, P.Y + Gap, L, T);
		DrawRect(HudHeatOrange, P.X - Gap - T, P.Y - L * 0.5f, T, L);
		DrawRect(HudHeatOrange, P.X + Gap, P.Y - L * 0.5f, T, L);
	}
}

void APressureHUD::DrawDashHoming(const APressureCharacter& Me)
{
	const UPressureMovementComponent* Move = Me.GetPressureMovement();
	if (!Move || !GetWorld() || !GetOwningPlayerController())
	{
		return;
	}
	// On after a grapple bounce off an enemy or a greatsword super jump; off once you dash or use a weapon. The brackets fade in and out.
	const bool bActive = Move->HomingActive();
	HomingFade = FMath::FInterpConstantTo(HomingFade, bActive ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), bActive ? 8.f : 4.f);
	if (HomingFade <= 0.f)
	{
		HomingLast = nullptr;
		return;
	}
	FVector Eye;
	FRotator Look;
	GetOwningPlayerController()->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	AActor* Best = bActive ? PressureCombat::AimedEnemy(&Me, Eye, Dir, Move->HomingDegrees, Move->DashAssistRange) : HomingLast.Get();
	if (bActive)
	{
		HomingLast = Best;
	}
	// A hexagon drawn as the middle of each edge, like the brackets around targets in the reference.
	auto Bracket = [&](const AActor* Who, float Alpha, bool bBest)
	{
		const FVector Mid = MiddleOf(Who);
		const float Dist = FVector::Dist(Eye, Mid);
		if (FVector::DotProduct(Mid - Eye, Dir) <= 0.f || Dist < 1.f)
		{
			return;
		}
		const FVector P = Project(Mid, false);
		float R = FMath::Clamp(S(2600.f) / Dist * 0.5f, S(18.f), S(54.f));
		if (bBest && !Calm()) { R *= 1.f + 0.07f * FMath::Sin(Time * 9.f); }
		const FLinearColor Ink = HudWithAlpha(bBest ? FLinearColor(1.f, 0.95f, 0.85f) : FLinearColor(0.9f, 0.8f, 0.7f), Alpha);
		FVector2D V[6];
		for (int32 k = 0; k < 6; ++k)
		{
			const float Angle = FMath::DegreesToRadians(60.f * k);
			V[k] = FVector2D(P.X + R * FMath::Cos(Angle), P.Y + R * FMath::Sin(Angle));
		}
		for (int32 k = 0; k < 6; ++k)
		{
			const FVector2D A = FMath::Lerp(V[k], V[(k + 1) % 6], 0.22f), B = FMath::Lerp(V[k], V[(k + 1) % 6], 0.78f);
			DrawLine(A.X, A.Y, B.X, B.Y, HudWithAlpha(Ink, 0.25f * Alpha), FMath::Max(4.f, S(5.f)));
			DrawLine(A.X, A.Y, B.X, B.Y, Ink, FMath::Max(1.5f, S(bBest ? 2.5f : 1.5f)));
		}
		if (bBest)
		{
			// Three quick pulses in the last second before it expires.
			const float Left = Move->HomingRemaining();
			const float Beat = Left < 1.f ? FMath::Pow(FMath::Abs(FMath::Sin(Left * UE_PI * 3.f)), 2.f) : 0.f;
			Text(TEXT("DASH"), P.X, P.Y + R + S(6.f), S(11.f + 5.f * Beat), HudWithAlpha(HudParryGreen, Alpha * (0.7f + 0.3f * Beat)), 1);
		}
	};
	if (bActive)
	{
		const float MinDot = FMath::Cos(FMath::DegreesToRadians(Move->HomingDegrees));
		auto Consider = [&](AActor* Who)
		{
			const FVector To = MiddleOf(Who) - Eye;
			if (Who != Best && FVector::DotProduct(To.GetSafeNormal(), Dir) > MinDot && To.Size() <= Move->DashAssistRange
				&& PressureCombat::IsAlive(Who) && PressureCombat::IsEnemy(&Me, Who) && SightCached(Who, Eye))
			{
				Bracket(Who, 0.45f * HomingFade, false);
			}
		};
		for (APressureCharacter* It : FrameCharacters) { Consider(It); }
		for (APressureTarget* It : FrameTargets) { Consider(It); }
	}
	if (Best && PressureCombat::IsAlive(Best))
	{
		Bracket(Best, HomingFade, true);
	}
}

void APressureHUD::DrawEnemyBar(const APressureCharacter& Me)
{
	FVector Eye;
	FRotator Look;
	GetOwningPlayerController()->GetPlayerViewPoint(Eye, Look);
	auto Visible = [&](const AActor* Who)
	{
		return Who && PressureCombat::IsAlive(Who) && PressureCombat::IsEnemy(&Me, Who) && FVector::Dist(Who->GetActorLocation(), Eye) <= EnemyRange
			&& FVector::DotProduct(MiddleOf(Who) - Eye, Look.Vector()) > 0.f && SightCached(Who, Eye);
	};
	const AActor* Shown = nullptr;
	for (APressureProjectile* It : FrameProjectiles)
	{
		if (!Shown && It->GetSource() == &Me && Visible(It->GetHomingTarget()))
		{
			Shown = It->GetHomingTarget();
		}
	}
	if (!Shown)
	{
		float Best = 0.5f; // within 60 degrees of the crosshair
		auto Consider = [&](const AActor* Who)
		{
			const float Dot = FVector::DotProduct((MiddleOf(Who) - Eye).GetSafeNormal(), Look.Vector());
			if (Dot > Best && Visible(Who))
			{
				Shown = Who;
				Best = Dot;
			}
		};
		for (APressureCharacter* It : FrameCharacters) { Consider(It); }
		for (APressureTarget* It : FrameTargets) { Consider(It); }
	}
	if (!Shown)
	{
		EnemyShown.Reset();
		return;
	}
	const float Pressure = PressureCombat::Pressure(Shown);
	if (EnemyShown.Get() != Shown || Pressure < EnemyTrail)
	{
		EnemyShown = Shown;
		EnemyTrail = Pressure;
		EnemyLastPressure = Pressure;
	}
	else
	{
		if (Pressure > EnemyLastPressure + HitStep)
		{
			EnemyHoldUntil = Time + TrailHold;
		}
		EnemyLastPressure = Pressure;
		if (Time >= EnemyHoldUntil)
		{
			EnemyTrail = FMath::Min(Pressure, EnemyTrail + GetWorld()->GetDeltaSeconds() * TrailCatchUp);
		}
	}
	const float W = S(520.f);
	const float X = Canvas->ClipX * 0.5f - W * 0.5f;
	const float Y = HasObjectives() ? S(110.f) : S(34.f); // below the objective strip when there is one
	Text(PressureCombat::Name(Shown), X + W * 0.5f, Y, S(20.f), HudWhite, 1, true);
	DrawRect(HudWithAlpha(FLinearColor::Black, 0.8f), X - S(2.f), Y + S(28.f), W + S(4.f), S(18.f));
	DrawRect(TrailColor, X, Y + S(30.f), W * FMath::Clamp(Pressure / FPressureGauge::Full, 0.f, 1.f), S(14.f));
	DrawRect(HudRed, X, Y + S(30.f), W * FMath::Clamp(EnemyTrail / FPressureGauge::Full, 0.f, 1.f), S(14.f));
}

void APressureHUD::DrawPickChoice(const FVector2D& Center)
{
	const APressurePlayerState* State = GetOwningPlayerController() ? GetOwningPlayerController()->GetPlayerState<APressurePlayerState>() : nullptr;
	if (!State || FPressureRules::PicksPending(State->SCombos, State->PicksTaken) <= 0)
	{
		return;
	}
	const TArray<EPressureWeapon> Options = State->PickOptions();
	const float W = S(520.f);
	const float X = Center.X - W * 0.5f;
	const float Y = Center.Y - S(160.f);
	Panel(X, Y, W, S(110.f) + Options.Num() * S(34.f), HudWithAlpha(HudPanelBg, 0.92f), HudHeatOrange);
	Text(TEXT("EARNED A WEAPON"), Center.X, Y + S(12.f), S(30.f), HudWhite, 1, true);
	const FString Replaces = State->Intermediate1 < EPressureWeapon::Count
		? FString::Printf(TEXT("REPLACES %s"), FPressureArsenalRules::Spec(State->Intermediate0).Name) : FString(TEXT("FILLS AN EMPTY SLOT"));
	Text(Replaces, Center.X, Y + S(52.f), S(15.f), HudLabel, 1);
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		Text(FString::Printf(TEXT("%d    %s"), i + 1, FPressureArsenalRules::Spec(Options[i]).Name), X + S(120.f), Y + S(86.f) + i * S(34.f), S(22.f), HudWhite);
	}
}

// ======================================================================== bottom left: weapons, pressure, movement

void APressureHUD::DrawVitals()
{
	// 2026-12-12 redesign: the plate is cut from the user's mockup (ArtSource/UI/v2/build_plate.py, 600 x 238 px, text painted out).
	// Every number, name and fill is live and sits at the position measured from that picture (plate pixels).
	const APressureCharacter* Character = Cast<APressureCharacter>(GetOwningPawn());
	if (!Character)
	{
		return;
	}
	const UPressureMovementComponent* Move = Cast<UPressureMovementComponent>(Character->GetCharacterMovement());
	TGuardValue<float> SlantGuard(TextSlant, 0.f); // upright, as in Mock_B: sheared text rendered soft
	const UPressureArsenalComponent* Arsenal = Character->GetArsenal();
	const FPressureComboNet& Combo = Character->GetCombo()->Get();
	const float Pressure = Character->GetPressure();
	const bool bCritical = Pressure >= FPressureGauge::Critical;
	const bool bCalm = Calm();
	DrawDamageFlash(Pressure);
	if (!HudChrome) { HudChrome = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudPlate.T_HudPlate")); }
	if (!HudPlateRed) { HudPlateRed = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudPlateRed.T_HudPlateRed")); }
	// Long brush streaks on the left edge and the bottom right corner, cut from the mockup: always there, behind everything.
	// Brush strokes on the left edge and the bottom right corner, cut from the mockups: none at D, one more at each step up, six at S.
	{
		const int32 Wanted[] = { 0, 1, 3, 4, 6 };
		const int32 Count = Wanted[FMath::Clamp(Combo.Rank, 0, 4)];
		const float Sx = Canvas->ClipX / 1672.f, Sy = Canvas->ClipY / 941.f;
		if (EdgeArt.Num() == 0)
		{
			for (int32 i = 0; i < 6; ++i) { EdgeArt.Add(LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pressure/UI/T_HudEdge%d.T_HudEdge%d"), i, i))); }
		}
		const float Dt = GetWorld()->GetDeltaSeconds();
		for (int32 i = 0; i < 6; ++i)
		{
			// One after another: a stroke starts only once the one before it is more than half drawn, and each wipes in from its own end.
			const bool bWant = i < Count;
			const bool bMayStart = i == 0 || EdgeShown[i - 1] >= 0.55f;
			EdgeShown[i] = bCalm ? (bWant ? 1.f : 0.f) : FMath::Clamp(EdgeShown[i] + (bWant ? (bMayStart ? 1.1f : 0.f) : -1.5f) * Dt, 0.f, 1.f);
			const float P01 = EdgeShown[i];
			if (!EdgeArt[i] || P01 < 0.01f) { continue; }
			const float Wipe = P01 * P01 * (3.f - 2.f * P01);
			if (i % 2 == 0) // left: from the top down
			{
				DrawTexture(EdgeArt[i], 0.f, 70.f * Sy, 190.f * Sx, 580.f * Sy * Wipe, 0.f, 0.f, 1.f, Wipe, FLinearColor::White, BLEND_Translucent);
			}
			else // bottom right: in from the right edge
			{
				DrawTexture(EdgeArt[i], Canvas->ClipX - 522.f * Sx * Wipe, Canvas->ClipY - 281.f * Sy, 522.f * Sx * Wipe, 281.f * Sy, 1.f - Wipe, 0.f, Wipe, 1.f, FLinearColor::White, BLEND_Translucent);
			}
		}
	}

	constexpr float ImgW = 600.f, TexX0 = -30.f, TexX1 = 706.f, TexH = 305.f; // T_HudPlate, cut from Mock_B (build_plate_b.py): plate x -30..706, y 0..305, runs off the screen's left and bottom edges
	const float K = S(483.f) / ImgW; // 30% smaller than the first cut (690)
	const float Margin = S(24.f);
	const FVector2D Origin(MinimapTarget ? Margin + MinimapScreenSize * UIScale + S(20.f) + 30.f * K : -TexX0 * K, Canvas->ClipY - TexH * K);
	constexpr float TiltDegrees = 0.f; // the art already leans; the text was measured on it
	const FVector2D Pivot = Origin + FVector2D(0.f, TexH) * K;
	const FVector2D GaugeShake = FVector2D::ZeroVector; // no HUD shake (Quinn 2026-12-12)
	const float Cs = FMath::Cos(FMath::DegreesToRadians(TiltDegrees)), Sn = FMath::Sin(FMath::DegreesToRadians(TiltDegrees));
	auto P = [&](float x, float y)
	{
		const FVector2D d = Origin + FVector2D(x, y) * K - Pivot;
		return Pivot + FVector2D(d.X * Cs - d.Y * Sn, d.X * Sn + d.Y * Cs);
	};
	auto Strip = [&](UTexture2D* Tex, float v0, float v1, const FVector2D& Offset, const FLinearColor& Tint)
	{
		if (!Tex || !Tex->GetResource())
		{
			return;
		}
		const FVector2D A = P(TexX0, v0 * TexH) + Offset, B = P(TexX1, v0 * TexH) + Offset, C = P(TexX1, v1 * TexH) + Offset, D = P(TexX0, v1 * TexH) + Offset;
		FCanvasTriangleItem One(A, B, C, FVector2D(0.f, v0), FVector2D(1.f, v0), FVector2D(1.f, v1), Tex->GetResource());
		FCanvasTriangleItem Two(A, C, D, FVector2D(0.f, v0), FVector2D(1.f, v1), FVector2D(0.f, v1), Tex->GetResource());
		for (FCanvasTriangleItem* Half : { &One, &Two })
		{
			Half->SetColor(Tint);
			Half->BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(*Half);
		}
	};
	FVector2D PartOffset = FVector2D::ZeroVector;
	// The part of a slanted bar between two fractions of its width (top edge starts at x0 and is w wide; the bottom edge leans back by lean).
	auto Part = [&](float y0, float y1, float x0, float w, float lean, float f0, float f1, const FLinearColor& Color)
	{
		Quad(P(x0 + w * f0, y0) + PartOffset, P(x0 + w * f1, y0) + PartOffset, P(x0 + w * f1 - lean, y1) + PartOffset, P(x0 + w * f0 - lean, y1) + PartOffset, Color);
	};
	auto CapTop = [](float CapCentre, float Size) { return CapCentre - 0.76f * Size; };
	// 2026-12-12 (Quinn): the panels, boxes, bars and outlines are vector shapes, so they stay sharp; only the brush backdrop and icons are art.
	Strip(HudChrome, 0.f, 1.f, FVector2D::ZeroVector, FLinearColor::White);
	if (!HudIcons) { HudIcons = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Pressure/UI/T_HudIcons.T_HudIcons")); }
	const float Rim = FMath::Max(1.5f, S(2.f));
	const FLinearColor PanelFill(0.02f, 0.002f, 0.002f, 0.97f), PanelRim(1.f, 0.08f, 0.06f), Orange(1.f, 0.55f, 0.05f);
	const FLinearColor BarDark = HudWithAlpha(FLinearColor(0.02f, 0.f, 0.f), 0.96f);
	// A box leaning right (its top edge sits Lean further right than its bottom), every corner indented (a small square notch), as in Mock_B.
	auto Frame = [&](float x0, float x1, float y0, float y1, float Lean, float Ch)
	{
		const FVector2D Top(Ch, 0.f), Side(-Lean / (y1 - y0) * Ch, Ch); // Ch along the top edge / down the side edge
		const FVector2D TL(x0 + Lean, y0), TR(x1 + Lean, y0), BR(x1, y1), BL(x0, y1);
		const FVector2D Pts[] = { TL + Top, TR - Top, TR - Top + Side, TR + Side, BR - Side, BR - Side - Top, BR - Top,
			BL + Top, BL + Top - Side, BL - Side, TL + Side, TL + Side + Top };
		TArray<FVector2D> Out;
		for (const FVector2D& V : Pts) { Out.Add(P(V.X, V.Y)); }
		return Out;
	};
	// Notched outlines are not convex: fill as a fan from the centre (they are star-shaped).
	auto FillShape = [&](const TArray<FVector2D>& Shape, const FLinearColor& Color, bool bAdditive)
	{
		FVector2D C = FVector2D::ZeroVector;
		for (const FVector2D& V : Shape) { C += V; }
		C /= Shape.Num();
		for (int32 i = 0; i < Shape.Num(); ++i) { Tri(C, Shape[i], Shape[(i + 1) % Shape.Num()], Color, bAdditive); }
	};
	auto Panel = [&](const TArray<FVector2D>& Shape)
	{
		FillShape(Shape, PanelFill, false);
		Outline(Shape, PanelRim, Rim);
	};
	auto Icon = [&](int32 Cell, float x, float y, float Size, const FLinearColor& Tint)
	{
		if (HudIcons && HudIcons->GetResource())
		{
			const FVector2D At = P(x, y);
			DrawTexture(HudIcons, At.X, At.Y, Size * K, Size * K, Cell / 3.f, 0.f, 1.f / 3.f, 1.f, Tint, BLEND_Translucent);
		}
	};

	// ---- seven weapon slots: each its own framed box; the held one gets an orange outline on exactly that frame
	const float Aura = Combo.bTree ? FMath::Clamp(Combo.TimeLeft / FPressureRules::ComboTime, 0.15f, 1.f) : 0.f;
	for (int32 i = 0; i < FPressureArsenalRules::NumSlots; ++i)
	{
		const float Cx = 108.f + 74.f * i;
		const TArray<FVector2D> Shape = Frame(Cx - 38.f, Cx + 28.f, 52.f, 106.f, 10.f, 7.f);
		Panel(Shape);
		const EPressureWeapon Weapon = Arsenal->GetSlot(i);
		if (Weapon >= EPressureWeapon::Count)
		{
			const FVector2D Empty = P(Cx, 72.f);
			Text(SlotKey(i), Empty.X, CapTop(Empty.Y, 17.f * K), 17.f * K, HudWithAlpha(HudWhite, 0.3f), 1);
			continue;
		}
		const int32 Tier = FPressureRules::Tier(Weapon);
		const int32 Max = FPressureArsenalRules::Spec(Weapon).MaxCharges;
		const int32 Left = Arsenal->GetCharges().Get(Weapon);
		const bool bCurrent = Arsenal->GetCurrent() == Weapon;
		const bool bLit = Combo.bTree && (Combo.Lit & FPressureRules::Bit(Weapon)) != 0;
		if (bCurrent)
		{
			FillShape(Shape, HudWithAlpha(Orange * 0.5f, 0.3f), false);
			Outline(Shape, Orange, FMath::Max(2.f, S(2.5f)));
			const float Age = Arsenal->GetSwitchAge() / FPressureArsenalRules::PulloutTime;
			if (Age >= 0.f && Age < 1.f) // just picked: a flash, and the frame pops outward once
			{
				const float Fade = FMath::Square(1.f - Age);
				FillShape(Shape, HudWithAlpha(FLinearColor(1.f, 0.85f, 0.5f), 0.3f * Fade), true);
				FVector2D Centre = FVector2D::ZeroVector;
				for (const FVector2D& V : Shape) { Centre += V; }
				Centre /= Shape.Num();
				const float Grow = 1.f + 0.12f * FMath::Sqrt(Age);
				TArray<FVector2D> Pop;
				for (const FVector2D& V : Shape) { Pop.Add(Centre + (V - Centre) * Grow); }
				Outline(Pop, HudWithAlpha(FLinearColor(1.f, 0.85f, 0.5f), Fade), FMath::Max(2.f, S(2.5f)));
			}
		}
		if (bLit)
		{
			FillShape(Shape, HudWithAlpha(TierColor(Tier), 0.3f * Aura), true);
			Outline(Shape, TierColor(Tier), FMath::Max(2.f, S(2.f)));
		}
		const bool bOut = Max > 0 && Left <= 0;
		const FLinearColor Ink = bOut ? HudWithAlpha(HudLabel, 0.35f) : bCurrent ? HudWhite : HudWithAlpha(HudWhite, 0.85f);
		const FVector2D Num = P(Cx, 72.f), Name = P(Cx - 3.f, 93.f);
		Text(SlotKey(i), Num.X, CapTop(Num.Y, 17.f * K), 17.f * K, Ink, 1);
		Text(FPressureArsenalRules::Spec(Weapon).Short, Name.X, CapTop(Name.Y, 15.f * K), 15.f * K, Ink, 1);
		for (int32 t = 0; t < (Tier >= 6 ? 3 : Tier); ++t) // tier as marks too, not just colour
		{
			const FVector2D Dot = P(Cx + 14.f, 57.f);
			DrawRect(TierColor(Tier), Dot.X + (i >= 4 ? -t : t) * S(7.f), Dot.Y, S(5.f), S(3.f)); // slots 5-7 grow left so they stay inside the box
		}
		for (int32 c = 0; c < Max && Max > 1; ++c) // charges: a small stack on the left, bottom one first
		{
			const FVector2D A = P(Cx - 30.f, 98.f - c * 7.f);
			DrawRect(c < Left ? HudHeatOrange : HudDim, A.X, A.Y, 9.f * K, 4.f * K);
		}
		if ((FPressureRules::IsIntermediate(Weapon) || Weapon == EPressureWeapon::Greatsword) && Arsenal->GetCooldownLeft(Weapon) > 0.f)
		{
			const FVector2D A = P(Cx - 30.f, 101.f);
			DrawRect(HudRed, A.X, A.Y, 52.f * K * (1.f - Arsenal->GetCooldownLeft(Weapon)), S(2.f));
		}
	}

	// ---- pressure: the painted percentage in its own frame, then nine blocks that fill up red
	Panel(Frame(40.f, 262.f, 118.f, 180.f, 10.f, 8.f));
	Panel(Frame(272.f, 560.f, 118.f, 180.f, 10.f, 8.f));
	const float Pulse = bCritical ? (bCalm ? 1.f : 0.5f + 0.5f * FMath::Sin(Time * 2.f * PI * 1.5f)) : 0.f;
	{
		TGuardValue<int32> Painted(BrushLevel, 3);
		const FVector2D Big = P(170.f, 146.f), Small = P(172.f, 153.f); // centred in its frame
		Text(FString::FromInt(FPressureGauge::Shown(Pressure)), Big.X, Big.Y - 0.47f * 60.f * K, 60.f * K, bCritical ? FMath::Lerp(HudRed, HudWhite, Pulse) : HudWhite, 2);
		TGuardValue<int32> Plain(BrushLevel, -1); // the painted letters have no percent sign
		Text(TEXT("%"), Small.X, Small.Y - 0.47f * 27.f * K, 27.f * K, HudWithAlpha(HudWhite, 0.9f), 0);
	}
	constexpr int32 Blocks = 9;
	constexpr float BlockSize = FPressureGauge::Full / Blocks;
	const bool bVenting = Time - VentTime < 0.7f;
	const FLinearColor BlockRed(0.95f, 0.03f, 0.03f);
	for (int32 i = 0; i < Blocks; ++i)
	{
		const float x0 = 290.f + 29.6f * i, w = 25.6f;
		auto Frac = [&](float Amount) { return FMath::Clamp((Amount - i * BlockSize) / BlockSize, 0.f, 1.f); };
		const float f = Frac(Pressure), tf = Frac(PressureTrail), vf = Frac(VentFrom);
		if (f > 0.f) { Part(128.f, 170.f, x0, w, 7.f, 0.f, f, BlockRed); Part(128.f, 133.f, x0, w, 0.8f, 0.f, f, HudWithAlpha(FLinearColor(1.f, 0.6f, 0.55f), 0.55f)); }
		if (f < 1.f)
		{
			Part(128.f, 170.f, x0, w, 7.f, f, 1.f, FLinearColor(0.2f, 0.015f, 0.015f)); // room left: the block stays, dark, so you can see how far the top is
			const TArray<FVector2D> Cell = { P(x0, 128.f), P(x0 + w, 128.f), P(x0 + w - 7.f, 170.f), P(x0 - 7.f, 170.f) };
			Outline(Cell, HudWithAlpha(BlockRed, 0.55f), FMath::Max(1.f, S(1.f)));
		}
		if (f > tf) { Part(128.f, 170.f, x0, w, 7.f, tf, f, TrailColor); }
		if (bVenting && vf > f) { Part(128.f, 170.f, x0, w, 7.f, f, vf, FLinearColor(0.2f, 0.9f, 0.3f)); }
	}
	if (!Move)
	{
		return;
	}

	// ---- GRAPPLE: a vertical bar right of the pressure blocks, filling bottom to top as it recharges
	const float Remaining = Move->GetGrappleCooldownRemaining();
	const float Ready = Move->GrappleCooldown > 0.f ? 1.f - FMath::Clamp(Remaining / Move->GrappleCooldown, 0.f, 1.f) : 1.f;
	Panel(Frame(568.f, 600.f, 118.f, 180.f, 10.f, 5.f));
	{
		const float y0 = 126.f, y1 = 172.f, Lean = 8.45f; // the box's lean plus 3 degrees in all
		auto At = [&](float x, float y) { return P(x + Lean * (y1 - y) / (y1 - y0), y); };
		const float yf = y1 - (y1 - y0) * Ready;
		Quad(At(577.8f, y0), At(591.8f, y0), At(591.8f, y1), At(577.8f, y1), BarDark); // centred in its box
		Quad(At(577.8f, yf), At(591.8f, yf), At(591.8f, y1), At(577.8f, y1), Ready >= 1.f ? FLinearColor(0.6f, 0.1f, 1.f) : FLinearColor(0.35f, 0.06f, 0.6f));
	}
	Icon(1, 606.f, 124.f, 34.f, Ready >= 1.f ? FLinearColor::White : FLinearColor(1.f, 1.f, 1.f, 0.4f));
	{
		const FVector2D GrLab = P(642.f, 141.f);
		Text(TEXT("GRAPPLE"), GrLab.X, CapTop(GrLab.Y, 14.f * K), 14.f * K, HudWithAlpha(HudPurple, Ready >= 1.f ? 1.f : 0.5f), 0);
	}

	// ---- DASH (70% of the row, one segment per charge) and SHOTO (30%)
	const int32 MaxCharges = FMath::Max(1, Move->DashMaxCharges);
	const float Charges = Move->GetDashCharges();
	Panel(Frame(40.f, 428.f, 190.f, 244.f, 10.f, 8.f));
	Icon(0, 58.f, 196.f, 44.f, FLinearColor::White);
	const FVector2D DashLab = P(114.f, 207.f), DashNum = P(414.f, 207.f);
	Text(TEXT("DASH"), DashLab.X, CapTop(DashLab.Y, 15.f * K), 15.f * K, HudWhite, 0);
	Text(FString::Printf(TEXT("%d/%d"), FMath::FloorToInt(Charges), MaxCharges), DashNum.X, CapTop(DashNum.Y, 16.f * K), 16.f * K, HudGold, 2);
	{
		const float x0 = 112.f, Total = 300.f, Gap = 10.f;
		const float SegW = (Total - Gap * (MaxCharges - 1)) / MaxCharges;
		for (int32 i = 0; i < MaxCharges; ++i)
		{
			const float Fill = FMath::Clamp(Charges - i, 0.f, 1.f);
			const float sx = x0 + i * (SegW + Gap);
			if (Fill > 0.f) { Part(221.f, 232.f, sx, SegW, 2.f, 0.f, Fill, Fill >= 1.f ? HudHeatOrange : HudWithAlpha(HudHeatOrange, 0.55f)); }
			if (Fill < 1.f) { Part(221.f, 232.f, sx, SegW, 2.f, Fill, 1.f, BarDark); }
		}
	}
	// SHOTO: always 1/1, locked (dimmed, can't be pressed) until a parry, smack or coin opens the 3 s tandem window; the bar drains with the window.
	const float Armed = Arsenal->GetShotoArmed();
	const float Lock = Armed > 0.f ? 1.f : 0.4f;
	Panel(Frame(438.f, 604.f, 190.f, 244.f, 10.f, 8.f));
	Icon(2, 450.f, 196.f, 42.f, FLinearColor(1.f, 1.f, 1.f, Lock));
	const FVector2D ShLab = P(500.f, 207.f), ShNum = P(592.f, 207.f);
	Text(TEXT("SHOTO"), ShLab.X, CapTop(ShLab.Y, 15.f * K), 15.f * K, HudWithAlpha(HudWhite, Lock), 0);
	Text(TEXT("1/1"), ShNum.X, CapTop(ShNum.Y, 16.f * K), 16.f * K, HudWithAlpha(HudWhite, Lock), 2);
	Part(221.f, 232.f, 498.f, 90.f, 2.f, 0.f, 1.f, BarDark);
	Part(221.f, 232.f, 498.f, 90.f, 2.f, 0.f, Armed > 0.f ? Armed : 1.f, HudWithAlpha(HudWhite, Lock));
}
