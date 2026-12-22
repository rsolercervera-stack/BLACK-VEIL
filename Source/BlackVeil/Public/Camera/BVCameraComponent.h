#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "BVCameraComponent.generated.h"

/**
 * First-person camera: control-rotation pitch applied manually, procedural
 * head-bob / breathing / landing dip / lean roll / hit shake, ADS FOV.
 *
 * bUsePawnControlRotation is disabled in this component on purpose: the FPS
 * pitch is applied here so lean-roll and bob-pitch compose deterministically
 * instead of fighting the engine's control-rotation update.
 * Every effect can be disabled from settings (accessibility / motion sickness).
 */
UCLASS(ClassGroup = (BlackVeil), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	UBVCameraComponent();

	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	void SetIsAiming(bool bNewAiming) { bIsAiming = bNewAiming; }

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	bool IsAiming() const { return bIsAiming; } // HOTFIX 023D

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	void SetLeanInput(float LeanInput01); // -1 (left) .. 1 (right)

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	void AddHitReaction(float Strength01);

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	void AddLandingImpulse(float ImpactSpeed);

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	float GetCurrentLeanDegrees() const { return CurrentLeanDegrees; }

	UFUNCTION(BlueprintCallable, Category = "BV|Camera")
	void SetEffectsEnabled(bool bHeadBob, bool bShake);
 
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera")
	float BaseFieldOfView = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera")
	float AimFieldOfView = 75.0f; // HOTFIX 023A: tactical ADS magnification from 90 base

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera")
	float FovTransitionSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	bool bEnableHeadBob = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	float HeadBobAmplitude = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	bool bEnableBreathing = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	bool bEnableCameraShake = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	float MaxLeanDegrees = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Camera|Effects")
	bool bEnableLean = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Camera")
	bool bIsAiming = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Camera")
	float CurrentLeanDegrees = 0.0f;

private:
	FVector BaseRelativeLocation = FVector::ZeroVector;
	bool bBaseLocationCaptured = false;

	float BobPhase = 0.0f;
	float BreathingTime = 0.0f;
	float LandingOffset = 0.0f;
	float LandingVelocity = 0.0f;
	float LeanTargetDegrees = 0.0f;
	float ShakeAmplitude = 0.0f;
	float ShakeTimeSeconds = 0.0f;
	bool bWasFalling = false;
	float PreviousVerticalVelocity = 0.0f;

	void ApplyCameraSpring(float DeltaTime);
};
