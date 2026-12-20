#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/BVTypes.h"
#include "BVHUDWidget.generated.h"

class UTextBlock;
class UProgressBar;

/**
 * Prototype HUD. Builds its own widget tree in C++ when no Blueprint layout
 * is assigned, so the lab is readable with zero art assets. If a BP_HUD
 * subclass binds the optional widgets, those are used instead.
 * There is intentionally no central health bar: body state is abstract text.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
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
	TObjectPtr<UProgressBar> CreatedInteractionProgressBar;

private:
	float MessageRemainingSeconds = 0.0f;
	float PollTimerSeconds = 0.0f;
	EBVHudMode LastAppliedHudMode = EBVHudMode::Full;
	bool bHudModeInitialized = false;

	UTextBlock* ResolveAmmoText() const;
	UTextBlock* ResolveWeaponNameText() const;
	UTextBlock* ResolvePromptText() const;
	UTextBlock* ResolveMessageText() const;
	UTextBlock* ResolveObjectiveText() const;
	UTextBlock* ResolveBodyStateText() const;
	UProgressBar* ResolveProgressBar() const;

	void BuildFallbackLayoutIfNeeded();
	void PollPawnState(float DeltaSeconds);
	void ApplyHudMode(EBVHudMode Mode);
	void SetTextOnBlock(UTextBlock* Block, const FText& Text) const;
	void SetBlockVisibility(UTextBlock* Block, bool bVisible) const;
};
