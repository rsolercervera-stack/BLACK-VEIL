#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BVMainMenuWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UTextBlock;
class ABVPlayerController;
class UBVSettingsWidget;

enum class EBVMenuScreen : uint8
{
	Main,
	Campaign,
	News,
	Credits,
	Settings,
	ConfirmExit
};

enum class EBVConfirmKind : uint8
{
	None,
	ExitGame
};

/**
 * BLACK VEIL main menu. Built entirely in C++ (no editor assets needed), so
 * it ships in the standalone build as-is. Screen flow: JUGAR opens the
 * recommended included map, training/lab open their maps only when they are
 * really present in this build, CAMPANA is a visible placeholder screen,
 * and SALIR always asks for confirmation.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** Called by the player controller every time the menu becomes visible. */
	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void NotifyMainMenuOpened();

private:
	UPROPERTY(Transient)
	TObjectPtr<ABVPlayerController> OwnerPC;

	UPROPERTY(Transient)
	TObjectPtr<UBVSettingsWidget> SettingsWidget;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MainPanel;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> CampaignPanel;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> NewsPanel;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> CreditsPanel;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> ConfirmPanel;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> TitleAccentBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> VersionText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ProfileText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> IncompleteText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NewsBodyText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PlayButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> TrainingButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> LabButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CampaignButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> NewsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CreditsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ExitButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CampaignBackButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> NewsBackButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CreditsBackButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmYesButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmNoButton;

	EBVMenuScreen Screen = EBVMenuScreen::Main;
	EBVConfirmKind ConfirmKind = EBVConfirmKind::None;
	TArray<UWidget*> FocusList;
	int32 FocusIndex = -1;
	TObjectPtr<UButton> HighlightedButton;

	bool bHasBuildInfo = false;
	FString BuildVersion;
	FString BuildNumber = TEXT("DEV");
	FString BuildProfile;
	TArray<FString> IncludedMaps;
	TMap<FString, bool> PackageExistsCache;

	void BuildLayoutIfNeeded();
	void BuildInfoPanel(TObjectPtr<UCanvasPanel>& OutPanel, const TCHAR* PanelName, const FString& TitleText,
		const FString& BodyText, TObjectPtr<UButton>& OutBackButton);
	void EnsureSettingsWidget();
	void LoadBuildInfo();
	FString LoadChangelogText() const;
	bool IsPackageAvailable(const FString& PackagePath);
	bool IsLabIncluded();
	bool IsTrainingIncluded();
	void RefreshAvailabilityTexts();
	void RefreshVersionTexts();
	void SetScreen(EBVMenuScreen NewScreen);
	void RebuildFocusList();
	void MoveFocus(int32 Direction);
	void FocusWidgetAt(int32 Index);
	void FocusButton(UButton* Button);
	void SetButtonHighlighted(UButton* Button, bool bHighlighted);
	void SetStatusText(const FString& Text);
	void OpenConfirm(EBVConfirmKind Kind);
	void CloseConfirm();
	void RequestTravel(const FString& PackagePath, const FString& DisplayTitle);
	ABVPlayerController* ResolveOwnerPC();
	void HandleSettingsClosed();

	UFUNCTION()
	void HandlePlayClicked();

	UFUNCTION()
	void HandleTrainingClicked();

	UFUNCTION()
	void HandleLabClicked();

	UFUNCTION()
	void HandleCampaignClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleNewsClicked();

	UFUNCTION()
	void HandleCreditsClicked();

	UFUNCTION()
	void HandleExitClicked();

	UFUNCTION()
	void HandlePanelBackClicked();

	UFUNCTION()
	void HandleConfirmYesClicked();

	UFUNCTION()
	void HandleConfirmNoClicked();
};
