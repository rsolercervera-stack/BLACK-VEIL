#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Settings/BVGameSettings.h"
#include "TimerManager.h"
#include "BVSettingsSubsystem.generated.h"

/**
 * Owns the persistent FBVGameSettings snapshot, validates/clamps it and
 * applies it to UGameUserSettings. Resolution changes use a confirmation
 * window: if the player does not confirm within 10 seconds the previous
 * mode is restored (see ConfirmPendingResolution()).
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	const FBVGameSettings& GetSettings() const { return Settings; }

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void SetSettings(const FBVGameSettings& NewSettings);

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ResetToDefaults();

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ApplySettingsToGameUserSettings();

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ApplyResolutionWithConfirmation(FVector2D NewResolution, int32 NewWindowMode);

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ConfirmPendingResolution();

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void RevertPendingResolution();

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	bool HasPendingResolutionConfirmation() const { return bHasPendingResolution; }

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ExportSettings(FBVGameSettings& OutSettings) const { OutSettings = Settings; }

	UFUNCTION(BlueprintCallable, Category = "BV|Settings")
	void ImportSettings(const FBVGameSettings& InSettings);

	DECLARE_MULTICAST_DELEGATE(FOnBVSettingsChanged);
	FOnBVSettingsChanged OnSettingsChanged;

private:
	UPROPERTY()
	FBVGameSettings Settings;

	UPROPERTY()
	FBVGameSettings PreConfirmationSettings;

	bool bHasPendingResolution = false;
	FTimerHandle ResolutionRevertTimerHandle;

	void HandleResolutionRevertTimeout();
	void ClampSettings(FBVGameSettings& InOutSettings) const;
	void ApplyScalabilityLevels() const;
};
