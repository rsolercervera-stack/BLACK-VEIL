#include "Weapons/BVWeaponBase.h"
#include "Core/BVLog.h"
#include "Weapons/BVWeaponDefinition.h"
#include "Core/BVTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h" // LoadObject (runtime-safe fallback)

ABVWeaponBase::ABVWeaponBase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* WeaponRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	RootComponent = WeaponRoot;

	WeaponMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMeshComponent->SetupAttachment(WeaponRoot);
	WeaponMeshComponent->SetMobility(EComponentMobility::Movable);
	WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProceduralRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ProceduralPresentation"));
	ProceduralRoot->SetupAttachment(WeaponRoot);

	MuzzleComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	MuzzleComponent->SetupAttachment(WeaponRoot);
	MuzzleComponent->SetRelativeLocation(FVector(45.0f, 0.0f, 2.0f));

	MuzzleFlashComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MuzzleFlash"));
	MuzzleFlashComponent->SetupAttachment(MuzzleComponent);
	MuzzleFlashComponent->SetRelativeLocation(FVector(6.0f, 0.0f, 0.0f));
	MuzzleFlashComponent->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	MuzzleFlashComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MuzzleFlashComponent->SetCastShadow(false);
	MuzzleFlashComponent->SetVisibility(false);
	// HOTFIX 018: resolve the basic-shape meshes HERE, in the constructor.
	// FObjectFinder asserts when used outside a constructor, and the
	// procedural presentation builders run at runtime (equip) - calling
	// them there crashed the game while finding Cylinder. Caching in the
	// constructor also registers the meshes as cook dependencies.
	{
		ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
		ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
		CachedCubeMesh = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;
		CachedCylinderMesh = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
		CachedSphereMesh = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;
		CachedConeMesh = ConeFinder.Succeeded() ? ConeFinder.Object : nullptr;
		if (!CachedCubeMesh || !CachedCylinderMesh || !CachedSphereMesh || !CachedConeMesh)
		{
			UE_LOG(LogBVWeapons, Warning,
				TEXT("BLACK VEIL: basic-shape mesh unavailable (cube=%s cylinder=%s sphere=%s cone=%s); procedural weapon presentation degraded."),
				CachedCubeMesh ? TEXT("OK") : TEXT("NO"), CachedCylinderMesh ? TEXT("OK") : TEXT("NO"),
				CachedSphereMesh ? TEXT("OK") : TEXT("NO"), CachedConeMesh ? TEXT("OK") : TEXT("NO"));
		}
	}
	if (CachedConeMesh)
	{
		MuzzleFlashComponent->SetStaticMesh(CachedConeMesh);
		MuzzleFlashComponent->SetRelativeScale3D(FVector(0.22f, 0.22f, 0.55f));
	}

	MuzzleFlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlashLight"));
	MuzzleFlashLight->SetupAttachment(MuzzleComponent);
	MuzzleFlashLight->SetMobility(EComponentMobility::Movable);
	MuzzleFlashLight->SetCastShadows(false);
	MuzzleFlashLight->SetIntensity(0.0f);
	MuzzleFlashLight->SetAttenuationRadius(650.0f);
	MuzzleFlashLight->SetVisibility(false);

	FlashlightComponent = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	FlashlightComponent->SetupAttachment(WeaponRoot);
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
	ConfigurePresentationVisibility();
	ApplyPresentationMaterials();
}

UStaticMesh* ABVWeaponBase::ResolveBasicMesh(UStaticMesh* CachedMesh, const TCHAR* Path)
{
	// HOTFIX 018: runtime-safe basic-mesh access. FObjectFinder must never
	// be called from here (asserts outside constructors); use the
	// constructor cache, with LoadObject as a legal runtime fallback.
	if (CachedMesh)
	{
		return CachedMesh;
	}
	return LoadObject<UStaticMesh>(nullptr, Path);
}

UStaticMeshComponent* ABVWeaponBase::MakePart(FName Name, UStaticMesh* Mesh, const FVector& Location,
	const FRotator& Rotation, const FVector& Scale, bool bMetal)
{
	// Presentation parts are built after spawn (first equip), so runtime
	// components are created as owned subobjects and registered explicitly.
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, Name);
	Part->SetupAttachment(ProceduralRoot);
	Part->RegisterComponent();
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(false);
	if (Mesh)
	{
		Part->SetStaticMesh(Mesh);
	}
	Part->SetRelativeLocation(Location);
	Part->SetRelativeRotation(Rotation);
	Part->SetRelativeScale3D(Scale);
	AllPartComponents.Add(Part);
	if (bMetal)
	{
		MetalParts.Add(Part);
	}
	else
	{
		PolymerParts.Add(Part);
	}
	return Part;
}

void ABVWeaponBase::BuildProceduralPresentation(EBVWeaponCategory Category, FName WeaponId)
{
	// BasicShapes are 100 cm unit meshes (Cube/Cylinder/Sphere/Cone), so
	// scales below are centimetres / 100 along each axis (in the builders).
	UStaticMesh* Cylinder = ResolveBasicMesh(CachedCylinderMesh, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = ResolveBasicMesh(CachedSphereMesh, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	if (Category == EBVWeaponCategory::Pistol)
	{
		BuildPistolSilhouette();
	}
	else
	{
		const bool bIsShotgun = (Category == EBVWeaponCategory::Shotgun) || (WeaponId == FName(TEXT("R-12")));
		const bool bIsPrecision = (Category == EBVWeaponCategory::PrecisionRifle) || (WeaponId == FName(TEXT("SR-8")));
		const bool bCompact = (Category == EBVWeaponCategory::SubmachineGun) || (WeaponId == FName(TEXT("MPX-9")));
		BuildRifleSilhouette(bCompact, bIsShotgun, bIsPrecision);
	}

	// Provisional FP arms/hands (Phase 018 placeholder, clearly procedural):
	// support arm reaches under the handguard, firing arm fills the grip.
	if (Category == EBVWeaponCategory::Pistol)
	{
		MakePart(TEXT("Part_ForearmGrip"), Cylinder, FVector(-9.0f, 4.0f, -16.0f),
			FRotator(52.0f, -12.0f, 0.0f), FVector(0.055f, 0.055f, 0.30f), false);
		MakePart(TEXT("Part_HandGrip"), Sphere, FVector(-4.0f, 0.0f, -9.0f),
			FRotator::ZeroRotator, FVector(0.055f, 0.045f, 0.075f), false);
	}
	else
	{
		MakePart(TEXT("Part_ForearmSupport"), Cylinder, FVector(26.0f, -8.0f, -11.0f),
			FRotator(74.0f, 16.0f, 0.0f), FVector(0.06f, 0.06f, 0.34f), false);
		MakePart(TEXT("Part_HandSupport"), Sphere, FVector(36.0f, -2.0f, -6.0f),
			FRotator::ZeroRotator, FVector(0.07f, 0.05f, 0.045f), false);
		MakePart(TEXT("Part_ForearmGrip"), Cylinder, FVector(-18.0f, 6.0f, -17.0f),
			FRotator(55.0f, -14.0f, 0.0f), FVector(0.06f, 0.06f, 0.32f), false);
		MakePart(TEXT("Part_HandGrip"), Sphere, FVector(-13.0f, 0.0f, -9.0f),
			FRotator::ZeroRotator, FVector(0.06f, 0.05f, 0.08f), false);
	}

}

void ABVWeaponBase::BuildRifleSilhouette(bool bCompact, bool bIsShotgun, bool bIsPrecision)
{
	UStaticMesh* Cube = ResolveBasicMesh(CachedCubeMesh, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = ResolveBasicMesh(CachedCylinderMesh, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	const FRotator AxisX(90.0f, 0.0f, 0.0f);

	const float ReceiverLen = bCompact ? 36.0f : (bIsShotgun ? 40.0f : 46.0f);
	const float HandguardLen = bCompact ? 18.0f : (bIsShotgun ? 26.0f : 30.0f);
	const float BarrelLen = bIsPrecision ? 42.0f : (bCompact ? 10.0f : (bIsShotgun ? 26.0f : 20.0f));
	const float GX = ReceiverLen * 0.5f + HandguardLen * 0.5f; // handguard centre X

	MakePart(TEXT("Part_Receiver"), Cube, FVector(0.0f, 0.0f, 0.0f), FRotator::ZeroRotator,
		FVector(ReceiverLen / 100.0f, 0.058f, 0.078f), false); // HOTFIX 022: slimmer receiver
	MakePart(TEXT("Part_Handguard"), Cube, FVector(GX, 0.0f, 0.5f), FRotator::ZeroRotator,
		FVector(HandguardLen / 100.0f, 0.062f, 0.062f), bIsShotgun);
	MakePart(TEXT("Part_Barrel"), Cylinder, FVector(GX + HandguardLen * 0.5f + BarrelLen * 0.5f, 0.0f, 1.5f),
		AxisX, FVector(bIsShotgun ? 0.032f : 0.022f, bIsShotgun ? 0.032f : 0.022f, BarrelLen / 100.0f), true);
	MakePart(TEXT("Part_MuzzleBrake"), Cylinder, FVector(GX + HandguardLen * 0.5f + BarrelLen + 2.5f, 0.0f, 1.5f),
		AxisX, FVector(0.038f, 0.038f, 0.06f), true);
	MakePart(TEXT("Part_TopRail"), Cube, FVector(2.0f, 0.0f, 5.8f), FRotator::ZeroRotator,
		FVector((ReceiverLen + HandguardLen * 0.6f) / 100.0f, 0.02f, 0.012f), true);
	MakePart(TEXT("Part_FrontSight"), Cube, FVector(GX + HandguardLen * 0.42f, 0.0f, 8.0f), FRotator::ZeroRotator,
		FVector(0.014f, 0.008f, 0.045f), true);
	MakePart(TEXT("Part_Stock"), Cube, FVector(-ReceiverLen * 0.5f - 6.0f, 0.0f, -1.5f),
		FRotator(6.0f, 0.0f, 0.0f), FVector(0.16f, 0.05f, 0.075f), false); // HOTFIX 022: shorter stock, clear of the camera
	MakePart(TEXT("Part_Grip"), Cube, FVector(-ReceiverLen * 0.32f, 0.0f, -8.0f),
		FRotator(-18.0f, 0.0f, 0.0f), FVector(0.04f, 0.045f, 0.11f), false);
	MakePart(TEXT("Part_Magazine"), Cube, FVector(ReceiverLen * 0.18f, 0.0f, -10.0f),
		FRotator(bCompact ? 4.0f : 12.0f, 0.0f, 0.0f), FVector(0.05f, 0.058f, bCompact ? 0.19f : 0.16f), bIsShotgun);
	MakePart(TEXT("Part_EjectionPort"), Cube, FVector(4.0f, -3.8f, 1.5f), FRotator::ZeroRotator,
		FVector(0.09f, 0.008f, 0.03f), true);

	if (bIsShotgun)
	{
		MakePart(TEXT("Part_PumpTube"), Cylinder, FVector(GX + 2.0f, 0.0f, -3.2f), AxisX,
			FVector(0.026f, 0.026f, 0.24f), true);
		MakePart(TEXT("Part_Pump"), Cube, FVector(GX, 0.0f, -3.2f), FRotator::ZeroRotator,
			FVector(0.13f, 0.055f, 0.05f), false);
	}
	else if (bIsPrecision)
	{
		MakePart(TEXT("Part_ScopeTube"), Cylinder, FVector(2.0f, 0.0f, 10.5f), AxisX,
			FVector(0.045f, 0.045f, 0.20f), true);
		MakePart(TEXT("Part_ScopeMountF"), Cube, FVector(8.0f, 0.0f, 7.5f), FRotator::ZeroRotator,
			FVector(0.03f, 0.03f, 0.05f), true);
		MakePart(TEXT("Part_ScopeMountR"), Cube, FVector(-4.0f, 0.0f, 7.5f), FRotator::ZeroRotator,
			FVector(0.03f, 0.03f, 0.05f), true);
		MakePart(TEXT("Part_BipodL"), Cylinder, FVector(GX + HandguardLen * 0.4f, -4.0f, -6.0f),
			FRotator(38.0f, 18.0f, 0.0f), FVector(0.014f, 0.014f, 0.22f), true);
		MakePart(TEXT("Part_BipodR"), Cylinder, FVector(GX + HandguardLen * 0.4f, 4.0f, -6.0f),
			FRotator(38.0f, -18.0f, 0.0f), FVector(0.014f, 0.014f, 0.22f), true);
		MakePart(TEXT("Part_CheekRiser"), Cube, FVector(-ReceiverLen * 0.5f - 8.0f, 0.0f, 3.5f),
			FRotator::ZeroRotator, FVector(0.16f, 0.055f, 0.03f), false);
	}
	else
	{
		MakePart(TEXT("Part_Optic"), Cube, FVector(2.0f, 0.0f, 8.6f), FRotator::ZeroRotator,
			FVector(0.09f, 0.04f, 0.045f), false);
		MakePart(TEXT("Part_OpticGlass"), Cylinder, FVector(6.8f, 0.0f, 8.6f), AxisX,
			FVector(0.032f, 0.032f, 0.012f), true);
		MakePart(TEXT("Part_Foregrip"), Cube, FVector(GX + 3.0f, 0.0f, -6.5f),
			FRotator(-10.0f, 0.0f, 0.0f), FVector(0.035f, 0.04f, 0.07f), false);
		if (bCompact)
		{
			MakePart(TEXT("Part_Suppressor"), Cylinder, FVector(GX + HandguardLen * 0.5f + BarrelLen + 6.0f, 0.0f, 1.5f),
				AxisX, FVector(0.042f, 0.042f, 0.11f), true);
		}
	}

	const float MuzzleX = GX + HandguardLen * 0.5f + BarrelLen + (bCompact ? 13.0f : 6.0f);
	MuzzleComponent->SetRelativeLocation(FVector(MuzzleX, 0.0f, 1.5f));
}

void ABVWeaponBase::BuildPistolSilhouette()
{
	UStaticMesh* Cube = ResolveBasicMesh(CachedCubeMesh, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = ResolveBasicMesh(CachedCylinderMesh, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	const FRotator AxisX(90.0f, 0.0f, 0.0f);

	MakePart(TEXT("Part_Slide"), Cube, FVector(2.0f, 0.0f, 2.0f), FRotator::ZeroRotator,
		FVector(0.19f, 0.032f, 0.045f), true);
	MakePart(TEXT("Part_Frame"), Cube, FVector(0.5f, 0.0f, -1.2f), FRotator::ZeroRotator,
		FVector(0.17f, 0.03f, 0.03f), false);
	MakePart(TEXT("Part_Grip"), Cube, FVector(-4.5f, 0.0f, -8.0f), FRotator(-14.0f, 0.0f, 0.0f),
		FVector(0.042f, 0.036f, 0.115f), false);
	MakePart(TEXT("Part_TriggerGuard"), Cube, FVector(3.5f, 0.0f, -5.8f), FRotator::ZeroRotator,
		FVector(0.075f, 0.008f, 0.01f), true);
	MakePart(TEXT("Part_Barrel"), Cylinder, FVector(12.0f, 0.0f, 1.8f), AxisX,
		FVector(0.018f, 0.018f, 0.03f), true);
	MakePart(TEXT("Part_FrontSight"), Cube, FVector(10.5f, 0.0f, 5.0f), FRotator::ZeroRotator,
		FVector(0.012f, 0.006f, 0.016f), true);
	MakePart(TEXT("Part_RearSight"), Cube, FVector(-6.5f, 0.0f, 5.0f), FRotator::ZeroRotator,
		FVector(0.02f, 0.024f, 0.016f), true);
	MakePart(TEXT("Part_MagPlate"), Cube, FVector(-6.2f, 0.0f, -13.8f), FRotator(-14.0f, 0.0f, 0.0f),
		FVector(0.05f, 0.04f, 0.012f), false);

	MuzzleComponent->SetRelativeLocation(FVector(14.0f, 0.0f, 1.8f));
}

void ABVWeaponBase::SetWeaponDefinition(UBVWeaponDefinition* Definition)
{
	WeaponDefinition = Definition;
	if (!Definition)
	{
		return;
	}

	UStaticMesh* Mesh = Definition->WeaponMesh.LoadSynchronous();
	if (!Mesh)
	{
		Mesh = Definition->WorldMesh.LoadSynchronous();
	}

	if (Mesh && WeaponMeshComponent)
	{
		WeaponMeshComponent->SetStaticMesh(Mesh);
		WeaponMeshComponent->SetVisibility(true);
		if (ProceduralRoot)
		{
			ProceduralRoot->SetVisibility(false);
		}
		bUsingProcedural = false;
		return;
	}

	// No art mesh assigned: procedural presentation (Phase 013). Rebuilt only
	// when the category/identity changes; parts are created once per actor.
	const EBVWeaponCategory Category = Definition->Category;
	if (!bProceduralBuilt || BuiltCategory != Category)
	{
		BuildProceduralPresentation(Category, Definition->WeaponId);
		BuiltCategory = Category;
		bProceduralBuilt = true;
	}
	if (WeaponMeshComponent)
	{
		WeaponMeshComponent->SetVisibility(false);
	}
	if (ProceduralRoot)
	{
		ProceduralRoot->SetVisibility(true);
	}
	bUsingProcedural = true;
}

void ABVWeaponBase::ConfigurePresentationVisibility()
{
	// First-person weapons render only for the local owner; AI weapons stay
	// visible to the player. Single-player game: owner chain decides.
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const bool bLocalOwner = OwnerPawn && Cast<APlayerController>(OwnerPawn->GetController()) != nullptr;

	TArray<UPrimitiveComponent*> Components;
	Components.Add(WeaponMeshComponent);
	for (UStaticMeshComponent* Part : AllPartComponents)
	{
		Components.Add(Part);
	}
	Components.Add(MuzzleFlashComponent);
	for (UPrimitiveComponent* Component : Components)
	{
		if (!Component)
		{
			continue;
		}
		Component->SetOnlyOwnerSee(bLocalOwner);
		Component->SetOwnerNoSee(false);
	}
	if (WeaponMeshComponent)
	{
		WeaponMeshComponent->SetCastShadow(!bLocalOwner);
	}
}

void ABVWeaponBase::ApplyPresentationMaterials()
{
	// Optional project materials created by Tools/Editor/bv_generate_materials.py.
	// Null-checked: the procedural presentation must work without them
	// (default material fallback). HOTFIX 018: log a clear warning instead
	// of failing silently, so "no material" is diagnosable from the log
	// (regenerate with bv_generate_materials.py in the editor Python).
	auto ApplyToParts = [this](const TCHAR* Path, const TArray<TObjectPtr<UStaticMeshComponent>>& Parts, const TCHAR* Label)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			for (UStaticMeshComponent* Part : Parts)
			{
				if (Part)
				{
					Part->SetMaterial(0, Material);
				}
			}
		}
		else
		{
			UE_LOG(LogBVWeapons, Warning,
				TEXT("BLACK VEIL: presentation material %s not found (%s); parts keep the default material. Regenerate materials with Tools/Editor/bv_generate_materials.py."),
				Label, Path);
		}
	};

	ApplyToParts(TEXT("/Game/BlackVeil/Materials/Instances/MI_BV_WeaponPolymer.MI_BV_WeaponPolymer"), PolymerParts, TEXT("MI_BV_WeaponPolymer"));
	ApplyToParts(TEXT("/Game/BlackVeil/Materials/Instances/MI_BV_WeaponMetal.MI_BV_WeaponMetal"), MetalParts, TEXT("MI_BV_WeaponMetal"));

	if (UMaterialInterface* Flash = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/BlackVeil/Materials/Instances/MI_BV_MuzzleFlash.MI_BV_MuzzleFlash")))
	{
		if (MuzzleFlashComponent)
		{
			MuzzleFlashComponent->SetMaterial(0, Flash);
		}
	}
	else
	{
		UE_LOG(LogBVWeapons, Warning,
			TEXT("BLACK VEIL: presentation material MI_BV_MuzzleFlash not found; muzzle flash keeps the default material. Regenerate materials with Tools/Editor/bv_generate_materials.py."));
	}
}

void ABVWeaponBase::PlayMuzzleFlash()
{
	MuzzleFlashRemainingSeconds = MuzzleFlashDurationSeconds;
	if (MuzzleFlashComponent)
	{
		MuzzleFlashComponent->SetRelativeRotation(FRotator(90.0f, FMath::RandRange(-25.0f, 25.0f), FMath::RandRange(0.0f, 360.0f)));
		const float FlashScale = FMath::RandRange(0.85f, 1.25f);
		MuzzleFlashComponent->SetRelativeScale3D(FVector(0.22f * FlashScale, 0.22f * FlashScale, 0.55f * FlashScale));
		MuzzleFlashComponent->SetVisibility(true);
	}
	if (MuzzleFlashLight)
	{
		MuzzleFlashLight->SetIntensity(4500.0f);
		MuzzleFlashLight->SetVisibility(true);
	}
	SetActorTickEnabled(true);
}

void ABVWeaponBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (MuzzleFlashRemainingSeconds <= 0.0f)
	{
		SetActorTickEnabled(false);
		return;
	}

	MuzzleFlashRemainingSeconds -= DeltaSeconds;
	const float Alpha = FMath::Clamp(MuzzleFlashRemainingSeconds / MuzzleFlashDurationSeconds, 0.0f, 1.0f);
	if (MuzzleFlashLight)
	{
		MuzzleFlashLight->SetIntensity(4500.0f * Alpha);
	}
	if (MuzzleFlashRemainingSeconds <= 0.0f)
	{
		if (MuzzleFlashComponent)
		{
			MuzzleFlashComponent->SetVisibility(false);
		}
		if (MuzzleFlashLight)
		{
			MuzzleFlashLight->SetIntensity(0.0f);
			MuzzleFlashLight->SetVisibility(false);
		}
		SetActorTickEnabled(false);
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
	if (bEnabled && bUsingProcedural)
	{
		for (UStaticMeshComponent* Part : AllPartComponents)
		{
			if (!Part)
			{
				continue;
			}
			Part->SetCollisionProfileName(TEXT("BlockAll"));
			Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Part->SetSimulatePhysics(true);
			Part->SetCastShadow(true);
		}
		return;
	}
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
