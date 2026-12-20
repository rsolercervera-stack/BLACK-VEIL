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

	// 0 = Ventana, 1 = Sin bordes (WindowedFullscreen), 2 = Pantalla completa.
	// bFullScreen stays synced (WindowMode == 2) for legacy consumers.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 WindowMode = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	bool bVSync = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	float ResolutionScale = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	float FrameRateLimit = 0.0f; // 0 = unlimited

	// Individual scalability levels: -1 = follow QualityPreset, 0..3 = forced
	// (0 Baja, 1 Media, 2 Alta, 3 Epica). Applied through the engine sg.*
	// Quality console variables by UBVSettingsSubsystem and persisted in the
	// dedicated settings slot, so they survive restarts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 TextureLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 ShadowLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 EffectsLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 PostProcessLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 ViewDistanceLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 AntiAliasingLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 ReflectionLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 GlobalIlluminationLevel = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Graphics")
	int32 FoliageLevel = -1;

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

	// Horizontal field of view in degrees (drives UBVCameraComponent::BaseFieldOfView).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Gameplay")
	float FieldOfView = 90.0f;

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
	bool bShowFpsCounter = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	bool bReduceFlashes = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Settings|Accessibility")
	bool bReduceShake = false;
};
