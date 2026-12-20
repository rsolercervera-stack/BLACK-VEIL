#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BVPauseMenuWidget.generated.h"

class UButton;
class UCanvasPanel;
class UTextBlock;
class ABVPlayerController;
class UBVSettingsWidget;

enum class EBVPauseScreen : uint8
{
	Main,
	Settings,
	ConfirmAction
};

enum class EBVPauseConfirmKind : uint8
{
	None,
	RestartTest,
	ReturnToMenu,
	QuitGame
};

/**
 * Pause menu (Esc in game). Built in C++ like the main menu. It never ticks
 * gameplay logic: buttons and key events drive everything, so it stays
 * responsive while the world is paused.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** Called by the player controller every time the pause menu opens. */
	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void NotifyPauseOpened();

private:
	UPROPERTY(Transient)
	TObjectPtr<ABVPlayerController> OwnerPC;

	UPROPERTY(Transient)
	TObjectPtr<UBVSettingsWidget> SettingsWidget;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MainPanel;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> ConfirmPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ConfirmBodyText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> RestartButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ReturnMenuButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmYesButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmNoButton;

	EBVPauseScreen Screen = EBVPauseScreen::Main;
	EBVPauseConfirmKind ConfirmKind = EBVPauseConfirmKind::None;
	TArray<UWidget*> FocusList;
	int32 FocusIndex = -1;
	TObjectPtr<UButton> HighlightedButton;

	void BuildLayoutIfNeeded();
	void EnsureSettingsWidget();
	void SetScreen(EBVPauseScreen NewScreen);
	void RebuildFocusList();
	void MoveFocus(int32 Direction);
	void FocusWidgetAt(int32 Index);
	void FocusButton(UButton* Button);
	void SetButtonHighlighted(UButton* Button, bool bHighlighted);
	void OpenConfirm(EBVPauseConfirmKind Kind, const FString& Message);
	void CloseConfirm();
	ABVPlayerController* ResolveOwnerPC();
	void HandleSettingsClosed();

	UFUNCTION()
	void HandleResumeClicked();

	UFUNCTION()
	void HandleRestartClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleReturnMenuClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleConfirmYesClicked();

	UFUNCTION()
	void HandleConfirmNoClicked();
};
