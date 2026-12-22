#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/BVTypes.h"
#include "Components/CanvasPanel.h"
#include "BVHUDWidget.generated.h"

class UTextBlock;
class UProgressBar;
class UBorder;
class UBVWeaponComponent;

/**
 * Prototype HUD. Builds its own widget tree in C++ when no Blueprint layout
 * is assigned, so the lab is readable with zero art assets. If a BP_HUD
 * subclass binds the optional widgets, those are used instead.
 * There is intentionally no central health bar: body state is abstract text.
 *
 * Phase 014: dynamic crosshair (gap follows weapon spread), hitmarker,
 * fire mode + weapon state + stance readouts. Values are refreshed every
 * tick from the pawn's weapon component, so nothing depends on delegate
 * binding order between controller, pawn and widget creation.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetAmmo(int32 MagazineAmmo, int32 ReserveAmmo);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetWeaponName(FName WeaponId, FText DisplayName);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetInteractionPrompt(const FText& Prompt, bool bHasFocus);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetInteractionProgress(float Progress01);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void ShowMessage(const FText& Message, float DurationSeconds = 3.0f);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetBodyStateText(const FText& Text);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetObjectiveText(const FText& Text);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetFireMode(EBVFireMode Mode);

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetWeaponState(EBVWeaponState State);

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AmmoText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ObjectiveText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> BodyStateText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> InteractionProgressBar;

protected:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedAmmoText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedWeaponNameText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedPromptText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedMessageText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedObjectiveText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedBodyStateText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedFpsText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> CreatedInteractionProgressBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedFireModeText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedWeaponStateText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedStanceText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> CrosshairBorders;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> HitmarkerBorders;

	// HOTFIX 023D: segmented magazine bar + stance pictogram panel.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> MagazineSegments;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> StanceIconPanel;

private:
	float MessageRemainingSeconds = 0.0f;
	float PollTimerSeconds = 0.0f;
	float HitmarkerRemainingSeconds = 0.0f;
	EBVHudMode LastAppliedHudMode = EBVHudMode::Full;
	bool bHudModeInitialized = false;
	float SmoothedFps = 0.0f;
	float FpsTextTimerSeconds = 0.0f;
	TWeakObjectPtr<UBVWeaponComponent> BoundWeaponComponent;
	EBVWeaponState LastShownWeaponState = EBVWeaponState::Unequipped;
	EBVGait LastGait = EBVGait::Walk;
	int32 LastMagazineLoaded = -1;
	int32 LastMagazineCapacity = -1;

	UTextBlock* ResolveAmmoText() const;
	UTextBlock* ResolveWeaponNameText() const;
	UTextBlock* ResolvePromptText() const;
	UTextBlock* ResolveMessageText() const;
	UTextBlock* ResolveObjectiveText() const;
	UTextBlock* ResolveBodyStateText() const;
	UProgressBar* ResolveProgressBar() const;

	void BuildFallbackLayoutIfNeeded();
	void BuildCrosshairAndHitmarker(UCanvasPanel* Canvas);
	void PollPawnState(float DeltaSeconds);
	void RefreshWeaponHud();
	void BindWeaponComponent(UBVWeaponComponent* WeaponComponent);
	void ApplyHudMode(EBVHudMode Mode);
	void UpdateCrosshair(float SpreadDegrees);
	void ShowHitmarker();
	void HandleHitConfirmed(FVector Location);
	void HandleHitConfirmedSound(FVector Location);
	void RefreshMagazineSegments();
	void UpdateStanceIcon();
	void SetTextOnBlock(UTextBlock* Block, const FText& Text) const;
	void SetBlockVisibility(UTextBlock* Block, bool bVisible) const;
};
