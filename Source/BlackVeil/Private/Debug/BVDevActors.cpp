#include "Debug/BVDevActors.h"
#include "Characters/BVTestCharacter.h"
#include "Debug/BVDeveloperToolsSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

ABVResettableProp::ABVResettableProp()
{
	PrimaryActorTick.bCanEverTick = false;

	PropMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropMesh"));
	PropMeshComponent->SetMobility(EComponentMobility::Movable);
	PropMeshComponent->SetSimulatePhysics(true);
	RootComponent = PropMeshComponent;

	// HOTFIX 018: plain locals in a constructor (no function-local statics):
	// FObjectFinder is legal here, and non-static avoids any first-use
	// initialisation-timing surprises when the class is first constructed.
	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		PropMeshComponent->SetStaticMesh(CubeFinder.Object);
	}
}

void ABVResettableProp::BeginPlay()
{
	Super::BeginPlay();
	InitialTransform = GetActorTransform();

	if (UWorld* World = GetWorld())
	{
		if (UBVDeveloperToolsSubsystem* Tools = World->GetSubsystem<UBVDeveloperToolsSubsystem>())
		{
			Tools->RegisterResettableProp(this);
		}
	}
}

void ABVResettableProp::ResetProp()
{
	SetActorTransform(InitialTransform, false, nullptr, ETeleportType::TeleportPhysics);
	if (PropMeshComponent)
	{
		PropMeshComponent->SetPhysicsLinearVelocity(FVector::ZeroVector, false, NAME_None);
		PropMeshComponent->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector, false, NAME_None);
		PropMeshComponent->SetSimulatePhysics(bSimulatePhysicsOnReset);
	}
}

ABVTestCharacterSpawner::ABVTestCharacterSpawner()
{
	PrimaryActorTick.bCanEverTick = false;
	TestCharacterClass = ABVTestCharacter::StaticClass();
	SpawnPointOffsets = {
		FVector(300.0f, 0.0f, 120.0f),
		FVector(300.0f, 180.0f, 120.0f),
		FVector(300.0f, -180.0f, 120.0f),
		FVector(480.0f, 0.0f, 120.0f)
	};
}

FTransform ABVTestCharacterSpawner::GetNextSpawnTransform()
{
	const int32 Count = SpawnPointOffsets.Num();
	const FVector Offset = (Count > 0)
		? SpawnPointOffsets[FMath::Abs(NextSpawnIndex) % Count]
		: FVector(300.0f, 0.0f, 120.0f);
	++NextSpawnIndex;

	const FVector WorldLocation = GetActorTransform().TransformPosition(Offset);
	const FRotator Facing = FRotator(0.0f, GetActorRotation().Yaw + 180.0f, 0.0f);
	return FTransform(Facing, WorldLocation, FVector::OneVector);
}

ABVTestCharacter* ABVTestCharacterSpawner::SpawnTestCharacter()
{
	UWorld* World = GetWorld();
	if (!World || !TestCharacterClass)
	{
		return nullptr;
	}
	const FTransform SpawnTransform = GetNextSpawnTransform();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<ABVTestCharacter>(TestCharacterClass.Get(), SpawnTransform, Params);
}

// --- Training target --------------------------------------------------------

ABVTrainingTarget::ABVTrainingTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* TargetRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TargetRoot"));
	RootComponent = TargetRoot;

	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	UStaticMeshComponent* Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BVTargetBase"));
	Base->SetupAttachment(TargetRoot);
	Base->SetMobility(EComponentMobility::Movable);
	Base->SetCollisionProfileName(TEXT("BlockAll"));
	Base->SetRelativeLocation(FVector(0.0f, 0.0f, 6.0f));
	Base->SetRelativeScale3D(FVector(0.7f, 0.9f, 0.12f));
	if (CubeFinder.Succeeded())
	{
		Base->SetStaticMesh(CubeFinder.Object);
	}

	UStaticMeshComponent* Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BVTargetPole"));
	Pole->SetupAttachment(TargetRoot);
	Pole->SetMobility(EComponentMobility::Movable);
	Pole->SetCollisionProfileName(TEXT("BlockAll"));
	Pole->SetRelativeLocation(FVector(-8.0f, 0.0f, 80.0f));
	Pole->SetRelativeScale3D(FVector(0.07f, 0.07f, 1.5f));
	if (CylinderFinder.Succeeded())
	{
		Pole->SetStaticMesh(CylinderFinder.Object);
	}

	PivotComponent = CreateDefaultSubobject<USceneComponent>(TEXT("BVTargetPivot"));
	PivotComponent->SetupAttachment(TargetRoot);
	PivotComponent->SetRelativeLocation(FVector(-8.0f, 0.0f, 155.0f));

	PlateMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BVTargetPlate"));
	PlateMeshComponent->SetupAttachment(PivotComponent);
	PlateMeshComponent->SetMobility(EComponentMobility::Movable);
	PlateMeshComponent->SetCollisionProfileName(TEXT("BlockAll"));
	PlateMeshComponent->SetRelativeLocation(FVector(8.0f, 0.0f, -38.0f));
	PlateMeshComponent->SetRelativeScale3D(FVector(0.04f, 0.7f, 0.9f));
	if (CubeFinder.Succeeded())
	{
		PlateMeshComponent->SetStaticMesh(CubeFinder.Object);
	}
}

void ABVTrainingTarget::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* TargetMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/BlackVeil/Materials/Instances/MI_BV_TrainingTarget.MI_BV_TrainingTarget")))
	{
		if (PlateMeshComponent)
		{
			PlateMeshComponent->SetMaterial(0, TargetMaterial);
		}
	}
	else
	{
		UE_LOG(LogBVPhysics, Warning,
			TEXT("BLACK VEIL: training-target material MI_BV_TrainingTarget not found; plate keeps the default material. Regenerate materials with Tools/Editor/bv_generate_materials.py."));
	}

	if (UWorld* World = GetWorld())
	{
		if (UBVDeveloperToolsSubsystem* Tools = World->GetSubsystem<UBVDeveloperToolsSubsystem>())
		{
			Tools->RegisterTrainingTarget(this);
		}
	}
}

EBVRegionState ABVTrainingTarget::ApplyBVHit_Implementation(FBVHitInfo HitInfo)
{
	++HitCount;

	// Swing away from the shot: pitch from forward penetration, roll from
	// the lateral component. Damped spring in Tick returns it to rest.
	const float ForwardComponent = FMath::Clamp(-HitInfo.HitDirection.X, -1.0f, 1.0f);
	const float LateralComponent = FMath::Clamp(HitInfo.HitDirection.Y, -1.0f, 1.0f);
	SwingPitchVelocity += ForwardComponent * HitInfo.Intensity * 320.0f;
	SwingRollVelocity += LateralComponent * HitInfo.Intensity * 140.0f;
	SetActorTickEnabled(true);

	UE_LOG(LogBVPhysics, Log, TEXT("BV training target %s hit #%d (intensity %.2f)."), *GetName(), HitCount, HitInfo.Intensity);
	return EBVRegionState::Affected;
}

void ABVTrainingTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Stiffness = 90.0f;
	const float Damping = 7.0f;
	SwingPitchVelocity += (-SwingPitchDegrees * Stiffness - SwingPitchVelocity * Damping) * DeltaSeconds;
	SwingPitchDegrees += SwingPitchVelocity * DeltaSeconds;
	SwingRollVelocity += (-SwingRollDegrees * Stiffness - SwingRollVelocity * Damping) * DeltaSeconds;
	SwingRollDegrees += SwingRollVelocity * DeltaSeconds;
	SwingPitchDegrees = FMath::Clamp(SwingPitchDegrees, -55.0f, 55.0f);
	SwingRollDegrees = FMath::Clamp(SwingRollDegrees, -40.0f, 40.0f);

	if (PivotComponent)
	{
		PivotComponent->SetRelativeRotation(FRotator(SwingPitchDegrees, 0.0f, SwingRollDegrees));
	}

	const bool bSettled = FMath::Abs(SwingPitchVelocity) < 0.5f && FMath::Abs(SwingRollVelocity) < 0.5f
		&& FMath::Abs(SwingPitchDegrees) < 0.05f && FMath::Abs(SwingRollDegrees) < 0.05f;
	if (bSettled)
	{
		SwingPitchDegrees = 0.0f;
		SwingRollDegrees = 0.0f;
		SwingPitchVelocity = 0.0f;
		SwingRollVelocity = 0.0f;
		if (PivotComponent)
		{
			PivotComponent->SetRelativeRotation(FRotator::ZeroRotator);
		}
		SetActorTickEnabled(false);
	}
}

void ABVTrainingTarget::ResetTarget()
{
	HitCount = 0;
	SwingPitchDegrees = 0.0f;
	SwingPitchVelocity = 0.0f;
	SwingRollDegrees = 0.0f;
	SwingRollVelocity = 0.0f;
	if (PivotComponent)
	{
		PivotComponent->SetRelativeRotation(FRotator::ZeroRotator);
	}
	SetActorTickEnabled(false);
}
