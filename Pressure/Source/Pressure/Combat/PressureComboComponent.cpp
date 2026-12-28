// PRESSURE - the server's combo: movement, hits and timers.

#include "Combat/PressureComboComponent.h"
#include "Combat/PressureChillComponent.h"
#include "Combat/PressureHitFeel.h"
#include "Combat/PressurePlayerState.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PressureAirPuff.h"
#include "PressureCharacter.h"
#include "PressureHUD.h"
#include "PressureCameraManager.h"
#include "PressureShake.h"
#include "PressureTracer.h"
#include "PressureMovementComponent.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureHarpoonComponent.h"
#include "Weapons/PressureTarget.h"

namespace
{
	APressureHUD* HudOf(const APressureCharacter* Who)
	{
		const APlayerController* PC = Who ? Cast<APlayerController>(Who->GetController()) : nullptr;
		return PC && PC->IsLocalController() ? PC->GetHUD<APressureHUD>() : nullptr;
	}
}

// ---------------------------------------------------------------- targets and enemies

namespace PressureCombat
{
	bool IsAlive(const AActor* Who)
	{
		if (const APressureCharacter* Fighter = Cast<APressureCharacter>(Who))
		{
			return !Fighter->IsDead();
		}
		const APressureTarget* Target = Cast<APressureTarget>(Who);
		return Target && !Target->IsDown();
	}

	float Pressure(const AActor* Who)
	{
		if (const APressureCharacter* Fighter = Cast<APressureCharacter>(Who))
		{
			return Fighter->GetPressure();
		}
		const APressureTarget* Target = Cast<APressureTarget>(Who);
		return Target ? Target->GetPressure() : 0.f;
	}

	/** The middle of the body. Training targets have their origin on the floor. */
	static FVector MiddleOfBody(const AActor* Who)
	{
		return Who->GetActorLocation() + FVector(0.f, 0.f, Cast<APressureTarget>(Who) ? 100.f : 0.f);
	}

	void Burst(const AActor* Who)
	{
		UWorld* World = Who ? Who->GetWorld() : nullptr;
		if (!World)
		{
			return;
		}
		const FVector From = MiddleOfBody(Who);
		auto Reaches = [&](const AActor* Other)
		{
			if (Other == Who || !IsAlive(Other) || FVector::Dist(From, MiddleOfBody(Other)) > FPressureGauge::BurstRadius)
			{
				return false;
			}
			// Walls stop it; bodies don't.
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureBurst), false, Who);
			Params.AddIgnoredActor(Other);
			return !World->LineTraceTestByObjectType(From, MiddleOfBody(Other), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		};
		for (TActorIterator<APressureCharacter> It(World); It; ++It) { if (Reaches(*It)) { It->ServerCaughtInBurst(); } }
		for (TActorIterator<APressureTarget> It(World); It; ++It) { if (Reaches(*It)) { It->ServerCaughtInBurst(); } }
	}

	void ShowBurst(const AActor* Who)
	{
		UWorld* World = Who ? Who->GetWorld() : nullptr;
		if (!World || World->GetNetMode() == NM_DedicatedServer)
		{
			return;
		}
		const FVector At = MiddleOfBody(Who);
		APressureCameraManager::ShakeNear(World, At, FPressureGauge::BurstRadius);
		// Steam up the body and hot streaks thrown out as far as the explosion reaches.
		// Not the steam for your own body: from inside it whites out the cracks running across your screen.
		const APawn* Body = Cast<APawn>(Who);
		if (!Body || !Body->IsLocallyControlled())
		{
			for (const float Z : { -60.f, 0.f, 60.f })
			{
				APressureAirPuff::Spawn(World, At + FVector(0.f, 0.f, Z), false, 1.7f, 0.8f);
			}
		}
		for (int32 i = 0; i < 16; ++i)
		{
			APressureTracer::Spawn(World, At, At + FMath::VRand() * FPressureGauge::BurstRadius * FMath::FRandRange(0.5f, 1.f), FLinearColor(1.f, 0.25f, 0.08f), 6.f, 0.25f);
		}
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Blast")))
		{
			UGameplayStatics::PlaySoundAtLocation(World, Sound, At, 1.f, 0.6f);
		}
	}

	bool IsEnemy(const AActor* Me, const AActor* Other)
	{
		if (!Other || Me == Other)
		{
			return false;
		}
		if (Cast<APressureTarget>(Other) || Cast<APressureTarget>(Me))
		{
			return !(Cast<APressureTarget>(Other) && Cast<APressureTarget>(Me));
		}
		const APressureCharacter* A = Cast<APressureCharacter>(Me);
		const APressureCharacter* B = Cast<APressureCharacter>(Other);
		if (!A || !B)
		{
			return false;
		}
		const APressurePlayerState* TeamA = A->GetPlayerState<APressurePlayerState>();
		const APressurePlayerState* TeamB = B->GetPlayerState<APressurePlayerState>();
		return !TeamA || !TeamB || TeamA->Team != TeamB->Team;
	}

	FString Name(const AActor* Who)
	{
		const APawn* Pawn = Cast<APawn>(Who);
		if (Pawn && Pawn->GetPlayerState())
		{
			return Pawn->GetPlayerState()->GetPlayerName().Left(16).ToUpper();
		}
		return Cast<APressureTarget>(Who) ? TEXT("TRAINING DUMMY") : TEXT("HOSTILE");
	}

	bool CanSee(const UWorld* World, const FVector& Eye, const AActor* Who)
	{
		if (!World || !Who)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureSight), false, Who);
		// Targets have their origin on the floor; aim at the middle of the body.
		const FVector Middle = Cast<APressureTarget>(Who) ? Who->GetActorLocation() + FVector(0.f, 0.f, 100.f) : Who->GetActorLocation();
		FHitResult Hit;
		const bool bTraceHit = World->LineTraceSingleByChannel(Hit, Eye, Middle, ECC_Visibility, Params);
		return FPressureRules::SightIsClear(bTraceHit, bTraceHit && Cast<APawn>(Hit.GetActor()) != nullptr);
	}

	AActor* AimedEnemy(const APressureCharacter* Me, const FVector& Eye, const FVector& Dir, float MaxDegrees, float Range)
	{
		AActor* Best = nullptr;
		float BestDot = FMath::Cos(FMath::DegreesToRadians(MaxDegrees));
		auto Consider = [&](AActor* Who, const FVector& Middle)
		{
			const FVector To = Middle - Eye;
			const float Dot = FVector::DotProduct(To.GetSafeNormal(), Dir);
			if (Dot > BestDot && To.Size() <= Range && IsAlive(Who) && IsEnemy(Me, Who) && CanSee(Me->GetWorld(), Eye, Who))
			{
				Best = Who;
				BestDot = Dot;
			}
		};
		for (TActorIterator<APressureCharacter> It(Me->GetWorld()); It; ++It) { Consider(*It, It->GetActorLocation()); }
		for (TActorIterator<APressureTarget> It(Me->GetWorld()); It; ++It) { Consider(*It, It->GetActorLocation() + FVector(0.f, 0.f, 100.f)); }
		return Best;
	}
}

// ---------------------------------------------------------------- component

UPressureComboComponent::UPressureComboComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

APressureCharacter* UPressureComboComponent::Character() const
{
	return Cast<APressureCharacter>(GetOwner());
}

void UPressureComboComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPressureComboComponent, Net, COND_OwnerOnly);
}

bool UPressureComboComponent::CanUse(EPressureWeapon W) const
{
	// No lock any more (2026-12-12, Declan): every weapon just has its own cooldown after it is used.
	return true;
}

void UPressureComboComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority())
	{
		ServerTick(DeltaTime);
	}
}

void UPressureComboComponent::ServerTick(float DeltaTime)
{
	APressureCharacter* Me = Character();
	if (!Me || Me->IsDead())
	{
		return;
	}
	const UPressureMovementComponent* Move = Me->GetPressureMovement();

	// ---- movement fills D to C, and shows a word for each move at D and C only
	const bool bNow[] = { Move->IsWallRunning(), Move->IsSliding(), Move->IsGrappling() };
	const bool bLatched = bNow[2] && !bWasMoving[2];
	if (!bNow[2] && bWasMoving[2] && State.Rank >= 1)
	{
		// Using the grapple in a combo gives it straight back (Quinn 2026-12-13).
		Me->ClearGrappleCooldown();
		ClientGrappleRestored();
	}
	for (int32 i = 0; i < FPressureRules::NumHeldMoves; ++i)
	{
		if (bNow[i])
		{
			const EPressureMoveKind Kind = static_cast<EPressureMoveKind>(i);
			State.Move(Kind, DeltaTime, !bWasMoving[i]);
			if (!bWasMoving[i] && FPressureRules::ShowsMoveWords(State.Rank))
			{
				ClientFeed(EPressureWeapon::Count, 1, false, FPressureRules::MoveWord(Kind));
			}
		}
		bWasMoving[i] = bNow[i];
	}
	const bool bDashNow = Move->IsDashing();
	if (bDashNow && !bWasDashing)
	{
		OnMoveEvent(EPressureMoveKind::Dash);
	}
	bWasDashing = bDashNow;
	const bool bMantling = Move->IsMantling();
	if (bMantling && !bWasMantling)
	{
		OnMoveEvent(EPressureMoveKind::Mantle);
	}
	bWasMantling = bMantling;
	// Speed pays too: nothing under 1000, the full wall-run rate at 1600.
	// Only your own legs and the grapple earn it: a weapon launch (jump pad, dash, rocket, harpoon) mutes it until you slow below 1000.
	if (bWeaponLaunched && GetWorld()->GetTimeSeconds() - LaunchedAt > 0.4f && Move->Velocity.Size2D() <= FPressureRules::MomentumStart) { bWeaponLaunched = false; }
	const float Fast = bWeaponLaunched ? 0.f : FPressureRules::MomentumFraction(Move->Velocity.Size2D());
	if (Fast > 0.f)
	{
		State.Move(EPressureMoveKind::Momentum, DeltaTime * Fast, false);
	}
	const float Past = FMath::Max(0.f, Move->Velocity.Size2D() - FPressureRules::MomentumStart);
	if (Fast > 0.f && FPressureRules::ShowsMoveWords(State.Rank))
	{
		MomentumPeak = FMath::Max(MomentumPeak, Past);
		if (MomentumShown <= 0.f || FMath::Abs(Past - MomentumShown) >= 20.f)
		{
			MomentumShown = FMath::Max(Past, 1.f);
			ClientMomentum(FMath::RoundToInt(Past), false);
		}
	}
	else if (MomentumShown > 0.f)
	{
		ClientMomentum(FMath::RoundToInt(MomentumPeak), true); // speed lost: the line locks in its final number
		MomentumShown = MomentumPeak = 0.f;
	}
	bWasFast = Fast > 0.f;

	// ---- grapple step: latching near the last enemy you hurt counts as a hit, with no damage
	AActor* Victim = LastVictim.Get();
	if (bLatched && State.Rank >= 1 && Victim && PressureCombat::IsAlive(Victim)
		&& FVector::Dist(Me->GetActorLocation(), Victim->GetActorLocation()) <= FPressureRules::GrappleStepRange
		&& PressureCombat::CanSee(GetWorld(), Me->GetPawnViewLocation(), Victim))
	{
		const float Aim = FVector::DotProduct(Me->GetBaseAimRotation().Vector(),
			(Victim->GetActorLocation() - Me->GetPawnViewLocation()).GetSafeNormal());
		if (State.Rank != 3 || Aim >= FMath::Cos(FMath::DegreesToRadians(FPressureRules::GrappleAimDegrees)))
		{
			FPressureStrike Step;
			Step.Victim = Victim;
			Step.Attack = EPressureWeapon::Grapple;
			Step.DamageScale = 0.f;
			ServerStrike(Step);
		}
	}

	// ---- timers
	const FPressureComboState::EEnd End = State.Tick(DeltaTime);
	if (End == FPressureComboState::EEnd::Dropped)
	{
		ClientRankDropped();
	}
	else if (End == FPressureComboState::EEnd::TimedOut)
	{
		State.Reset();
		ClientNote(TEXT("COMBO ENDED"));
	}


	Publish();
}

void UPressureComboComponent::Publish()
{
	APressureCharacter* Me = Character();
	if (State.Rank > Net.Rank && Me->GetPressureMovement())
	{
		// Ranking up gives half a dash charge back (Quinn 2026-12-13); the client keeps its own dash clock.
		Me->GetPressureMovement()->RestoreDashCharge(0.5f);
		ClientDashRestored();
	}
	Net.Rank = static_cast<uint8>(State.Rank);
	Net.Bar = State.BarFraction();
	Net.TimeLeft = FMath::Max(0.f, State.TimeLeft);
}

void UPressureComboComponent::Damage(const FPressureStrike& Strike, float Amount, bool bShatter)
{
	APressureCharacter* Me = Character();
	AActor* Victim = Strike.Victim;
	const FVector Point = Strike.Point, Dir = Strike.Dir;
	// Known before the damage: if this kills them, it is how the body flies.
	const FVector Throw = FPressureHitFeelRules::DeathThrow(Strike.Attack, Strike.Fling.IsNearlyZero() ? Dir : Strike.Fling);
	auto SetThrow = [Victim](const FVector& Velocity)
	{
		if (APressureCharacter* Body = Cast<APressureCharacter>(Victim)) { Body->ServerSetDeathThrow(Velocity); }
		else if (APressureTarget* Dummy = Cast<APressureTarget>(Victim)) { Dummy->ServerSetDeathThrow(Velocity); }
	};
	SetThrow(Throw);
	FHitResult Hit;
	Hit.ImpactPoint = Point;
	Hit.ImpactNormal = -Dir;
	const float Done = UGameplayStatics::ApplyPointDamage(Victim, Amount, Dir, Hit, Me->GetController(), Me, UDamageType::StaticClass());
	SetThrow(FVector::ZeroVector); // a later death by anything else just drops
	if (Done > 0.f)
	{
		Me->NoteCombat();
		Me->GetArsenal()->ServerDealt(Strike, FMath::Min(Done, FPressureGauge::DamageToFill), bShatter);
	}
}

void UPressureComboComponent::ServerStrike(const FPressureStrike& Strike)
{
	APressureCharacter* Me = Character();
	AActor* Victim = Strike.Victim;
	if (!Me || !Victim || !PressureCombat::IsAlive(Victim) || !PressureCombat::IsEnemy(Me, Victim))
	{
		return;
	}
	const int32 Rank = Strike.SourceRank >= 0 ? Strike.SourceRank : State.Rank;
	const bool bKillTrick = Strike.Trick != EPressureTrick::Count && FPressureRules::KillTrick(Strike.Trick) && !State.Jumped(Strike.Trick);
	// Frozen solid and hit hard: the ice breaks, for more damage (the Freeze Ray's payoff, 2026-12-27).
	const bool bShatter = FPressureHitFeelRules::Shatters(UPressureChillComponent::ChillOf(Victim), FPressureHitFeelRules::IsHeavy(Strike.Attack, Strike.DamageScale));
	const float Wanted = FPressureRules::StrikeDamage(Rank, Strike.DamageScale, Strike.FlatDamage) * (bShatter ? FPressureHitFeelRules::ShatterDamage : 1.f);
	const float Dealt = FPressureRules::Landed(PressureCombat::Pressure(Victim), Wanted, Rank, bKillTrick);
	LastVictim = Victim;
	if (Dealt > 0.f)
	{
		if (bShatter) { Victim->FindComponentByClass<UPressureChillComponent>()->ServerReset(); }
		Damage(Strike, Dealt, bShatter);
	}
	else if (Wanted > 0.f)
	{
		Me->NoteCombat();
		ClientNote(TEXT("HELD AT 99%  ·  REACH A TO KILL"));
	}

	if (Strike.bCountHit)
	{
		FPressureHitInfo Info;
		Info.Attack = Strike.Attack;
		const UPressureMovementComponent* Move = Me->GetPressureMovement();
		Info.bMoving = Move->IsWallRunning() || Move->IsSliding() || Move->IsGrappling();
		const ACharacter* Body = Cast<ACharacter>(Victim);
		Info.bTargetAirborne = Body && Body->GetCharacterMovement()->IsFalling();
		Info.bLongRange = FVector::Dist(Me->GetActorLocation(), Victim->GetActorLocation()) >= FPressureRules::LongRange;
		Info.Volley = Strike.Volley;
		Info.Bonus = Strike.Bonus;
		Info.Trick = Strike.Trick;
		if (State.Hit(Info))
		{
			const FString Label = bShatter && Dealt > 0.f ? TEXT("SHATTERED") : Strike.Trick == EPressureTrick::Rocket ? TEXT("ROCKET SHOT")
				: Strike.Trick == EPressureTrick::Greatsword ? TEXT("SWORD SHOT")
				: Strike.Trick == EPressureTrick::Grenade ? TEXT("GRENADE SHOT")
				: Strike.Trick == EPressureTrick::Orb ? TEXT("ORB SHOT")
				: Strike.Bonus == EPressureTrick::Pin ? TEXT("PINNED")
				: Strike.Bonus == EPressureTrick::Transform ? TEXT("TRICK CLEAVE")
				: Strike.Bonus == EPressureTrick::Skate ? TEXT("SKATE")
				: FString(FPressureArsenalRules::HitWord(Strike.Attack, State.Rank));
			ClientFeed(Strike.Attack, Strike.Landed, Strike.Bonus != EPressureTrick::Count || Strike.Trick != EPressureTrick::Count, Label);
		}
	}
	Publish();
}

int32 UPressureComboComponent::ServerNewVolley(int32 Fired)
{
	if (Volleys.Num() > 32)
	{
		Volleys.Reset(); // far older than any projectile still flying
	}
	Volleys.Add(++NextVolley).Fired = Fired;
	return NextVolley;
}

void UPressureComboComponent::ServerVolleyHit(int32 VolleyId, FPressureStrike Strike)
{
	FVolleyRecord* Volley = Volleys.Find(VolleyId);
	if (!Volley)
	{
		return;
	}
	++Volley->Landed;
	if (Volley->Landed == 2) // a burst needs two nails to count at all
	{
		const int32 Rank = Strike.SourceRank >= 0 ? Strike.SourceRank : State.Rank;
		Strike.Volley = FPressureRules::Volley(2, Volley->Fired, Rank);
		Strike.Landed = 2;
		FPressureHitInfo Plain;
		Plain.Attack = Strike.Attack;
		Volley->Extra = State.Score(Plain) * (FPressureRules::Volley(1, Volley->Fired, Rank) - 1.f);
		ServerStrike(Strike);
	}
	else if (Volley->Landed > 2 && State.Rank >= 1)
	{
		State.Extra(Volley->Extra, Strike.Attack);
		ClientFeed(Strike.Attack, 1, false, FPressureArsenalRules::HitWord(Strike.Attack, State.Rank));
	}
}

void UPressureComboComponent::DebugSetRank(int32 Rank)
{
	State.Reset();
	State.Rank = FMath::Clamp(Rank, 0, FPressureRules::MaxRank);
	if (State.Rank > 0)
	{
		State.TimeLeft = FPressureRules::ComboTime;
		State.Bar = 0.6f * FPressureRules::BarSize(State.Rank);
		// A full feed, so the whole meter can be seen and measured.
		ClientFeed(EPressureWeapon::RocketArm, 1, true, TEXT("ROCKET SHOT"));
		for (const EPressureWeapon Weapon : { EPressureWeapon::AssaultRifle, EPressureWeapon::Melee, EPressureWeapon::HandCannon, EPressureWeapon::Shotgun })
		{
			ClientFeed(Weapon, 1, false, FPressureArsenalRules::HitWord(Weapon, State.Rank));
		}
	}
	Publish();
}

void UPressureComboComponent::ServerTookHit()
{
	const float Before = State.TimeLeft;
	State.TookHit();
	if (State.TimeLeft < Before)
	{
		ClientNote(TEXT("HIT  ·  COMBO TIME CUT"));
	}
}

void UPressureComboComponent::ServerDied()
{
	State.Reset();
	LastVictim.Reset();
}

// ---------------------------------------------------------------- owner feedback

void UPressureComboComponent::ClientNote_Implementation(const FString& Text)
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->ShowNotice(Text);
	}
}

void UPressureComboComponent::ClientMomentum_Implementation(int32 Past, bool bEnded)
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->SetMomentum(Past, bEnded);
	}
}

void UPressureComboComponent::ClientFeed_Implementation(EPressureWeapon Attack, int32 Count, bool bTrick, const FString& Label)
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->AddFeed(Label, Count, bTrick);
	}
}

void UPressureComboComponent::ClientRankDropped_Implementation()
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->PlayCombatSound(TEXT("Combat/S_ComboFail"));
	}
}

void UPressureComboComponent::ClientDashRestored_Implementation()
{
	if (const APressureCharacter* Me = Character(); Me && Me->GetPressureMovement() && !Me->HasAuthority())
	{
		Me->GetPressureMovement()->RestoreDashCharge(0.5f);
	}
}

void UPressureComboComponent::ClientGrappleRestored_Implementation()
{
	if (APressureCharacter* Me = Character())
	{
		Me->ClearGrappleCooldownLocal();
		if (APressureHUD* HUD = HudOf(Me)) { HUD->ShowNotice(TEXT("GRAPPLE RESTORED")); }
	}
}

void UPressureComboComponent::BeginPlay()
{
	Super::BeginPlay();
	const APressureCharacter* Me = Character();
	if (GetOwner()->HasAuthority() && Me && Me->GetPressureMovement())
	{
		Me->GetPressureMovement()->OnMoveEvent.AddUObject(this, &UPressureComboComponent::OnMoveEvent);
	}
}

void UPressureComboComponent::OnMoveEvent(EPressureMoveKind Kind)
{
	const APressureCharacter* Me = Character();
	if (!Me || Me->IsDead())
	{
		return;
	}
	State.Move(Kind, FPressureRules::BurstSeconds(Kind), true);
	if (FPressureRules::ShowsMoveWords(State.Rank))
	{
		ClientFeed(EPressureWeapon::Count, 1, false, FPressureRules::MoveWord(Kind));
	}
	Publish();
}
