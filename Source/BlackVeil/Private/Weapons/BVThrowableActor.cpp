#include "Weapons/BVThrowableActor.h"
#include "Core/BVLog.h"
#include "Damage/BVHitInfo.h"
#include "Weapons/BVBallistics.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"

ABVThrowableActor::ABVThrowableActor()
{
	PrimaryActorTick.bCanEverTick = false;

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BVThrowableBody"));
	RootComponent = BodyMesh;
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetCollisionProfileName(TEXT("PhysicsActor"));

	// Engine basic-shape sphere as same-name placeholder art (100 cm unit
	// mesh; scale 0.09 -> 9 cm ball, grenade-sized). Resolved here in the
	// constructor (the only place FObjectFinder is legal; HOTFIX 018).
	{
		ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		CachedSphereMesh = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;
	}
	if (CachedSphereMesh)
	{
		BodyMesh->SetStaticMesh(CachedSphereMesh);
	}
	BodyMesh->SetRelativeScale3D(FVector(0.09f, 0.09f, 0.09f));
	BodyMesh->SetSimulatePhysics(true);
	BodyMesh->SetLinearDamping(0.12f);
	BodyMesh->SetAngularDamping(0.45f);

	BlastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BVThrowableBlastLight"));
	BlastLight->SetupAttachment(BodyMesh);
	BlastLight->SetIntensity(0.0f);
	BlastLight->SetAttenuationRadius(1400.0f);
	BlastLight->SetCastShadows(false);
	BlastLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABVThrowableActor::InitThrowable(const FBVWeaponData& InData, AActor* InSourceActor, float FuseRemainingOverride)
{
	Data = InData;
	SourceActor = InSourceActor;
	bIsSmoke = (Data.ThrowableItemType == TEXT("smoke")) || (Data.SmokeDuration > 0.f);
	bInitialized = true;

	float Fuse = FuseRemainingOverride;
	if (Fuse <= 0.f)
	{
		Fuse = bIsSmoke
			? ((Data.SmokeDelayAfterGround > 0.f) ? Data.SmokeDelayAfterGround : Data.ThrowableFuseTime)
			: Data.ThrowableFuseTime;
	}
	Fuse = FMath::Max(0.05f, Fuse);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FuseTimerHandle);
		World->GetTimerManager().SetTimer(FuseTimerHandle, this, &ABVThrowableActor::OnFuseExpired, Fuse, false);
	}
	UE_LOG(LogBVWeapons, Log, TEXT("BV throwable %s armed by %s (fuse %.2fs)."),
		*Data.Id, InSourceActor ? *InSourceActor->GetName() : TEXT("none"), Fuse);
}

void ABVThrowableActor::DetonateNow()
{
	if (!bInitialized || bDetonated || bSmokeActive)
	{
		return;
	}
	OnFuseExpired();
}

void ABVThrowableActor::OnFuseExpired()
{
	if (bIsSmoke)
	{
		ActivateSmoke();
	}
	else
	{
		ExplodeFrag();
	}
}

void ABVThrowableActor::ExplodeFrag()
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;

	UWorld* World = GetWorld();
	if (!World)
	{
		Destroy();
		return;
	}

	// Brief blast light pulse (visual placeholder for the explosion FX).
	if (BlastLight)
	{
		BlastLight->SetIntensity(6000.0f);
		BlastLight->SetLightColor(FColor(255, 176, 92));
	}
	if (BodyMesh)
	{
		BodyMesh->SetSimulatePhysics(false);
		BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BodyMesh->SetVisibility(false);
	}

	const FVector BlastLocation = GetActorLocation();
	const float RadiusM = (Data.ThrowableRadiusM > 0.f) ? Data.ThrowableRadiusM : 8.f;
	const float RadiusCm = RadiusM * 100.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVThrowableBlast), false);
	if (SourceActor.IsValid())
	{
		Params.AddIgnoredActor(SourceActor.Get());
	}
	Params.AddIgnoredActor(this);

	TArray<FHitResult> Overlaps;
	const bool bAnyOverlap = World->OverlapMultiByChannel(Overlaps, BlastLocation,
		FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(RadiusCm), Params);

	static int32 ExplosionEventCounter = 0;
	const int32 EventId = ++ExplosionEventCounter;

	if (bAnyOverlap)
	{
		TSet<TObjectPtr<AActor>> Processed;
		for (const FHitResult& Overlap : Overlaps)
		{
			AActor* Victim = Overlap.GetActor();
			if (!Victim || Victim == this || Processed.Contains(Victim))
			{
				continue;
			}
			Processed.Add(Victim);
			if (!Victim->GetClass()->ImplementsInterface(UBVDamageableInterface::StaticClass()))
			{
				continue;
			}

			FVector VictimCenter = Victim->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
			if (UPrimitiveComponent* HitComp = Overlap.GetComponent())
			{
				VictimCenter = HitComp->Bounds.GetBoxCenter();
			}
			const float DistM = (VictimCenter - BlastLocation).Size() / 100.f;
			const float Damage = FBVBallistics::RadialDamageAt(Data.ThrowableDamageProfile, DistM);
			if (Damage <= 0.f)
			{
				continue;
			}

			// Line-of-sight gate (web losBlocked equivalent): a wall between
			// the blast and the victim cancels the damage.
			FCollisionQueryParams LosParams(SCENE_QUERY_STAT(BVThrowableLOS), false);
			if (SourceActor.IsValid())
			{
				LosParams.AddIgnoredActor(SourceActor.Get());
			}
			LosParams.AddIgnoredActor(this);
			FHitResult LosHit;
			const bool bBlocked = World->LineTraceSingleByChannel(LosHit, BlastLocation + FVector(0.0f, 0.0f, 10.0f),
				VictimCenter, ECC_Visibility, LosParams);
			if (bBlocked && LosHit.GetActor() != Victim)
			{
				continue;
			}

			FBVHitInfo HitInfo;
			HitInfo.SourceActor = SourceActor.Get();
			HitInfo.HitComponent = Overlap.GetComponent();
			HitInfo.HitLocation = VictimCenter;
			HitInfo.ImpactPoint = VictimCenter;
			HitInfo.HitDistance = DistM * 100.f;
			HitInfo.HitDirection = (VictimCenter - BlastLocation).GetSafeNormal();
			HitInfo.SurfaceNormal = HitInfo.HitDirection * -1.0f;
			HitInfo.Category = EBVHitCategory::Explosion;
			HitInfo.Intensity = FBVBallistics::IntensityFromDamage(Damage);
			HitInfo.bUseExplicitDamage = true;
			HitInfo.HitZone = TEXT("chest");
			HitInfo.WeaponId = FName(*Data.Id);
			HitInfo.EventId = EventId;
			IBVDamageableInterface::Execute_ApplyBVHit(Victim, HitInfo);
		}
	}

	UE_LOG(LogBVWeapons, Log, TEXT("BV frag %s detonated at blast radius %.1fm."), *Data.Id, RadiusM);

	World->GetTimerManager().SetTimer(CleanupTimerHandle, this, &ABVThrowableActor::FinishAndDestroy, 0.12f, false);
}

void ABVThrowableActor::ActivateSmoke()
{
	if (bSmokeActive || bDetonated)
	{
		return;
	}
	bSmokeActive = true;

	if (BodyMesh)
	{
		BodyMesh->SetSimulatePhysics(false);
		BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// Soft placeholder cloud: engine sphere scaled to ~the JSON radius.
		// Unit sphere diameter is 100 cm; scale = diameter/100.
		const float DiameterCm = FMath::Max(200.f, Data.ThrowableRadiusM * 100.f * 1.8f);
		const float S = DiameterCm / 100.f;
		BodyMesh->SetRelativeScale3D(FVector(S, S, S * 0.55f));
		BodyMesh->SetVisibility(true);
	}

	const float Life = (Data.SmokeDuration > 0.f) ? Data.SmokeDuration : 15.f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(CleanupTimerHandle, this, &ABVThrowableActor::FinishAndDestroy, Life, false);
	}
	UE_LOG(LogBVWeapons, Log, TEXT("BV smoke %s deployed for %.1fs at radius %.1fm."),
		*Data.Id, Life, Data.ThrowableRadiusM);
}

void ABVThrowableActor::FinishAndDestroy()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FuseTimerHandle);
		World->GetTimerManager().ClearTimer(CleanupTimerHandle);
	}
	Destroy();
}
