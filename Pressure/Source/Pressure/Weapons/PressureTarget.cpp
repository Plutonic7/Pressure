// PRESSURE - training targets (placed by Scripts/build_test_arena.py).

#include "PressureTarget.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "EngineUtils.h"
#include "PressureCharacter.h"
#include "PressureProjectile.h"
#include "TimerManager.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float DownTime = 3.f;
	constexpr float ShootEvery = 3.5f;
	constexpr float ShootRange = 2000.f;
	constexpr float BladeSpeed = 1500.f;
	constexpr float ThrowTime = 0.45f;  // the arm swing
	constexpr float FlyTime = 1.1f;     // a burst figure tumbles away for this long, then is gone until it gets up
	constexpr float ReleaseAt = 0.2f;   // the star leaves the hand here, at the top of the forward swing
	TAutoConsoleVariable<int32> CVarShoots(TEXT("pressure.DummyShoots"), 1, TEXT("Training targets throw blades at nearby players."));
}

APressureTarget::APressureTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true); // the chain hook drags dummies (2026-12-20): everyone sees where it left them

	// Origin on the floor, like the stations.
	USceneComponent* Floor = CreateDefaultSubobject<USceneComponent>(TEXT("Floor"));
	RootComponent = Floor;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	CreateDefaultSubobject<UPressureChillComponent>(TEXT("Chill")); // takes the Freeze Ray's Chill and shows the bar, so it can be tried here
	Capsule->InitCapsuleSize(35.f, 100.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn")); // shots, saw and splash look for pawns
	Capsule->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	Capsule->SetupAttachment(Floor);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dark(TEXT("/Game/Pressure/Arena/Materials/MI_AR_Dark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BeltOrange(TEXT("/Game/Pressure/Arena/Materials/MI_AR_E_Orange"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedHead(TEXT("/Game/Pressure/Arena/Materials/MI_AR_Red"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HitGlow(TEXT("/Game/Pressure/Arena/Materials/MI_AR_E_White"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Pressure/Fonts/F_PressureSolid"));
	Calm = Dark.Object;
	Orange = BeltOrange.Object;
	Armed = RedHead.Object;
	Flash = HitGlow.Object;

	// A black training figure with an orange belt (Quinn 2026-12-12), about 1.9 m.
	Figure = CreateDefaultSubobject<USceneComponent>(TEXT("Figure"));
	Figure->SetupAttachment(Floor);
	// The parts are the meshes of ArtSource/Characters/Dummy/Dummy.blend (imported by Scripts/import_dummy.py), already in place on the figure;
	// the arms are relative to their shoulder pivot.
	auto Part = [&](const TCHAR* Name, USceneComponent* Parent)
	{
		const FString Path = FString::Printf(TEXT("/Game/Pressure/Dummy/SM_Dummy_%s"), Name); // must outlive the finder
		ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh(*Path); // optional so Scripts/import_dummy.py can run before the meshes exist
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetStaticMesh(Mesh.Get());
		Component->SetMaterial(0, Dark.Object);
		Component->SetCollisionProfileName(TEXT("NoCollision"));
		Component->SetupAttachment(Parent);
		return Component;
	};
	auto Shoulder = [&](const TCHAR* Name, float Side)
	{
		USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(Name);
		Pivot->SetupAttachment(Figure);
		Pivot->SetRelativeLocation(FVector(0.f, 27.f * Side, 144.f));
		Pivot->SetRelativeRotation(FRotator(0.f, 0.f, 8.f * Side)); // arms hang a little away from the body
		return Pivot;
	};
	// New names: dummies saved in the level still carry the old Body/Head attachment to the floor.
	Body = Part(TEXT("Torso"), Figure);
	Belt = Part(TEXT("Belt"), Figure);
	Belt->SetMaterial(0, BeltOrange.Object);
	Head = Part(TEXT("HeadBall"), Figure);
	// A robe and a hood like the Emperor's, no face or hands: a long robe with a flared hem and the belt over it, a mantle over the
	// shoulders, a deep cowl with a brow that sags over the face, and a small peak.
	for (const TCHAR* Name : { TEXT("Robe"), TEXT("RobeHem"), TEXT("RobeSkirt"), TEXT("Mantle"), TEXT("HoodBack"), TEXT("HoodBrow"), TEXT("HoodPeak"), TEXT("LegL"), TEXT("LegR") })
	{
		Limbs.Add(Part(Name, Figure));
	}
	USceneComponent* LeftShoulder = Shoulder(TEXT("LeftShoulder"), -1.f);
	RightShoulder = Shoulder(TEXT("RightShoulder"), 1.f);
	Limbs.Add(Part(TEXT("ArmL"), LeftShoulder));
	Limbs.Add(Part(TEXT("ArmR"), RightShoulder));

	Number = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Number"));
	Number->SetupAttachment(Floor);
	Number->SetRelativeLocation(FVector(0.f, 0.f, 235.f));
	Number->SetFont(Font.Object);
	Number->SetWorldSize(45.f);
	Number->SetHorizontalAlignment(EHTA_Center);
	Number->SetTextRenderColor(FColor(255, 150, 40));
	Number->SetText(FText::GetEmpty());

	StateLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StateLabel"));
	StateLabel->SetupAttachment(Floor);
	StateLabel->SetRelativeLocation(FVector(0.f, 0.f, 285.f));
	StateLabel->SetFont(Font.Object);
	StateLabel->SetWorldSize(18.f);
	StateLabel->SetHorizontalAlignment(EHTA_Center);
	StateLabel->SetTextRenderColor(FColor(190, 190, 190));
	StateLabel->SetText(FText::FromString(TEXT("BLADES OFF  [E]")));
}

void APressureTarget::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureTarget, LastDamage);
	DOREPLIFETIME(APressureTarget, bShooting);
	DOREPLIFETIME(APressureTarget, Hits);
	DOREPLIFETIME(APressureTarget, Pressure);
	DOREPLIFETIME(APressureTarget, Throws);
	DOREPLIFETIME(APressureTarget, ThrowYaw);
	DOREPLIFETIME(APressureTarget, DeathThrow);
}

float APressureTarget::TakeDamage(float Amount, FDamageEvent const& Event, AController* EventInstigator, AActor* Causer)
{
	if (IsDown())
	{
		return 0.f;
	}
	const float Actual = Super::TakeDamage(Amount, Event, EventInstigator, Causer);
	if (HasAuthority() && Actual > 0.f)
	{
		LastDamage = Actual;
		SinceDamaged = 0.f;
		++Hits;
		OnRep_Hits();
		Pressure = FPressureGauge::Raise(Pressure, Actual);
		if (IsDown()) { DeathThrow = NextThrow; }
		OnRep_Pressure();
		if (IsDown())
		{
			PressureCombat::Burst(this);
			FTimerHandle Handle;
			GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this] { Pressure = 0.f; OnRep_Pressure(); }), DownTime, false);
		}
	}
	return Actual;
}

void APressureTarget::ServerCaughtInBurst()
{
	if (HasAuthority() && !IsDown())
	{
		const float Before = Pressure;
		Pressure = FPressureGauge::AfterBurst(Pressure);
		LastDamage = FPressureGauge::ToDamage(Pressure - Before);
		SinceDamaged = 0.f;
		++Hits;
		OnRep_Hits();
	}
}

void APressureTarget::ServerKnock(const FVector& Velocity)
{
	if (!HasAuthority()) { return; }
	if (KnockAge < 0.f) { KnockFrom = GetActorLocation(); }
	KnockVelocity = Velocity;
	KnockAge = 0.f;
}

void APressureTarget::UpdateKnock(float DeltaSeconds)
{
	constexpr float Gravity = 1225.f; // a player's
	constexpr float MaxTime = 5.f;
	KnockAge += DeltaSeconds;
	if (KnockAge > MaxTime) // off the map
	{
		SetActorLocation(KnockFrom);
		KnockAge = -1.f;
		return;
	}
	// The body, lifted a little so the floor it stands on does not catch it.
	const FVector Up(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight() + 2.f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f);
	// Whatever would stop a walking body: not triggers, and not other bodies.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureKnock), false, this);
	for (TActorIterator<APawn> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	KnockVelocity.Z -= Gravity * DeltaSeconds;
	FVector Here = GetActorLocation();
	FVector Step = KnockVelocity * DeltaSeconds;
	for (int32 Try = 0; Try < 3 && !Step.IsNearlyZero(); ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Here + Up, Here + Up + Step, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			Here += Step;
			break;
		}
		if (Hit.bStartPenetrating) { Here += Hit.Normal * (Hit.PenetrationDepth + 0.5f); }
		else { Here += Step * Hit.Time; }
		if (Hit.Normal.Z > 0.7f && KnockVelocity.Z <= 0.f) // on its feet again
		{
			SetActorLocation(Here + FVector(0.f, 0.f, 3.f)); // the sweep rides 3 cm higher than the feet
			KnockAge = -1.f;
			return;
		}
		// Along the wall or ceiling with what is left; already leaving it (off the floor it stood in), as it was.
		Step = Step * (1.f - Hit.Time);
		if (FVector::DotProduct(KnockVelocity, Hit.Normal) < 0.0)
		{
			KnockVelocity = FVector::VectorPlaneProject(KnockVelocity, Hit.Normal);
			Step = FVector::VectorPlaneProject(Step, Hit.Normal);
		}
		Step += Hit.Normal * 0.1f;
	}
	SetActorLocation(Here);
}

void APressureTarget::OnRep_Pressure()
{
	if (IsDown() && !bWasDown)
	{
		PressureCombat::ShowBurst(this);
		// Thrown by the blow that did it, for looks only: the target itself stays where it stands.
		FlyAge = 0.f;
		const FVector Way = FVector(DeathThrow.X, DeathThrow.Y, 0.f);
		const FVector Chest = GetActorLocation() + FVector(0.f, 0.f, 100.f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureDummyFly), false, this);
		FHitResult Wall;
		FlyFar = GetWorld()->LineTraceSingleByObjectType(Wall, Chest, Chest + Way * FlyTime, FCollisionObjectQueryParams(ECC_WorldStatic), Params)
			? FMath::Max(0.f, Wall.Distance - 60.f) : Way.Size() * FlyTime;
	}
	else if (!IsDown() && bWasDown)
	{
		FlyAge = -1.f;
		FlinchState = FPressureFlinch();
		Figure->SetRelativeLocation(FVector::ZeroVector);
		Figure->SetWorldRotation(Facing);
		Figure->SetVisibility(true, true);
	}
	bWasDown = IsDown();
}

void APressureTarget::Paint(bool bFlash)
{
	for (UStaticMeshComponent* Limb : Limbs)
	{
		Limb->SetMaterial(0, bFlash ? Flash : Calm);
	}
	Body->SetMaterial(0, bFlash ? Flash : Calm);
	Belt->SetMaterial(0, bFlash ? Flash : Orange);
	Head->SetMaterial(0, bFlash ? Flash : bShooting ? Armed : Calm);
}

void APressureTarget::BeginPlay()
{
	Super::BeginPlay();
	Facing = Figure->GetComponentQuat();
	OnRep_Shooting();
	if (HasAuthority())
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, this, &APressureTarget::ServerShoot, ShootEvery, true);
	}
}

void APressureTarget::ServerShoot()
{
	if (IsDown() || !bShooting || !CVarShoots.GetValueOnGameThread())
	{
		return;
	}
	const FVector Eye = GetActorLocation() + FVector(0.f, 0.f, 150.f);
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (It->IsDead() || Distance > ShootRange || !PressureCombat::CanSee(GetWorld(), Eye, *It))
		{
			continue;
		}
		// Only the target nearest to a player throws, so a row of them is not a firing squad.
		bool bNearest = true;
		for (TActorIterator<APressureTarget> Other(GetWorld()); Other; ++Other)
		{
			bNearest &= *Other == this || Other->IsDown() || FVector::Dist(It->GetActorLocation(), Other->GetActorLocation()) >= Distance;
		}
		if (!bNearest)
		{
			continue;
		}
		// Turn to them and swing the arm; the star leaves the hand partway through.
		ThrowYaw = (It->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		++Throws;
		OnRep_Throws();
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &APressureTarget::Release, TWeakObjectPtr<AActor>(*It)), ReleaseAt, false);
		return;
	}
}

void APressureTarget::Release(TWeakObjectPtr<AActor> At)
{
	if (IsDown() || !At.IsValid())
	{
		return;
	}
	const FVector Hand = GetActorLocation() + FVector(0.f, 0.f, 150.f);
	const FVector Dir = (At->GetActorLocation() - Hand).GetSafeNormal();
	if (APressureProjectile* Star = GetWorld()->SpawnActor<APressureProjectile>(Hand + Dir * 60.f, Dir.Rotation()))
	{
		Star->Init(EPressureWeapon::Knives, this, BladeSpeed, 2); // a thrown blade (it was the Saw's until the Saw was retired, 2026-12-16)
		Star->SetShuriken();
	}
}

void APressureTarget::OnRep_Throws()
{
	ThrowAge = 0.f;
	Facing = FRotator(0.f, ThrowYaw, 0.f).Quaternion();
	Figure->SetWorldRotation(FlinchState.Turn() * Facing);
}

void APressureTarget::OnRep_Hits()
{
	SinceHit = 0.f;
	Number->SetText(FText::AsNumber(FMath::RoundToInt(LastDamage)));
	Paint(true);
}

void APressureTarget::UpdateFigure(float DeltaSeconds)
{
	if (FlyAge >= 0.f)
	{
		constexpr float Gravity = 980.f;
		constexpr float Tumble = 260.f; // degrees a second, over backwards along the throw
		FlyAge += DeltaSeconds;
		if (FlyAge >= FlyTime)
		{
			FlyAge = -1.f;
			Figure->SetVisibility(false, true);
			return;
		}
		const FVector Way = FVector(DeathThrow.X, DeathThrow.Y, 0.f).GetSafeNormal();
		const float Along = FMath::Min(FlyFar, FVector(DeathThrow.X, DeathThrow.Y, 0.f).Size() * FlyAge);
		const float Height = FMath::Max(0.f, DeathThrow.Z * FlyAge - 0.5f * Gravity * FlyAge * FlyAge);
		const float Angle = FMath::Min(90.f, Tumble * FlyAge); // flat on its back, and stays so
		const FQuat Turn(FVector::CrossProduct(FVector::UpVector, Way), FMath::DegreesToRadians(Angle));
		Figure->SetWorldLocationAndRotation(GetActorLocation() + Way * Along + FVector(0.f, 0.f, Height + 25.f * Angle / 90.f), Turn * Facing);
	}
	else if (FlinchState.IsActive() && !IsDown())
	{
		FlinchState.Tick(DeltaSeconds);
		Figure->SetWorldRotation(FlinchState.Turn() * Facing);
	}
}

void APressureTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateFigure(DeltaSeconds);
	if (KnockAge >= 0.f) { UpdateKnock(FMath::Min(DeltaSeconds, 0.05f)); }
	// SinceDamaged only feeds Drain, which is a no-op at 0 pressure; every hit resets SinceDamaged to 0 before raising Pressure.
	const bool bDrain = HasAuthority() && Pressure > 0.f && !IsDown();
	const bool bThrow = ThrowAge < ThrowTime;
	const bool bHit = SinceHit < 3.f;
	if (!bDrain && !bThrow && !bHit)
	{
		return;
	}
	if (bDrain)
	{
		SinceDamaged += DeltaSeconds;
		Pressure = FPressureGauge::Drain(Pressure, SinceDamaged, DeltaSeconds);
	}
	if (bThrow)
	{
		// Overarm: wind back, whip forward past straight down at the release, settle back to hanging.
		ThrowAge += DeltaSeconds;
		const float T = FMath::Min(ThrowAge, ThrowTime);
		const float Pitch = T < ReleaseAt ? FMath::InterpEaseOut(0.f, -150.f, T / ReleaseAt, 2.f)
			: T < 0.3f ? FMath::Lerp(-150.f, 40.f, (T - ReleaseAt) / (0.3f - ReleaseAt))
			: FMath::InterpEaseInOut(40.f, 0.f, (T - 0.3f) / (ThrowTime - 0.3f), 2.f);
		RightShoulder->SetRelativeRotation(FRotator(Pitch, 0.f, 8.f));
	}
	if (!bHit)
	{
		return;
	}
	const bool bWasFlashing = SinceHit < 0.12f;
	SinceHit += DeltaSeconds;
	if (bWasFlashing && SinceHit >= 0.12f)
	{
		Paint(false);
	}
	if (SinceHit >= 3.f)
	{
		Number->SetText(FText::GetEmpty());
	}
	else if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector Eye;
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		Number->SetWorldRotation(FRotator(0.f, (Eye - Number->GetComponentLocation()).Rotation().Yaw, 0.f));
	}
}

void APressureTarget::OnRep_Shooting()
{
	StateLabel->SetText(FText::FromString(bShooting ? TEXT("BLADES ON  [E]") : TEXT("BLADES OFF  [E]")));
	StateLabel->SetTextRenderColor(bShooting ? FColor(255, 150, 40) : FColor(190, 190, 190));
	Paint(SinceHit < 0.12f);
}

void APressureTarget::ServerToggleShooting()
{
	bShooting = !bShooting;
	OnRep_Shooting();
}

APressureTarget* APressureTarget::FindInReach(const APawn* Pawn)
{
	constexpr float Reach = 350.f;
	constexpr float MinAim = 0.7f; // within about 45 degrees of where you look
	APressureTarget* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	if (!Pawn || !Pawn->GetWorld())
	{
		return nullptr;
	}
	const FVector Aim = Pawn->GetBaseAimRotation().Vector();
	for (TActorIterator<APressureTarget> It(Pawn->GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() + FVector(0.f, 0.f, 100.f) - Pawn->GetPawnViewLocation();
		const float Distance = To.Size();
		if (Distance <= Reach && FVector::DotProduct(Aim, To / FMath::Max(Distance, 1.f)) >= MinAim && Distance < BestDistance)
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	return Best;
}
