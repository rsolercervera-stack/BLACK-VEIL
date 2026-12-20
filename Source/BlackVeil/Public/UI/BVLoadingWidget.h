#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BVLoadingWidget.generated.h"

class UTextBlock;

/**
 * Indeterminate loading screen shown while the game travels to another map.
 * It never fakes a percentage: it only cycles an activity indicator next to
 * the (real) destination name supplied by the game instance.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVLoadingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "BV|UI")
	void SetLoadingTitle(const FString& Title);

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedTitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CreatedSubtitleText;

	FString TitleBase = TEXT("CARGANDO...");
	float DotTimerSeconds = 0.0f;
	int32 DotCount = 0;

	void BuildLayoutIfNeeded();
};
