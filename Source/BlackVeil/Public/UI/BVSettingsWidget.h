#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/CheckBox.h" // ECheckBoxState in handler declarations (HOTFIX 016)
#include "Components/ComboBoxString.h" // ESelectInfo::Type in handler declarations (HOTFIX 016)
#include "Settings/BVGameSettings.h"
#include "BVSettingsWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UCheckBox;
class UComboBoxString;
class USlider;
class UTextBlock;
class UBVSettingsSubsystem;

DECLARE_MULTICAST_DELEGATE(FOnBVSettingsPanelClosed);

/**
 * Functional settings panel shared by the main menu and the pause menu.
 *
 * Edits are staged in a working copy: nothing is applied or persisted until
 * the player presses APLICAR. Resolution/window-mode changes go through the
 * settings subsystem confirmation flow (10 s to keep them or they revert).
 * Cancel (VOLVER / Esc) discards the staged copy without touching the
 * persisted settings.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	FOnBVSettingsPanelClosed OnPanelClosed;

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void ClosePanel(); // Discards staged edits, like VOLVER.

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	bool IsPanelOpen() const { return bPanelOpen; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UBorder> PanelBorder;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> GraphicsPage;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> GameplayPage;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> AudioPage;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> ConfirmBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ConfirmText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResolutionScaleValueText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SensitivityValueText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AimValueText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FovValueText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MasterValueText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EffectsValueText;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> ResolutionCombo;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> WindowModeCombo;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> VSyncCheck;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> FpsLimitCombo;

	UPROPERTY(Transient)
	TObjectPtr<USlider> ResolutionScaleSlider;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UComboBoxString>> ScalabilityCombos;

	UPROPERTY(Transient)
	TObjectPtr<USlider> SensitivitySlider;

	UPROPERTY(Transient)
	TObjectPtr<USlider> AimSlider;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> InvertYCheck;

	UPROPERTY(Transient)
	TObjectPtr<USlider> FovSlider;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> HeadBobCheck;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> ShakeCheck;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> ReduceShakeCheck;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> HudModeCombo;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> FpsCounterCheck;

	UPROPERTY(Transient)
	TObjectPtr<USlider> MasterSlider;

	UPROPERTY(Transient)
	TObjectPtr<USlider> EffectsSlider;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GraphicsTabButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GameplayTabButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> AudioTabButton;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> PresetButtons;

	UPROPERTY(Transient)
	TObjectPtr<UButton> KeepResolutionButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> RevertResolutionButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ApplyButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResetButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> BackButton;

	TArray<UWidget*> FocusList;
	int32 FocusIndex = -1;
	TObjectPtr<UButton> HighlightedButton;
	int32 ActivePage = 0;
	bool bPanelOpen = false;
	bool bRefreshing = false;
	bool bBoundSettingsChanged = false;
	FBVGameSettings WorkingCopy;
	TArray<FString> ResolutionOptions;
	TArray<FString> FpsLimitOptions;
	TArray<float> FpsLimitValues;

	UBVSettingsSubsystem* GetSettingsSubsystem() const;
	void BuildLayoutIfNeeded();
	UTextBlock* MakeLabel(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, int32 FontSize,
		const FLinearColor& Color, float X, float Y, float Width, float Height = 26.0f);
	UButton* MakeRowButton(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, float X, float Y, float Width, float Height = 32.0f);
	UCheckBox* MakeRowCheckBox(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, float X, float Y, float Width = 300.0f);
	UComboBoxString* MakeRowCombo(UCanvasPanel* Parent, const TCHAR* Name, float X, float Y, float Width = 220.0f);
	USlider* MakeRowSlider(UCanvasPanel* Parent, const TCHAR* Name, float X, float Y, float Width,
		float MinValue, float MaxValue, float StepSize);
	void ShowPage(int32 PageIndex);
	void RefreshControls(const FBVGameSettings& Source);
	void RebuildFocusList();
	void MoveFocus(int32 Direction);
	void FocusWidgetAt(int32 Index);
	void SetButtonHighlighted(UButton* Button, bool bHighlighted);
	void SetStatus(const FString& Text);
	void UpdateConfirmBarVisibility();
	void SetPreset(int32 Preset);
	void RefreshPresetButtons();
	int32 GetLevel(const FBVGameSettings& Settings, int32 Index) const;
	void SetLevel(FBVGameSettings& Settings, int32 Index, int32 Level) const;
	void HandleSettingsChangedExternal();

	UFUNCTION()
	void OnApplyClicked();

	UFUNCTION()
	void OnResetClicked();

	UFUNCTION()
	void OnBackClicked();

	UFUNCTION()
	void OnKeepResolutionClicked();

	UFUNCTION()
	void OnRevertResolutionClicked();

	UFUNCTION()
	void OnGraphicsTabClicked();

	UFUNCTION()
	void OnGameplayTabClicked();

	UFUNCTION()
	void OnAudioTabClicked();

	UFUNCTION()
	void OnPreset0Clicked();

	UFUNCTION()
	void OnPreset1Clicked();

	UFUNCTION()
	void OnPreset2Clicked();

	UFUNCTION()
	void OnPreset3Clicked();

	UFUNCTION()
	void OnPreset4Clicked();

	void OnResolutionComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	void OnWindowModeComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	void OnFpsLimitComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	void OnHudModeComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	void OnScalabilityComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	void OnResolutionScaleChanged(float Value);
	void OnSensitivityChanged(float Value);
	void OnAimChanged(float Value);
	void OnFovChanged(float Value);
	void OnMasterVolumeChanged(float Value);
	void OnEffectsVolumeChanged(float Value);
	void OnVSyncChanged(ECheckBoxState State);
	void OnInvertYChanged(ECheckBoxState State);
	void OnHeadBobChanged(ECheckBoxState State);
	void OnShakeChanged(ECheckBoxState State);
	void OnReduceShakeChanged(ECheckBoxState State);
	void OnFpsCounterChanged(ECheckBoxState State);
};
