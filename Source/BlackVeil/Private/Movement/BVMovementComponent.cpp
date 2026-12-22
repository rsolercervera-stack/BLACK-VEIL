#include "Movement/BVMovementComponent.h"
#include "Core/BVLog.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVCharacterConditionComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"

UBVMovementComponent::UBVMovementComponent()
{
	// Root-cause fix (Phase 012): ACharacter::Crouch refuses unless the
	// movement component allows it. BVCharacterBase installs this class as
	// the default subobject class, so every BV character inherits this.
	NavAgentProps.bCanCrouch = true;
	SetCrouchedHalfHeight(55.0f);
	MaxWalkSpeed = 560.0f;
	MaxWalkSpeedCrouched = 140.0f;
	MaxFlySpeed = 600.0f;
	JumpZVelocity = 380.0f;
	AirControl = 0.25f;
	GroundFriction = 8.0f;
	BrakingFrictionFactor = 1.0f;
	BrakingDecelerationWalking = 1400.0f;
}

void UBVMovementComponent::InitializeComponent()
{
	Super::InitializeComponent();
	if (ACharacter* OwnerChar = GetOwnerCharacter())
	{
		if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
		{
			StoredStandingCapsuleHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
		}
		StoredCrouchedHalfHeight = GetCrouchedHalfHeight();
	}
}

ACharacter* UBVMovementComponent::GetOwnerCharacter() const
{
	return Cast<ACharacter>(GetOwner());
}

float UBVMovementComponent::GetMobilityFactor() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return 1.0f;
	}
	if (const UBVLocalizedDamageComponent* Damage = Owner->FindComponentByClass<UBVLocalizedDamageComponent>())
	{
		return FMath::Clamp(Damage->GetMobilityFactor(), 0.0f, 1.0f);
	}
	return 1.0f;
}

float UBVMovementComponent::GetStaminaSpeedFactor() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return 1.0f;
	}
	if (const UBVCharacterConditionComponent* Condition = Owner->FindComponentByClass<UBVCharacterConditionComponent>())
	{
		return Condition->GetStaminaSpeedFactor();
	}
	return 1.0f;
}

bool UBVMovementComponent::IsSprintingEffective() const
{
	if (!bWantsSprint || IsCrouching() || bProne)
	{
		return false;
	}
	if (Velocity.Size2D() < 10.0f)
	{
		return false;
	}
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	const float ForwardDot = FVector::DotProduct(Owner->GetActorForwardVector(), Velocity.GetSafeNormal2D());
	if (ForwardDot < 0.30f)
	{
		return false;
	}
	if (const UBVCharacterConditionComponent* Condition = Owner->FindComponentByClass<UBVCharacterConditionComponent>())
	{
		if (Condition->IsExhausted())
		{
			return false;
		}
	}
	return true;
}

float UBVMovementComponent::GetMaxSpeed() const
{
	float Speed = WalkSpeed;
	if (bProne && IsCrouching())
	{
		Speed = ProneSpeed;
	}
	else if (IsCrouching())
	{
		Speed = CrouchSpeed;
	}
	else if (IsSprintingEffective())
	{
		Speed = SprintSpeed * GetStaminaSpeedFactor();
	}

	if (bWantsAim && !bProne && !IsSprintingEffective())
	{
		Speed *= AimSpeedFactor;
	}

	Speed *= GetMobilityFactor();
	Speed *= WeaponMoveSpeedMultiplier; // U2: weapon handling weight
	return FMath::Max(0.0f, Speed);
}

bool UBVMovementComponent::HasHeadroomToStand() const
{
	ACharacter* OwnerChar = GetOwnerCharacter();
	UWorld* World = GetWorld();
	if (!OwnerChar || !World)
	{
		return false;
	}
	const UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent();
	if (!Capsule)
	{
		return false;
	}

	const FVector Location = OwnerChar->GetActorLocation();
	const float CurrentHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float NeededTop = StoredStandingCapsuleHalfHeight + 4.0f;
	if (NeededTop <= CurrentHalfHeight)
	{
		return true;
	}

	const FVector Start = Location + FVector(0.0, 0.0, CurrentHalfHeight);
	const FVector End = Location + FVector(0.0, 0.0, NeededTop);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVStandUp), false);
	Params.AddIgnoredActor(OwnerChar);
	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
}

bool UBVMovementComponent::CanStandUp() const
{
	return HasHeadroomToStand();
}

bool UBVMovementComponent::TryEnterProne()
{
	ACharacter* OwnerChar = GetOwnerCharacter();
	if (!OwnerChar || IsFalling())
	{
		return false;
	}
	if (bProne)
	{
		return true;
	}
	// Capsule half height must never drop below the effective radius:
	// clamp prone height to radius + margin so collision stays valid.
	float EffectiveProneHalfHeight = ProneCapsuleHalfHeight;
	if (const UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
	{
		EffectiveProneHalfHeight = FMath::Max(EffectiveProneHalfHeight, Capsule->GetUnscaledCapsuleRadius() + 4.0f);
	}
	SetCrouchedHalfHeight(EffectiveProneHalfHeight);
	OwnerChar->Crouch(false);
	bProne = true;
	UE_LOG(LogBlackVeil, Verbose, TEXT("BV prone entered on %s"), *OwnerChar->GetName());
	return true;
}

bool UBVMovementComponent::TryExitProne()
{
	ACharacter* OwnerChar = GetOwnerCharacter();
	if (!OwnerChar || !bProne)
	{
		return true;
	}
	if (!HasHeadroomToStand())
	{
		UE_LOG(LogBlackVeil, Log, TEXT("BV prone exit blocked: no headroom on %s"), *OwnerChar->GetName());
		return false;
	}
	SetCrouchedHalfHeight(StoredCrouchedHalfHeight);
	OwnerChar->UnCrouch(false);
	bProne = false;
	return true;
}

bool UBVMovementComponent::ToggleProne()
{
	return bProne ? TryExitProne() : TryEnterProne();
}

EBVGait UBVMovementComponent::GetCurrentGait() const
{
	if (bProne)
	{
		return EBVGait::Prone;
	}
	if (IsCrouching())
	{
		return EBVGait::Crouch;
	}
	if (bWantsAim)
	{
		return EBVGait::ADSWalk;
	}
	if (IsSprintingEffective())
	{
		return EBVGait::Sprint;
	}
	return EBVGait::Walk;
}
