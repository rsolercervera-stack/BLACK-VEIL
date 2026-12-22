#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/BVInteractableInterface.h"
#include "Damage/BVHitInfo.h" // HOTFIX 023C: IBVDamageableInterface (door)
#include "BVInteractableActor.generated.h"

class UStaticMeshComponent;

/**
 * Base placeable interactable (lever, terminal, pickup point, ...).
 * The mesh is assigned in the editor; logic/state lives here so save data
 * only needs PersistentId + booleans.
 */
UCLASS(Blueprintable, BlueprintType, Abstract)
class BLACKVEIL_API ABVInteractableActor : public AActor, public IBVInteractableInterface
{
	GENERATED_BODY()

public:
	ABVInteractableActor();

	virtual void BVInteract_Implementation(AActor* Interactor) override;
	virtual bool BVCanInteract_Implementation(AActor* Interactor) override;
	virtual FText BVGetInteractionPrompt_Implementation() override;
	virtual float BVGetInteractionDurationSeconds_Implementation() override;

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	void SetBlocked(bool bNewBlocked) { bIsBlocked = bNewBlocked; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Interaction")
	TObjectPtr<UStaticMeshComponent> InteractableMeshComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	FName PersistentId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	FText PromptText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	float InteractDurationSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	bool bIsBlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	bool bOneShot = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Interaction")
	bool bHasBeenUsed = false;
};

/**
 * Hinged door. The actor origin is the hinge line; the mesh is offset by half
 * its width. Rotation is interpolated in Tick (no physics push on the player).
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVDoorActor : public ABVInteractableActor, public IBVDamageableInterface
{
	GENERATED_BODY()

public:
	ABVDoorActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BVInteract_Implementation(AActor* Interactor) override;
	virtual bool BVCanInteract_Implementation(AActor* Interactor) override;
	virtual FText BVGetInteractionPrompt_Implementation() override;

	// HOTFIX 023C: a shot door swings open (shootable knob/latch).
	virtual EBVRegionState ApplyBVHit_Implementation(FBVHitInfo HitInfo) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction|Door")
	void SetOpenState(bool bOpen, bool bInstant = false);

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction|Door")
	bool GetIsOpen() const { return bIsOpen; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction|Door")
	float DoorWidthCentimeters = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction|Door")
	float DoorHeightCentimeters = 210.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction|Door")
	float OpenAngleDegrees = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction|Door")
	float OpenSpeed = 3.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Interaction|Door")
	bool bIsOpen = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Interaction|Door")
	float CurrentAngleDegrees = 0.0f;
};
