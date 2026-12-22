#include "Interaction/BVInteractableActor.h"
#include "Core/BVLog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "CollisionShape.h"

ABVInteractableActor::ABVInteractableActor()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("InteractableRoot"));
	RootComponent = Root;

	InteractableMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InteractableMesh"));
	InteractableMeshComponent->SetupAttachment(Root);
	InteractableMeshComponent->SetCollisionProfileName(TEXT("BlockAll"));

	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube")); // HOTFIX 018: constructor-local, not static
	if (CubeFinder.Succeeded())
	{
		InteractableMeshComponent->SetStaticMesh(CubeFinder.Object);
	}
}

void ABVInteractableActor::BVInteract_Implementation(AActor* Interactor)
{
	(void)Interactor;
	bHasBeenUsed = true;
	UE_LOG(LogBVInteraction, Log, TEXT("BV interacted with %s"), *GetName());
}

bool ABVInteractableActor::BVCanInteract_Implementation(AActor* Interactor)
{
	(void)Interactor;
	if (bIsBlocked)
	{
		return false;
	}
	if (bOneShot && bHasBeenUsed)
	{
		return false;
	}
	return true;
}

FText ABVInteractableActor::BVGetInteractionPrompt_Implementation()
{
	return PromptText;
}

float ABVInteractableActor::BVGetInteractionDurationSeconds_Implementation()
{
	return InteractDurationSeconds;
}

// --- Door -------------------------------------------------------------------

ABVDoorActor::ABVDoorActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PromptText = FText::FromString(TEXT("Abrir / cerrar puerta"));

	if (InteractableMeshComponent)
	{
		InteractableMeshComponent->SetRelativeLocation(FVector(DoorWidthCentimeters * 0.5f, 0.0f, DoorHeightCentimeters * 0.5f));
		InteractableMeshComponent->SetRelativeScale3D(FVector(
			DoorWidthCentimeters / 100.0f,
			0.06f,
			DoorHeightCentimeters / 100.0f));
	}
}

void ABVDoorActor::SetOpenState(bool bOpen, bool bInstant)
{
	bIsOpen = bOpen;
	if (bInstant)
	{
		CurrentAngleDegrees = bOpen ? OpenAngleDegrees : 0.0f;
		if (RootComponent)
		{
			RootComponent->SetRelativeRotation(FRotator(0.0f, CurrentAngleDegrees, 0.0f));
		}
	}
}

EBVRegionState ABVDoorActor::ApplyBVHit_Implementation(FBVHitInfo HitInfo)
{
	(void)HitInfo;
	if (!bIsOpen)
	{
		SetOpenState(true);
	}
	return EBVRegionState::Affected;
}

void ABVDoorActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float TargetAngle = bIsOpen ? OpenAngleDegrees : 0.0f;
	CurrentAngleDegrees = FMath::FInterpTo(CurrentAngleDegrees, TargetAngle, DeltaSeconds, FMath::Max(0.1f, OpenSpeed));
	if (RootComponent && !FMath::IsNearlyEqual(CurrentAngleDegrees, RootComponent->GetRelativeRotation().Yaw, 0.01f))
	{
		RootComponent->SetRelativeRotation(FRotator(0.0f, CurrentAngleDegrees, 0.0f));
	}
}

void ABVDoorActor::BVInteract_Implementation(AActor* Interactor)
{
	(void)Interactor;

	// Phase 020: never swing into an obstacle. Probe the swung panel volume
	// (box at the open position) before opening; closing is always allowed.
	if (!bIsOpen)
	{
		if (UWorld* World = GetWorld())
		{
			const FRotator OpenRotation(0.0f, OpenAngleDegrees, 0.0f);
			const FVector OpenDirection = OpenRotation.RotateVector(GetActorForwardVector());
			const FVector ProbeCenter = GetActorLocation()
				+ OpenDirection * (DoorWidthCentimeters * 0.5f)
				+ FVector(0.0f, 0.0f, DoorHeightCentimeters * 0.5f);
			FCollisionShape ProbeShape;
			ProbeShape.SetBox(FVector3f(FVector(DoorWidthCentimeters * 0.5f, 10.0f, DoorHeightCentimeters * 0.5f)));
			FCollisionQueryParams ProbeParams(SCENE_QUERY_STAT(BVDoorSwing), false);
			ProbeParams.AddIgnoredActor(this);
			if (Interactor)
			{
				ProbeParams.AddIgnoredActor(Interactor);
			}
			if (World->OverlapBlockingTestByChannel(ProbeCenter, FQuat(OpenRotation), ECC_Visibility, ProbeShape, ProbeParams))
			{
				UE_LOG(LogBVInteraction, Log, TEXT("BV door %s refused to open: swing path obstructed."), *GetName());
				return;
			}
		}
	}

	bHasBeenUsed = true;
	SetOpenState(!bIsOpen, false);
	UE_LOG(LogBVInteraction, Log, TEXT("BV door %s -> %s"), *GetName(), bIsOpen ? TEXT("open") : TEXT("closed"));
}

bool ABVDoorActor::BVCanInteract_Implementation(AActor* Interactor)
{
	return !bIsBlocked && ABVInteractableActor::BVCanInteract_Implementation(Interactor);
}

FText ABVDoorActor::BVGetInteractionPrompt_Implementation()
{
	return FText::FromString(bIsOpen ? TEXT("Cerrar puerta") : TEXT("Abrir puerta"));
}
