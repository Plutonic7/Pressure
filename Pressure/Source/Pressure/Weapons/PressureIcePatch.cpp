// PRESSURE - one patch of Freeze Ray ice.

#include "Weapons/PressureIcePatch.h"
#include "Weapons/PressureIce.h"
#include "Weapons/PressureIceSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

APressureIcePatch::APressureIcePatch()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // on only while it grows or fades
	bReplicates = true;
	SetReplicatingMovement(false); // it never moves
	SetNetUpdateFrequency(2.f);    // only BornAt changes, on a refresh

	// A flat disc, 150 cm across and 1 cm thick (the engine cylinder is 100 x 100, centred).
	Frost = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frost"));
	RootComponent = Frost;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Disc(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Disc.Succeeded()) { Frost->SetStaticMesh(Disc.Object); }
	Frost->SetWorldScale3D(FVector(FPressureIceRules::Radius / 50.f, FPressureIceRules::Radius / 50.f, 0.01f));
	Frost->SetCollisionProfileName(TEXT("NoCollision"));
	Frost->SetCastShadow(false);
	Frost->SetGenerateOverlapEvents(false);
}

APressureIcePatch* APressureIcePatch::ServerSpawn(UWorld* World, const FVector& At, const FVector& Normal, AActor* Painter)
{
	if (!World) { return nullptr; }
	// Deferred, so BornAt is set before BeginPlay schedules the fade and the end. Lifted a hair off the floor so it never
	// flickers into it.
	const FTransform Where(FQuat::FindBetweenNormals(FVector::UpVector, Normal), At + Normal * 0.6f);
	APressureIcePatch* Patch = World->SpawnActorDeferred<APressureIcePatch>(APressureIcePatch::StaticClass(), Where, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Patch)
	{
		Patch->Painter = Painter;
		Patch->BornAt = Patch->ServerNow();
		Patch->MeasureFloor(At, Normal);
		Patch->FinishSpawning(Where);
	}
	return Patch;
}

void APressureIcePatch::MeasureFloor(const FVector& At, const FVector& Up)
{
	using R = FPressureIceRules;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureIceFloor), false, Painter.Get());
	// Floor within 3 cm below the patch, or anything above it (a step or a wall hides the ice there).
	auto HasFloorAt = [this, &At, &Up, &Params](const FVector& Spoke)
	{
		FHitResult Hit;
		return GetWorld()->LineTraceSingleByChannel(Hit, At + Spoke + Up * 12.f, At + Spoke - Up * 3.f, ECC_Visibility, Params);
	};
	Reach.Init(255, R::Spokes);
	for (int32 i = 0; i < R::Spokes; ++i)
	{
		const FVector Spoke = R::Spoke(i, Up);
		constexpr int32 Steps = 4;
		int32 Step = 1;
		while (Step <= Steps && HasFloorAt(Spoke * (static_cast<float>(Step) / Steps))) { ++Step; }
		if (Step > Steps) { continue; } // floor all the way: the usual case
		float Good = static_cast<float>(Step - 1) / Steps, Bad = static_cast<float>(Step) / Steps;
		for (int32 Halve = 0; Halve < 5; ++Halve) // to within a centimetre of the edge
		{
			const float Middle = (Good + Bad) * 0.5f;
			(HasFloorAt(Spoke * Middle) ? Good : Bad) = Middle;
		}
		Reach[i] = static_cast<uint8>(FMath::FloorToInt32(Good * 254.f));
	}
}

void APressureIcePatch::ServerRefresh()
{
	BornAt = ServerNow();
	ForceNetUpdate();
	Schedule();
}

float APressureIcePatch::ServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	return State ? static_cast<float>(State->GetServerWorldTimeSeconds()) : (World ? World->GetTimeSeconds() : 0.f);
}

void APressureIcePatch::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureIcePatch, BornAt);
	DOREPLIFETIME_CONDITION(APressureIcePatch, Reach, COND_InitialOnly);
}

void APressureIcePatch::BeginPlay()
{
	Super::BeginPlay();
	if (UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld())) { Ice->Register(this); }
	if (GetNetMode() != NM_DedicatedServer)
	{
		LaidAt = GetWorld()->GetTimeSeconds();
		// Made by Scripts/make_ice_patch_material.py: its pattern comes from the world (along those axes), so overlapping patches read as one sheet.
		// Already in memory (UPressurePreloadSubsystem). Not found in the constructor: that would stop the script replacing it.
		FrostPaint = Frost->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Effects/M_IcePatch.M_IcePatch")));
		if (FrostPaint)
		{
			const FPressureIceRules::FAxes Own = FPressureIceRules::Axes(GetActorUpVector());
			FrostPaint->SetVectorParameterValue(TEXT("AxisA"), FLinearColor(Own.A));
			FrostPaint->SetVectorParameterValue(TEXT("AxisB"), FLinearColor(Own.B));
		}
		if (FrostPaint && Reach.Num() == FPressureIceRules::Spokes)
		{
			// The spokes' lengths in the patch's own axes, four to a parameter.
			float Ends[FPressureIceRules::Spokes];
			for (int32 i = 0; i < FPressureIceRules::Spokes; ++i) { Ends[i] = FPressureIceRules::SpokeEnd(i, Reach[i], GetActorUpVector()).Size(); }
			for (int32 i = 0; i < 4; ++i)
			{
				FrostPaint->SetVectorParameterValue(FName(*FString::Printf(TEXT("Reach%d"), i)), FLinearColor(Ends[i * 4], Ends[i * 4 + 1], Ends[i * 4 + 2], Ends[i * 4 + 3]));
			}
		}
	}
	else
	{
		Frost->SetVisibility(false);
	}
	Schedule();
}

void APressureIcePatch::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UPressureIceSubsystem* Ice = UPressureIceSubsystem::Get(GetWorld())) { Ice->Unregister(this); }
	Super::EndPlay(Reason);
}

void APressureIcePatch::OnRep_BornAt()
{
	Schedule();
}

void APressureIcePatch::Schedule()
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	SetActorTickEnabled(FrostPaint && World->GetTimeSeconds() - LaidAt < FPressureIceRules::GrowTime);
	ShowFrost();
	const float Age = FMath::Max(0.f, ServerNow() - BornAt);
	const float UntilFade = FPressureIceRules::Life - FPressureIceRules::FadeTime - Age;
	const float UntilEnd = FPressureIceRules::Life - Age;
	FTimerManager& Timers = World->GetTimerManager();
	Timers.ClearTimer(FadeTimer);
	Timers.ClearTimer(EndTimer);
	if (UntilFade > 0.f)
	{
		Timers.SetTimer(FadeTimer, FTimerDelegate::CreateWeakLambda(this, [this] { SetActorTickEnabled(true); }), UntilFade, false);
	}
	else
	{
		SetActorTickEnabled(true);
	}
	// Only the server removes it; a client's copy goes when the server's does.
	if (HasAuthority())
	{
		if (UntilEnd > 0.f) { Timers.SetTimer(EndTimer, FTimerDelegate::CreateWeakLambda(this, [this] { Destroy(); }), UntilEnd, false); }
		else { Destroy(); }
	}
}

void APressureIcePatch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ShowFrost();
	if (GetWorld()->GetTimeSeconds() - LaidAt >= FPressureIceRules::GrowTime && GetAge() < FPressureIceRules::Life - FPressureIceRules::FadeTime)
	{
		SetActorTickEnabled(false); // fully grown: the fade timer turns it back on
	}
}

void APressureIcePatch::ShowFrost()
{
	if (FrostPaint)
	{
		FrostPaint->SetScalarParameterValue(TEXT("Opacity"), FMath::Min(FPressureIceRules::Grown(GetWorld()->GetTimeSeconds() - LaidAt), FPressureIceRules::Opacity(GetAge())));
	}
}
