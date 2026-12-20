#include "Settings/BVSettingsSubsystem.h"
#include "Core/BVLog.h"
#include "Save/BVSaveGame.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"

namespace
{
	const TCHAR* SettingsSlotName = TEXT("BlackVeil_Settings");
}

void UBVSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Dedicated settings slot: loading settings must never overwrite a campaign save.
	if (UGameplayStatics::DoesSaveGameExist(SettingsSlotName, 0))
	{
		if (USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(SettingsSlotName, 0))
		{
			if (UBVSaveGame* BvSave = Cast<UBVSaveGame>(Loaded))
			{
				Settings = BvSave->Settings;
				UE_LOG(LogBVSave, Log, TEXT("BLACK VEIL settings loaded from dedicated slot."));
			}
		}
	}

	ClampSettings(Settings);
}

void UBVSettingsSubsystem::ClampSettings(FBVGameSettings& InOutSettings) const
{
	InOutSettings.QualityPreset = FMath::Clamp(InOutSettings.QualityPreset, 0, 4);
	InOutSettings.Resolution.X = FMath::Clamp(InOutSettings.Resolution.X, 640.0f, 7680.0f);
	InOutSettings.Resolution.Y = FMath::Clamp(InOutSettings.Resolution.Y, 360.0f, 4320.0f);
	InOutSettings.ResolutionScale = FMath::Clamp(InOutSettings.ResolutionScale, 50.0f, 120.0f);
	InOutSettings.FrameRateLimit = (InOutSettings.FrameRateLimit < 0.0f) ? 0.0f : InOutSettings.FrameRateLimit;
	InOutSettings.LookSensitivity = FMath::Clamp(InOutSettings.LookSensitivity, 0.05f, 5.0f);
	InOutSettings.AimSensitivityMultiplier = FMath::Clamp(InOutSettings.AimSensitivityMultiplier, 0.05f, 2.0f);
	InOutSettings.MasterVolume = FMath::Clamp(InOutSettings.MasterVolume, 0.0f, 1.0f);
	InOutSettings.MusicVolume = FMath::Clamp(InOutSettings.MusicVolume, 0.0f, 1.0f);
	InOutSettings.EffectsVolume = FMath::Clamp(InOutSettings.EffectsVolume, 0.0f, 1.0f);
	InOutSettings.DialogueVolume = FMath::Clamp(InOutSettings.DialogueVolume, 0.0f, 1.0f);
	InOutSettings.AmbienceVolume = FMath::Clamp(InOutSettings.AmbienceVolume, 0.0f, 1.0f);
	InOutSettings.SubtitleScale = FMath::Clamp(InOutSettings.SubtitleScale, 0.5f, 2.0f);
	InOutSettings.UiScale = FMath::Clamp(InOutSettings.UiScale, 0.5f, 2.0f);
	InOutSettings.WindowMode = FMath::Clamp(InOutSettings.WindowMode, 0, 2);
	InOutSettings.FieldOfView = FMath::Clamp(InOutSettings.FieldOfView, 60.0f, 120.0f);

	int32* ScalabilityLevels[] =
	{
		&InOutSettings.TextureLevel,
		&InOutSettings.ShadowLevel,
		&InOutSettings.EffectsLevel,
		&InOutSettings.PostProcessLevel,
		&InOutSettings.ViewDistanceLevel,
		&InOutSettings.AntiAliasingLevel,
		&InOutSettings.ReflectionLevel,
		&InOutSettings.GlobalIlluminationLevel,
		&InOutSettings.FoliageLevel
	};
	for (int32* Level : ScalabilityLevels)
	{
		*Level = FMath::Clamp(*Level, -1, 3);
	}
}

void UBVSettingsSubsystem::SetSettings(const FBVGameSettings& NewSettings)
{
	Settings = NewSettings;
	ClampSettings(Settings);
	ApplySettingsToGameUserSettings();
	OnSettingsChanged.Broadcast();
}

void UBVSettingsSubsystem::ImportSettings(const FBVGameSettings& InSettings)
{
	SetSettings(InSettings);
}

void UBVSettingsSubsystem::ResetToDefaults()
{
	Settings = FBVGameSettings();
	ApplySettingsToGameUserSettings();
	OnSettingsChanged.Broadcast();
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL settings reset to defaults."));
}

void UBVSettingsSubsystem::ApplySettingsToGameUserSettings()
{
	UGameUserSettings* UserSettings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!UserSettings)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: GameUserSettings unavailable, settings kept in memory only."));
		return;
	}

	const FIntPoint IntResolution(
		FMath::RoundToInt(Settings.Resolution.X),
		FMath::RoundToInt(Settings.Resolution.Y));

	Settings.bFullScreen = (Settings.WindowMode == 2);

	UserSettings->SetScreenResolution(IntResolution);
	EWindowMode::Type RequestedMode = EWindowMode::Windowed; // HOTFIX 016: EWindowMode is a namespace; the enum is EWindowMode::Type
	if (Settings.WindowMode == 1)
	{
		RequestedMode = EWindowMode::WindowedFullscreen;
	}
	else if (Settings.WindowMode == 2)
	{
		RequestedMode = EWindowMode::Fullscreen;
	}
	UserSettings->SetFullscreenMode(RequestedMode);
	UserSettings->SetVSyncEnabled(Settings.bVSync);
	UserSettings->SetResolutionScaleValueEx(Settings.ResolutionScale);
	UserSettings->SetFrameRateLimit(Settings.FrameRateLimit);

	if (Settings.QualityPreset < 4)
	{
		UserSettings->SetOverallScalabilityLevel(Settings.QualityPreset);
	}

	UserSettings->ApplySettings(false);
	ApplyScalabilityLevels();

	// Real master volume: au.MasterVolume scales the final audio output.
	if (IConsoleVariable* MasterVolumeVar = IConsoleManager::Get().FindConsoleVariable(TEXT("au.MasterVolume")))
	{
		MasterVolumeVar->Set(FMath::Clamp(Settings.MasterVolume, 0.0f, 1.0f));
	}
	else
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: au.MasterVolume cvar unavailable; master volume kept in settings only this session."));
	}

	UserSettings->SaveSettings();

	// Persist into the dedicated settings slot (never into a campaign slot).
	if (UBVSaveGame* SaveObject = Cast<UBVSaveGame>(UGameplayStatics::CreateSaveGameObject(UBVSaveGame::StaticClass())))
	{
		SaveObject->SaveVersion = 1;
		SaveObject->Settings = Settings;
		SaveObject->SavedAtUtc = FDateTime::UtcNow();
		UGameplayStatics::SaveGameToSlot(SaveObject, SettingsSlotName, 0);
	}
}

void UBVSettingsSubsystem::ApplyScalabilityLevels() const
{
	struct FScalabilityLevelRef
	{
		const TCHAR* CVarName;
		int32 Level;
	};

	const FScalabilityLevelRef Levels[] =
	{
		{ TEXT("sg.TextureQuality"), Settings.TextureLevel },
		{ TEXT("sg.ShadowQuality"), Settings.ShadowLevel },
		{ TEXT("sg.EffectsQuality"), Settings.EffectsLevel },
		{ TEXT("sg.PostProcessQuality"), Settings.PostProcessLevel },
		{ TEXT("sg.ViewDistanceQuality"), Settings.ViewDistanceLevel },
		{ TEXT("sg.AntiAliasingQuality"), Settings.AntiAliasingLevel },
		{ TEXT("sg.ReflectionQuality"), Settings.ReflectionLevel },
		{ TEXT("sg.GlobalIlluminationQuality"), Settings.GlobalIlluminationLevel },
		{ TEXT("sg.FoliageQuality"), Settings.FoliageLevel }
	};

	for (const FScalabilityLevelRef& Entry : Levels)
	{
		if (Entry.Level < 0)
		{
			continue; // -1 = follow the quality preset.
		}
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Entry.CVarName))
		{
			Var->Set(Entry.Level);
		}
		else
		{
			UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: scalability cvar %s unavailable; level kept in settings only."), Entry.CVarName);
		}
	}
}

void UBVSettingsSubsystem::ApplyResolutionWithConfirmation(FVector2D NewResolution, int32 NewWindowMode)
{
	PreConfirmationSettings = Settings;
	bHasPendingResolution = true;

	Settings.Resolution = NewResolution;
	Settings.WindowMode = NewWindowMode;
	Settings.bFullScreen = (NewWindowMode == 2);
	ClampSettings(Settings);
	ApplySettingsToGameUserSettings();

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			FTimerManager& TimerManager = World->GetTimerManager();
			TimerManager.ClearTimer(ResolutionRevertTimerHandle);
			TimerManager.SetTimer(ResolutionRevertTimerHandle, this, &UBVSettingsSubsystem::HandleResolutionRevertTimeout, 10.0f, false);
			UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL resolution change pending confirmation for 10 seconds."));
			return;
		}
	}

	UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: no world available for resolution revert timer; keeping new resolution."));
	bHasPendingResolution = false;
}

void UBVSettingsSubsystem::ConfirmPendingResolution()
{
	if (!bHasPendingResolution)
	{
		return;
	}
	bHasPendingResolution = false;

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			World->GetTimerManager().ClearTimer(ResolutionRevertTimerHandle);
		}
	}
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL resolution confirmed by player."));
}

void UBVSettingsSubsystem::RevertPendingResolution()
{
	if (!bHasPendingResolution)
	{
		return;
	}
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			World->GetTimerManager().ClearTimer(ResolutionRevertTimerHandle);
		}
	}
	HandleResolutionRevertTimeout();
}

void UBVSettingsSubsystem::HandleResolutionRevertTimeout()
{
	if (!bHasPendingResolution)
	{
		return;
	}
	UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL resolution not confirmed: reverting to previous settings."));
	bHasPendingResolution = false;
	Settings = PreConfirmationSettings;
	ApplySettingsToGameUserSettings();
	OnSettingsChanged.Broadcast();
}
