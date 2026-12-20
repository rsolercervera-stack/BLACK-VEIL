#include "Animation/BVCharacterAnimInstance.h"
#include "Camera/BVCameraComponent.h"
#include "Characters/BVCharacterBase.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVCharacterConditionComponent.h"
#include "Physics/BVPhysicalReactionComponent.h"
#include "Movement/BVMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"

void UBVCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwnerCharacter = Cast<ABVCharacterBase>(TryGetPawnOwner());
	if (OwnerCharacter.IsValid())
	{
		DamageComponent = OwnerCharacter->GetDamageComponent();
		if (UBVPhysicalReactionComponent* Reaction = OwnerCharacter->GetPhysicalReactionComponent())
		{
			Reaction->OnHitFlinch.AddDynamic(this, &UBVCharacterAnimInstance::HandleHitFlinch);
		}
	}
}

float UBVCharacterAnimInstance::SeverityOfState(EBVRegionState State) const
{
	switch (State)
	{
	case EBVRegionState::Affected: return 0.25f;
	case EBVRegionState::ReducedFunction: return 0.6f;
	case EBVRegionState::Incapacitated:
	case EBVRegionState::Unavailable: return 1.0f;
	default: return 0.0f;
	}
}

float UBVCharacterAnimInstance::MaxSeverity(EBVBodyRegion A, EBVBodyRegion B, EBVBodyRegion C) const
{
	if (!DamageComponent.IsValid())
	{
		return 0.0f;
	}
	return FMath::Max(
		SeverityOfState(DamageComponent->GetRegionState(A)),
		FMath::Max(SeverityOfState(DamageComponent->GetRegionState(B)), SeverityOfState(DamageComponent->GetRegionState(C))));
}

void UBVCharacterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	ABVCharacterBase* Owner = OwnerCharacter.Get();
	if (!Owner)
	{
		OwnerCharacter = Cast<ABVCharacterBase>(TryGetPawnOwner());
		Owner = OwnerCharacter.Get();
		if (!Owner)
		{
			return;
		}
		DamageComponent = Owner->GetDamageComponent();
	}

	const FVector Velocity = Owner->GetVelocity();
	Speed = Velocity.Size2D();

	UCharacterMovementComponent* Movement = Owner->GetCharacterMovement();
	bIsCrouching = Movement && Movement->IsCrouching();
	bIsInAir = Movement && Movement->IsFalling();

	if (UBVMovementComponent* BvMovement = Cast<UBVMovementComponent>(Movement))
	{
		bIsSprinting = BvMovement->IsSprintingEffective();
		bIsProne = BvMovement->IsProne();
		const UBVCameraComponent* BVCamera = Owner->FindComponentByClass<UBVCameraComponent>();
		LeanAngleDegrees = BVCamera ? BVCamera->GetCurrentLeanDegrees() : 0.0f;
	}

	if (AController* Controller = Owner->GetController())
	{
		AimPitchDegrees = Controller->GetControlRotation().Pitch;
	}

	const FRotator ActorRotation = Owner->GetActorRotation();
	DirectionDegrees = FMath::FindDeltaAngleDegrees(ActorRotation.Yaw, Velocity.Rotation().Yaw);

	if (UBVLocalizedDamageComponent* Damage = DamageComponent.Get())
	{
		BodyGlobalState = Damage->GetGlobalState();
		MobilityFactor = Damage->GetMobilityFactor();
		LeftLegSeverity = MaxSeverity(EBVBodyRegion::ThighLeft, EBVBodyRegion::LowerLegLeft, EBVBodyRegion::FootLeft);
		RightLegSeverity = MaxSeverity(EBVBodyRegion::ThighRight, EBVBodyRegion::LowerLegRight, EBVBodyRegion::FootRight);
		LeftArmSeverity = MaxSeverity(EBVBodyRegion::UpperArmLeft, EBVBodyRegion::ForearmLeft, EBVBodyRegion::HandLeft);
		RightArmSeverity = MaxSeverity(EBVBodyRegion::UpperArmRight, EBVBodyRegion::ForearmRight, EBVBodyRegion::HandRight);
		TorsoSeverity = MaxSeverity(EBVBodyRegion::TorsoUpper, EBVBodyRegion::TorsoLower, EBVBodyRegion::Pelvis);
	}

	if (UBVCharacterConditionComponent* Condition = Owner->GetConditionComponent())
	{
		Stamina01 = Condition->GetStamina01();
	}

	if (UBVPhysicalReactionComponent* Reaction = Owner->GetPhysicalReactionComponent())
	{
		PhysicsState = Reaction->GetReactionState();
	}
}

void UBVCharacterAnimInstance::HandleHitFlinch(EBVBodyRegion Region, float Intensity)
{
	if (Intensity <= 0.05f)
	{
		return;
	}
	switch (Region)
	{
	case EBVBodyRegion::ShoulderLeft:
	case EBVBodyRegion::UpperArmLeft:
	case EBVBodyRegion::ForearmLeft:
	case EBVBodyRegion::HandLeft: bFlinchLeftArm = true; break;
	case EBVBodyRegion::ShoulderRight:
	case EBVBodyRegion::UpperArmRight:
	case EBVBodyRegion::ForearmRight:
	case EBVBodyRegion::HandRight: bFlinchRightArm = true; break;
	case EBVBodyRegion::ThighLeft:
	case EBVBodyRegion::KneeLeft:
	case EBVBodyRegion::LowerLegLeft:
	case EBVBodyRegion::FootLeft: bFlinchLeftLeg = true; break;
	case EBVBodyRegion::ThighRight:
	case EBVBodyRegion::KneeRight:
	case EBVBodyRegion::LowerLegRight:
	case EBVBodyRegion::FootRight: bFlinchRightLeg = true; break;
	case EBVBodyRegion::Head:
	case EBVBodyRegion::Neck:
	case EBVBodyRegion::TorsoUpper:
	case EBVBodyRegion::TorsoLower:
	case EBVBodyRegion::Pelvis: bFlinchTorso = true; break;
	default: break;
	}
}

void UBVCharacterAnimInstance::ConsumeFlinchTriggers()
{
	bFlinchLeftArm = false;
	bFlinchRightArm = false;
	bFlinchLeftLeg = false;
	bFlinchRightLeg = false;
	bFlinchTorso = false;
}
