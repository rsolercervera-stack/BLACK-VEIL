#include "Physics/BVPhysicalReactionComponent.h"
#include "Core/BVLog.h"
#include "Characters/BVCharacterBase.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVRegionProfile.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace
{
	int32 GActiveFullRagdollCount = 0;
}

UBVPhysicalReactionComponent::UBVPhysicalReactionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UBVPhysicalReactionComponent::BeginPlay()
{
	Super::BeginPlay();
	ResolveMesh();
	SetComponentTickEnabled(false);
}

void UBVPhysicalReactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PartialPhysicsTimerHandle);
		World->GetTimerManager().ClearTimer(StumbleTimerHandle);
	}
	ReleaseGlobalRagdollBudget();
	Super::EndPlay(EndPlayReason);
}

void UBVPhysicalReactionComponent::ResolveMesh()
{
	OwnerCharacter = Cast<ABVCharacterBase>(GetOwner());
	if (OwnerCharacter.IsValid())
	{
		MeshComponent = OwnerCharacter->GetMesh();
	}
	else if (ACharacter* Char = Cast<ACharacter>(GetOwner()))
	{
		MeshComponent = Char->GetMesh();
	}

	if (MeshComponent.IsValid())
	{
		const FName Root = GetRootBone();
		bHasValidPhysicsBody = Root.IsNone() ? false : (MeshComponent->GetBodyInstance(Root) != nullptr);
		if (!bHasValidPhysicsBody)
		{
			UE_LOG(LogBVPhysics, Verbose, TEXT("BV physics: %s has a skeletal mesh but no valid physics body (root bone '%s' / physics asset missing). Capsule reactions only until a skeleton with PhysicsAsset is assigned."),
				*GetName(), *Root.ToString());
		}
	}
	else
	{
		bHasValidPhysicsBody = false;
	}
}

FName UBVPhysicalReactionComponent::GetRootBone(FBVHitInfo* OutInfo) const
{
	(void)OutInfo;
	if (ABVCharacterBase* Owner = OwnerCharacter.Get())
	{
		if (UBVLocalizedDamageComponent* Damage = Owner->GetDamageComponent())
		{
			if (Damage->RegionProfile)
			{
				return Damage->RegionProfile->RootBoneName;
			}
		}
	}
	return TEXT("pelvis");
}

void UBVPhysicalReactionComponent::SetReactionState(EBVPhysicsReactionState NewState)
{
	if (ReactionState == NewState)
	{
		return;
	}
	ReactionState = NewState;
	OnPhysicsStateChanged.Broadcast(NewState);
	const bool bShouldTick = (NewState == EBVPhysicsReactionState::FullRagdoll || NewState == EBVPhysicsReactionState::Grounded);
	SetComponentTickEnabled(bShouldTick);
}

void UBVPhysicalReactionComponent::ApplyClampedImpulse(const FVector& DesiredImpulse, const FVector& Location, FName Bone)
{
	if (!MeshComponent.IsValid() || DesiredImpulse.IsNearlyZero())
	{
		return;
	}
	const FVector Clamped = DesiredImpulse.GetClampedToMaxSize(FMath::Max(1.0f, MaxImpulseMagnitude));
	MeshComponent->AddImpulseAtLocation(Clamped, Location, Bone);
}

void UBVPhysicalReactionComponent::ReactToHit(const FBVHitInfo& HitInfo, EBVRegionState ResultingRegionState, EBVBodyGlobalState ResultingGlobalState)
{
	ResolveMesh();
	OnHitFlinch.Broadcast(HitInfo.Region, HitInfo.Intensity);

	const bool bMajorOutcome =
		ResultingRegionState == EBVRegionState::Incapacitated
		|| ResultingGlobalState == EBVBodyGlobalState::Incapacitated
		|| ResultingGlobalState == EBVBodyGlobalState::Unconscious
		|| ResultingGlobalState == EBVBodyGlobalState::Dead;

	// Phase 1 (fallback / no skeleton): a clamped stumble only. The capsule
	// character stays synchronised; it never pretends to be skeletal ragdoll.
	if (!bHasValidPhysicsBody)
	{
		if (bMajorOutcome && OwnerCharacter.IsValid())
		{
			// CharacterBase reacts to the damage component state (input/movement gating).
			SetReactionState(EBVPhysicsReactionState::Incapacitated);
			UE_LOG(LogBVPhysics, Log, TEXT("BV physics fallback (no physics body) on %s: incapacitated without mesh."),
				*OwnerCharacter->GetName());
		}
		else if (HitInfo.Intensity >= 0.45f && OwnerCharacter.IsValid())
		{
			const FVector Horizontal = FVector(HitInfo.HitDirection.X, HitInfo.HitDirection.Y, 0.0).GetSafeNormal();
			const FVector Stumble = Horizontal * 160.0f + FVector::UpVector * 70.0f;
			OwnerCharacter->LaunchCharacter(Stumble, false, false);
			SetReactionState(EBVPhysicsReactionState::Stumbling);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(StumbleTimerHandle);
				World->GetTimerManager().SetTimer(StumbleTimerHandle, this, &UBVPhysicalReactionComponent::FinishStumble, 0.45f, false);
			}
		}
		return;
	}

	// HOTFIX 023B: leg hits collapse the lower body (partial physics below
	// the hit bone + mobility loss from the damage component) instead of an
	// instant full ragdoll, unless the whole-body state is already major.
	const bool bIsLegRegion =
		HitInfo.Region == EBVBodyRegion::ThighLeft || HitInfo.Region == EBVBodyRegion::ThighRight
		|| HitInfo.Region == EBVBodyRegion::KneeLeft || HitInfo.Region == EBVBodyRegion::KneeRight
		|| HitInfo.Region == EBVBodyRegion::LowerLegLeft || HitInfo.Region == EBVBodyRegion::LowerLegRight
		|| HitInfo.Region == EBVBodyRegion::FootLeft || HitInfo.Region == EBVBodyRegion::FootRight;
	const bool bGlobalMajor = ResultingGlobalState == EBVBodyGlobalState::Incapacitated
		|| ResultingGlobalState == EBVBodyGlobalState::Unconscious
		|| ResultingGlobalState == EBVBodyGlobalState::Dead;
	if (bIsLegRegion && !bGlobalMajor && !HitInfo.BoneName.IsNone()
		&& ResultingRegionState >= EBVRegionState::ReducedFunction)
	{
		const bool bLegIncapacitated = ResultingRegionState == EBVRegionState::Incapacitated
			|| ResultingRegionState == EBVRegionState::Unavailable;
		EnterPartialPhysics(HitInfo.BoneName, bLegIncapacitated ? 2.5f : 1.4f);
		if (bLegIncapacitated && OwnerCharacter.IsValid())
		{
			const FVector Horizontal = FVector(HitInfo.HitDirection.X, HitInfo.HitDirection.Y, 0.0).GetSafeNormal();
			OwnerCharacter->LaunchCharacter(Horizontal * 60.0f + FVector::DownVector * 50.0f, false, false);
			SetReactionState(EBVPhysicsReactionState::Incapacitated);
		}
		UE_LOG(LogBVPhysics, Log, TEXT("BV leg collapse (partial physics) on %s bone=%s incapacitated=%s"),
			*GetOwner()->GetName(), *HitInfo.BoneName.ToString(), bLegIncapacitated ? TEXT("YES") : TEXT("NO"));
		return;
	}

	// Full ragdoll: major outcome, or an extreme hit in any profile.
	const float Threshold = (HitInfo.ReactionProfile == EBVRealismProfile::Realistic)
		? FMath::Min(FullRagdollIntensityThreshold, 0.75f)
		: FullRagdollIntensityThreshold;

	if (bMajorOutcome || HitInfo.Intensity >= Threshold)
	{
		const FVector Impulse = HitInfo.HitDirection * FMath::Clamp(HitInfo.Intensity * MaxImpulseMagnitude, 150.0f, MaxImpulseMagnitude);
		EnterFullRagdoll(Impulse, HitInfo.HitLocation, HitInfo.BoneName);
		return;
	}

	// Phase 2: partial physics for arm/shoulder regions only (limb below the hit bone).
	const bool bIsArmRegion =
		HitInfo.Region == EBVBodyRegion::ShoulderLeft || HitInfo.Region == EBVBodyRegion::ShoulderRight
		|| HitInfo.Region == EBVBodyRegion::UpperArmLeft || HitInfo.Region == EBVBodyRegion::UpperArmRight
		|| HitInfo.Region == EBVBodyRegion::ForearmLeft || HitInfo.Region == EBVBodyRegion::ForearmRight
		|| HitInfo.Region == EBVBodyRegion::HandLeft || HitInfo.Region == EBVBodyRegion::HandRight;

	if (bIsArmRegion && ResultingRegionState >= EBVRegionState::ReducedFunction && !HitInfo.BoneName.IsNone())
	{
		EnterPartialPhysics(HitInfo.BoneName, 1.2f);
		return;
	}

	// Localised stumble for legs/torso; otherwise the flinch broadcast above is enough.
	if (HitInfo.Intensity >= 0.45f && OwnerCharacter.IsValid())
	{
		const FVector Horizontal = FVector(HitInfo.HitDirection.X, HitInfo.HitDirection.Y, 0.0).GetSafeNormal();
		OwnerCharacter->LaunchCharacter(Horizontal * 140.0f + FVector::UpVector * 60.0f, false, false);
		SetReactionState(EBVPhysicsReactionState::Stumbling);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(StumbleTimerHandle);
			World->GetTimerManager().SetTimer(StumbleTimerHandle, this, &UBVPhysicalReactionComponent::FinishStumble, 0.45f, false);
		}
	}
	else
	{
		SetReactionState(EBVPhysicsReactionState::HitReaction);
	}
}

bool UBVPhysicalReactionComponent::EnterFullRagdoll(const FVector& Impulse, const FVector& HitLocation, FName HitBone)
{
	ResolveMesh();
	if (!MeshComponent.IsValid() || !bHasValidPhysicsBody)
	{
		UE_LOG(LogBVPhysics, Warning, TEXT("BV EnterFullRagdoll refused: no valid physics body on %s"), *GetOwner()->GetName());
		return false;
	}
	if (ReactionState == EBVPhysicsReactionState::FullRagdoll || ReactionState == EBVPhysicsReactionState::Grounded)
	{
		return true; // Never re-trigger ragdoll on a character that is already simulating.
	}
	if (GActiveFullRagdollCount >= FMath::Max(1, MaxSimultaneousFullRagdolls))
	{
		UE_LOG(LogBVPhysics, Warning, TEXT("BV ragdoll budget reached (%d); falling back to stumble."), GActiveFullRagdollCount);
		SetReactionState(EBVPhysicsReactionState::Stumbling);
		return false;
	}

	ABVCharacterBase* OwnerChar = OwnerCharacter.Get();
	if (!OwnerChar)
	{
		return false;
	}

	PreRagdollCapsuleLocation = OwnerChar->GetActorLocation();
	RagdollSeconds = 0.0f;
	SettleTimerSeconds = 0.0f;
	VelocityClampTimerSeconds = 0.0f;
	bCountedInGlobalRagdollBudget = true;
	++GActiveFullRagdollCount;

	if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (UCharacterMovementComponent* Movement = OwnerChar->GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_None);
		Movement->StopMovementImmediately();
	}

	MeshComponent->SetAllBodiesSimulatePhysics(true);
	MeshComponent->SetCollisionProfileName(TEXT("Ragdoll"));

	const FName BoneToImpulseAt = HitBone.IsNone() ? GetRootBone() : HitBone;
	const FVector ImpulseLocation = HitLocation.IsNearlyZero() ? MeshComponent->GetBoneLocation(BoneToImpulseAt) : HitLocation;
	ApplyClampedImpulse(Impulse, ImpulseLocation, BoneToImpulseAt);

	SetReactionState(EBVPhysicsReactionState::FullRagdoll);
	UE_LOG(LogBVPhysics, Log, TEXT("BV full ragdoll started on %s (active=%d)."), *OwnerChar->GetName(), GActiveFullRagdollCount);
	return true;
}

void UBVPhysicalReactionComponent::EnterPartialPhysics(FName BoneName, float DurationSeconds)
{
	ResolveMesh();
	if (!MeshComponent.IsValid() || !bHasValidPhysicsBody || BoneName.IsNone())
	{
		return;
	}
	if (MeshComponent->GetBodyInstance(BoneName) == nullptr)
	{
		return;
	}
	PartialPhysicsBone = BoneName;
	MeshComponent->SetAllBodiesBelowSimulatePhysics(BoneName, true, true);
	SetReactionState(EBVPhysicsReactionState::PartialPhysics);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PartialPhysicsTimerHandle);
		World->GetTimerManager().SetTimer(PartialPhysicsTimerHandle, this, &UBVPhysicalReactionComponent::FinishPartialPhysics, FMath::Max(0.05f, DurationSeconds), false);
	}
}

void UBVPhysicalReactionComponent::FinishPartialPhysics()
{
	if (MeshComponent.IsValid() && !PartialPhysicsBone.IsNone())
	{
		MeshComponent->SetAllBodiesBelowSimulatePhysics(PartialPhysicsBone, false, true);
	}
	PartialPhysicsBone = NAME_None;
	if (ReactionState == EBVPhysicsReactionState::PartialPhysics)
	{
		SetReactionState(EBVPhysicsReactionState::Animated);
	}
}

void UBVPhysicalReactionComponent::FinishStumble()
{
	if (ReactionState == EBVPhysicsReactionState::Stumbling)
	{
		SetReactionState(EBVPhysicsReactionState::Animated);
	}
}

bool UBVPhysicalReactionComponent::TraceGroundBelow(const FVector& FromLocation, FVector& OutGroundPoint) const
{
	OutGroundPoint = FromLocation;
	if (!OwnerCharacter.IsValid())
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector End = FromLocation - FVector(0.0, 0.0, 400.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVRagdollGround), false);
	Params.AddIgnoredActor(OwnerCharacter.Get());
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, FromLocation, End, ECC_Visibility, Params))
	{
		OutGroundPoint = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool UBVPhysicalReactionComponent::CheckHeadroomAt(const FVector& CapsuleLocation) const
{
	if (!OwnerCharacter.IsValid())
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float StandingHalfHeight = OwnerCharacter->GetStandingCapsuleHalfHeight();
	const FVector Start = CapsuleLocation + FVector(0.0, 0.0, StandingHalfHeight * 0.5f);
	const FVector End = CapsuleLocation + FVector(0.0, 0.0, StandingHalfHeight + 4.0f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVRagdollHeadroom), false);
	Params.AddIgnoredActor(OwnerCharacter.Get());
	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
}

bool UBVPhysicalReactionComponent::CanRecoverNow() const
{
	if (ReactionState != EBVPhysicsReactionState::Grounded && ReactionState != EBVPhysicsReactionState::FullRagdoll)
	{
		return false;
	}
	if (!MeshComponent.IsValid())
	{
		return false;
	}
	const FVector PelvisLocation = MeshComponent->GetBoneLocation(GetRootBone());
	FVector GroundPoint;
	if (!TraceGroundBelow(PelvisLocation + FVector(0.0, 0.0, 100.0), GroundPoint))
	{
		return false;
	}
	const float StandingHalfHeight = OwnerCharacter.IsValid() ? OwnerCharacter->GetStandingCapsuleHalfHeight() : 88.0f;
	const FVector CandidateCapsule = FVector(PelvisLocation.X, PelvisLocation.Y, GroundPoint.Z + StandingHalfHeight);
	return CheckHeadroomAt(CandidateCapsule);
}

bool UBVPhysicalReactionComponent::TryRecoverFromRagdoll()
{
	if (ReactionState != EBVPhysicsReactionState::Grounded && ReactionState != EBVPhysicsReactionState::FullRagdoll)
	{
		return false;
	}
	if (!CanRecoverNow())
	{
		UE_LOG(LogBVPhysics, Log, TEXT("BV ragdoll recovery blocked (no safe standing space) on %s"), *GetOwner()->GetName());
		SetReactionState(EBVPhysicsReactionState::Grounded);
		return false;
	}
	SetReactionState(EBVPhysicsReactionState::GetUp);
	return ResetToAnimatedPerformingGetUpCheck();
}

bool UBVPhysicalReactionComponent::ResetToAnimatedPerformingGetUpCheck()
{
	ABVCharacterBase* OwnerChar = OwnerCharacter.Get();
	if (!OwnerChar || !MeshComponent.IsValid())
	{
		return false;
	}

	const FVector PelvisLocation = MeshComponent->GetBoneLocation(GetRootBone());
	FVector GroundPoint;
	TraceGroundBelow(PelvisLocation + FVector(0.0, 0.0, 100.0), GroundPoint);
	const float StandingHalfHeight = OwnerChar->GetStandingCapsuleHalfHeight();
	const FVector CandidateCapsule = FVector(PelvisLocation.X, PelvisLocation.Y, GroundPoint.Z + StandingHalfHeight);

	if (!CheckHeadroomAt(CandidateCapsule))
	{
		UE_LOG(LogBVPhysics, Warning, TEXT("BV get-up refused: insufficient headroom on %s"), *OwnerChar->GetName());
		SetReactionState(EBVPhysicsReactionState::Grounded);
		return false;
	}

	// Stop simulating first, then place the capsule, then let animation own the bones again.
	MeshComponent->SetAllBodiesSimulatePhysics(false);
	MeshComponent->SetCollisionProfileName(TEXT("CharacterMesh"));
	MeshComponent->SetAnimationMode(EAnimationMode::AnimationBlueprint);

	if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	const FRotator Facing = FRotator(0.0, OwnerChar->GetActorRotation().Yaw, 0.0);
	OwnerChar->SetActorLocationAndRotation(CandidateCapsule, Facing, false, nullptr, ETeleportType::TeleportPhysics);

	if (UCharacterMovementComponent* Movement = OwnerChar->GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
	}
	MeshComponent->RefreshBoneTransforms();

	ReleaseGlobalRagdollBudget();
	SetReactionState(EBVPhysicsReactionState::Animated);
	UE_LOG(LogBVPhysics, Log, TEXT("BV ragdoll recovery complete on %s."), *OwnerChar->GetName());
	return true;
}

void UBVPhysicalReactionComponent::ReleaseGlobalRagdollBudget()
{
	if (bCountedInGlobalRagdollBudget)
	{
		bCountedInGlobalRagdollBudget = false;
		GActiveFullRagdollCount = FMath::Max(0, GActiveFullRagdollCount - 1);
	}
}

void UBVPhysicalReactionComponent::StopAllPhysicsReactions()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PartialPhysicsTimerHandle);
		World->GetTimerManager().ClearTimer(StumbleTimerHandle);
	}
	FinishPartialPhysics();
	ReleaseGlobalRagdollBudget();

	if (MeshComponent.IsValid())
	{
		MeshComponent->SetAllBodiesSimulatePhysics(false);
		MeshComponent->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	}
	if (ABVCharacterBase* OwnerChar = OwnerCharacter.Get())
	{
		if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
	SetReactionState(EBVPhysicsReactionState::Animated);
	SetComponentTickEnabled(false);
}

void UBVPhysicalReactionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (ReactionState != EBVPhysicsReactionState::FullRagdoll && ReactionState != EBVPhysicsReactionState::Grounded)
	{
		return;
	}
	if (!MeshComponent.IsValid())
	{
		SetComponentTickEnabled(false);
		return;
	}

	RagdollSeconds += DeltaTime;

	// Safety: corrupted physics must never leak into gameplay.
	const FVector Velocity = MeshComponent->GetComponentVelocity();
	if (Velocity.ContainsNaN())
	{
		UE_LOG(LogBVPhysics, Error, TEXT("BV NaN velocity detected on %s: forcing safe recovery check."), *GetOwner()->GetName());
		TryRecoverFromRagdoll();
		return;
	}

	VelocityClampTimerSeconds += DeltaTime;
	if (VelocityClampTimerSeconds >= 0.1f)
	{
		VelocityClampTimerSeconds = 0.0f;
		if (Velocity.Size() > MaxBodySpeed)
		{
			const FVector Clamped = Velocity.GetClampedToMaxSize(MaxBodySpeed);
			MeshComponent->SetPhysicsLinearVelocity(Clamped, false, GetRootBone());
		}
	}

	if (ReactionState == EBVPhysicsReactionState::FullRagdoll)
	{
		if (Velocity.Size() < SettleSpeedThreshold)
		{
			SettleTimerSeconds += DeltaTime;
			if (SettleTimerSeconds >= SettleDurationSeconds)
			{
				SetReactionState(EBVPhysicsReactionState::Grounded);
				UE_LOG(LogBVPhysics, Verbose, TEXT("BV ragdoll settled on %s after %.2fs."), *GetOwner()->GetName(), RagdollSeconds);
			}
		}
		else
		{
			SettleTimerSeconds = 0.0f;
		}
	}
}
