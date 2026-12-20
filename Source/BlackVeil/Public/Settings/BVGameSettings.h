#pragma once

#include "CoreMinimal.h"
#include "Core/BVTypes.h"
#include "BVGameSettings.generated.h"

/**
 * Persistent, engine-independent settings snapshot for BLACK VEIL.
 * Applied to UGameUserSettings by UBVSettingsSubsystem. Kept in its own
 * header so the SaveGame can reference it without a circular dependency.
 */
USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVGameSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 QualityPreset = 2; // 0 Low, 1 Medium, 2 High, 3 Ultra, 4 Custom

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	FVector2D Resolution = FVector2D(1920.0f, 1080.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bFullScreen = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bVSync = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	float ResolutionScale = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	float FrameRateLimit = 0.0f; // 0 = unlimited

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bMotionBlur = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bChromaticAberration = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bFilmGrain = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	EBVDifficulty Difficulty = EBVDifficulty::Operative;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	EBVRealismProfile RealismProfile = EBVRealismProfile::Tactical;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	EBVHudMode HudMode = EBVHudMode::Full;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bInvertLookPitch = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	float LookSensitivity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	float AimSensitivityMultiplier = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bEnableHeadBob = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bEnableCameraShake = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bToggleAim = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bToggleSprint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bToggleCrouch = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	bool bToggleLean = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Audio")
	float MasterVolume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Audio")
	float MusicVolume = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Audio")
	float EffectsVolume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Audio")
	float DialogueVolume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Audio")
	float AmbienceVolume = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	float SubtitleScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	float UiScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	bool bReduceFlashes = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	bool bReduceShake = false;
};
