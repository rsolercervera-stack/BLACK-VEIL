#include "Core/BVPlayerController.h"
#include "Core/BVLog.h"
#include "UI/BVHUDWidget.h"
#include "UI/BVDeveloperMenuWidget.h"
#include "Debug/BVDeveloperToolsSubsystem.h"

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

		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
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
	const bool bNewPaused = !IsPaused();
	SetPause(bNewPaused);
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
