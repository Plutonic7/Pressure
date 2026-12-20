// Copyright Epic Games, Inc. All Rights Reserved.

#include "PressurePlayerController.h"
#include "GameMapsSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Combat/PressurePlayerState.h"
#include "PressureMatchSubsystem.h"
#include "Weapons/PressureTarget.h"
#include "PressureShip.h"
#include "PressureMapGate.h"
#include "PressureShipHUD.h"
#include "PressureHUD.h"
#include "PressureShipRules.h"
#include "PressureCharacter.h"
#include "Weapons/PressureArsenalComponent.h"
#include "Weapons/PressureStation.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "TimerManager.h"
#include "Blueprint/UserWidget.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Pressure.h"
#include "PressureCameraManager.h"
#include "PressureGameUserSettings.h"
#include "UI/PressureMenuWidget.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Input/SVirtualJoystick.h"

APressurePlayerController::APressurePlayerController()
{
	// set the player camera manager class
	PlayerCameraManagerClass = APressureCameraManager::StaticClass();

	// The template's input actions, so the character's bindings (which use the same assets) fire.
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveFinder(TEXT("/Game/Input/Actions/IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> JumpFinder(TEXT("/Game/Input/Actions/IA_Jump"));
	static ConstructorHelpers::FObjectFinder<UInputAction> LookFinder(TEXT("/Game/Input/Actions/IA_Look"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MouseLookFinder(TEXT("/Game/Input/Actions/IA_MouseLook"));
	MoveAction = MoveFinder.Object;
	JumpAction = JumpFinder.Object;
	LookAction = LookFinder.Object;
	MouseLookAction = MouseLookFinder.Object;

	// New actions need no asset: a default UInputAction is a digital (bool) action.
	SlideAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Slide"));
	DashAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Dash"));
	GrappleAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Grapple"));
	AttackAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Attack"));
	MeleeAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Melee"));
	AltFireAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_AltFire"));
	for (int32 i = 1; i <= FPressureArsenalRules::NumSlots; ++i)
	{
		WeaponActions.Add(CreateDefaultSubobject<UInputAction>(*FString::Printf(TEXT("IA_Weapon%d"), i)));
	}
	WeaponNextAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_WeaponNext"));
	WeaponPrevAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_WeaponPrev"));
	MenuAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Menu"));
}

void APressurePlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn touch controls on local player controllers
	if (IsLocalPlayerController() && ShouldUseTouchControls())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);
		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);
		}
		else
		{
			UE_LOG(LogPressure, Error, TEXT("Could not spawn mobile controls widget."));
		}
	}

	if (IsLocalPlayerController())
	{
		if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
		{
			Settings->ApplyGameplaySettings(this);
		}
	}
}

void APressurePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!IsLocalPlayerController())
	{
		return;
	}

	if (ShouldUseTouchControls())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}
		}
	}

	RebuildKeyBindings();

	InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &APressurePlayerController::DebugHurt); // debug: take 20 damage
	InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &APressurePlayerController::ToggleRangeRings); // debug: unit-range rings
	InputComponent->BindKey(EKeys::F3, IE_Pressed, this, &APressurePlayerController::ToggleThirdPerson); // debug camera
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &APressurePlayerController::OrbitOn).bConsumeInput = false;
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &APressurePlayerController::OrbitOff).bConsumeInput = false;
	// Debug third person zoom: + / - on the main row (the = key is + without Shift) or the numpad. Only acts while F3 is on.
	for (const FKey& Key : { EKeys::Equals, EKeys::Add }) { InputComponent->BindKey(Key, IE_Pressed, this, &APressurePlayerController::ZoomIn).bConsumeInput = false; }
	for (const FKey& Key : { EKeys::Hyphen, EKeys::Subtract }) { InputComponent->BindKey(Key, IE_Pressed, this, &APressurePlayerController::ZoomOut).bConsumeInput = false; }
	// shortcut: F is fixed, not in the rebind list; add an Inspect action to UPressureGameUserSettings if players ask to move it.
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &APressurePlayerController::Inspect).bConsumeInput = false;

	// Ship hub keys. Non-consuming, so Space still jumps.
	for (const FKey& Key : { EKeys::E, EKeys::Gamepad_FaceButton_Top })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &APressurePlayerController::Interact).bConsumeInput = false;
	}

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(MenuAction, ETriggerEvent::Started, this, &APressurePlayerController::ToggleMenu);
	}
}

void APressurePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (bRangeRings && GetPawn() && IsLocalController())
	{
		const FVector Feet = GetPawn()->GetActorLocation() - FVector(0.f, 0.f, GetPawn()->GetSimpleCollisionHalfHeight() - 2.f);
		for (int32 Unit = 3; Unit <= 15; Unit += 3)
		{
			DrawDebugCircle(GetWorld(), Feet, Unit * 100.f, 96, FColor(40, 120, 255), false, 0.f, 0, 3.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
			for (int32 Quarter = 0; Quarter < 4; ++Quarter) // a label every 90 degrees, like a compass
			{
				const FVector Out = FRotator(0.f, 90.f * Quarter, 0.f).Vector();
				DrawDebugString(GetWorld(), Feet + Out * Unit * 100.f + FVector(0.f, 0.f, 10.f), FString::Printf(TEXT("%d"), Unit), nullptr, FColor(90, 160, 255), 0.f, true, 1.5f);
			}
		}
	}
	APressureCharacter* Dead = Cast<APressureCharacter>(GetPawn());
	const APressurePlayerState* State = GetPlayerState<APressurePlayerState>();
	if (!Dead || !Dead->IsDead() || !State || FPressureRules::PicksPending(State->SCombos, State->PicksTaken) <= 0)
	{
		return;
	}
	const TArray<EPressureWeapon> Options = State->PickOptions();
	const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight }; // 8 intermediates since 2026-12-16
	for (int32 i = 0; i < Options.Num() && i < UE_ARRAY_COUNT(Keys); ++i)
	{
		if (WasInputKeyJustPressed(Keys[i]))
		{
			Dead->ServerChoosePick(Options[i]);
			return;
		}
	}
}

void APressurePlayerController::RebuildKeyBindings()
{
	if (!IsLocalPlayerController() || ShouldUseTouchControls())
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!Subsystem || !Settings)
	{
		return;
	}

	if (RuntimeMappingContext)
	{
		Subsystem->RemoveMappingContext(RuntimeMappingContext);
	}
	UInputMappingContext* Context = NewObject<UInputMappingContext>(this);

	// Modifier helpers. These reproduce the template's IMC_Default / IMC_MouseLook exactly:
	// forward/back keys are swizzled onto the Y axis, back/left keys are negated.
	auto Swizzle = [Context](FEnhancedActionKeyMapping& Mapping)
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context)); // default order YXZ
	};
	auto Negate = [Context](FEnhancedActionKeyMapping& Mapping)
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context)); // default negates X, Y, Z
	};
	auto DeadZone = [Context](FEnhancedActionKeyMapping& Mapping)
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierDeadZone>(Context)); // default radial, 0.2
	};
	auto MapMove = [&](FKey Key, bool bForwardAxis, bool bNegative)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(MoveAction, Key);
		if (bForwardAxis) { Swizzle(Mapping); }
		if (bNegative)    { Negate(Mapping); }
	};

	using S = UPressureGameUserSettings;

	// Rebindable keyboard/mouse keys.
	MapMove(Settings->GetKey(S::ActionMoveForward), true, false);
	MapMove(Settings->GetKey(S::ActionMoveBackward), true, true);
	MapMove(Settings->GetKey(S::ActionMoveLeft), false, true);
	MapMove(Settings->GetKey(S::ActionMoveRight), false, false);
	Context->MapKey(JumpAction, Settings->GetKey(S::ActionJump));
	Context->MapKey(SlideAction, Settings->GetKey(S::ActionSlide));
	Context->MapKey(DashAction, Settings->GetKey(S::ActionDash));
	// No key for the grapple since 2026-12-20: it is a weapon in a slot, fired with the attack button.
	Context->MapKey(AttackAction, Settings->GetKey(S::ActionAttack));
	Context->MapKey(MeleeAction, Settings->GetKey(S::ActionMelee));
	Context->MapKey(AltFireAction, Settings->GetKey(S::ActionAltFire));
	const FName SlotNames[] = { S::ActionWeapon1, S::ActionWeapon2, S::ActionWeapon3, S::ActionWeapon4, S::ActionWeapon5, S::ActionWeapon6, S::ActionWeapon7 };
	for (int32 i = 0; i < WeaponActions.Num(); ++i)
	{
		Context->MapKey(WeaponActions[i], Settings->GetKey(SlotNames[i]));
	}
	Context->MapKey(WeaponNextAction, Settings->GetKey(S::ActionWeaponNext));
	Context->MapKey(WeaponPrevAction, Settings->GetKey(S::ActionWeaponPrev));

	// Fixed: arrow keys, mouse look, menu.
	MapMove(EKeys::Up, true, false);
	MapMove(EKeys::Down, true, true);
	MapMove(EKeys::Left, false, true);
	MapMove(EKeys::Right, false, false);
	{
		FEnhancedActionKeyMapping& Mouse = Context->MapKey(MouseLookAction, EKeys::Mouse2D);
		UInputModifierNegate* NegateY = NewObject<UInputModifierNegate>(Context);
		NegateY->bX = false;
		NegateY->bZ = false;
		Mouse.Modifiers.Add(NegateY);
	}
	Context->MapKey(MenuAction, EKeys::Escape);

	// Fixed: gamepad.
	DeadZone(Context->MapKey(MoveAction, EKeys::Gamepad_Left2D));
	DeadZone(Context->MapKey(LookAction, EKeys::Gamepad_Right2D));
	Context->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	Context->MapKey(SlideAction, EKeys::Gamepad_FaceButton_Right);
	Context->MapKey(DashAction, EKeys::Gamepad_FaceButton_Left);
	Context->MapKey(GrappleAction, EKeys::Gamepad_LeftShoulder);
	Context->MapKey(AttackAction, EKeys::Gamepad_RightTrigger);
	Context->MapKey(MeleeAction, EKeys::Gamepad_RightThumbstick);
	Context->MapKey(AltFireAction, EKeys::Gamepad_LeftTrigger);
	Context->MapKey(WeaponNextAction, EKeys::Gamepad_DPad_Up);
	Context->MapKey(WeaponPrevAction, EKeys::Gamepad_DPad_Left);
	Context->MapKey(MenuAction, EKeys::Gamepad_Special_Right);

	RuntimeMappingContext = Context;
	Subsystem->AddMappingContext(RuntimeMappingContext, 0);
}

void APressurePlayerController::ToggleMenu()
{
	if (MenuWidget && MenuWidget->IsInViewport())
	{
		CloseMenu();
	}
	else
	{
		OpenMenu();
	}
}

void APressurePlayerController::OpenMenu()
{
	if (!IsLocalPlayerController())
	{
		return;
	}
	if (!MenuWidget)
	{
		MenuWidget = CreateWidget<UPressureMenuWidget>(this, UPressureMenuWidget::StaticClass());
	}
	if (!MenuWidget || MenuWidget->IsInViewport())
	{
		return;
	}

	MenuWidget->AddToViewport(100);
	MenuWidget->ShowPauseMenu();

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(MenuWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
	FlushPressedKeys();

	// Only pause when playing alone; pausing a listen server would freeze everyone.
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
}

void APressurePlayerController::CloseMenu()
{
	if (!MenuWidget || !MenuWidget->IsInViewport())
	{
		return;
	}
	MenuWidget->RemoveFromParent();

	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	FlushPressedKeys();

	if (GetNetMode() == NM_Standalone)
	{
		SetPause(false);
	}

	if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		Settings->SaveSettings();
	}
}

bool APressurePlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}

void APressurePlayerController::PressurePhase(int32 Phase)
{
	if (UPressureMatchSubsystem* Match = UPressureMatchSubsystem::Get(this))
	{
		Match->SetPhase(Phase);
	}
}

FName APressurePlayerController::HubMap()
{
	return FName(*FPackageName::ObjectPathToPackageName(UGameMapsSettings::GetGameDefaultMap()));
}

bool APressurePlayerController::IsOnShipHub() const
{
	// The other studies have launch tables too. Strip the PIE prefix before comparing.
	return UGameplayStatics::GetCurrentLevelName(this, true) == FPackageName::GetShortName(HubMap());
}

void APressurePlayerController::ReturnToShip()
{
	if (!IsLocalPlayerController() || IsOnShipHub())
	{
		return;
	}
	CloseMenu();
	const FString Ship = HubMap().ToString();
	if (HasAuthority())
	{
		// The host takes everyone home, and keeps listening if hosting.
		GetWorld()->ServerTravel(GetNetMode() == NM_Standalone ? Ship : Ship + TEXT("?listen"));
	}
	else
	{
		ClientTravel(Ship, TRAVEL_Absolute); // a guest leaves on their own
	}
}

void APressurePlayerController::Inspect()
{
	if (const APressureCharacter* Me = Cast<APressureCharacter>(GetPawn()); Me && Me->GetArsenal())
	{
		Me->GetArsenal()->InspectPressed();
	}
}

void APressurePlayerController::Interact()
{
	// Run only on the host's own input. The loaded level supplies the destination.
	if (HasAuthority() && IsLocalPlayerController())
	{
		if (const APressureMapGate* Gate = APressureMapGate::FindInReach(GetPawn()))
		{
			for (TActorIterator<APressureLaunchTable> Table(GetWorld()); Table; ++Table)
			{
				if (Table->IsCounting())
				{
					return;
				}
			}
			const FString Map = Gate->Destination.GetLongPackageName();
			if (FPackageName::DoesPackageExist(Map))
			{
				const FString URL = GetNetMode() == NM_ListenServer ? Map + TEXT("?listen") : Map;
				UE_LOG(LogPressure, Log, TEXT("Gallery: travelling to %s"), *URL);
				GetWorld()->ServerTravel(URL);
			}
			else
			{
				UE_LOG(LogPressure, Warning, TEXT("Gallery: missing map %s"), *Map);
			}
			return;
		}
	}
	if (APressureLaunchTable::FindInReach(GetPawn()))
	{
		ServerRequestForceStart(true);
	}
	else if (APressureStation* Station = APressureStation::FindInReach(GetPawn()))
	{
		if (Station->Kind != EPressureStationKind::Storage)
		{
			ServerUseStation(Station);
		}
		else if (APressureHUD* HUD = GetHUD<APressureHUD>())
		{
			HUD->ToggleStorage(); // looking only: nothing for the server to do
		}
	}
	else if (APressureTarget* Dummy = APressureTarget::FindInReach(GetPawn()))
	{
		ServerToggleDummy(Dummy);
	}
}

void APressurePlayerController::ServerToggleDummy_Implementation(APressureTarget* Dummy)
{
	if (Dummy && APressureTarget::FindInReach(GetPawn()) == Dummy)
	{
		Dummy->ServerToggleShooting();
	}
}

void APressurePlayerController::ServerUseStation_Implementation(APressureStation* Station)
{
	APressureCharacter* User = Cast<APressureCharacter>(GetPawn());
	if (Station && User && !User->IsDead() && Station->IsInReach(User))
	{
		Station->Use(*User);
	}
}

void APressurePlayerController::PressureForceStart(float DelaySeconds)
{
	if (DelaySeconds > 0.f)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this] { ServerRequestForceStart(false); }), DelaySeconds, false);
		return;
	}
	ServerRequestForceStart(false);
}

void APressurePlayerController::ServerRequestForceStart_Implementation(bool bNeedReach)
{
	// On the server, only the host's own controller is local.
	const bool bIsHost = IsLocalController();
	for (TActorIterator<APressureLaunchTable> It(GetWorld()); It; ++It)
	{
		if (FPressureShipRules::CanForceStart(bIsHost, It->IsCounting())
			&& (!bNeedReach || APressureLaunchTable::FindInReach(GetPawn()) == *It))
		{
			It->StartCountdown();
		}
	}
}

void APressurePlayerController::OrbitOn() { if (APressureCharacter* C = Cast<APressureCharacter>(GetPawn())) { C->SetOrbiting(true); } }
void APressurePlayerController::OrbitOff() { if (APressureCharacter* C = Cast<APressureCharacter>(GetPawn())) { C->SetOrbiting(false); } }
void APressurePlayerController::ZoomIn() { if (APressureCharacter* C = Cast<APressureCharacter>(GetPawn())) { C->ZoomThirdPerson(-1.f); } }
void APressurePlayerController::ZoomOut() { if (APressureCharacter* C = Cast<APressureCharacter>(GetPawn())) { C->ZoomThirdPerson(1.f); } }
