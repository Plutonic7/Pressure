// PRESSURE - everything that flies.

#include "PressureProjectile.h"
#include "Combat/PressureComboComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "PressureCharacter.h"
#include "Weapons/PressureTarget.h"
#include "PressureTracer.h"
#include "Weapons/PressureArsenalComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float RocketSelfKnockback = 900.f;
	constexpr float AxeOutTime = 0.4f;      // about 10 m before it turns back
	constexpr float AxeCatchRange = 150.f;
	constexpr float SmackSpeedScale = 2.2f;
	constexpr float RallySpeedStep = 1.35f;
	constexpr float RallySpeedCap = 2.5f;
	constexpr float HomingDegrees = 90.f;   // "homes gently": degrees it can turn per second
	constexpr float ProjectileLife = 5.f;
	constexpr float SlowRange = FPressureRules::ShotSlowRange;
	constexpr float SlowSpeed = FPressureRules::ShotSlowSpeed;
}

APressureProjectile::APressureProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true);
	InitialLifeSpan = ProjectileLife;

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->InitSphereRadius(6.f);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_WorldDynamic);
	Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	RootComponent = Sphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetCollisionProfileName(TEXT("NoCollision"));
	Mesh->SetupAttachment(Sphere);

	Trail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trail"));
	Trail->SetStaticMesh(Cube.Object);
	Trail->SetCollisionProfileName(TEXT("NoCollision"));
	Trail->SetCastShadow(false);
	Trail->SetupAttachment(Sphere);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
}

void APressureProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APressureProjectile, Weapon);
	DOREPLIFETIME(APressureProjectile, bCore);
	DOREPLIFETIME(APressureProjectile, Source);
	DOREPLIFETIME(APressureProjectile, HomingTarget);
	DOREPLIFETIME(APressureProjectile, Rally);
	DOREPLIFETIME(APressureProjectile, bReturning);
	DOREPLIFETIME(APressureProjectile, bSmackUsed);
	DOREPLIFETIME(APressureProjectile, bShuriken);
}

void APressureProjectile::Init(EPressureWeapon InWeapon, AActor* InSource, float Speed, int32 InRank)
{
	Weapon = InWeapon;
	Source = InSource;
	SourceRank = InRank;
	FuseLeft = FPressureArsenalRules::GrenadeFuse;
	NextZap = FPressureArsenalRules::OrbZapEvery;
	OnRep_Look();
	Fly(GetActorForwardVector(), Speed);
	if (InSource)
	{
		Sphere->IgnoreActorWhenMoving(InSource, true);
	}
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &APressureProjectile::OnPawn);
	Movement->OnProjectileStop.AddDynamic(this, &APressureProjectile::OnWorld);
}

void APressureProjectile::SetVolley(int32 Id, int32 InRank, float InDamageScale)
{
	VolleyId = Id;
	SourceRank = InRank;
	DamageScale = InDamageScale;
}

float APressureProjectile::GetSpeed() const
{
	return GetVelocity().Size();
}

void APressureProjectile::Fly(const FVector& Dir, float Speed)
{
	Movement->SetUpdatedComponent(Sphere); // a wall stop detaches it
	Movement->Velocity = Dir.GetSafeNormal() * Speed;
	Movement->UpdateComponentVelocity();
}

void APressureProjectile::OnRep_Look()
{
	FVector Size(0.2f, 0.02f, 0.02f);
	switch (Weapon)
	{
	case EPressureWeapon::RocketArm: Size = FVector(0.4f, 0.14f, 0.14f); break;
	case EPressureWeapon::Axe:       Size = FVector(0.55f, 0.06f, 0.3f); break;
	case EPressureWeapon::Coin:      Size = FVector(0.1f, 0.1f, 0.03f); break;
	case EPressureWeapon::GrenadeLauncher: Size = FVector(0.12f, 0.1f, 0.1f); break;
	case EPressureWeapon::StakeGun:  Size = FVector(0.6f, 0.03f, 0.03f); break;
	case EPressureWeapon::ReactorOrb: Size = FVector(0.32f, 0.32f, 0.32f); break;
	default: break;
	}
	// Grenades fall and bounce off the level (and stop for good only on an enemy or when the fuse runs out); the orb is big.
	const bool bGrenade = Weapon == EPressureWeapon::GrenadeLauncher;
	if (bCore)
	{
		Size = FVector(0.1f, 0.1f, 0.1f); // a small glowing ball
	}
	Movement->ProjectileGravityScale = bCore ? FPressureArsenalRules::CoreGravity : bGrenade && !bParried ? FPressureArsenalRules::GrenadeGravity : 0.f;
	Movement->bShouldBounce = bGrenade;
	Movement->Bounciness = FPressureArsenalRules::GrenadeBounciness;
	Movement->bRotationFollowsVelocity = !bGrenade && !bCore;
	Sphere->SetSphereRadius(Weapon == EPressureWeapon::ReactorOrb ? 22.f : bGrenade || bCore ? 9.f : 6.f);
	// The rough Blender part, if it is imported (ArtSource/Weapons/<Weapon>/Parts): the shell, the stake, the reactor core.
	{
		const TCHAR* Part = bCore ? nullptr : Weapon == EPressureWeapon::GrenadeLauncher ? TEXT("/Game/Pressure/Arsenal/GrenadeShell/SM_GrenadeShell_Rough")
			: Weapon == EPressureWeapon::StakeGun ? TEXT("/Game/Pressure/Arsenal/Stake/SM_Stake_Rough")
			: Weapon == EPressureWeapon::ReactorOrb ? TEXT("/Game/Pressure/Arsenal/ReactorCore/SM_ReactorCore_Rough") : nullptr;
		UStaticMesh* Rough = Part && FPackageName::DoesPackageExist(Part) ? LoadObject<UStaticMesh>(nullptr, Part) : nullptr;
		if (Rough && Mesh->GetStaticMesh() != Rough)
		{
			Mesh->SetStaticMesh(Rough);
		}
		if (Rough)
		{
			Size = FVector::OneVector;
		}
	}
	if (bShuriken)
	{
		// Two thin flat squares crossed at 45 degrees: an eight-point star about 18 cm across, dark steel.
		Size = FVector(0.13f, 0.13f, 0.012f);
		UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Arena/Materials/MI_AR_Steel"));
		if (Steel) { Mesh->SetMaterial(0, Steel); }
		if (!StarB)
		{
			StarB = NewObject<UStaticMeshComponent>(this, TEXT("StarB"));
			StarB->SetStaticMesh(Mesh->GetStaticMesh());
			StarB->SetCollisionProfileName(TEXT("NoCollision"));
			StarB->SetupAttachment(Mesh);
			StarB->SetRelativeRotation(FRotator(0.f, 45.f, 0.f));
			if (Steel) { StarB->SetMaterial(0, Steel); }
			StarB->RegisterComponent();
		}
	}
	// Each rally return burns bigger.
	Mesh->SetRelativeScale3D(Size * (1.f + 0.35f * FMath::Min<int32>(Rally, 4)));
	if (Rally > 0)
	{
		if (UMaterialInterface* Hot = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pressure/Arena/Materials/MI_AR_E_Red")))
		{
			Mesh->SetMaterial(0, Hot);
		}
	}
	if (Trail && GetNetMode() != NM_DedicatedServer)
	{
		FLinearColor Colour(1.f, 0.7f, 0.25f); // nails and blades: amber
		switch (Weapon)
		{
		case EPressureWeapon::RocketArm: Colour = FLinearColor(1.f, 0.4f, 0.08f); break;
		case EPressureWeapon::Axe:       Colour = FLinearColor(0.75f, 0.85f, 1.f); break;
		case EPressureWeapon::Coin:      Colour = FLinearColor(1.f, 0.85f, 0.3f); break;
		case EPressureWeapon::GrenadeLauncher: Colour = FLinearColor(1.f, 0.55f, 0.1f); break;
		case EPressureWeapon::StakeGun:  Colour = FLinearColor(0.9f, 0.9f, 0.85f); break;
		case EPressureWeapon::ReactorOrb: Colour = FLinearColor(0.2f, 0.95f, 1.f); break; // reactor cyan
		default: break;
		}
		if (bCore)
		{
			Colour = FLinearColor(1.f, 0.75f, 0.2f); // the core: hot yellow
		}
		if (Rally > 0)
		{
			Colour = FLinearColor(1.f, 0.12f, 0.1f); // a rallied shot burns red
		}
		TrailPaint = APressureTracer::Paint(Trail, Colour);
	}
	// The returning axe passes through walls to get back to you.
	Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, bReturning ? ECR_Ignore : ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_WorldDynamic, bReturning ? ECR_Ignore : ECR_Block);
}

void APressureProjectile::PostNetReceiveVelocity(const FVector& NewVelocity)
{
	Movement->SetUpdatedComponent(Sphere);
	Movement->Velocity = NewVelocity;
}

void APressureProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The streak behind it is as long as it travels in a twentieth of a second, so a fast rocket leaves a long one.
	if (bShuriken)
	{
		Mesh->AddLocalRotation(FRotator(0.f, 1260.f * DeltaSeconds, 0.f)); // spins flat, three and a half turns a second
	}
	if (Trail)
	{
		const float Length = FPressureTracerRules::TrailLength(GetVelocity().Size());
		const float Width = Weapon == EPressureWeapon::ReactorOrb ? 26.f : Weapon == EPressureWeapon::RocketArm ? 9.f : Weapon == EPressureWeapon::Axe || Weapon == EPressureWeapon::GrenadeLauncher ? 5.f : 2.f;
		Trail->SetRelativeLocation(FVector(-Length * 0.5f, 0.f, 0.f));
		Trail->SetRelativeScale3D(FVector(Length / 100.f, Width / 100.f, Width / 100.f));
	}
	if (!HasAuthority())
	{
		return;
	}
	if (IsFused() && !bSpent)
	{
		FuseLeft -= DeltaSeconds;
		if (FuseLeft <= 0.f)
		{
			Detonate(1.f, EPressureTrick::Count);
			return;
		}
	}
	if (Weapon == EPressureWeapon::ReactorOrb && !bSpent && !bParried)
	{
		NextZap -= DeltaSeconds;
		if (NextZap <= 0.f)
		{
			NextZap += FPressureArsenalRules::OrbZapEvery;
			Zap();
		}
	}
	if (!IsFused()) // a falling grenade or core keeps its arc
	{
		SlowNearTargets(DeltaSeconds);
	}
	if (CruiseSpeed <= 0.f)
	{
		Age += DeltaSeconds; // a slowed axe must not turn back before it arrives
	}
	if (Weapon == EPressureWeapon::Axe && !bParried)
	{
		if (!bReturning && !bSmacked && Age >= AxeOutTime)
		{
			StartReturn();
		}
		if (bReturning)
		{
			const FVector To = Source ? Source->GetActorLocation() - GetActorLocation() : FVector::ZeroVector;
			if (!Source || To.Size() <= AxeCatchRange)
			{
				Destroy(); // caught
				return;
			}
			Fly(To, FPressureArsenalRules::Spec(Weapon).ProjectileSpeed);
			return;
		}
	}
	if (HomingTarget && PressureCombat::IsAlive(HomingTarget))
	{
		const FVector Aim = HomingTarget->GetActorLocation() + FVector(0.f, 0.f, HomingTarget->IsA<APawn>() ? 0.f : 100.f);
		const FVector Now = GetVelocity().GetSafeNormal();
		const FVector Want = (Aim - GetActorLocation()).GetSafeNormal();
		const float Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Now, Want), -1.f, 1.f));
		if (Angle > KINDA_SMALL_NUMBER)
		{
			const float Step = FMath::Min(1.f, FMath::DegreesToRadians(HomingDegrees) * DeltaSeconds / Angle);
			Fly(FMath::Lerp(Now, Want, Step), GetSpeed());
		}
	}
}

void APressureProjectile::SlowNearTargets(float DeltaSeconds)
{
	bool bClosing = false;
	const float Reach = SlowRange + GetSpeed() * DeltaSeconds;
	for (TActorIterator<APressureCharacter> It(GetWorld()); It && !bReturning && !bClosing; ++It)
	{
		bClosing = *It != Source && !It->IsDead() && !AlreadyHit.Contains(*It) && PressureCombat::IsEnemy(Source, *It)
			&& FVector::Dist(GetActorLocation(), It->GetActorLocation()) <= Reach && SecondsToHit(*It) < 100.f;
	}
	if (bClosing && CruiseSpeed <= 0.f && GetSpeed() > SlowSpeed)
	{
		CruiseSpeed = GetSpeed();
		Fly(GetVelocity(), SlowSpeed);
	}
	else if (!bClosing && CruiseSpeed > 0.f)
	{
		Fly(GetVelocity(), CruiseSpeed);
		CruiseSpeed = 0.f;
	}
}

void APressureProjectile::StartReturn()
{
	CruiseSpeed = 0.f;
	bReturning = true;
	HomingTarget = nullptr;
	OnRep_Look();
	SetLifeSpan(ProjectileLife);
}

bool APressureProjectile::CanBeParriedBy(const APressureCharacter* Who) const
{
	// Everything that flies can be parried.
	return !bReturning && Who && Source != Who && PressureCombat::IsEnemy(Who, Source);
}

float APressureProjectile::SecondsToHit(const AActor* Who) const
{
	const FVector Velocity = GetVelocity();
	const float Speed = Velocity.Size();
	const FVector To = Who->GetActorLocation() - GetActorLocation();
	const float Along = Speed > 1.f ? FVector::DotProduct(To, Velocity / Speed) : -1.f;
	if (Along <= 0.f || (To - Velocity / Speed * Along).Size() > 160.f) // passing wide
	{
		return 100.f;
	}
	return FPressureRules::SecondsToReach(To.Size(), Speed);
}

bool APressureProjectile::CanBeSmackedBy(const APressureCharacter* Who) const
{
	return Weapon == EPressureWeapon::Axe && bReturning && !bSmackUsed && Who && Source == Who;
}

void APressureProjectile::Reflect(APressureCharacter* By, bool bIsPerfect, int32 InRank)
{
	AActor* Sender = Source;
	if (Source)
	{
		Sphere->IgnoreActorWhenMoving(Source, false);
	}
	Source = By;
	Sphere->IgnoreActorWhenMoving(By, true);
	HomingTarget = Sender;
	Rally = static_cast<uint8>(FMath::Min(Rally + 1, 250));
	bParried = true;
	bPerfect = bIsPerfect;
	bSmacked = false;
	bTrickShot = false;
	SourceRank = InRank;
	VolleyId = 0;
	DamageScale = 1.f;
	AlreadyHit.Reset();
	const float Base = FMath::Max(FPressureArsenalRules::Spec(Weapon).ProjectileSpeed, 1500.f);
	const float Speed = FMath::Min((CruiseSpeed > 0.f ? CruiseSpeed : GetSpeed()) * RallySpeedStep, Base * RallySpeedCap);
	CruiseSpeed = 0.f;
	const FVector Back = Sender ? Sender->GetActorLocation() + FVector(0.f, 0.f, Sender->IsA<APawn>() ? 0.f : 100.f) - GetActorLocation()
		: -GetVelocity();
	SetLifeSpan(ProjectileLife);
	OnRep_Look();
	Fly(Back, Speed);
}

void APressureProjectile::Smack(const FVector& Dir, AActor* Target, int32 InRank)
{
	bSmackUsed = true; // one smack per throw
	bSmacked = true;
	bReturning = false;
	CruiseSpeed = 0.f;
	HomingTarget = Target;
	SourceRank = InRank;
	AlreadyHit.Reset();
	SetLifeSpan(ProjectileLife);
	OnRep_Look();
	Fly(Dir, FPressureArsenalRules::Spec(Weapon).ProjectileSpeed * SmackSpeedScale);
}

void APressureProjectile::TryTrickShot(APressureCharacter* By, const FVector& Origin, const FVector& Dir, float Range)
{
	// Your own grenade or reactor orb, shot out of the air: it goes off at once, half as wide again (Quake / ULTRAKILL).
	if ((IsFused() || Weapon == EPressureWeapon::ReactorOrb) && Source == By && !bParried && !bSpent
		&& FMath::PointDistToSegment(GetActorLocation(), Origin, Origin + Dir * Range) <= FPressureArsenalRules::ShotDetonationReach)
	{
		SourceRank = -1; // judged at your rank as it goes off
		LitAtFire = -1;
		Detonate(FPressureArsenalRules::ShotDetonationRadius, IsFused() ? EPressureTrick::Grenade : EPressureTrick::Orb);
		return;
	}
	if (Weapon != EPressureWeapon::RocketArm || Source != By || bTrickShot || bParried
		|| FMath::PointDistToSegment(GetActorLocation(), Origin, Origin + Dir * Range) > 70.f)
	{
		return;
	}
	bTrickShot = true;
	SourceRank = -1; // judged at your rank when it lands
	LitAtFire = -1;
	AActor* Target = PressureCombat::AimedEnemy(By, Origin, Dir, 20.f, 6000.f);
	HomingTarget = Target;
	Rally = 1; // burns bright
	OnRep_Look();
	const FVector Out = Target ? Target->GetActorLocation() - GetActorLocation() : Dir;
	Fly(Out, GetSpeed() * 1.5f);
}

void APressureProjectile::OnPawn(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool bFromSweep, const FHitResult& Hit)
{
	if (!HasAuthority() || bSpent || bReturning || !Other || Other == Source || AlreadyHit.Contains(Other)
		|| !PressureCombat::IsAlive(Other) || !PressureCombat::IsEnemy(Source, Other))
	{
		return;
	}
	FHitResult At = Hit;
	if (!bFromSweep)
	{
		At.ImpactPoint = GetActorLocation();
	}
	Impact(Other, At);
}

void APressureProjectile::OnWorld(const FHitResult& Hit)
{
	if (!HasAuthority())
	{
		return;
	}
	if (Weapon == EPressureWeapon::Axe && !bParried)
	{
		StartReturn();
		return;
	}
	if (Weapon == EPressureWeapon::GrenadeLauncher && !bParried)
	{
		return; // came to rest: it waits for its fuse
	}
	Impact(nullptr, Hit);
}

void APressureProjectile::Impact(AActor* Direct, const FHitResult& Hit)
{
	if (bSpent || !HasAuthority())
	{
		return;
	}
	const FVector Point = Direct ? FVector(Hit.ImpactPoint) : FVector(Hit.ImpactPoint) + Hit.ImpactNormal * 10.f;
	if (Direct)
	{
		AlreadyHit.Add(Direct);
		const FVector Along = GetVelocity().IsNearlyZero() ? GetActorForwardVector() : GetVelocity().GetSafeNormal();
		const bool bPinned = Weapon == EPressureWeapon::StakeGun && StakePinsVictim(Direct, Along);
		HitBonus = bPinned ? EPressureTrick::Pin : EPressureTrick::Count;
		Deal(Direct, Along, Point, true);
		HitBonus = EPressureTrick::Count;
		if (Weapon == EPressureWeapon::StakeGun)
		{
			StakeAfterHit(Direct, Along, bPinned);
		}
	}
	if (!Direct && Weapon == EPressureWeapon::Nailgun) // a nail that sticks in the level leaves a hole
	{
		if (const APressureCharacter* Shooter = Cast<APressureCharacter>(Source)) { if (UPressureArsenalComponent* Arsenal = Shooter->GetArsenal()) { Arsenal->ShowBulletHoles({ FVector_NetQuantize(Hit.ImpactPoint) }, { FVector_NetQuantizeNormal(Hit.ImpactNormal) }); } }
	}
	if (Weapon == EPressureWeapon::Axe && !bParried)
	{
		if (bSmacked)
		{
			StartReturn(); // it comes home to be caught
		}
		return; // thrown out: flies on and returns
	}
	bSpent = true;
	if (BlastRadius() > 0.f)
	{
		Splash(Direct ? GetActorLocation() : Point, Direct);
	}
	Destroy();
}

void APressureProjectile::Splash(const FVector& At, AActor* Direct)
{
	const float Radius = BlastRadius() * SplashScale;
	// Every machine sees and feels it (sent through the shooter, as this actor is about to go).
	if (const APressureCharacter* Shooter = Cast<APressureCharacter>(Source))
	{
		if (UPressureArsenalComponent* Arsenal = Shooter->GetArsenal()) { Arsenal->ShowBlast(At, Radius, Weapon); }
	}
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(PressureSplash), false, this));
	TArray<AActor*, TInlineAllocator<8>> Seen;
	bool bCounted = Direct != nullptr;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Victim == Direct || Seen.Contains(Victim))
		{
			continue;
		}
		Seen.Add(Victim);
		if (!PressureCombat::CanSee(GetWorld(), At, Victim))
		{
			continue;
		}
		const FVector Away = Victim->GetActorLocation() - At;
		if (Victim == Source)
		{
			// Your own blast: a quarter of the damage, never finishing you off unless you are almost full, and a push (rocket jump).
			APressureCharacter* Self = Cast<APressureCharacter>(Victim);
			if (Self && !Self->IsDead())
			{
				const float Falloff = FMath::Clamp(1.f - Away.Size() / Radius, 0.f, 1.f);
				Self->ServerLaunch(Self->GetVelocity() + Away.GetSafeNormal() * RocketSelfKnockback * Falloff); // keeps your momentum
				const float Hurt = FPressureArsenalRules::SelfDamage(BlastSelfDamage() * Falloff, Self->GetPressure());
				UGameplayStatics::ApplyDamage(Self, Hurt, Self->GetController(), Self, UDamageType::StaticClass());
			}
			continue;
		}
		if (PressureCombat::IsEnemy(Source, Victim) && PressureCombat::IsAlive(Victim))
		{
			Deal(Victim, Away.GetSafeNormal(), Victim->GetActorLocation() - Away.GetSafeNormal() * 30.f, !bCounted);
			bCounted = true;
		}
	}
}

void APressureProjectile::Deal(AActor* Victim, const FVector& Dir, const FVector& Point, bool bCountHit)
{
	APressureCharacter* Fighter = Cast<APressureCharacter>(Source);
	if (!Fighter)
	{
		// A training dummy's shot: stings, but never kills.
		UGameplayStatics::ApplyDamage(Victim, FPressureRules::Landed(PressureCombat::Pressure(Victim), FPressureRules::Damage(2), 2, false), nullptr, Source, UDamageType::StaticClass());
		return;
	}
	if (Fighter->IsDead())
	{
		return;
	}
	FPressureStrike Strike;
	Strike.Victim = Victim;
	Strike.Attack = Weapon;
	Strike.SourceRank = SourceRank;
	Strike.LitAtFire = LitAtFire;
	Strike.Point = Point;
	Strike.Dir = Dir;
	Strike.bCountHit = bCountHit;
	Strike.DamageScale = DamageScale;
	Strike.bReturn = bParried;
	if (bParried && bPerfect)
	{
		Strike.Trick = EPressureTrick::PerfectParry;
	}
	else if (bTrickShot)
	{
		Strike.Trick = EPressureTrick::Rocket;
	}
	else if (BlastTrick != EPressureTrick::Count)
	{
		Strike.Trick = BlastTrick; // a grenade or orb shot out of the air
	}
	if (HitBonus != EPressureTrick::Count)
	{
		Strike.Bonus = HitBonus; // the stake's pin
	}
	if (bSmacked)
	{
		Strike.bSmacked = true;
		Strike.Bonus = EPressureTrick::AxeSmack;
	}
	if (Weapon == EPressureWeapon::Coin)
	{
		Strike.Bonus = EPressureTrick::Coin;
	}
	if (VolleyId != 0)
	{
		Fighter->GetCombo()->ServerVolleyHit(VolleyId, Strike);
	}
	else
	{
		Fighter->GetCombo()->ServerStrike(Strike);
	}
}

// ---------------------------------------------------------------- grenade, stake and reactor orb (2026-12-16)

void APressureProjectile::SetCore()
{
	bCore = true;
	FuseLeft = FPressureArsenalRules::CoreFuse;
	OnRep_Look();
}

float APressureProjectile::BlastRadius() const
{
	return bCore ? FPressureArsenalRules::CoreRadius : FPressureArsenalRules::Spec(Weapon).SplashRadius;
}

float APressureProjectile::BlastSelfDamage() const
{
	return bCore ? FPressureArsenalRules::CoreSelfSplash : FPressureArsenalRules::Spec(Weapon).SelfSplash;
}

void APressureProjectile::Detonate(float RadiusScale, EPressureTrick Trick)
{
	if (bSpent || !HasAuthority())
	{
		return;
	}
	bSpent = true;
	SplashScale = RadiusScale;
	BlastTrick = Trick;
	Splash(GetActorLocation(), nullptr);
	Destroy();
}

void APressureProjectile::Zap()
{
	// Everyone the orb could arc to: enemy fighters and training dummies, alive and in its line of sight.
	TArray<AActor*> Candidates;
	TArray<FVector> Where;
	auto Consider = [&](AActor* Who)
	{
		if (Who && Who != Source && PressureCombat::IsEnemy(Source, Who) && PressureCombat::IsAlive(Who)
			&& FVector::DistSquared(Who->GetActorLocation(), GetActorLocation()) <= FMath::Square(FPressureArsenalRules::OrbZapRange)
			&& PressureCombat::CanSee(GetWorld(), GetActorLocation(), Who))
		{
			Candidates.Add(Who);
			Where.Add(Who->GetActorLocation());
		}
	};
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { Consider(*It); }
	for (TActorIterator<APressureTarget> It(GetWorld()); It; ++It) { Consider(*It); }
	const TArray<int32> Targets = FPressureArsenalRules::OrbZapTargets(GetActorLocation(), Where);
	if (Targets.Num() == 0)
	{
		return;
	}
	TArray<FVector_NetQuantize> Ends;
	const float Full = DamageScale;
	DamageScale = Full * FPressureArsenalRules::OrbZapDamageScale; // a sting each pulse; the blast is the real hit
	for (const int32 i : Targets)
	{
		AActor* Victim = Candidates[i];
		const bool bFirst = !Zapped.Contains(Victim); // each victim is one combo hit per orb, however often it is zapped
		if (bFirst) { Zapped.Add(Victim); }
		Ends.Add(Where[i]);
		Deal(Victim, (Where[i] - GetActorLocation()).GetSafeNormal(), Where[i], bFirst);
	}
	DamageScale = Full;
	MulticastZaps(Ends);
}

void APressureProjectile::MulticastZaps_Implementation(const TArray<FVector_NetQuantize>& Ends)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// A crooked arc: three short cyan streaks with a kink, from the orb to each victim.
	for (const FVector_NetQuantize& End : Ends)
	{
		const FVector From = GetActorLocation();
		const FVector To(End);
		const FVector Side = FVector::CrossProduct((To - From).GetSafeNormal(), FVector::UpVector).GetSafeNormal() * FMath::FRandRange(-40.f, 40.f);
		const FVector A = FMath::Lerp(From, To, 0.33f) + Side + FVector(0.f, 0.f, FMath::FRandRange(-30.f, 30.f));
		const FVector B = FMath::Lerp(From, To, 0.66f) - Side * 0.6f;
		const FLinearColor Cyan(0.3f, 0.95f, 1.f);
		APressureTracer::Spawn(GetWorld(), From, A, Cyan, 3.f, 0.12f);
		APressureTracer::Spawn(GetWorld(), A, B, Cyan, 3.f, 0.12f);
		APressureTracer::Spawn(GetWorld(), B, To, Cyan, 3.f, 0.12f);
	}
}

bool APressureProjectile::StakePinsVictim(AActor* Victim, const FVector& Dir) const
{
	if (!Cast<APressureCharacter>(Victim))
	{
		return false; // dummies don't move anyway
	}
	// Is there level geometry close behind them, along the shot?
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PressureStakePin), false, this);
	Params.AddIgnoredActor(Victim);
	if (Source) { Params.AddIgnoredActor(Source); }
	for (TActorIterator<APressureCharacter> It(GetWorld()); It; ++It) { Params.AddIgnoredActor(*It); }
	FHitResult Wall;
	const FVector From = Victim->GetActorLocation();
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, From, From + Dir * FPressureArsenalRules::StakePinWallDistance, ECC_Visibility, Params);
	return FPressureArsenalRules::StakePins(bWall, bWall ? Wall.Distance : 0.f);
}

void APressureProjectile::StakeAfterHit(AActor* Victim, const FVector& Dir, bool bPinned)
{
	APressureCharacter* Hit = Cast<APressureCharacter>(Victim);
	if (!Hit || Hit->IsDead())
	{
		return;
	}
	if (bPinned)
	{
		// Nailed to the wall: slammed into it, then held there (no movement or harpoon) for a moment.
		Hit->ServerLaunch(Dir * 300.f);
		Hit->ApplyStagger(FPressureArsenalRules::StakePinTime);
	}
	else
	{
		Hit->ServerLaunch(Hit->GetVelocity() * 0.3f + Dir * FPressureArsenalRules::StakeKnockback + FVector(0.f, 0.f, 200.f));
	}
}
