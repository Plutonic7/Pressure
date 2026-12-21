// Mantle: exit speed, climb time and jump clearance (PressureMantle.h), plus real grabs against boxes in a temporary world.
// Run: UnrealEditor-Cmd Pressure.uproject -ExecCmds="Automation RunTests Pressure.Mantle;Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"
#include "PressureMantle.h"
#include "PressureMovementComponent.h"
#include "PressureCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MantleFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

/** Reaches the movement component's private mantle steps (a friend of it). */
struct FPressureMantleTestAccess
{
	static bool TryMantle(UPressureMovementComponent& Move, const FVector& Velocity, const FVector& Input)
	{
		Move.SetMovementMode(MOVE_Falling);
		Move.Velocity = Velocity;
		Move.Acceleration = Input;
		return Move.TryMantle();
	}
	static void Climb(UPressureMovementComponent& Move)
	{
		for (int32 Step = 0; Step < 120 && Move.IsMantling(); ++Step)
		{
			Move.PhysMantle(1.f / 120.f, 1);
		}
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleExitSpeed, "Pressure.Mantle.ExitSpeed", MantleFlags)
bool FMantleExitSpeed::RunTest(const FString&)
{
	using R = FPressureMantle;
	TestEqual(TEXT("slow entry gets the floor"), R::ExitSpeed(100.f, 0.5f, 520.f, 1440.f), 520.f, 0.01f);
	TestEqual(TEXT("fast entry keeps half"), R::ExitSpeed(1400.f, 0.5f, 520.f, 1440.f), 700.f, 0.01f);
	TestEqual(TEXT("capped at the air speed limit"), R::ExitSpeed(4000.f, 0.5f, 520.f, 1440.f), 1440.f, 0.01f);
	TestEqual(TEXT("backwards entry counts as none"), R::ExitSpeed(-2000.f, 0.5f, 520.f, 1440.f), 520.f, 0.01f);
	TestEqual(TEXT("a floor above the cap wins"), R::ExitSpeed(900.f, 0.5f, 520.f, 400.f), 520.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleDurationByHeight, "Pressure.Mantle.Duration", MantleFlags)
bool FMantleDurationByHeight::RunTest(const FString&)
{
	using R = FPressureMantle;
	auto At = [](float Height) { return R::ClimbDuration(Height, 45.f, 200.f, 0.18f, 0.35f); };
	TestEqual(TEXT("lowest ledge"), At(45.f), 0.18f, 0.0001f);
	TestEqual(TEXT("highest ledge"), At(200.f), 0.35f, 0.0001f);
	TestEqual(TEXT("half way"), At(122.5f), 0.265f, 0.0001f);
	TestEqual(TEXT("clamped below"), At(0.f), 0.18f, 0.0001f);
	TestEqual(TEXT("clamped above"), At(500.f), 0.35f, 0.0001f);
	TestEqual(TEXT("no height range: the full time"), R::ClimbDuration(50.f, 100.f, 100.f, 0.18f, 0.35f), 0.35f, 0.0001f);
	TestTrue(TEXT("never zero"), R::ClimbDuration(50.f, 45.f, 200.f, 0.f, 0.f) > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleWillClear, "Pressure.Mantle.WillClear", MantleFlags)
bool FMantleWillClear::RunTest(const FString&)
{
	using R = FPressureMantle;
	constexpr float G = 1127.f;
	// (ledge height above feet, gap to the wall, speed toward it, vertical speed, gravity, fall multiplier)
	TestTrue(TEXT("rising fast over a low ledge clears it"), R::WillClear(60.f, 35.f, 200.f, 600.f, G, 1.25f));
	TestFalse(TEXT("too close to rise over it in time"), R::WillClear(60.f, 20.f, 520.f, 600.f, G, 1.25f));
	TestFalse(TEXT("falling"), R::WillClear(60.f, 35.f, 200.f, -100.f, G, 1.25f));
	TestFalse(TEXT("pressed on the wall"), R::WillClear(60.f, 0.5f, 520.f, 600.f, G, 1.25f));
	TestFalse(TEXT("no approach speed"), R::WillClear(60.f, 35.f, 10.f, 600.f, G, 1.25f));
	TestFalse(TEXT("moving away"), R::WillClear(60.f, 35.f, -300.f, 600.f, G, 1.25f));
	TestFalse(TEXT("a tall ledge"), R::WillClear(190.f, 35.f, 200.f, 600.f, G, 1.25f));
	// Past the apex (600^2 / 2G = 159.7 cm at 0.53 s) the heavier fall gravity applies: at 1 s, 159.7 - 154.0 = 5.7 cm.
	TestEqual(TEXT("height after the apex uses the fall multiplier"), R::HeightAfter(1.f, 600.f, G, 1.25f), 5.7f, 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleDefaults, "Pressure.Mantle.Defaults", MantleFlags)
bool FMantleDefaults::RunTest(const FString&)
{
	const UPressureMovementComponent* CMC = GetDefault<UPressureMovementComponent>();
	TestEqual(TEXT("exit speed floor is walk speed"), CMC->MantleExitSpeed, CMC->MaxWalkSpeed, 0.01f);
	TestEqual(TEXT("speed kept"), CMC->MantleSpeedKept, 0.5f, 0.0001f);
	TestEqual(TEXT("shortest climb"), CMC->MantleMinDuration, 0.18f, 0.0001f);
	TestEqual(TEXT("longest climb"), CMC->MantleDuration, 0.35f, 0.0001f);
	TestEqual(TEXT("lowest ledge"), CMC->MantleMinHeight, 45.f, 0.0001f);
	TestEqual(TEXT("highest ledge"), CMC->MantleMaxHeight, 200.f, 0.0001f);
	TestEqual(TEXT("unknown climb reports the full time"), CMC->GetMantleClimbDuration(), CMC->MantleDuration, 0.0001f);
	return true;
}

namespace
{
	/** A character-sized mover (APressureCharacter itself is abstract) with its feet at Z = 0, 30 cm from the face of a box that starts Bottom cm up and ends Top cm up. */
	struct FMantleScene
	{
		static constexpr float Gap = 30.f;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		UPressureMovementComponent* Move = nullptr;

		FMantleScene(float Top, float Bottom = -100.f)
		{
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const UCapsuleComponent* Default = GetDefault<APressureCharacter>()->GetCapsuleComponent();
			ACharacter* Character = World->SpawnActor<ACharacter>(FVector(0.f, 0.f, Default->GetScaledCapsuleHalfHeight()), FRotator::ZeroRotator, Spawn);
			Character->GetCapsuleComponent()->SetCapsuleSize(Default->GetScaledCapsuleRadius(), Default->GetScaledCapsuleHalfHeight());
			Move = NewObject<UPressureMovementComponent>(Character);
			Move->SetUpdatedComponent(Character->GetCapsuleComponent());
			Move->RegisterComponentWithWorld(World);

			AActor* Wall = World->SpawnActor<AActor>(Spawn);
			UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
			Box->SetBoxExtent(FVector(150.f, 200.f, (Top - Bottom) * 0.5f));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->SetWorldLocation(FVector(Default->GetScaledCapsuleRadius() + Gap + 150.f, 0.f, (Top + Bottom) * 0.5f));
			Wall->SetRootComponent(Box);
			Box->RegisterComponentWithWorld(World);
		}
		~FMantleScene() { World->DestroyWorld(false); }

		bool Try(const FVector& Velocity = FVector::ZeroVector) { return FPressureMantleTestAccess::TryMantle(*Move, Velocity, FVector(1000.f, 0.f, 0.f)); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleGrabHeights, "Pressure.Mantle.World.GrabHeights", MantleFlags)
bool FMantleGrabHeights::RunTest(const FString&)
{
	for (const float Top : { 46.f, 60.f, 90.f, 150.f, 190.f })
	{
		FMantleScene Scene(Top);
		TestTrue(FString::Printf(TEXT("grabs a %.0f cm ledge"), Top), Scene.Try());
		TestEqual(FString::Printf(TEXT("%.0f cm climb time"), Top), Scene.Move->GetMantleClimbDuration(),
			FPressureMantle::ClimbDuration(Top, 45.f, 200.f, 0.18f, 0.35f), 0.002f);
	}
	for (const float Top : { 40.f, 210.f })
	{
		FMantleScene Scene(Top);
		TestFalse(FString::Printf(TEXT("refuses a %.0f cm ledge"), Top), Scene.Try());
	}
	FMantleScene Slab(80.f, 55.f); // a thin floating slab, below the centre of the capsule
	TestTrue(TEXT("grabs a thin low slab"), Slab.Try());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleGrabJumpOver, "Pressure.Mantle.World.LeavesClearingJumps", MantleFlags)
bool FMantleGrabJumpOver::RunTest(const FString&)
{
	FMantleScene Scene(60.f);
	TestFalse(TEXT("a jump that clears the box is left alone"), Scene.Try(FVector(150.f, 0.f, 600.f)));
	TestTrue(TEXT("the same jump too fast to rise in time is grabbed"), Scene.Try(FVector(900.f, 0.f, 600.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMantleKeepsSpeed, "Pressure.Mantle.World.KeepsSpeed", MantleFlags)
bool FMantleKeepsSpeed::RunTest(const FString&)
{
	for (const float Entry : { 100.f, 1400.f })
	{
		FMantleScene Scene(150.f);
		TestTrue(TEXT("grabbed"), Scene.Try(FVector(Entry, 0.f, 0.f)));
		FPressureMantleTestAccess::Climb(*Scene.Move);
		TestFalse(TEXT("climb finished"), Scene.Move->IsMantling());
		TestEqual(FString::Printf(TEXT("exit speed from %.0f"), Entry), static_cast<float>(Scene.Move->Velocity.Size2D()), Entry > 1040.f ? 700.f : 520.f, 0.5f);
		TestEqual(TEXT("fallback once the climb is over"), Scene.Move->GetMantleClimbDuration(), Scene.Move->MantleDuration, 0.0001f);
	}
	return true;
}

#endif
