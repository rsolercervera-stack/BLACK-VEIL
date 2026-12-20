#include "Effects/BVImpactFlashActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABVImpactFlashActor::ABVImpactFlashActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("ImpactFlashRoot"));
	RootComponent = Root;

	FlashMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlashMesh"));
	FlashMeshComponent->SetupAttachment(Root);
	FlashMeshComponent->SetMobility(EComponentMobility::Movable);
	FlashMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlashMeshComponent->SetCastShadow(false);
	FlashMeshComponent->SetVisibility(false);

	ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere")); // HOTFIX 018: constructor-local, not static
	if (SphereFinder.Succeeded())
	{
		FlashMeshComponent->SetStaticMesh(SphereFinder.Object);
	}

	FlashLightComponent = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlashLight"));
	FlashLightComponent->SetupAttachment(Root);
	FlashLightComponent->SetMobility(EComponentMobility::Movable);
	FlashLightComponent->SetCastShadows(false);
	FlashLightComponent->SetIntensity(0.0f);
	FlashLightComponent->SetAttenuationRadius(320.0f);
	FlashLightComponent->SetVisibility(false);

	SetActorHiddenInGame(true);
}

void ABVImpactFlashActor::PlayImpactFlash(const FVector& Location, const FVector& Normal, EBVSurfaceType Surface)
{
	SetActorLocation(Location + Normal.GetSafeNormal() * 2.0f, false, nullptr, ETeleportType::TeleportPhysics);

	float Scale = 0.16f;
	float LightIntensity = 1200.0f;
	switch (Surface)
	{
	case EBVSurfaceType::Metal:
		Scale = 0.10f;
		LightIntensity = 2000.0f;
		break;
	case EBVSurfaceType::Glass:
		Scale = 0.22f;
		LightIntensity = 1600.0f;
		break;
	case EBVSurfaceType::Wood:
		Scale = 0.14f;
		LightIntensity = 900.0f;
		break;
	case EBVSurfaceType::Concrete:
	case EBVSurfaceType::Stone:
		Scale = 0.17f;
		LightIntensity = 1100.0f;
		break;
	default:
		break;
	}

	StartScale = FVector(Scale);
	StartLightIntensity = LightIntensity;
	RemainingSeconds = DurationSeconds;

	if (FlashMeshComponent)
	{
		FlashMeshComponent->SetRelativeScale3D(StartScale * 1.5f);
		FlashMeshComponent->SetVisibility(true);
	}
	if (FlashLightComponent)
	{
		FlashLightComponent->SetIntensity(StartLightIntensity);
		FlashLightComponent->SetVisibility(true);
	}
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void ABVImpactFlashActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (RemainingSeconds <= 0.0f)
	{
		SetActorTickEnabled(false);
		return;
	}

	RemainingSeconds -= DeltaSeconds;
	const float Alpha = FMath::Clamp(RemainingSeconds / DurationSeconds, 0.0f, 1.0f);
	if (FlashMeshComponent)
	{
		// Puff expands slightly then collapses; light decays with alpha.
		const float Factor = FMath::Lerp(0.35f, 1.15f, Alpha);
		FlashMeshComponent->SetRelativeScale3D(StartScale * Factor);
	}
	if (FlashLightComponent)
	{
		FlashLightComponent->SetIntensity(StartLightIntensity * Alpha);
	}

	if (RemainingSeconds <= 0.0f)
	{
		if (FlashMeshComponent)
		{
			FlashMeshComponent->SetVisibility(false);
		}
		if (FlashLightComponent)
		{
			FlashLightComponent->SetIntensity(0.0f);
			FlashLightComponent->SetVisibility(false);
		}
		SetActorHiddenInGame(true);
		SetActorTickEnabled(false);
	}
}
