#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "BVPlayerController.generated.h"

class UBVHUDWidget;
class UBVDeveloperMenuWidget;
class UBVMainMenuWidget;
class UBVPauseMenuWidget;
class UBVLoadingWidget;

/**
 * Player controller: Enhanced Input ownership, HUD/Developer-menu lifetime,
 * pause handling and development console commands.
 * Development exec functions are real no-ops in Shipping builds.
 */
UCLASS(Blueprintable, BlueprintType, config = Game)
class BLACKVEIL_API ABVPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABVPlayerController();

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override; // HOTFIX 022: gameplay input on possess
	virtual void SetupInputComponent() override;

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	UBVHUDWidget* GetHUDWidget() const { return HudWidget; }

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	bool ToggleDeveloperMenu();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetDeveloperMenuVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "BV|UI|Dev")
	void SetHudVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "BV|UI|Dev")
	bool IsHudVisible() const { return bHudVisible; }

	UFUNCTION(BlueprintCallable, Category = "BV|Dev")
	void TogglePauseGame();

	// --- Front-end: main menu / pause / loading / travel (Session 004) ---
	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void ShowMainMenu();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void HideMainMenu();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	bool IsInMainMenu() const { return bInMainMenu; }

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void RequestTravelToMap(const FString& PackagePath, const FString& DisplayTitle, bool bShowMenuAfterTravel);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void ResumeFromPauseMenu();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void RequestRestartCurrentLevel();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void RequestReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void QuitToDesktop();

	// --- Development console commands (disabled in Shipping) ---
	UFUNCTION(Exec, Category = "BLACK VEIL|Dev")
	void BVSpawnTestCharacter();

	UFUNCTION(Exec, Category = "BLACK VEIL|Dev")
	void BVResetTestCharacters();

	UFUNCTION(Exec, Category = "BLACK VEIL|Dev")
	void BVResetLab();

	UFUNCTION(Exec, Category = "BLACK VEIL|Dev")
	void BVSlowMotion(float TimeScale = 0.25f);

	UFUNCTION(Exec, Category = "BLACK VEIL|Dev")
	void BVFreeCamera();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|UI")
	TSubclassOf<UBVHUDWidget> HudWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|UI")
	TSubclassOf<UBVDeveloperMenuWidget> DeveloperMenuWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|UI")
	TSubclassOf<UBVMainMenuWidget> MainMenuWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|UI")
	TSubclassOf<UBVPauseMenuWidget> PauseMenuWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|UI")
	TSubclassOf<UBVLoadingWidget> LoadingWidgetClass;

protected:
	UFUNCTION()
	void HandlePauseAction();

	UPROPERTY(Transient)
	TObjectPtr<UBVHUDWidget> HudWidget;

	UPROPERTY(Transient)
	TObjectPtr<UBVDeveloperMenuWidget> DeveloperMenuWidget;

	bool bDeveloperMenuOpen = false;
	bool bHudVisible = true;

	UPROPERTY(Transient)
	TObjectPtr<UBVMainMenuWidget> MainMenuWidget;

	UPROPERTY(Transient)
	TObjectPtr<UBVPauseMenuWidget> PauseMenuWidget;

	UPROPERTY(Transient)
	TObjectPtr<UBVLoadingWidget> LoadingWidget;

	bool bInMainMenu = false;
	bool bPauseMenuOpen = false;
	bool bTravelPending = false;
	bool bSmokeActive = false;
	int32 SmokePollCount = 0;
	FString PendingTravelMap;
	bool bPendingShowMenuAfter = false;
	FTimerHandle TravelTimerHandle;
	FTimerHandle SmokeTimerHandle;
	TArray<FString> SmokeCheckpoints;

	void EnterGameplayMode();
	void ShowPauseMenu();
	void HidePauseMenu();
	void HandleTravelTimer();
	bool ShouldSkipFrontEnd() const;
	void EnsureLoadingWidget();
	void SmokePoll();
	void SmokeFinish();
	void SmokeDelayedQuit();
	FString SmokeCheckpointDetail(const FString& Name, bool bPassed, const FString& Detail) const;
};
