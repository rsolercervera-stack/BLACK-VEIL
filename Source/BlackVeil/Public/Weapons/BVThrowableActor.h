#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h" // FTimerHandle members
#include "Data/BVWeaponDataSubsystem.h"
#include "BVThrowableActor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UStaticMesh;

/**
 * Live throwable projectile (frag grenade / smoke grenade) spawned by
 * UBVWeaponComponent from the JSON throwable section. Real simulating
 * physics (project gravity, PhysicsActor profile) plus a fuse timer.
 *
 * Behaviour mirrors legacy-web grenades.ts:
 *  - Frag: fuse expires -> radial explicit damage (throwable damageProfile,
 *    0 beyond the last point) gated by line-of-sight, delivered through
 *    FBVHitInfo with bUseExplicitDamage.
 *  - Smoke: after the ground delay/fuse it parks as a big soft sphere for
 *    SmokeDuration seconds (visual placeholder; the U4 AI vision queries
 *    will consume its position/radius). Cooked fuses (holding the trigger)
 *    shorten the fuse exactly like the web build.
 *
 * The body mesh is the engine BasicShapes sphere (same-name placeholder);
 * final grenade art replaces it without code changes.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVThrowableActor : public AActor
{
	GENERATED_BODY()

public:
	ABVThrowableActor();

	/** Configures the round after spawn: data copy, thrower and fuse length. */
	UFUNCTION(BlueprintCallable, Category = "BV|Throwable")
	void InitThrowable(const FBVWeaponData& InData, AActor* InSourceActor, float FuseRemainingOverride);

	UFUNCTION(BlueprintCallable, Category = "BV|Throwable")
	bool IsSmoke() const { return bIsSmoke; }

	UFUNCTION(BlueprintCallable, Category = "BV|Throwable")
	void DetonateNow();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Throwable")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Throwable|FX")
	TObjectPtr<UPointLightComponent> BlastLight;

private:
	// HOTFIX 018 pattern: basic-shape mesh resolved in the constructor
	// (the only place FObjectFinder is legal) and cached in a member.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedSphereMesh;

	FBVWeaponData Data;
	TWeakObjectPtr<AActor> SourceActor;
	FTimerHandle FuseTimerHandle;
	FTimerHandle CleanupTimerHandle;
	bool bIsSmoke = false;
	bool bInitialized = false;
	bool bDetonated = false;
	bool bSmokeActive = false;

	void OnFuseExpired();
	void ExplodeFrag();
	void ActivateSmoke();
	void FinishAndDestroy();
};
