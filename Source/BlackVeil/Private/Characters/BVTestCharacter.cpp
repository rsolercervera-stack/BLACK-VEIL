#include "Characters/BVTestCharacter.h"
#include "Core/BVLog.h"
#include "Physics/BVPhysicalReactionComponent.h"
#include "Debug/BVDeveloperToolsSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"

ABVTestCharacter::ABVTestCharacter()
{
	TeamId = EBVTeam::Enemy;
	PersistentId = TEXT("LabTestCharacter");
	Tags.Add(FName(TEXT("BV_LabTest")));
	AutoPossessAI = EAutoPossessAI::Disabled;
}

void ABVTestCharacter::BeginPlay()
{
	Super::BeginPlay();
	SpawnTransform = GetActorTransform();

	if (UWorld* World = GetWorld())
	{
		if (UBVDeveloperToolsSubsystem* Tools = World->GetSubsystem<UBVDeveloperToolsSubsystem>())
		{
			Tools->RegisterTestCharacter(this);
		}
	}
}

void ABVTestCharacter::SetSpawnTransform(const FTransform& NewTransform)
{
	SpawnTransform = NewTransform;
	SetActorTransform(NewTransform, false, nullptr, ETeleportType::TeleportPhysics);
}

void ABVTestCharacter::ResetTestCharacter()
{
	if (PhysicalReactionComponent)
	{
		PhysicalReactionComponent->StopAllPhysicsReactions();
	}

	ResetBodyState();

	SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
		Movement->Velocity = FVector::ZeroVector;
	}
	UE_LOG(LogBVPhysics, Log, TEXT("BV lab test character reset: %s"), *GetName());
}
