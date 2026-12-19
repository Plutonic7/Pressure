// PRESSURE - the server's combo: movement, hits, timers, finishers.

#include "Combat/PressureComboComponent.h"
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
	constexpr float LitGrace = 0.25f; // a shot sent just before the lights changed still counts as lit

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
	DOREPLIFETIME(UPressureComboComponent, bBoost); // enemies can see you carry it
}

bool UPressureComboComponent::CanUse(EPressureWeapon W) const
{
	// No lock any more (2026-12-12, Declan): lit weapons are only a suggestion; every weapon just has its own cooldown after it is used.
	return true;
}

bool UPressureComboComponent::WasLit(EPressureWeapon W) const
{
	const uint32 Bit = FPressureRules::Bit(W);
	return (Net.Lit & Bit) != 0 || (GetWorld()->GetTimeSeconds() - LitChanged < LitGrace && (PrevLit & Bit) != 0);
}

void UPressureComboComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (OrbitLeft > 0.f && Orbit)
	{
		OrbitLeft -= DeltaTime;
		Orbit->SetVisibility(OrbitLeft > 0.f && OrbitTarget.IsValid());
		if (OrbitTarget.IsValid())
		{
			const float Angle = OrbitLeft * 22.f;
			Orbit->SetWorldLocationAndRotation(OrbitTarget->GetActorLocation() + FVector(FMath::Cos(Angle) * 130.f, FMath::Sin(Angle) * 130.f,
				Cast<APressureTarget>(OrbitTarget.Get()) ? 100.f : 0.f), FRotator(Angle * 200.f, FMath::RadiansToDegrees(Angle), 0.f));
		}
	}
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
	if (!bNow[2] && bWasMoving[2] && State.bTree)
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
				ClientFeed(EPressureWeapon::Shoto, 1, false, FPressureRules::MoveWord(Kind));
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
	if (bLatched && State.bTree && WasLit(EPressureWeapon::Grapple) && Victim && PressureCombat::IsAlive(Victim)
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
	if (End == FPressureComboState::EEnd::TimedOut)
	{
		const int32 Ended = State.Rank;
		WeakFinisher(Ended);
		State.Reset();
		if (Ended >= 2)
		{
			ClientComboFailed();
			RestoreCooldowns();
		}
		else
		{
			ClientNote(TEXT("COMBO ENDED"));
		}
	}
	else if (End == FPressureComboState::EEnd::HeadStartExpired)
	{
		State.Reset();
		ClientNote(TEXT("HEAD START LOST"));
	}

	// ---- ultimates winding up
	for (int32 i = Ultimates.Num() - 1; i >= 0; --i)
	{
		FPending& Pending = Ultimates[i];
		AActor* Target = Pending.Target.Get();
		if (!Target || !PressureCombat::IsAlive(Target))
		{
			Ultimates.RemoveAt(i);
			continue;
		}
		if (const APressureCharacter* Fighter = Cast<APressureCharacter>(Target))
		{
			const bool bDashing = Fighter->GetPressureMovement()->IsDashing();
			Pending.bEscaped |= bDashing && !Pending.bWasDashing; // a dash started in the wind-up
			Pending.bWasDashing = bDashing;
		}
		Pending.Time -= DeltaTime;
		if (Pending.Time > 0.f)
		{
			continue;
		}
		const FVector At = Target->GetActorLocation();
		if (Pending.bEscaped)
		{
			ClientNote(TEXT("THEY DASHED CLEAR"));
		}
		else
		{
			Damage(Target, 100000.f, At, FVector::UpVector);
			// The blast around it hurts, but never finishes anyone off.
			auto Splash = [&](AActor* Other)
			{
				if (Other != Target && PressureCombat::IsAlive(Other) && PressureCombat::IsEnemy(Me, Other)
					&& FVector::Dist(At, Other->GetActorLocation()) <= FPressureRules::UltimateSplashRadius)
				{
					Damage(Other, FPressureRules::Landed(PressureCombat::Pressure(Other), FPressureRules::UltimateSplash, 0, false), Other->GetActorLocation(), FVector::UpVector);
				}
			};
			for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { Splash(*It); }
			for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Splash(*It); }
		}
		Ultimates.RemoveAt(i);
	}

	Publish();
}

void UPressureComboComponent::Publish()
{
	APressureCharacter* Me = Character();
	EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
	Me->GetArsenal()->GetSlots(Slots);
	const uint32 Lit = State.Lit(Slots, Me->GetArsenal()->ReadyMask());
	if (Lit != Net.Lit)
	{
		const bool bGrappleLit = (Lit & ~Net.Lit & FPressureRules::Bit(EPressureWeapon::Grapple)) != 0;
		PrevLit = Net.Lit;
		LitChanged = GetWorld()->GetTimeSeconds();
		if (bGrappleLit && State.bTree)
		{
			Me->ClearGrappleCooldown();
		}
	}
	if (State.Rank > Net.Rank && Me->GetPressureMovement())
	{
		// Ranking up gives half a dash charge back (Quinn 2026-12-13); the client keeps its own dash clock.
		Me->GetPressureMovement()->RestoreDashCharge(0.5f);
		ClientDashRestored();
	}
	Net.Rank = static_cast<uint8>(State.Rank);
	Net.Bar = State.BarFraction();
	Net.bTree = State.bTree;
	Net.TimeLeft = FMath::Max(0.f, State.TimeLeft);
	Net.HeadStart = State.bTree ? 0.f : FMath::Max(0.f, State.HeadStartLeft);
	Net.Lit = Lit;
	Net.Element = State.Element;
	Net.Shape = State.Shape;
}

void UPressureComboComponent::Damage(AActor* Victim, float Amount, const FVector& Point, const FVector& Dir)
{
	APressureCharacter* Me = Character();
	FHitResult Hit;
	Hit.ImpactPoint = Point;
	Hit.ImpactNormal = -Dir;
	const float Done = UGameplayStatics::ApplyPointDamage(Victim, Amount, Dir, Hit, Me->GetController(), Me, UDamageType::StaticClass());
	if (Done > 0.f)
	{
		Me->NoteCombat();
		Me->GetArsenal()->ServerDealt(Victim, FMath::Min(Done, FPressureGauge::DamageToFill), Point, Dir);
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
	const float Wanted = FPressureRules::Damage(Rank) * Strike.DamageScale;
	const float Dealt = FPressureRules::Landed(PressureCombat::Pressure(Victim), Wanted, Rank, bKillTrick);
	LastVictim = Victim;
	if (Dealt > 0.f)
	{
		Damage(Victim, Dealt, Strike.Point, Strike.Dir);
	}
	else if (Wanted > 0.f)
	{
		Me->NoteCombat();
		ClientNote(TEXT("HELD AT 99%  ·  REACH A TO KILL"));
	}

	const int32 Before = State.Rank;
	if (Strike.Trick == EPressureTrick::PerfectParry)
	{
		State.Trick(Strike.Trick, EPressureWeapon::Shoto);
		ClientFeed(Strike.Attack, 1, true, TEXT("PERFECT PARRY"));
	}
	else if (!Strike.bReturn && Strike.bCountHit)
	{
		FPressureHitInfo Info;
		Info.Attack = Strike.Attack;
		{ const EPressureFireMode M = FPressureArsenalRules::Spec(Strike.Attack).Mode; Info.bMelee = M == EPressureFireMode::Melee || M == EPressureFireMode::Dash; } // whip, shoto, greatsword
		const UPressureMovementComponent* Move = Me->GetPressureMovement();
		Info.bMoving = Move->IsWallRunning() || Move->IsSliding() || Move->IsGrappling();
		const ACharacter* Body = Cast<ACharacter>(Victim);
		Info.bTargetAirborne = Body && Body->GetCharacterMovement()->IsFalling();
		Info.bLongRange = FVector::Dist(Me->GetActorLocation(), Victim->GetActorLocation()) >= FPressureRules::LongRange;
		Info.Volley = Strike.Volley;
		Info.bLit = FPressureRules::LitForStrike(Strike.LitAtFire, WasLit(Strike.Attack));
		Info.Bonus = Strike.Bonus;
		Info.Trick = Strike.Trick;
		if (State.Hit(Info))
		{
			const FString Label = Strike.bSmacked ? TEXT("AXE SMACK")
				: Strike.Trick == EPressureTrick::Rocket ? TEXT("ROCKET SHOT")
				: Strike.Trick == EPressureTrick::Greatsword ? TEXT("SWORD SHOT")
				: Strike.Trick == EPressureTrick::Grenade ? TEXT("GRENADE SHOT")
				: Strike.Trick == EPressureTrick::Orb ? TEXT("ORB SHOT")
				: Strike.Bonus == EPressureTrick::Pin ? TEXT("PINNED")
				: Strike.Bonus == EPressureTrick::Transform ? TEXT("TRICK CLEAVE")
				: FString(FPressureArsenalRules::HitWord(Strike.Attack, State.Rank));
			ClientFeed(Strike.Attack, Strike.Landed, Strike.Bonus != EPressureTrick::Count || Strike.Trick != EPressureTrick::Count, Label);
		}
	}
	if (State.Rank >= 4 && Before < 4)
	{
		Finisher(Strike);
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
	if (Strike.Attack == EPressureWeapon::Coin)
	{
		Strike.bCountHit = Volley->Landed == 1; // two coins: two damage events, one hit
		ServerStrike(Strike);
		return;
	}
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
	else if (Volley->Landed > 2 && State.bTree)
	{
		const int32 Before = State.Rank;
		State.Extra(Volley->Extra, Strike.Attack);
		ClientFeed(Strike.Attack, 1, false, FPressureArsenalRules::HitWord(Strike.Attack, State.Rank));
		if (State.Rank >= 4 && Before < 4)
		{
			Finisher(Strike);
		}
	}
}

void UPressureComboComponent::ServerParried()
{
	const int32 Before = State.Rank;
	State.Parry();
	ClientFeed(EPressureWeapon::Shoto, 1, true, TEXT("PARRY"));
	if (State.Rank >= 4 && Before < 4)
	{
		FPressureStrike Strike;
		Strike.Victim = LastVictim.Get();
		Strike.Trick = EPressureTrick::Parry;
		Finisher(Strike);
	}
	Publish();
}

void UPressureComboComponent::Finisher(const FPressureStrike& Strike)
{
	APressureCharacter* Me = Character();
	// A parry that reaches S always gives the ultimate.
	const bool bParryS = Strike.Trick == EPressureTrick::Parry || Strike.Trick == EPressureTrick::PerfectParry;
	const EPressureWeapon Payoff = bParryS ? EPressureWeapon::Count : State.Payoff;
	const FString Word = FPressureRules::FinisherWord(State.Element, State.Shape, Payoff, Strike.bSmacked);
	const FPressureRules::FFinisherSound Sound = FPressureRules::FinisherSoundFor(State.Element, State.Shape, Payoff, Strike.bSmacked);
	const bool bHadBoost = bBoost;
	const bool bMeleeS = FPressureRules::MostlyMelee(State.MeleeHits, State.AllHits);
	bBoost = false;

	if (Payoff == EPressureWeapon::Shoto && !Strike.bSmacked)
	{
		Vent(FPressureRules::BigVent);
	}
	else if (Payoff == EPressureWeapon::Grapple && !Strike.bSmacked)
	{
		bBoost = true;
	}
	else if (Strike.Victim && PressureCombat::IsAlive(Strike.Victim))
	{
		Ultimates.Add({ Strike.Victim, FPressureRules::UltimateWindUp, false, false });
		if (APressureCharacter* Target = Cast<APressureCharacter>(Strike.Victim))
		{
			Target->GetCombo()->ClientWarn(FPressureRules::UltimateWindUp, Word);
		}
		if (Strike.bSmacked)
		{
			MulticastCyclone(Strike.Victim);
		}
	}
	if (bMeleeS)
	{
		Vent(FPressureRules::MeleeSVent);
		ClientNote(FString::Printf(TEXT("MELEE S  ·  -%.0f%% PRESSURE"), FPressureRules::MeleeSVent));
	}
	if (bHadBoost)
	{
		Vent(FPressureRules::BigVent); // proposal: the saved boost pays out as an extra vent
		ClientNote(FString::Printf(TEXT("BOOST  ·  -%.0f%% PRESSURE"), FPressureRules::BigVent));
	}
	if (APressurePlayerState* Mine = Me->GetPlayerState<APressurePlayerState>())
	{
		++Mine->SCombos;
	}
	State.Reset();
	RestoreCooldowns();
	ClientFinisher(Word, false, Sound.Theme, Sound.Shape, Sound.Effect, Sound.Special);
}

void UPressureComboComponent::WeakFinisher(int32 Rank)
{
	AActor* Victim = LastVictim.Get();
	if (Rank < 2 || Rank > 3)
	{
		return;
	}
	if (Victim && PressureCombat::IsAlive(Victim))
	{
		const float Amount = Rank == 3 ? FPressureRules::WeakFinisherA : FPressureRules::WeakFinisherB;
		const float Dealt = FPressureRules::Landed(PressureCombat::Pressure(Victim), Amount, Rank, false);
		if (Dealt > 0.f)
		{
			Damage(Victim, Dealt, Victim->GetActorLocation(), FVector::UpVector);
		}
	}
	// Failing at A: the S word it was building, weakened (WEAK TOXIN); at B only the opening weapon is known.
	const FString Name = Rank == 3 ? FPressureRules::UltimateWord(State.Element, State.Shape) : FString(FPressureRules::ElementWord(State.Element));
	ClientFinisher(FString::Printf(TEXT("WEAK %s"), *Name), true, -1, -1, -1, -1);
}

void UPressureComboComponent::Vent(float Percent)
{
	Character()->ServerVent(Percent);
}

void UPressureComboComponent::RestoreCooldowns()
{
	APressureCharacter* Me = Character();
	Me->GetArsenal()->ServerRestore();
	Me->GetHarpoon()->ServerRestore();
	Me->ClearGrappleCooldown();
	ClientRestored();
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
	bBoost = false;
	Ultimates.Reset();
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

void UPressureComboComponent::ClientFinisher_Implementation(const FString& Word, bool bShatter, int32 Theme, int32 Shape, int32 Effect, int32 Special)
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		FPressureRules::FFinisherSound Sound;
		Sound.Theme = Theme;
		Sound.Shape = Shape;
		Sound.Effect = Effect;
		Sound.Special = Special;
		HUD->ShowFinisher(Word, bShatter, Sound);
	}
	if (!bShatter) // a real S finisher lands with a jolt; a weak one doesn't
	{
		APressureCameraManager::ShakePawn(Character(), FPressureShakeRules::FinisherTrauma);
	}
}

void UPressureComboComponent::ClientComboFailed_Implementation()
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->PlayCombatSound(TEXT("Combat/S_ComboFail"));
	}
}

void UPressureComboComponent::ClientWarn_Implementation(float Seconds, const FString& Word)
{
	if (APressureHUD* HUD = HudOf(Character()))
	{
		HUD->ShowWarning(Word, Seconds);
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

void UPressureComboComponent::ClientRestored_Implementation()
{
	APressureCharacter* Me = Character();
	if (!Me)
	{
		return;
	}
	Me->GetArsenal()->OwnerRestore();
	Me->ClearGrappleCooldownLocal();
	if (APressureHUD* HUD = HudOf(Me))
	{
		HUD->ShowNotice(TEXT("COOLDOWNS RESTORED"));
	}
}

void UPressureComboComponent::MulticastCyclone_Implementation(AActor* Target)
{
	if (GetNetMode() == NM_DedicatedServer || !Target)
	{
		return;
	}
	if (!Orbit)
	{
		Orbit = NewObject<UStaticMeshComponent>(GetOwner());
		Orbit->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Orbit->SetCollisionProfileName(TEXT("NoCollision"));
		Orbit->SetAbsolute(true, true, true);
		Orbit->RegisterComponent();
		Orbit->SetWorldScale3D(FVector(0.7f, 0.08f, 0.35f));
	}
	OrbitTarget = Target;
	OrbitLeft = FPressureRules::UltimateWindUp;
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
		ClientFeed(EPressureWeapon::Shoto, 1, false, FPressureRules::MoveWord(Kind));
	}
	Publish();
}
