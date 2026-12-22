#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/BVTypes.h"
#include "BVImpactFlashActor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

/**
 * Pooled impact puff/light used by UBVWeaponComponent. One actor instance is
 * reused round-robin (max 16) instead of spawning/destroying per bullet:
 * a sphere mesh pulses and shrinks over ~0.14 s with a shadowless point
 * light spike sized by surface type. Provisional Phase 013 feedback; final
 * surface particles/decals replace this actor without touching ballistics.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVImpactFlashActor : public AActor
{
	GENERATED_BODY()

public:
	ABVImpactFlashActor();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Effects")
	void PlayImpactFlash(const FVector& Location, const FVector& Normal, EBVSurfaceType Surface);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Effects")
	TObjectPtr<UStaticMeshComponent> FlashMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Effects")
	TObjectPtr<UPointLightComponent> FlashLightComponent;

private:
	float RemainingSeconds = 0.0f;
	float DurationSeconds = 0.14f;
	FVector StartScale = FVector(0.16f);
	float StartLightIntensity = 1200.0f;
};
