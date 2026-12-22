#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Core/BVTypes.h"
#include "BVMovementComponent.generated.h"

/**
 * Character movement extension: gait speeds (walk/sprint/crouch/prone/ADS),
 * stamina gating, injury mobility factor and a safe prone implementation on
 * top of the native crouch system. Standing up is always headroom-checked.
 * Frame-rate independent: speeds are velocities, not per-frame increments.
 */
UCLASS(ClassGroup = (BlackVeil), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UBVMovementComponent();

	virtual void InitializeComponent() override;
	virtual float GetMaxSpeed() const override;

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	void SetWantsSprint(bool bNewWantsSprint) { bWantsSprint = bNewWantsSprint; }

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	void SetWantsAim(bool bNewWantsAim) { bWantsAim = bNewWantsAim; }

	// U2: driven by the weapon component from JSON handling/ads numbers
	// (handling.moveSpeedMultiplier, ads.moveSpeedMultiplier, attachments).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Movement|Weapon")
	float WeaponMoveSpeedMultiplier = 1.0f;

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	void SetWeaponMoveSpeedMultiplier(float NewMultiplier)
	{
		WeaponMoveSpeedMultiplier = FMath::Clamp(NewMultiplier, 0.05f, 2.0f);
	}

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool IsSprintingEffective() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool IsProne() const { return bProne; }

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool TryEnterProne();

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool TryExitProne();

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool ToggleProne();

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	bool CanStandUp() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Movement")
	EBVGait GetCurrentGait() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Speeds")
	float WalkSpeed = 280.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Speeds")
	float SprintSpeed = 520.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Speeds")
	float CrouchSpeed = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Speeds")
	float ProneSpeed = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Speeds")
	float AimSpeedFactor = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Movement|Prone")
	float ProneCapsuleHalfHeight = 46.0f; // clamped at runtime to >= capsule radius + 4

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Movement")
	bool bWantsSprint = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Movement")
	bool bWantsAim = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Movement")
	bool bProne = false;

protected:
	float StoredStandingCapsuleHalfHeight = 88.0f;
	float StoredCrouchedHalfHeight = 55.0f;

private:
	float GetMobilityFactor() const;
	float GetStaminaSpeedFactor() const;
	bool HasHeadroomToStand() const;
	ACharacter* GetOwnerCharacter() const;
};
