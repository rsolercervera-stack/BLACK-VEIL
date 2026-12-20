#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BVPlayerController.generated.h"

class UBVHUDWidget;
class UBVDeveloperMenuWidget;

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

protected:
	UFUNCTION()
	void HandlePauseAction();

	UPROPERTY(Transient)
	TObjectPtr<UBVHUDWidget> HudWidget;

	UPROPERTY(Transient)
	TObjectPtr<UBVDeveloperMenuWidget> DeveloperMenuWidget;

	bool bDeveloperMenuOpen = false;
	bool bHudVisible = true;
};
