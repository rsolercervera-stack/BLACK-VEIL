#include "Weapons/BVWeaponBase.h"
#include "Weapons/BVWeaponDefinition.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"

ABVWeaponBase::ABVWeaponBase()
{
	PrimaryActorTick.bCanEverTick = false;

	WeaponMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMeshComponent->SetMobility(EComponentMobility::Movable);
	WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = WeaponMeshComponent;

	MuzzleComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	MuzzleComponent->SetupAttachment(WeaponMeshComponent);
	MuzzleComponent->SetRelativeLocation(FVector(45.0f, 0.0f, 4.0f));

	FlashlightComponent = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	FlashlightComponent->SetupAttachment(WeaponMeshComponent);
	FlashlightComponent->SetRelativeLocation(FVector(18.0f, 0.0f, 6.0f));
	FlashlightComponent->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
	FlashlightComponent->SetIntensity(0.0f);
	FlashlightComponent->SetVisibility(false);
}

void ABVWeaponBase::BeginPlay()
{
	Super::BeginPlay();
	if (WeaponDefinition)
	{
		SetWeaponDefinition(WeaponDefinition);
	}
}

void ABVWeaponBase::SetWeaponDefinition(UBVWeaponDefinition* Definition)
{
	WeaponDefinition = Definition;
	if (!Definition || !WeaponMeshComponent)
	{
		return;
	}

	UStaticMesh* Mesh = Definition->WeaponMesh.LoadSynchronous();
	if (!Mesh)
	{
		Mesh = Definition->WorldMesh.LoadSynchronous();
	}
	if (Mesh)
	{
		WeaponMeshComponent->SetStaticMesh(Mesh);
	}
}

void ABVWeaponBase::SetFlashlightEnabled(bool bEnabled)
{
	if (FlashlightComponent)
	{
		FlashlightComponent->SetVisibility(bEnabled);
		FlashlightComponent->SetIntensity(bEnabled ? 2500.0f : 0.0f);
	}
}

void ABVWeaponBase::SetDroppedPhysicsEnabled(bool bEnabled)
{
	if (!WeaponMeshComponent)
	{
		return;
	}
	if (bEnabled)
	{
		WeaponMeshComponent->SetCollisionProfileName(TEXT("BlockAll"));
		WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		WeaponMeshComponent->SetSimulatePhysics(true);
	}
	else
	{
		WeaponMeshComponent->SetSimulatePhysics(false);
		WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

FVector ABVWeaponBase::GetMuzzleWorldLocation() const
{
	return MuzzleComponent ? MuzzleComponent->GetComponentLocation() : GetActorLocation();
}
