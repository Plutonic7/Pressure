// PRESSURE - the coin (2026-12-27): UPressureArsenalComponent methods. The owner throws; the server flies the coins, bends the
// shots that hit them and sends the punched ones. Rules in PressureCoin.h, the coin itself in PressureCoinActor.h.
#include "Weapons/PressureArsenalComponent.h"

#include "Combat/PressureComboComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressureHUD.h"
#include "PressureMovementComponent.h"
#include "PressureTracer.h"
#include "Sound/SoundBase.h"
#include "Weapons/PressureCoin.h"
#include "Weapons/PressureCoinActor.h"
#include "Weapons/PressureMelee.h"
#include "Weapons/PressureProjectile.h"
#include "Weapons/PressureTarget.h"

using C = FPressureCoinRules;

namespace
{
	/** Every living enemy of Me in sight of From, nearest first. */
	TArray<AActor*> EnemiesInSight(const APressureCharacter* Me, const FVector& From)
	{
		TArray<AActor*> Out;
		auto Consider = [&](AActor* Who)
		{
			if (PressureCombat::IsEnemy(Me, Who) && PressureCombat::IsAlive(Who) && FVector::Dist(From, UPressureMovementComponent::MeatHookPoint(Who)) <= C::SeekRange
				&& PressureCombat::CanSee(Me->GetWorld(), From, Who))
			{
				Out.Add(Who);
			}
		};
		for (TActorIterator<APressureCharacter> It(Me->GetWorld()); It; ++It) { Consider(*It); }
		for (TActorIterator<APressureTarget> It(Me->GetWorld()); It; ++It) { Consider(*It); }
		Out.Sort([&](const AActor& A, const AActor& B)
		{
			return FVector::DistSquared(From, UPressureMovementComponent::MeatHookPoint(&A)) < FVector::DistSquared(From, UPressureMovementComponent::MeatHookPoint(&B));
		});
		return Out;
	}
}

// ---------------------------------------------------------------- owner

void UPressureArsenalComponent::ThrowCoin()
{
	APressureCharacter* Owner = Character();
	if (!Owner || !GetWorld() || Owner->IsDead() || Owner->IsMantleArmsPlaying() || !Owner->GetCombo()->CanUse(EPressureWeapon::Coin))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	float& Next = NextShot[static_cast<int32>(EPressureWeapon::Coin)];
	if (Charges.Get(EPressureWeapon::Coin) <= 0)
	{
		const APlayerController* PC = Cast<APlayerController>(Owner->GetController());
		if (APressureHUD* HUD = PC ? PC->GetHUD<APressureHUD>() : nullptr) { HUD->ShowNotice(TEXT("NO COINS")); }
		return;
	}
	if (Now < Next)
	{
		return;
	}
	Next = Now + IntervalFor(EPressureWeapon::Coin);
	CancelInspect();
	Owner->GetPressureMovement()->ClearHoming();
	CoinFlickStart = Now; // your own hand flicks on the press; the others hear it from the server
	ServerFire(Owner->GetControlRotation().Vector(), EPressureWeapon::Coin, 0);
}

// ---------------------------------------------------------------- server

void UPressureArsenalComponent::ServerThrowCoin(const FVector& Aim)
{
	APressureCharacter* Owner = Character();
	const FVector Eye = Owner->GetPawnViewLocation();
	FVector From = Eye + Aim * 60.f;
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByObjectType(Wall, Eye, From, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PressureCoin), false, Owner)))
	{
		From = Eye; // up against a wall
	}
	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.Instigator = Owner;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APressureCoin* Coin = GetWorld()->SpawnActor<APressureCoin>(From, FRotator(0.f, Aim.Rotation().Yaw, 0.f), Params))
	{
		Coin->Throw(C::ThrowVelocity(Aim, Owner->GetVelocity()));
	}
}

void UPressureArsenalComponent::RefillCoins()
{
	if (C::Refill(Charges.Get(EPressureWeapon::Coin), FPressureArsenalRules::Spec(EPressureWeapon::Coin).MaxCharges, GetWorld()->GetTimeSeconds(), NextCoinAt))
	{
		Charges.AddOne(EPressureWeapon::Coin);
		SendCharges();
	}
}

float UPressureArsenalComponent::ShooterLag() const
{
	const APressureCharacter* Owner = Character();
	const APlayerState* State = Owner && !Owner->IsLocallyControlled() ? Owner->GetPlayerState() : nullptr;
	return State ? FMath::Clamp(State->GetPingInMilliseconds() / 1000.f, 0.f, C::MaxRewind) : 0.f;
}

void UPressureArsenalComponent::ServerRicochet(APressureCoin* First, EPressureWeapon W, float GunScale, int32 Rank)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	bool bSplit = First->SplitsNow(ShooterLag());
	int32 Coins = 1;
	FVector At = First->GetActorLocation();
	TArray<FVector_NetQuantize> Path = { At };
	First->Spend();
	// Every other coin in the open first, nearest to nearest.
	while (APressureCoin* Next = APressureCoin::Nearest(World, At))
	{
		bSplit |= Next->SplitsNow();
		At = Next->GetActorLocation();
		Path.Add(At);
		++Coins;
		Next->Spend();
	}
	TArray<FVector_NetQuantize> Ends;
	// Then your own rocket, grenade or orb in the air: the shot does to it what a direct one would.
	APressureProjectile* Explosive = nullptr;
	float Closest = C::ExplosiveRange;
	for (TActorIterator<APressureProjectile> It(World); It; ++It)
	{
		const FVector There = It->GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureCoin), false, Owner);
		if (It->IsTrickTarget(Owner) && FVector::Dist(At, There) < Closest && !World->LineTraceTestByObjectType(At, There, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Closest = FVector::Dist(At, There);
			Explosive = *It;
		}
	}
	const TArray<AActor*> Enemies = EnemiesInSight(Owner, At);
	int32 Shots = bSplit ? 2 : 1;
	if (Explosive)
	{
		const FVector There = Explosive->GetActorLocation();
		Ends.Add(There);
		Explosive->TryTrickShot(Owner, At, (There - At).GetSafeNormal(), FVector::Dist(At, There) + 1.f);
		--Shots;
	}
	// Then the nearest enemies; a split shot takes two different ones.
	for (int32 i = 0; i < FMath::Min(Shots, Enemies.Num()); ++i)
	{
		const FVector There = UPressureMovementComponent::MeatHookPoint(Enemies[i]);
		Ends.Add(There);
		FPressureStrike Strike;
		Strike.Victim = Enemies[i];
		Strike.Attack = W;
		Strike.SourceRank = Rank;
		Strike.Point = There;
		Strike.Dir = (There - At).GetSafeNormal();
		Strike.bCountHit = i == 0;
		Strike.DamageScale = C::DamageScale(GunScale, Coins);
		Strike.Bonus = EPressureTrick::Coin;
		Owner->GetCombo()->ServerStrike(Strike);
	}
	if (Ends.Num() == 0)
	{
		// Nothing to seek: off in a random direction, into whatever is there.
		const FVector Dir = FMath::VRand();
		FHitResult Wall;
		const bool bWall = World->LineTraceSingleByChannel(Wall, At, At + Dir * C::SeekRange, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(PressureCoin), false, Owner));
		Ends.Add(bWall ? FVector(Wall.ImpactPoint) : At + Dir * C::SeekRange);
		if (bWall) { MulticastBulletHoles({ Wall.ImpactPoint }, { Wall.ImpactNormal }); }
	}
	MulticastCoinShot(Path, Ends);
}

bool UPressureArsenalComponent::ServerPunchCoin(const FVector& Origin, const FVector& Aim)
{
	APressureCharacter* Owner = Character();
	UWorld* World = GetWorld();
	const float Lag = ShooterLag();
	APressureCoin* Coin = nullptr;
	float Closest = C::PunchReach;
	for (TActorIterator<APressureCoin> It(World); It; ++It)
	{
		const FVector To = It->PositionAgo(Lag) - Origin;
		if (It->CanPunch() && To.Size() < Closest && FVector::DotProduct(To.GetSafeNormal(), Aim) >= C::PunchCone)
		{
			Closest = To.Size();
			Coin = *It;
		}
	}
	if (!Coin)
	{
		return false;
	}
	const FVector From = Coin->GetActorLocation();
	const TArray<AActor*> Enemies = EnemiesInSight(Owner, From);
	FVector There;
	if (Enemies.Num() > 0)
	{
		There = UPressureMovementComponent::MeatHookPoint(Enemies[0]);
		FPressureStrike Strike;
		Strike.Victim = Enemies[0];
		Strike.Attack = EPressureWeapon::Melee;
		Strike.Point = There;
		Strike.Dir = (There - From).GetSafeNormal();
		Strike.FlatDamage = FPressureMeleeRules::Damage; // a punch is a punch, however far the coin carries it
		Strike.Bonus = EPressureTrick::Coin;
		Owner->GetCombo()->ServerStrike(Strike);
		// Up again over their head, unless a ceiling is in the way.
		FVector Over = There + FVector(0.0, 0.0, C::PunchLift);
		FHitResult Ceiling;
		if (World->LineTraceSingleByObjectType(Ceiling, There, Over, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PressureCoin), false)))
		{
			Over = FMath::Lerp(There, FVector(Ceiling.ImpactPoint), 0.8f);
		}
		Coin->Bounce(Over);
	}
	else
	{
		// Nobody in sight: to whatever you face, and up from there.
		FHitResult Wall;
		const bool bWall = World->LineTraceSingleByObjectType(Wall, From, From + Aim * C::SeekRange, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PressureCoin), false));
		There = bWall ? FVector(Wall.ImpactPoint + Wall.ImpactNormal * 15.f) : From + Aim * 2000.f;
		Coin->Bounce(There);
	}
	MulticastMeleeLanded(From);
	MulticastCoinShot({ From }, { There });
	return true;
}

// ---------------------------------------------------------------- every machine

void UPressureArsenalComponent::MulticastCoinShot_Implementation(const TArray<FVector_NetQuantize>& Path, const TArray<FVector_NetQuantize>& Ends)
{
	UWorld* World = GetWorld();
	if (!World || Path.Num() == 0 || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	const int32 Sparks = Settings && Settings->bReduceMotion ? 0 : 5;
	const FLinearColor Gold(1.f, 0.72f, 0.18f);
	USoundBase* Ping = LoadObject<USoundBase>(nullptr, TEXT("/Game/Pressure/Audio/Weapons/S_Shing"));
	for (int32 i = 0; i < Path.Num(); ++i)
	{
		if (i > 0) { APressureTracer::Spawn(World, FVector(Path[i - 1]), FVector(Path[i]), Gold, 3.f, 0.35f); }
		for (int32 k = 0; k < Sparks; ++k)
		{
			APressureTracer::Spawn(World, FVector(Path[i]), FVector(Path[i]) + FMath::VRand() * 35.f, Gold, 1.5f, 0.12f);
		}
		if (Ping) { UGameplayStatics::PlaySoundAtLocation(this, Ping, FVector(Path[i]), 0.9f, 1.3f + 0.15f * i); }
	}
	for (const FVector_NetQuantize& End : Ends)
	{
		APressureTracer::Spawn(World, FVector(Path.Last()), FVector(End), Gold, 3.f, 0.35f);
	}
}
