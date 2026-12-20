#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BVCharacterConditionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVStaminaChanged, float, Stamina01);

/**
 * Abstract physical condition that is NOT injury: stamina/fatigue.
 * Updated explicitly by the movement code (no per-frame tick). Exhaustion is
 * a latch: once stamina hits zero the character is exhausted until stamina
 * recovers above the re-enable threshold, which prevents sprint flicker.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVCharacterConditionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVCharacterConditionComponent();

	UFUNCTION(BlueprintCallable, Category = "BV|Condition")
	void UpdateStamina(float DeltaSeconds, bool bSprintingAndMoving);

	UFUNCTION(BlueprintCallable, Category = "BV|Condition")
	float GetStamina01() const { return StaminaEnergy / MaxStaminaEnergy; }

	UFUNCTION(BlueprintCallable, Category = "BV|Condition")
	bool IsExhausted() const { return bExhausted; }

	/** 1.0 = fresh, lower when exhausted. Multiplied into sprint speed. */
	UFUNCTION(BlueprintCallable, Category = "BV|Condition")
	float GetStaminaSpeedFactor() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Condition")
	void ResetCondition();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Condition")
	float MaxStaminaEnergy = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Condition")
	float SprintDrainPerSecond = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Condition")
	float RecoveryPerSecond = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Condition")
	float ExhaustedSpeedFactor = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Condition")
	float RecoverThreshold01 = 0.25f;

	UPROPERTY(BlueprintAssignable, Category = "BV|Condition|Events")
	FOnBVStaminaChanged OnStaminaChanged;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Condition")
	float StaminaEnergy = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Condition")
	bool bExhausted = false;
};
