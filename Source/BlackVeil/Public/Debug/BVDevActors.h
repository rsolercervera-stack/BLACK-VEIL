#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BVDevActors.generated.h"

class UStaticMeshComponent;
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
