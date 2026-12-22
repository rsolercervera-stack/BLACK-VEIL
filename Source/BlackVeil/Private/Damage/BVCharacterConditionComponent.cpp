#include "Damage/BVCharacterConditionComponent.h"

UBVCharacterConditionComponent::UBVCharacterConditionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBVCharacterConditionComponent::UpdateStamina(float DeltaSeconds, bool bSprintingAndMoving)
{
	if (DeltaSeconds <= 0.0f || MaxStaminaEnergy <= 0.0f)
	{
		return;
	}

	const float Old01 = GetStamina01();
	if (bSprintingAndMoving && !bExhausted)
	{
		StaminaEnergy = FMath::Max(0.0f, StaminaEnergy - SprintDrainPerSecond * DeltaSeconds);
		if (StaminaEnergy <= 0.0f)
		{
			bExhausted = true;
		}
	}
	else
	{
		StaminaEnergy = FMath::Min(MaxStaminaEnergy, StaminaEnergy + RecoveryPerSecond * DeltaSeconds);
		if (bExhausted && GetStamina01() >= RecoverThreshold01)
		{
			bExhausted = false;
		}
	}

	const float New01 = GetStamina01();
	if (!FMath::IsNearlyEqual(Old01, New01, 0.001f))
	{
		OnStaminaChanged.Broadcast(New01);
	}
}

float UBVCharacterConditionComponent::GetStaminaSpeedFactor() const
{
	return bExhausted ? ExhaustedSpeedFactor : 1.0f;
}

void UBVCharacterConditionComponent::ResetCondition()
{
	StaminaEnergy = MaxStaminaEnergy;
	bExhausted = false;
	OnStaminaChanged.Broadcast(1.0f);
}
