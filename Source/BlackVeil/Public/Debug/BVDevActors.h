#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Damage/BVHitInfo.h"
#include "BVDevActors.generated.h"

class UStaticMeshComponent;
class USceneComponent;
class ABVTestCharacter;

/**
 * Resettable dynamic prop for the physics laboratory.
 * Captures its initial transform on BeginPlay and can be teleported back with
 * zeroed physics velocity. Registering is automatic via the dev-tools subsystem.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVResettableProp : public AActor
{
	GENERATED_BODY()

public:
	ABVResettableProp();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	void ResetProp();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab")
	TObjectPtr<UStaticMeshComponent> PropMeshComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Lab")
	bool bSimulatePhysicsOnReset = true;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab")
	FTransform InitialTransform;
};

/**
 * Configurable test-character spawn points for L_PhysicsLab.
 * Offsets are relative to this actor; index rotates round-robin.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVTestCharacterSpawner : public AActor
{
	GENERATED_BODY()

public:
	ABVTestCharacterSpawner();

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	ABVTestCharacter* SpawnTestCharacter();

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	FTransform GetNextSpawnTransform();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Lab")
	TArray<FVector> SpawnPointOffsets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Lab")
	TSubclassOf<ABVTestCharacter> TestCharacterClass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab")
	int32 NextSpawnIndex = 0;
};

/**
 * Training-range steel/paper target (Phase 017). Implements the damage
 * interface so the real hitscan pipeline registers hits on it; the plate
 * swings on a damped spring pivot (no physics body needed) and counts hits.
 * Resettable from the F1 dev menu / laboratory reset.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVTrainingTarget : public AActor, public IBVDamageableInterface
{
	GENERATED_BODY()

public:
	ABVTrainingTarget();

	virtual void Tick(float DeltaSeconds) override;

	// IBVDamageableInterface
	virtual EBVRegionState ApplyBVHit_Implementation(FBVHitInfo HitInfo) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Lab|Target")
	void ResetTarget();

	UFUNCTION(BlueprintCallable, Category = "BV|Lab|Target")
	int32 GetHitCount() const { return HitCount; }

	UFUNCTION(BlueprintCallable, Category = "BV|Lab|Target")
	UStaticMeshComponent* GetPlateComponent() const { return PlateMeshComponent; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab|Target")
	TObjectPtr<UStaticMeshComponent> PlateMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab|Target")
	TObjectPtr<USceneComponent> PivotComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab|Target")
	int32 HitCount = 0;

protected:
	virtual void BeginPlay() override;

private:
	float SwingPitchDegrees = 0.0f;
	float SwingPitchVelocity = 0.0f;
	float SwingRollDegrees = 0.0f;
	float SwingRollVelocity = 0.0f;
};
