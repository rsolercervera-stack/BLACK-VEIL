#include "Core/BVPlayerController.h"
#include "Core/BVLog.h"
#include "Core/BVGameInstance.h"
#include "Core/BVBuildInfo.h"
#include "UI/BVHUDWidget.h"
#include "UI/BVDeveloperMenuWidget.h"
#include "Debug/BVDeveloperToolsSubsystem.h"
#include "UI/BVMainMenuWidget.h"
#include "UI/BVPauseMenuWidget.h"
#include "UI/BVLoadingWidget.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Characters/BVPlayerCharacter.h"
#include "Weapons/BVWeaponComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "EnhancedInputComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "HAL/FileManager.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"

ABVPlayerController::ABVPlayerController()
{
}

void ABVPlayerController::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	if (!DeveloperMenuWidgetClass)
	{
		DeveloperMenuWidgetClass = UBVDeveloperMenuWidget::StaticClass();
	}
#endif

	if (!HudWidgetClass)
	{
		HudWidgetClass = UBVHUDWidget::StaticClass();
	}

	HudWidget = CreateWidget<UBVHUDWidget>(this, HudWidgetClass);
	if (HudWidget)
	{
		HudWidget->AddToViewport(10);
	}
	else
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: failed to create HUD widget."));
	}

	// Front-end (Session 004): main menu on boot unless a smoke test or an
	// unattended/test run asks otherwise.
	UBVGameInstance* FrontGameInstance = Cast<UBVGameInstance>(GetGameInstance());
	bSmokeActive = FrontGameInstance && FrontGameInstance->bSmokeTestActive;
	if (bSmokeActive)
	{
		SmokePollCount = 0;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(SmokeTimerHandle, this, &ABVPlayerController::SmokePoll, 0.4f, true);
		}
		return;
	}
	if (!ShouldSkipFrontEnd() && FrontGameInstance && FrontGameInstance->bStartInMainMenu)
	{
		ShowMainMenu();
	}
	else
	{
		// HOTFIX 022: direct map start / PIE / post-travel worlds must
		// never inherit a stale UI input mode or ignore-input state
		// left behind by a previous menu on this controller.
		EnterGameplayMode();
	}
}

void ABVPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (InputComponent)
	{
		InputComponent->BindAction(TEXT("PauseGame"), IE_Pressed, this, &ABVPlayerController::HandlePauseAction);
	}
}

bool ABVPlayerController::ToggleDeveloperMenu()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	SetDeveloperMenuVisible(!bDeveloperMenuOpen);
	return bDeveloperMenuOpen;
#endif
}

void ABVPlayerController::SetDeveloperMenuVisible(bool bVisible)
{
#if UE_BUILD_SHIPPING
	return;
#else
	bVisible = bVisible && !IsPaused();

	if (bVisible)
	{
		if (!DeveloperMenuWidget)
		{
			TSubclassOf<UBVDeveloperMenuWidget> WidgetClass = DeveloperMenuWidgetClass ? DeveloperMenuWidgetClass.Get() : UBVDeveloperMenuWidget::StaticClass();
			DeveloperMenuWidget = CreateWidget<UBVDeveloperMenuWidget>(this, WidgetClass);
		}
		if (DeveloperMenuWidget)
		{
			if (!DeveloperMenuWidget->IsInViewport())
			{
				DeveloperMenuWidget->AddToViewport(100);
			}
			DeveloperMenuWidget->SetVisibility(ESlateVisibility::Visible);
			DeveloperMenuWidget->RefreshAll();
		}
		bDeveloperMenuOpen = true;

		FInputModeUIOnly InputMode;
		if (DeveloperMenuWidget)
		{
			InputMode.SetWidgetToFocus(DeveloperMenuWidget->TakeWidget());
		}
		SetInputMode(InputMode);
		SetShowMouseCursor(true);
	}
	else
	{
		if (DeveloperMenuWidget)
		{
			DeveloperMenuWidget->SetVisibility(ESlateVisibility::Hidden);
		}
		bDeveloperMenuOpen = false;

		if (bInMainMenu && MainMenuWidget)
		{
			FInputModeUIOnly InputMode;
			InputMode.SetWidgetToFocus(MainMenuWidget->TakeWidget());
			SetInputMode(InputMode);
			SetShowMouseCursor(true);
		}
		else
		{
			SetInputMode(FInputModeGameOnly());
			SetShowMouseCursor(false);
		}
	}
#endif
}

void ABVPlayerController::SetHudVisible(bool bVisible)
{
	bHudVisible = bVisible;
	if (HudWidget)
	{
		HudWidget->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ABVPlayerController::TogglePauseGame()
{
	if (bInMainMenu || bSmokeActive || bTravelPending)
	{
		return;
	}
	const bool bNewPaused = !IsPaused();
	SetPause(bNewPaused);
	if (bNewPaused)
	{
		ShowPauseMenu();
	}
	else
	{
		HidePauseMenu();
	}
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL pause -> %s"), bNewPaused ? TEXT("ON") : TEXT("OFF"));
}

void ABVPlayerController::HandlePauseAction()
{
#if !UE_BUILD_SHIPPING
	if (bDeveloperMenuOpen)
	{
		SetDeveloperMenuVisible(false);
		return;
	}
#endif
	TogglePauseGame();
}

// ---------------------------------------------------------------------------
// Development exec commands. Real implementations in editor/dev builds only.
// ---------------------------------------------------------------------------

namespace
{
	UBVDeveloperToolsSubsystem* GetDevTools(APlayerController* Controller)
	{
#if UE_BUILD_SHIPPING
		return nullptr;
#else
		if (!Controller || !Controller->GetWorld())
		{
			return nullptr;
		}
		return Controller->GetWorld()->GetSubsystem<UBVDeveloperToolsSubsystem>();
#endif
	}
}

void ABVPlayerController::BVSpawnTestCharacter()
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogBlackVeil, Warning, TEXT("BVSpawnTestCharacter is disabled in Shipping."));
#else
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->SpawnTestCharacterAtNextSpawnPoint();
	}
#endif
}

void ABVPlayerController::BVResetTestCharacters()
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogBlackVeil, Warning, TEXT("BVResetTestCharacters is disabled in Shipping."));
#else
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ResetAllTestCharacters();
	}
#endif
}

void ABVPlayerController::BVResetLab()
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogBlackVeil, Warning, TEXT("BVResetLab is disabled in Shipping."));
#else
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ResetLaboratory();
	}
#endif
}

void ABVPlayerController::BVSlowMotion(float TimeScale)
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogBlackVeil, Warning, TEXT("BVSlowMotion is disabled in Shipping."));
#else
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->SetSimulationTimeScale(TimeScale);
	}
#endif
}

void ABVPlayerController::BVFreeCamera()
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogBlackVeil, Warning, TEXT("BVFreeCamera is disabled in Shipping."));
#else
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ToggleFreeCamera();
	}
#endif
}

// ---------------------------------------------------------------------------
// Front-end: main menu / pause menu / loading / travel (Session 004)
// ---------------------------------------------------------------------------

bool ABVPlayerController::ShouldSkipFrontEnd() const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("BVNoMenu")))
	{
		return true;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("unattended")))
	{
		return true; // automation / CI editor runs must not pop menus
	}
	// HOTFIX 016: UEngine has no GameViewportClient member in UE 5.4.4;
	// the world-owned viewport client is the correct source (null-safe in
	// PIE, standalone, map travel and NullRHI contexts).
	if (!GetWorld() || !GetWorld()->GetGameViewport())
	{
		return true;
	}
	return false;
}

void ABVPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// HOTFIX 022: possessing outside any menu means gameplay input.
	// Covers possess-after-BeginPlay ordering in PIE/direct starts and
	// the first pawn after travel. (The EnhancedInput mapping context
	// itself is registered by the character in SetupPlayerInputComponent
	// at priority 0, which possession also triggers.)
	if (!bSmokeActive && !bInMainMenu && !bPauseMenuOpen && !bTravelPending && !bDeveloperMenuOpen)
	{
		EnterGameplayMode();
	}
}

void ABVPlayerController::ShowMainMenu()
{
	if (!MainMenuWidget)
	{
		TSubclassOf<UBVMainMenuWidget> WidgetClass = MainMenuWidgetClass ? MainMenuWidgetClass.Get() : UBVMainMenuWidget::StaticClass();
		MainMenuWidget = CreateWidget<UBVMainMenuWidget>(this, WidgetClass);
	}
	if (!MainMenuWidget)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: failed to create main menu widget."));
		return;
	}
	if (!MainMenuWidget->IsInViewport())
	{
		MainMenuWidget->AddToViewport(50);
	}
	MainMenuWidget->SetVisibility(ESlateVisibility::Visible);
	bInMainMenu = true;
	SetHudVisible(false);
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(MainMenuWidget->TakeWidget());
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
	MainMenuWidget->NotifyMainMenuOpened();
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL main menu shown."));
}

void ABVPlayerController::HideMainMenu()
{
	if (MainMenuWidget)
	{
		MainMenuWidget->RemoveFromParent();
	}
	EnterGameplayMode();
}

void ABVPlayerController::EnterGameplayMode()
{
	bInMainMenu = false;
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	SetHudVisible(true);
}

void ABVPlayerController::ShowPauseMenu()
{
	if (!PauseMenuWidget)
	{
		TSubclassOf<UBVPauseMenuWidget> WidgetClass = PauseMenuWidgetClass ? PauseMenuWidgetClass.Get() : UBVPauseMenuWidget::StaticClass();
		PauseMenuWidget = CreateWidget<UBVPauseMenuWidget>(this, WidgetClass);
	}
	if (!PauseMenuWidget)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: failed to create pause menu widget."));
		return;
	}
	if (!PauseMenuWidget->IsInViewport())
	{
		PauseMenuWidget->AddToViewport(90);
	}
	PauseMenuWidget->SetVisibility(ESlateVisibility::Visible);
	bPauseMenuOpen = true;

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(PauseMenuWidget->TakeWidget());
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
	PauseMenuWidget->NotifyPauseOpened();
}

void ABVPlayerController::HidePauseMenu()
{
	if (PauseMenuWidget)
	{
		PauseMenuWidget->RemoveFromParent();
	}
	bPauseMenuOpen = false;
	if (!bInMainMenu)
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
}

void ABVPlayerController::ResumeFromPauseMenu()
{
	if (IsPaused())
	{
		SetPause(false);
	}
	HidePauseMenu();
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL pause -> OFF (resume)"));
}

void ABVPlayerController::EnsureLoadingWidget()
{
	if (!LoadingWidget)
	{
		TSubclassOf<UBVLoadingWidget> WidgetClass = LoadingWidgetClass ? LoadingWidgetClass.Get() : UBVLoadingWidget::StaticClass();
		LoadingWidget = CreateWidget<UBVLoadingWidget>(this, WidgetClass);
	}
}

void ABVPlayerController::RequestTravelToMap(const FString& PackagePath, const FString& DisplayTitle, bool bShowMenuAfterTravel)
{
	if (bTravelPending || PackagePath.IsEmpty())
	{
		return;
	}
	bTravelPending = true;
	PendingTravelMap = PackagePath;
	bPendingShowMenuAfter = bShowMenuAfterTravel;

	if (IsPaused())
	{
		SetPause(false);
	}
	if (PauseMenuWidget)
	{
		PauseMenuWidget->RemoveFromParent();
	}
	bPauseMenuOpen = false;
	if (MainMenuWidget)
	{
		MainMenuWidget->RemoveFromParent();
	}
	bInMainMenu = false;

	// HOTFIX 022: leave UI input immediately when Play/Lab/training is
	// pressed (the loading widget is HitTestInvisible). Previously the
	// UIOnly mode and ignore-input flags survived into the game world.
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);

	if (UBVGameInstance* GameInstance = Cast<UBVGameInstance>(GetGameInstance()))
	{
		GameInstance->bStartInMainMenu = bShowMenuAfterTravel;
		GameInstance->LoadingScreenTitle = DisplayTitle;
	}

	EnsureLoadingWidget();
	if (LoadingWidget)
	{
		LoadingWidget->SetLoadingTitle(DisplayTitle);
		if (!LoadingWidget->IsInViewport())
		{
			LoadingWidget->AddToViewport(200);
		}
		LoadingWidget->SetVisibility(ESlateVisibility::Visible);
	}

	// HOTFIX 022: do NOT re-set ignore-input here; input stays in
	// gameplay mode during the short travel countdown above.

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TravelTimerHandle, this, &ABVPlayerController::HandleTravelTimer, 0.15f, false);
	}
	else
	{
		HandleTravelTimer();
	}
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL travel requested: %s (menu after: %s)"),
		*PackagePath, bShowMenuAfterTravel ? TEXT("YES") : TEXT("NO"));
}

void ABVPlayerController::HandleTravelTimer()
{
	if (PendingTravelMap.IsEmpty())
	{
		bTravelPending = false;
		return;
	}
	UGameplayStatics::OpenLevel(this, FName(*PendingTravelMap));
}

void ABVPlayerController::RequestRestartCurrentLevel()
{
	const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
	RequestTravelToMap(CurrentLevel, TEXT("REINICIANDO PRUEBA..."), false);
}

void ABVPlayerController::RequestReturnToMainMenu()
{
	const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
	RequestTravelToMap(CurrentLevel, TEXT("CARGANDO MENU PRINCIPAL..."), true);
}

void ABVPlayerController::QuitToDesktop()
{
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL quit requested by player."));
	// User-requested quit (menu/pause). HOTFIX 016: UE 5.4.4 has no
	// EQuitPrivilege::Silent; the real signature is
	// QuitGame(WorldContext, SpecificPlayer, EQuitPreference, bool).
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

// ---------------------------------------------------------------------------
// Packaged smoke test (-BVSmokeTest): checkpoint report + clean quit.
// The report is written BEFORE quitting so the caller can verify it; a
// process that is merely alive for a few seconds is never treated as proof.
// ---------------------------------------------------------------------------

FString ABVPlayerController::SmokeCheckpointDetail(const FString& Name, bool bPassed, const FString& Detail) const
{
	return FString::Printf(TEXT("%s|%s|%s"), *Name, bPassed ? TEXT("PASS") : TEXT("FAIL"), *Detail);
}

void ABVPlayerController::SmokePoll()
{
	++SmokePollCount;
	UBVGameInstance* GameInstance = Cast<UBVGameInstance>(GetGameInstance());

	if (SmokePollCount == 1)
	{
		SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("GameInstanceInit"), GameInstance != nullptr,
			GameInstance ? TEXT("BVGameInstance creado") : TEXT("sin GameInstance")));
		SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("SettingsSubsystemReady"),
			GameInstance && GameInstance->GetBVSettingsSubsystem() != nullptr, TEXT("subsistema de ajustes")));
		const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
		SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("InitialMapLoaded"), true, CurrentLevel));
		SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("MenuSkippedInSmoke"), true, TEXT("-BVSmokeTest activo")));
	}

	// HOTFIX 016: ControlledPawn (a local named Pawn would shadow
	// AController::Pawn -> error C4458).
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		if (SmokePollCount >= 25)
		{
			SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("PlayerSpawned"), false, TEXT("sin pawn tras 10 s")));
			SmokeFinish();
		}
		return;
	}

	SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("PlayerSpawned"), true, ControlledPawn->GetName()));
	UEnhancedInputComponent* EnhancedComponent = Cast<UEnhancedInputComponent>(ControlledPawn->InputComponent);
	SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("EnhancedInputInitialized"), EnhancedComponent != nullptr,
		EnhancedComponent ? TEXT("UEnhancedInputComponent en el pawn") : TEXT("pawn sin componente Enhanced Input")));
	ABVPlayerCharacter* PlayerCharacter = Cast<ABVPlayerCharacter>(ControlledPawn);
	SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("WeaponsInitialized"),
		PlayerCharacter && PlayerCharacter->GetWeaponComponent() != nullptr,
		PlayerCharacter ? TEXT("componente de armas presente") : TEXT("pawn no es ABVPlayerCharacter")));

	SmokeFinish();
}

void ABVPlayerController::SmokeFinish()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SmokeTimerHandle);
	}

	SmokeCheckpoints.Add(SmokeCheckpointDetail(TEXT("ControlledQuit"), true, TEXT("Salida automatica programada tras escribir el informe")));

	auto EscapeJson = [](FString Value)
	{
		Value.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
		return Value;
	};

	bool bAllPass = true;
	FString CheckpointJson;
	for (const FString& Checkpoint : SmokeCheckpoints)
	{
		TArray<FString> Parts;
		Checkpoint.ParseIntoArray(Parts, TEXT("|"));
		const FString Name = Parts.IsValidIndex(0) ? Parts[0] : TEXT("?");
		const FString Status = Parts.IsValidIndex(1) ? Parts[1] : TEXT("FAIL");
		const FString Detail = Parts.IsValidIndex(2) ? Parts[2] : TEXT("");
		if (Status != TEXT("PASS"))
		{
			bAllPass = false;
		}
		if (!CheckpointJson.IsEmpty())
		{
			CheckpointJson += TEXT(",");
		}
		CheckpointJson += FString::Printf(TEXT("{\"Name\":\"%s\",\"Status\":\"%s\",\"Detail\":\"%s\"}"),
			*EscapeJson(Name), *EscapeJson(Status), *EscapeJson(Detail));
	}

	const FString ReportJson = FString::Printf(
		TEXT("{\"Product\":\"%s\",\"Version\":\"%s\",\"Map\":\"%s\",\"TimestampUtc\":\"%s\",\"OverallPass\":%s,\"Checkpoints\":[%s]}"),
		*EscapeJson(BVBuildInfo::ProductName),
		*EscapeJson(BVBuildInfo::Version),
		*EscapeJson(UGameplayStatics::GetCurrentLevelName(this, true)),
		*FDateTime::UtcNow().ToString(TEXT("%Y-%m-%dT%H:%M:%SZ")),
		bAllPass ? TEXT("true") : TEXT("false"),
		*CheckpointJson);

	const FString LogDir = FPaths::ProjectSavedDir() / TEXT("Logs");
	IFileManager::Get().MakeDirectory(*LogDir, true);
	const FString ReportPath = LogDir / TEXT("BV_SmokeTestReport.json");
	const bool bWrote = FFileHelper::SaveStringToFile(ReportJson, *ReportPath);
	UE_LOG(LogBlackVeil, Log, TEXT("BV SMOKE TEST finished: overall=%s report_written=%s path=%s"),
		bAllPass ? TEXT("PASS") : TEXT("FAIL"), bWrote ? TEXT("YES") : TEXT("NO"), *ReportPath);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SmokeTimerHandle, this, &ABVPlayerController::SmokeDelayedQuit, 1.2f, false);
	}
	else
	{
		SmokeDelayedQuit();
	}
}

void ABVPlayerController::SmokeDelayedQuit()
{
	// Automated smoke-test exit (HOTFIX 016). The JSON report is already
	// written and logged in SmokeFinish, so the runner reads the real
	// verdict from it; RequestExit(false) ends the packaged process
	// gracefully without menu-quit semantics and without any forced kill.
	FPlatformMisc::RequestExit(false);
}
