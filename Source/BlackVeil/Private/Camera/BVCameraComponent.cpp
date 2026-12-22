#include "Camera/BVCameraComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

UBVCameraComponent::UBVCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Manual FPS pitch composition (see class comment).
	bUsePawnControlRotation = false;
	FieldOfView = BaseFieldOfView;
}

void UBVCameraComponent::SetLeanInput(float LeanInput01)
{
	const float Clamped = FMath::Clamp(LeanInput01, -1.0f, 1.0f);
	LeanTargetDegrees = bEnableLean ? (-Clamped * MaxLeanDegrees) : 0.0f;
	if (!bEnableLean)
	{
		LeanTargetDegrees = 0.0f;
	}
}

void UBVCameraComponent::SetEffectsEnabled(bool bHeadBob, bool bShake)
{
	bEnableHeadBob = bHeadBob;
	bEnableCameraShake = bShake;
	if (!bShake)
	{
		ShakeAmplitude = 0.0f;
		ShakeTimeSeconds = 0.0f;
	}
}

void UBVCameraComponent::AddHitReaction(float Strength01)
{
	if (!bEnableCameraShake)
	{
		return;
	}
	const float Strength = FMath::Clamp(Strength01, 0.0f, 1.0f);
	ShakeAmplitude = FMath::Max(ShakeAmplitude, Strength * 2.5f);
	ShakeTimeSeconds = FMath::Max(ShakeTimeSeconds, 0.22f);
}

void UBVCameraComponent::AddLandingImpulse(float ImpactSpeed)
{
	const float Normalized = FMath::Clamp(ImpactSpeed / 900.0f, 0.0f, 1.0f);
	LandingVelocity -= Normalized * 22.0f;
}

void UBVCameraComponent::ApplyCameraSpring(float DeltaTime)
{
	// Damped spring for the landing dip. Stable for the frame times we target.
	const float Stiffness = 90.0f;
	const float Damping = 12.0f;
	LandingVelocity += (-LandingOffset * Stiffness - LandingVelocity * Damping) * DeltaTime;
	LandingOffset += LandingVelocity * DeltaTime;
	LandingOffset = FMath::Clamp(LandingOffset, -14.0f, 14.0f);
}

void UBVCameraComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->GetController())
	{
		return;
	}
	APlayerController* PlayerController = Cast<APlayerController>(OwnerPawn->GetController());
	if (!PlayerController)
	{
		return; // FPS camera belongs to the local player only.
	}

	if (!bBaseLocationCaptured)
	{
		BaseRelativeLocation = GetRelativeLocation();
		bBaseLocationCaptured = true;
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(OwnerPawn);
	const FVector Velocity = OwnerCharacter ? OwnerCharacter->GetVelocity() : OwnerPawn->GetVelocity();
	const float Speed2D = Velocity.Size2D();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	const bool bFalling = Movement && Movement->IsFalling();

	if (bWasFalling && !bFalling && PreviousVerticalVelocity < -250.0f)
	{
		AddLandingImpulse(-PreviousVerticalVelocity);
	}
	bWasFalling = bFalling;
	PreviousVerticalVelocity = Velocity.Z;

	// FOV (ADS transition).
	const float EffectiveAimFov = (AimFovOverride > 0.0f) ? AimFovOverride : AimFieldOfView;
	const float EffectiveTransition = (AimTransitionOverride > 0.0f) ? AimTransitionOverride : FovTransitionSpeed;
	const float TargetFov = bIsAiming ? EffectiveAimFov : BaseFieldOfView;
	const float NewFov = FMath::FInterpTo(FieldOfView, TargetFov, DeltaTime, FMath::Max(0.1f, EffectiveTransition));
	FieldOfView = NewFov;

	// Head bob + breathing (procedural, frame-rate independent distance based).
	float BobZ = 0.0f;
	float BobPitch = 0.0f;
	const bool bGrounded = Movement && Movement->IsMovingOnGround();
	if (bEnableHeadBob && bGrounded && Speed2D > 15.0f)
	{
		BobPhase += DeltaTime * Speed2D * 0.085f;
		const float SpeedFactor = FMath::Clamp(Speed2D / 300.0f, 0.25f, 1.6f);
		BobZ = FMath::Sin(BobPhase * 2.0f) * HeadBobAmplitude * SpeedFactor;
		BobPitch = FMath::Sin(BobPhase) * 0.35f * SpeedFactor;
	}

	float BreathZ = 0.0f;
	if (bEnableBreathing && Speed2D < 40.0f)
	{
		BreathingTime += DeltaTime;
		BreathZ = FMath::Sin(BreathingTime * 1.35f) * 0.45f;
	}

	ApplyCameraSpring(DeltaTime);

	// Lean.
	CurrentLeanDegrees = FMath::FInterpTo(CurrentLeanDegrees, LeanTargetDegrees, DeltaTime, 8.0f);

	// Hit shake (deterministic sine blend, decays fast).
	float ShakePitch = 0.0f;
	float ShakeYaw = 0.0f;
	float ShakeRoll = 0.0f;
	if (ShakeTimeSeconds > 0.0f && bEnableCameraShake)
	{
		ShakeTimeSeconds = FMath::Max(0.0f, ShakeTimeSeconds - DeltaTime);
		const float t = ShakeTimeSeconds * 55.0f;
		const float Fade = FMath::Clamp(ShakeTimeSeconds / 0.22f, 0.0f, 1.0f);
		ShakePitch = FMath::Sin(t) * ShakeAmplitude * Fade;
		ShakeYaw = FMath::Sin(t * 1.3f + 1.7f) * ShakeAmplitude * 0.7f * Fade;
		ShakeRoll = FMath::Sin(t * 0.8f + 0.6f) * ShakeAmplitude * 0.5f * Fade;
		if (ShakeTimeSeconds <= 0.0f)
		{
			ShakeAmplitude = 0.0f;
		}
	}

	SetRelativeLocation(BaseRelativeLocation + FVector(0.0, 0.0, BobZ + BreathZ + LandingOffset));

	const float ControlPitch = PlayerController->GetControlRotation().Pitch;
	const FRotator CameraRotation(
		ControlPitch + BobPitch + ShakePitch,
		ShakeYaw,
		CurrentLeanDegrees + ShakeRoll);
	SetRelativeRotation(CameraRotation);
}

void UBVCameraComponent::SetAimOverrides(float InAimFieldOfView, float InTransitionSpeed)
{
	AimFovOverride = InAimFieldOfView;
	AimTransitionOverride = InTransitionSpeed;
}

void UBVCameraComponent::ClearAimOverrides()
{
	AimFovOverride = -1.0f;
	AimTransitionOverride = -1.0f;
}
