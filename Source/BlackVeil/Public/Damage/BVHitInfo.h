#pragma once

#include "CoreMinimal.h"
#include "Damage/BVBodyTypes.h"
#include "Core/BVTypes.h"
#include "BVHitInfo.generated.h"

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVHitInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	TWeakObjectPtr<AActor> SourceActor;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	TWeakObjectPtr<UPrimitiveComponent> HitComponent;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FName BoneName = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	EBVBodyRegion Region = EBVBodyRegion::Unknown;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FVector HitLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FVector HitDirection = FVector::ForwardVector;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FVector SurfaceNormal = FVector::UpVector;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	EBVHitCategory Category = EBVHitCategory::Ballistic;

	/** Normalised gameplay intensity, clamped to 0..1 by the damage component. */
	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	float Intensity = 0.5f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	EBVRealismProfile ReactionProfile = EBVRealismProfile::Tactical;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	float SimulationTimeSeconds = 0.0f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	int32 EventId = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	EBVBodyGlobalState PreviousBodyState = EBVBodyGlobalState::Normal;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FName WeaponId = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	EBVSurfaceType SurfaceType = EBVSurfaceType::Unknown;

	// U2: world-space impact point and distance from the trace origin. The
	// damageable components (localized damage, U3 hitboxes) read the exact
	// region from BoneName when known; these fields carry the ballistic
	// context (falloff distance, zone classification) for reactions/TTK.
	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FVector ImpactPoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	float HitDistance = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	FName HitZone = NAME_None;

	// True when this hit carries explicit ballistic damage (weapon damage
	// profiles / grenade falloff) instead of a raw normalised intensity
	// request. Set by the weapon traces so downstream systems never re-apply
	// a second falloff curve to the same hit.
	UPROPERTY(BlueprintReadWrite, Category = "BV|Damage")
	bool bUseExplicitDamage = false;
};

/**
 * Interface implemented by every character that can receive localised hits.
 * The weapon system talks to characters through this interface only, so the
 * trace code never depends on a concrete character class.
 */
UINTERFACE(BlueprintType, MinimalAPI)
class UBVDamageableInterface : public UInterface
{
	GENERATED_BODY()
};

class IBVDamageableInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BV|Damage")
	EBVRegionState ApplyBVHit(FBVHitInfo HitInfo);
};
