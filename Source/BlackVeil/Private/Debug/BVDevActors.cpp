#include "Debug/BVDevActors.h"
#include "Characters/BVTestCharacter.h"
#include "Debug/BVDeveloperToolsSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"

ABVResettableProp::ABVResettableProp()
{
	PrimaryActorTick.bCanEverTick = false;

	PropMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropMesh"));
	PropMeshComponent->SetMobility(EComponentMobility::Movable);
	PropMeshComponent->SetSimulatePhysics(true);
	RootComponent = PropMeshComponent;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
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
