#include "Characters/BVPlayerCharacter.h"
#include "Core/BVLog.h"
#include "Core/BVGameInstance.h"
#include "Core/BVPlayerController.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Damage/BVCharacterConditionComponent.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "UI/BVHUDWidget.h"
#include "Campaign/BVMissionSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Engine/World.h"

namespace
{
	FVector GetControlForwardVector(const APawn* Pawn)
	{
		if (!Pawn)
		{
			return FVector::ForwardVector;
		}
		const FRotator YawRotation(0.0f, Pawn->GetActorRotation().Yaw, 0.0f);
		return YawRotation.Vector();
	}

	FVector GetControlRightVector(const APawn* Pawn)
	{
		if (!Pawn)
		{
			return FVector::RightVector;
		}
		const FRotator YawRotation(0.0f, Pawn->GetActorRotation().Yaw, 0.0f);
		return FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	}
}

ABVPlayerCharacter::ABVPlayerCharacter()
{
	TeamId = EBVTeam::PlayerTeam;
	PersistentId = TEXT("SPECTER");
	Tags.Add(FName(TEXT("BV_Player")));

	GetMesh()->SetVisibility(false);

	PlayerCameraComponent = CreateDefaultSubobject<UBVCameraComponent>(TEXT("BVPlayerCamera"));
	PlayerCameraComponent->SetupAttachment(GetCapsuleComponent());
	PlayerCameraComponent->SetRelativeLocation(FVector(0.0f, 0.0f, BaseEyeHeightAboveCapsuleCenter));

	WeaponComponent = CreateDefaultSubobject<UBVWeaponComponent>(TEXT("BVWeapons"));
	InteractionComponent = CreateDefaultSubobject<UBVInteractionComponent>(TEXT("BVInteraction"));
	SquadComponent = CreateDefaultSubobject<UBVSquadComponent>(TEXT("BVSquad"));
}

void ABVPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UBVGameInstance* GameInstance = Cast<UBVGameInstance>(GetGameInstance()))
	{
		if (UBVSettingsSubsystem* SettingsSubsystem = GameInstance->GetBVSettingsSubsystem())
		{
			SettingsSubsystem->OnSettingsChanged.AddUObject(this, &ABVPlayerCharacter::ApplySettings);
		}
	}
	ApplySettings();

	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetController()))
	{
		if (UBVHUDWidget* Hud = PlayerController->GetHUDWidget())
		{
			if (WeaponComponent)
			{
				WeaponComponent->OnAmmoChanged.AddDynamic(Hud, &UBVHUDWidget::SetAmmo);
				WeaponComponent->OnWeaponEquipped.AddDynamic(Hud, &UBVHUDWidget::SetWeaponName);
				Hud->SetAmmo(WeaponComponent->GetMagazineAmmo(), WeaponComponent->GetReserveAmmo());
				Hud->SetWeaponName(WeaponComponent->GetCurrentWeaponId(), WeaponComponent->GetCurrentDisplayName());
			}
			if (InteractionComponent)
			{
				InteractionComponent->OnInteractionFocusChanged.AddDynamic(Hud, &UBVHUDWidget::SetInteractionPrompt);
				InteractionComponent->OnInteractionProgressChanged.AddDynamic(Hud, &UBVHUDWidget::SetInteractionProgress);
			}
		}
	}
}

UBVSettingsSubsystem* GetSettingsSubsystem(const AActor* ActorContext)
{
	const UGameInstance* GameInstance = ActorContext ? ActorContext->GetGameInstance() : nullptr;
	const UBVGameInstance* BVInstance = Cast<UBVGameInstance>(GameInstance);
	return BVInstance ? BVInstance->GetBVSettingsSubsystem() : nullptr;
}

void ABVPlayerCharacter::ApplySettings()
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	if (!SettingsSubsystem || !PlayerCameraComponent)
	{
		return;
	}
	const FBVGameSettings& Settings = SettingsSubsystem->GetSettings();
	PlayerCameraComponent->bEnableHeadBob = Settings.bEnableHeadBob;
	PlayerCameraComponent->bEnableCameraShake = Settings.bEnableCameraShake && !Settings.bReduceShake;
	PlayerCameraComponent->bEnableLean = !Settings.bReduceShake;
	PlayerCameraComponent->BaseFieldOfView = Settings.FieldOfView;
	if (!Settings.bEnableHeadBob)
	{
		PlayerCameraComponent->SetEffectsEnabled(false, PlayerCameraComponent->bEnableCameraShake);
	}
}

float ABVPlayerCharacter::GetLookSensitivity() const
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	const float Base = SettingsSubsystem ? SettingsSubsystem->GetSettings().LookSensitivity : 1.0f;
	// Enhanced-input mouse deltas arrive in pixel-like units; 0.25 deg/unit keeps defaults sane.
	return Base * 0.25f;
}

float ABVPlayerCharacter::GetAimSensitivityMultiplier() const
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	return SettingsSubsystem ? SettingsSubsystem->GetSettings().AimSensitivityMultiplier : 0.6f;
}

bool ABVPlayerCharacter::GetSettingToggleAim() const
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	return SettingsSubsystem ? SettingsSubsystem->GetSettings().bToggleAim : false;
}

bool ABVPlayerCharacter::GetSettingToggleSprint() const
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	return SettingsSubsystem ? SettingsSubsystem->GetSettings().bToggleSprint : false;
}

bool ABVPlayerCharacter::GetSettingToggleCrouch() const
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	return SettingsSubsystem ? SettingsSubsystem->GetSettings().bToggleCrouch : false;
}

void ABVPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (UBVMovementComponent* Movement = GetBVMovementComponent())
	{
		if (ConditionComponent)
		{
			const bool bSprintingMoving = Movement->IsSprintingEffective() && GetVelocity().Size2D() > 20.0f;
			ConditionComponent->UpdateStamina(DeltaSeconds, bSprintingMoving);
		}
	}

	UpdateLeanFromInput(DeltaSeconds);

	// U2: body appears only when the player looks down at it.
	if (bShowBodyWhenLookingDown)
	{
		const AController* Controller = GetController();
		const float ControlPitch = Controller ? Controller->GetControlRotation().Pitch : 0.0f;
		SetBodyVisible(ControlPitch < BodyShowPitchDegrees);
	}
}

void ABVPlayerCharacter::SetBodyVisible(bool bVisible)
{
	if (bVisible == bBodyVisibleApplied)
	{
		return;
	}
	bBodyVisibleApplied = bVisible;
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		MeshComponent->SetVisibility(bVisible);
	}
}

void ABVPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);

	if (MappingContext && PlayerController)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}

	if (EnhancedInput)
	{
		if (MoveAction) { EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABVPlayerCharacter::HandleMove); }
		if (LookAction) { EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABVPlayerCharacter::HandleLook); }
		if (JumpAction)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleJumpStarted);
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleJumpCompleted);
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleJumpCompleted);
		}
		if (SprintAction)
		{
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleSprintStarted);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleSprintCompleted);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleSprintCompleted);
		}
		if (CrouchAction)
		{
			EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleCrouchStarted);
			EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleCrouchCompleted);
			EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleCrouchCompleted);
		}
		if (ProneAction) { EnhancedInput->BindAction(ProneAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleProneStarted); }
		if (LeanAction)
		{
			EnhancedInput->BindAction(LeanAction, ETriggerEvent::Triggered, this, &ABVPlayerCharacter::HandleLean);
			EnhancedInput->BindAction(LeanAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleLeanCompleted);
			EnhancedInput->BindAction(LeanAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleLeanCompleted);
		}
		if (InteractAction)
		{
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleInteractStarted);
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleInteractCompleted);
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleInteractCompleted);
		}
		if (FireAction)
		{
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleFireStarted);
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleFireCompleted);
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleFireCompleted);
		}
		if (AimAction)
		{
			EnhancedInput->BindAction(AimAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleAimStarted);
			EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleAimCompleted);
			EnhancedInput->BindAction(AimAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleAimCompleted);
		}
		if (ReloadAction) { EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleReloadStarted); }
		if (FireModeAction) { EnhancedInput->BindAction(FireModeAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleFireModeStarted); }
		if (InspectAction) { EnhancedInput->BindAction(InspectAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleInspectStarted); }
		if (FlashlightAction) { EnhancedInput->BindAction(FlashlightAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleFlashlightStarted); }
		if (WeaponSlot1Action) { EnhancedInput->BindAction(WeaponSlot1Action, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleWeaponSlot1Started); }
		if (WeaponSlot2Action) { EnhancedInput->BindAction(WeaponSlot2Action, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleWeaponSlot2Started); }
		if (WeaponSlot3Action) { EnhancedInput->BindAction(WeaponSlot3Action, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleWeaponSlot3Started); }
		if (DevMenuAction) { EnhancedInput->BindAction(DevMenuAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleDevMenuStarted); }
		if (MissionAction) { EnhancedInput->BindAction(MissionAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleMissionStarted); }
		if (SquadAction) { EnhancedInput->BindAction(SquadAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleSquadStarted); }
		if (FreeLookAction)
		{
			EnhancedInput->BindAction(FreeLookAction, ETriggerEvent::Started, this, &ABVPlayerCharacter::HandleFreeLookStarted);
			EnhancedInput->BindAction(FreeLookAction, ETriggerEvent::Completed, this, &ABVPlayerCharacter::HandleFreeLookCompleted);
			EnhancedInput->BindAction(FreeLookAction, ETriggerEvent::Canceled, this, &ABVPlayerCharacter::HandleFreeLookCompleted);
		}
	}

	// Legacy fallback per missing action (DefaultInput.ini). Prevents a dead pawn
	// before the Enhanced Input assets have been generated in the editor.
	if (!MoveAction)
	{
		PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &ABVPlayerCharacter::LegacyMoveForward);
		PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &ABVPlayerCharacter::LegacyMoveRight);
	}
	if (!LookAction)
	{
		PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &ABVPlayerCharacter::LegacyLookForward);
		PlayerInputComponent->BindAxis(TEXT("LookRight"), this, &ABVPlayerCharacter::LegacyLookRight);
	}
	if (!LeanAction)
	{
		PlayerInputComponent->BindAxis(TEXT("Lean"), this, &ABVPlayerCharacter::LegacyLean);
	}
	if (!JumpAction)
	{
		PlayerInputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ABVPlayerCharacter::LegacyJumpPressed);
		PlayerInputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ABVPlayerCharacter::LegacyJumpReleased);
	}
	if (!SprintAction)
	{
		PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Pressed, this, &ABVPlayerCharacter::LegacySprintPressed);
		PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Released, this, &ABVPlayerCharacter::LegacySprintReleased);
	}
	if (!CrouchAction)
	{
		PlayerInputComponent->BindAction(TEXT("Crouch"), IE_Pressed, this, &ABVPlayerCharacter::LegacyCrouchPressed);
		PlayerInputComponent->BindAction(TEXT("Crouch"), IE_Released, this, &ABVPlayerCharacter::LegacyCrouchReleased);
	}
	if (!ProneAction)
	{
		PlayerInputComponent->BindAction(TEXT("Prone"), IE_Pressed, this, &ABVPlayerCharacter::LegacyPronePressed);
	}
	if (!InteractAction)
	{
		PlayerInputComponent->BindAction(TEXT("Interact"), IE_Pressed, this, &ABVPlayerCharacter::LegacyInteractPressed);
		PlayerInputComponent->BindAction(TEXT("Interact"), IE_Released, this, &ABVPlayerCharacter::LegacyInteractReleased);
	}
	if (!ReloadAction)
	{
		PlayerInputComponent->BindAction(TEXT("Reload"), IE_Pressed, this, &ABVPlayerCharacter::LegacyReloadPressed);
	}
	if (!FireModeAction)
	{
		PlayerInputComponent->BindAction(TEXT("FireMode"), IE_Pressed, this, &ABVPlayerCharacter::LegacyFireModePressed);
	}
	if (!InspectAction)
	{
		PlayerInputComponent->BindAction(TEXT("InspectWeapon"), IE_Pressed, this, &ABVPlayerCharacter::LegacyInspectPressed);
	}
	if (!FlashlightAction)
	{
		PlayerInputComponent->BindAction(TEXT("Flashlight"), IE_Pressed, this, &ABVPlayerCharacter::LegacyFlashlightPressed);
	}
	if (!WeaponSlot1Action)
	{
		PlayerInputComponent->BindAction(TEXT("PrimaryWeapon"), IE_Pressed, this, &ABVPlayerCharacter::LegacyPrimaryWeaponPressed);
	}
	if (!WeaponSlot2Action)
	{
		PlayerInputComponent->BindAction(TEXT("SecondaryWeapon"), IE_Pressed, this, &ABVPlayerCharacter::LegacySecondaryWeaponPressed);
	}
	if (!DevMenuAction)
	{
		PlayerInputComponent->BindAction(TEXT("DevMenu"), IE_Pressed, this, &ABVPlayerCharacter::LegacyDevMenuPressed);
	}
	if (!MissionAction)
	{
		PlayerInputComponent->BindAction(TEXT("Missions"), IE_Pressed, this, &ABVPlayerCharacter::LegacyMissionsPressed);
	}
	if (!SquadAction)
	{
		PlayerInputComponent->BindAction(TEXT("SquadOrders"), IE_Pressed, this, &ABVPlayerCharacter::LegacySquadOrdersPressed);
	}
}


void ABVPlayerCharacter::LegacyJumpPressed() { HandleJumpStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyJumpReleased() { HandleJumpCompleted(FInputActionValue()); }
void ABVPlayerCharacter::LegacySprintPressed() { HandleSprintStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacySprintReleased() { HandleSprintCompleted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyCrouchPressed() { HandleCrouchStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyCrouchReleased() { HandleCrouchCompleted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyPronePressed() { HandleProneStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyInteractPressed() { HandleInteractStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyInteractReleased() { HandleInteractCompleted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyReloadPressed() { HandleReloadStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyFireModePressed() { HandleFireModeStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyInspectPressed() { HandleInspectStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyFlashlightPressed() { HandleFlashlightStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyPrimaryWeaponPressed() { HandleWeaponSlot1Started(FInputActionValue()); }
void ABVPlayerCharacter::LegacySecondaryWeaponPressed() { HandleWeaponSlot2Started(FInputActionValue()); }
void ABVPlayerCharacter::LegacyDevMenuPressed() { HandleDevMenuStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyMissionsPressed() { HandleMissionStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacySquadOrdersPressed() { HandleSquadStarted(FInputActionValue()); }
void ABVPlayerCharacter::LegacyLean(float Value) { HandleLean(FInputActionValue(Value)); }

void ABVPlayerCharacter::BindEnhancedAction(UInputAction* Action, ETriggerEvent TriggerEvent, void(ABVPlayerCharacter::*Handler)(const FInputActionValue&))
{
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (Action && Handler)
		{
			EnhancedInput->BindAction(Action, TriggerEvent, this, Handler);
		}
	}
}

void ABVPlayerCharacter::HandleMove(const FInputActionValue& Value)
{
	LastMoveInput = Value.Get<FVector2D>();
	if (!CanAct())
	{
		return;
	}
	const FVector Forward = GetControlForwardVector(this);
	const FVector Right = GetControlRightVector(this);
	AddMovementInput(Forward, LastMoveInput.Y);
	AddMovementInput(Right, LastMoveInput.X);
}

void ABVPlayerCharacter::LegacyMoveForward(float Value)
{
	if (!CanAct() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	LastMoveInput.Y = Value;
	AddMovementInput(GetControlForwardVector(this), Value);
}

void ABVPlayerCharacter::LegacyMoveRight(float Value)
{
	if (!CanAct() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	LastMoveInput.X = Value;
	AddMovementInput(GetControlRightVector(this), Value);
}

void ABVPlayerCharacter::HandleLook(const FInputActionValue& Value)
{
	const FVector2D Look = Value.Get<FVector2D>();
	float Sensitivity = GetLookSensitivity();
	if (bAimHeld && WeaponComponent)
	{
		Sensitivity *= GetAimSensitivityMultiplier();
	}
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	const bool bInvertPitch = SettingsSubsystem ? SettingsSubsystem->GetSettings().bInvertLookPitch : false;
	AddControllerYawInput(Look.X * Sensitivity);
	AddControllerPitchInput(Look.Y * Sensitivity * (bInvertPitch ? 1.0f : -1.0f));
}

void ABVPlayerCharacter::LegacyLookRight(float Value)
{
	AddControllerYawInput(Value * GetLookSensitivity());
}

void ABVPlayerCharacter::LegacyLookForward(float Value)
{
	UBVSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem(this);
	const bool bInvertPitch = SettingsSubsystem ? SettingsSubsystem->GetSettings().bInvertLookPitch : false;
	AddControllerPitchInput(Value * GetLookSensitivity() * (bInvertPitch ? 1.0f : -1.0f));
}

void ABVPlayerCharacter::HandleJumpStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (!CanAct())
	{
		return;
	}
	if (TryVaultObstacle())
	{
		return;
	}
	Jump();
}

void ABVPlayerCharacter::HandleJumpCompleted(const FInputActionValue& Value)
{
	(void)Value;
	StopJumping();
}

bool ABVPlayerCharacter::TryVaultObstacle()
{
	UWorld* World = GetWorld();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!World || !Movement || Movement->IsFalling() || GetVelocity().Size2D() < 80.0f)
	{
		return false;
	}
	if (LastMoveInput.Y < 0.5f)
	{
		return false;
	}
	const FVector Forward = GetControlForwardVector(this);
	const FVector Start = GetActorLocation() + Forward * 30.0f + FVector(0.0, 0.0, 25.0f);
	const FVector End = Start + Forward * 70.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BvVault), false);
	Params.AddIgnoredActor(this);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return false;
	}
	// Only vault low obstacles; walls stay walls.
	if (Hit.ImpactPoint.Z > GetActorLocation().Z + 115.0f)
	{
		return false;
	}
	const FVector VaultVelocity = Forward * FMath::Max(300.0f, GetVelocity().Size2D() * 0.75f) + FVector(0.0, 0.0, 340.0f);
	LaunchCharacter(VaultVelocity, false, false);
	UE_LOG(LogBlackVeil, Verbose, TEXT("BV vault over low obstacle."));
	return true;
}

void ABVPlayerCharacter::HandleSprintStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (UBVMovementComponent* Movement = GetBVMovementComponent())
	{
		if (GetSettingToggleSprint())
		{
			bSprintToggleLatched = !bSprintToggleLatched;
			Movement->SetWantsSprint(bSprintToggleLatched);
		}
		else
		{
			Movement->SetWantsSprint(true);
		}
	}
}

void ABVPlayerCharacter::HandleSprintCompleted(const FInputActionValue& Value)
{
	(void)Value;
	if (!GetSettingToggleSprint())
	{
		if (UBVMovementComponent* Movement = GetBVMovementComponent())
		{
			Movement->SetWantsSprint(false);
		}
	}
}

void ABVPlayerCharacter::HandleCrouchStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (!CanAct())
	{
		return;
	}
	UBVMovementComponent* Movement = GetBVMovementComponent();
	if (Movement && Movement->IsProne())
	{
		Movement->TryExitProne();
		return;
	}
	if (GetSettingToggleCrouch())
	{
		bCrouchToggleLatched = !bCrouchToggleLatched;
		if (bCrouchToggleLatched)
		{
			Crouch(false);
		}
		else if (Movement && Movement->CanStandUp())
		{
			UnCrouch(false);
		}
		else
		{
			bCrouchToggleLatched = true;
			UE_LOG(LogBlackVeil, Log, TEXT("BV stand-up blocked: no headroom."));
		}
	}
	else
	{
		Crouch(false);
	}
}

void ABVPlayerCharacter::HandleCrouchCompleted(const FInputActionValue& Value)
{
	(void)Value;
	if (GetSettingToggleCrouch())
	{
		return;
	}
	if (UBVMovementComponent* Movement = GetBVMovementComponent())
	{
		if (Movement->IsProne())
		{
			return;
		}
		if (Movement->CanStandUp())
		{
			UnCrouch(false);
		}
		else
		{
			UE_LOG(LogBlackVeil, Log, TEXT("BV stand-up blocked: no headroom (staying crouched)."));
		}
	}
}

void ABVPlayerCharacter::HandleProneStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (!CanAct())
	{
		return;
	}
	if (UBVMovementComponent* Movement = GetBVMovementComponent())
	{
		Movement->ToggleProne();
	}
}

void ABVPlayerCharacter::HandleLean(const FInputActionValue& Value)
{
	// Axis1D actions carry a scalar; Axis2D lean actions carry it in X.
	const EInputActionValueType Type = Value.GetValueType();
	if (Type == EInputActionValueType::Axis1D)
	{
		LeanInputValue = Value.Get<float>();
	}
	else if (Type == EInputActionValueType::Axis2D)
	{
		LeanInputValue = Value.Get<FVector2D>().X;
	}
	else
	{
		LeanInputValue = Value.Get<bool>() ? 1.0f : 0.0f;
	}
}

void ABVPlayerCharacter::HandleLeanCompleted(const FInputActionValue& Value)
{
	(void)Value;
	LeanInputValue = 0.0f;
	if (PlayerCameraComponent)
	{
		PlayerCameraComponent->SetLeanInput(0.0f);
	}
}

void ABVPlayerCharacter::UpdateLeanFromInput(float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!PlayerCameraComponent)
	{
		return;
	}
	if (GetBVMovementComponent() && GetBVMovementComponent()->IsProne())
	{
		PlayerCameraComponent->SetLeanInput(0.0f);
		return;
	}

	float EffectiveLean = FMath::Clamp(LeanInputValue, -1.0f, 1.0f);
	if (!FMath::IsNearlyZero(EffectiveLean))
	{
		// Do not lean into a wall: shorten the lean when sideways space is blocked.
		UWorld* World = GetWorld();
		if (World)
		{
			const FVector Right = GetControlRightVector(this) * FMath::Sign(EffectiveLean);
			const FVector Start = GetActorLocation() + FVector(0.0, 0.0, 60.0f);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BVLeanSpace), false);
			Params.AddIgnoredActor(this);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Start, Start + Right * LeanSpaceTraceDistance, ECC_Visibility, Params))
			{
				EffectiveLean *= 0.25f;
			}
		}
	}
	PlayerCameraComponent->SetLeanInput(EffectiveLean);
}

void ABVPlayerCharacter::HandleInteractStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (InteractionComponent && CanAct())
	{
		InteractionComponent->TryBeginInteract();
	}
}

void ABVPlayerCharacter::HandleInteractCompleted(const FInputActionValue& Value)
{
	(void)Value;
	if (InteractionComponent)
	{
		InteractionComponent->CancelHoldInteract();
	}
}

void ABVPlayerCharacter::HandleFireStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent && CanAct())
	{
		WeaponComponent->OnTriggerPressed();
	}
}

void ABVPlayerCharacter::HandleFireCompleted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->OnTriggerReleased();
	}
}

void ABVPlayerCharacter::ApplyAimState()
{
	const bool bEffectiveAiming = bAimHeld && !bFreeLookHeld && CanAct();
	if (WeaponComponent)
	{
		WeaponComponent->SetAimingInput(bEffectiveAiming);
	}
	if (PlayerCameraComponent)
	{
		PlayerCameraComponent->SetIsAiming(bEffectiveAiming);
	}
	if (UBVMovementComponent* Movement = GetBVMovementComponent())
	{
		Movement->SetWantsAim(bEffectiveAiming);
	}
}

void ABVPlayerCharacter::HandleAimStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (GetSettingToggleAim())
	{
		bAimHeld = !bAimHeld;
	}
	else
	{
		bAimHeld = true;
	}
	ApplyAimState();
}

void ABVPlayerCharacter::HandleAimCompleted(const FInputActionValue& Value)
{
	(void)Value;
	if (!GetSettingToggleAim())
	{
		bAimHeld = false;
		ApplyAimState();
	}
}

void ABVPlayerCharacter::HandleReloadStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent && CanAct())
	{
		WeaponComponent->StartReload();
	}
}

void ABVPlayerCharacter::HandleFireModeStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->CycleFireMode();
	}
}

void ABVPlayerCharacter::HandleInspectStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent && CanAct())
	{
		WeaponComponent->InspectWeapon();
	}
}

void ABVPlayerCharacter::HandleFlashlightStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->ToggleFlashlight();
	}
}

void ABVPlayerCharacter::HandleWeaponSlot1Started(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->EquipSlot(0);
	}
}

void ABVPlayerCharacter::HandleWeaponSlot2Started(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->EquipSlot(1);
	}
}

void ABVPlayerCharacter::HandleWeaponSlot3Started(const FInputActionValue& Value)
{
	(void)Value;
	if (WeaponComponent)
	{
		WeaponComponent->EquipSlot(2);
	}
}

void ABVPlayerCharacter::HandleDevMenuStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetController()))
	{
		PlayerController->ToggleDeveloperMenu();
	}
}

void ABVPlayerCharacter::HandleMissionStarted(const FInputActionValue& Value)
{
	(void)Value;
	ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetController());
	UBVHUDWidget* Hud = PlayerController ? PlayerController->GetHUDWidget() : nullptr;
	if (!Hud)
	{
		return;
	}
	FText Message = FText::FromString(TEXT("Sin mision cargada en este escenario."));
	if (UWorld* World = GetWorld())
	{
		if (UBVMissionSubsystem* Missions = World->GetSubsystem<UBVMissionSubsystem>())
		{
			Message = Missions->GetCurrentObjectiveSummary();
		}
	}
	Hud->ShowMessage(Message, 4.0f);
}

void ABVPlayerCharacter::HandleSquadStarted(const FInputActionValue& Value)
{
	(void)Value;
	if (!SquadComponent)
	{
		return;
	}
	const EBVSquadOrder Order = SquadComponent->CycleOrder();
	FText Message = FText::FromString(TEXT("Escuadra: seguir"));
	if (Order == EBVSquadOrder::HoldPosition)
	{
		Message = FText::FromString(TEXT("Escuadra: mantener posicion"));
	}
	else if (Order == EBVSquadOrder::Regroup)
	{
		Message = FText::FromString(TEXT("Escuadra: reagrupar"));
	}
	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetController()))
	{
		if (UBVHUDWidget* Hud = PlayerController->GetHUDWidget())
		{
			Hud->ShowMessage(Message, 2.5f);
		}
	}
}

void ABVPlayerCharacter::HandleFreeLookStarted(const FInputActionValue& Value)
{
	(void)Value;
	bFreeLookHeld = true;
	ApplyAimState();
}

void ABVPlayerCharacter::HandleFreeLookCompleted(const FInputActionValue& Value)
{
	(void)Value;
	bFreeLookHeld = false;
	ApplyAimState();
}
