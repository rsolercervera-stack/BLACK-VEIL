#pragma once

#include "CoreMinimal.h"
#include "Characters/BVCharacterBase.h"
#include "BVTestCharacter.generated.h"

/**
 * Laboratory target character. Capsule + body-condition logic always work;
 * skeletal ragdoll works as soon as a SkeletalMesh + PhysicsAsset +
 * AnimBP + RegionProfile DA are assigned in the editor. Until then it is
 * explicitly a capsule proxy (see KNOWN_ISSUES), never a fake skeleton.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVTestCharacter : public ABVCharacterBase
{
	GENERATED_BODY()

public:
	ABVTestCharacter();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	void ResetTestCharacter();

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	void SetSpawnTransform(const FTransform& NewTransform);

	UFUNCTION(BlueprintCallable, Category = "BV|Lab")
	FTransform GetSpawnTransform() const { return SpawnTransform; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Lab")
	FTransform SpawnTransform;
};
