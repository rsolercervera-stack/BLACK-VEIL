#include "Characters/BVCharacterBase.h"
#include "Core/BVLog.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVCharacterConditionComponent.h"
#include "Physics/BVPhysicalReactionComponent.h"
#include "Inventory/BVInventoryComponent.h"
#include "Weapons/BVWeaponComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

ABVCharacterBase::ABVCharacterBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBVMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 88.0f);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));


	USkeletalMeshComponent* CharacterMeshComp = GetMesh();
	CharacterMeshComp->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));
	CharacterMeshComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	CharacterMeshComp->SetCollisionProfileName(TEXT("CharacterMesh"));
	CharacterMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	DamageComponent = CreateDefaultSubobject<UBVLocalizedDamageComponent>(TEXT("BVLocalizedDamage"));
	PhysicalReactionComponent = CreateDefaultSubobject<UBVPhysicalReactionComponent>(TEXT("BVPhysicalReaction"));
	ConditionComponent = CreateDefaultSubobject<UBVCharacterConditionComponent>(TEXT("BVCondition"));
	InventoryComponent = CreateDefaultSubobject<UBVInventoryComponent>(TEXT("BVInventory"));
}

void ABVCharacterBase::SyncGenericTeamIdFromEnum()
{
	switch (TeamId)
	{
	case EBVTeam::PlayerTeam: GenericTeamIdValue = FGenericTeamId(1); break;
	case EBVTeam::Enemy: GenericTeamIdValue = FGenericTeamId(2); break;
	case EBVTeam::Civilian: GenericTeamIdValue = FGenericTeamId(3); break;
	default: GenericTeamIdValue = FGenericTeamId(0); break;
	}
}

FGenericTeamId ABVCharacterBase::GetGenericTeamId() const
{
	return GenericTeamIdValue;
}

void ABVCharacterBase::SetGenericTeamId(const FGenericTeamId& TeamID)
{
	GenericTeamIdValue = TeamID;
	switch (TeamID.GetId())
	{
	case 1: TeamId = EBVTeam::PlayerTeam; break;
	case 2: TeamId = EBVTeam::Enemy; break;
	case 3: TeamId = EBVTeam::Civilian; break;
	default: TeamId = EBVTeam::Neutral; break;
	}
}

ETeamAttitude::Type ABVCharacterBase::GetTeamAttitudeTowards(const AActor& Other) const
{
	const IGenericTeamAgentInterface* OtherAgent = Cast<IGenericTeamAgentInterface>(&Other);
	if (!OtherAgent)
	{
		return ETeamAttitude::Neutral;
	}
	const uint8 OtherTeam = OtherAgent->GetGenericTeamId().GetId();
	const uint8 MyTeam = GenericTeamIdValue.GetId();
	if ((MyTeam == 1 && OtherTeam == 2) || (MyTeam == 2 && OtherTeam == 1))
	{
		return ETeamAttitude::Hostile;
	}
	if (MyTeam != 0 && MyTeam == OtherTeam)
	{
		return ETeamAttitude::Friendly;
	}
	return ETeamAttitude::Neutral;
}

void ABVCharacterBase::BeginPlay()
{
	Super::BeginPlay();
	SyncGenericTeamIdFromEnum();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		StandingCapsuleHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	}

	if (DamageComponent)
	{
		DamageComponent->ResetAllRegions();
		DamageComponent->OnIncapacitated.AddDynamic(this, &ABVCharacterBase::HandleBodyIncapacitated);
		DamageComponent->OnArmFunctionChanged.AddDynamic(this, &ABVCharacterBase::HandleArmFunctionChanged);
	}
}

EBVRegionState ABVCharacterBase::ApplyBVHit_Implementation(FBVHitInfo HitInfo)
{
	if (!DamageComponent)
	{
		return EBVRegionState::Unavailable;
	}

	HitInfo.PreviousBodyState = DamageComponent->GetGlobalState();
	if (HitInfo.SimulationTimeSeconds <= 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			HitInfo.SimulationTimeSeconds = World->GetTimeSeconds();
		}
	}

	const EBVRegionState ResultingRegionState = DamageComponent->ApplyHit(HitInfo);
	if (PhysicalReactionComponent)
	{
		PhysicalReactionComponent->ReactToHit(HitInfo, ResultingRegionState, DamageComponent->GetGlobalState());
	}
	return ResultingRegionState;
}

void ABVCharacterBase::ResetBodyState()
{
	bMovementDisabledByBody = false;
	if (ConditionComponent)
	{
		ConditionComponent->ResetCondition();
	}
	if (DamageComponent)
	{
		DamageComponent->ResetAllRegions();
	}
	if (PhysicalReactionComponent)
	{
		PhysicalReactionComponent->StopAllPhysicsReactions();
	}
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
		Movement->StopMovementImmediately();
	}
}

bool ABVCharacterBase::CanAct() const
{
	if (bBlockActionsWhenIncapacitated && bMovementDisabledByBody)
	{
		return false;
	}
	if (DamageComponent && DamageComponent->IsIncapacitated())
	{
		return false;
	}
	if (PhysicalReactionComponent && PhysicalReactionComponent->IsInFullRagdoll())
	{
		return false;
	}
	return true;
}

bool ABVCharacterBase::IsIncapacitated() const
{
	return DamageComponent && DamageComponent->IsIncapacitated();
}

UBVMovementComponent* ABVCharacterBase::GetBVMovementComponent() const
{
	return Cast<UBVMovementComponent>(GetCharacterMovement());
}

void ABVCharacterBase::HandleBodyIncapacitated(EBVBodyRegion CausingRegion)
{
	bMovementDisabledByBody = true;
	UE_LOG(LogBVDamage, Log, TEXT("BV %s incapacitated (region %d). Actions blocked, body state kept."),
		*GetName(), (int32)CausingRegion);
	DropHeldWeaponIfGripLost(true);
	DropHeldWeaponIfGripLost(false);
}

void ABVCharacterBase::HandleArmFunctionChanged(bool bLeftArm, bool bCanUse)
{
	if (!bCanUse)
	{
		DropHeldWeaponIfGripLost(bLeftArm);
	}
}

void ABVCharacterBase::DropHeldWeaponIfGripLost(bool bLeftArm)
{
	// The weapon component is optional (civilians/test dummies may not carry one).
	if (UBVWeaponComponent* Weapons = FindComponentByClass<UBVWeaponComponent>())
	{
		if (DamageComponent && !DamageComponent->HasReliableGrip(bLeftArm))
		{
			Weapons->DropCurrentWeapon(true);
		}
	}
}
