#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BVDeveloperMenuWidget.generated.h"

class UTextBlock;
class UButton;

/**
 * F1 development menu for the physics laboratory.
 * Layout is built in C++ (no BP assets required). Dev-only: the owning
 * player controller never creates this widget in Shipping builds.
 * Unavailable metrics are shown as N/D.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVDeveloperMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|UI")
	void RefreshAll();

protected:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatsText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SlowMotionButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> FreeCameraButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> FireDiagnosticsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> HudToggleButton;

private:
	bool bLayoutBuilt = false;
	float SmoothedFrameRate = 0.0f;
	float RefreshTimerSeconds = 0.0f;

	UFUNCTION()
	void HandleSpawnClicked();

	UFUNCTION()
	void HandleResetCharactersClicked();

	UFUNCTION()
	void HandleResetLabClicked();

	UFUNCTION()
	void HandleResetPlayerBodyClicked();

	UFUNCTION()
	void HandleSlowMotionClicked();

	UFUNCTION()
	void HandleFreeCameraClicked();

	UFUNCTION()
	void HandleResetTargetsClicked();

	UFUNCTION()
	void HandleFireDiagnosticsClicked();

	UFUNCTION()
	void HandleToggleHudClicked();

	UFUNCTION()
	void HandleCloseClicked();

	void BuildLayout();
	void UpdateButtonLabels();
};
