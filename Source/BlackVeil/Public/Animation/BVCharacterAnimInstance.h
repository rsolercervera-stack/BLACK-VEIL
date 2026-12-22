#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Damage/BVBodyTypes.h"
#include "Physics/BVPhysicalReactionComponent.h"
#include "BVCharacterAnimInstance.generated.h"

class ABVCharacterBase;
class UBVLocalizedDamageComponent;

/**
 * Data bridge between gameplay state and an Animation Blueprint.
 * Animation Blueprints (assets) are created in the editor; this class is the
 * code contract they bind to. If a character has no AnimBP, this instance is
 * never created and the character still simulates/logics correctly.
 */
UCLASS(BlueprintType, Blueprintable, Transient)
class BLACKVEIL_API UBVCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Animation")
	void ConsumeFlinchTriggers();

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float Speed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float DirectionDegrees = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bIsCrouching = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bIsProne = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bIsInAir = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bIsSprinting = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float LeanAngleDegrees = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float AimPitchDegrees = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float MobilityFactor = 1.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float Stamina01 = 1.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	EBVBodyGlobalState BodyGlobalState = EBVBodyGlobalState::Normal;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	EBVPhysicsReactionState PhysicsState = EBVPhysicsReactionState::Animated;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float LeftLegSeverity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float RightLegSeverity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float LeftArmSeverity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float RightArmSeverity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	float TorsoSeverity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bFlinchLeftArm = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bFlinchRightArm = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bFlinchLeftLeg = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bFlinchRightLeg = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "BV|Animation")
	bool bFlinchTorso = false;

private:
	TWeakObjectPtr<ABVCharacterBase> OwnerCharacter;
	TWeakObjectPtr<UBVLocalizedDamageComponent> DamageComponent;

	UFUNCTION()
	void HandleHitFlinch(EBVBodyRegion Region, float Intensity);

	float SeverityOfState(EBVRegionState State) const;
	float MaxSeverity(EBVBodyRegion A, EBVBodyRegion B, EBVBodyRegion C) const;
};
