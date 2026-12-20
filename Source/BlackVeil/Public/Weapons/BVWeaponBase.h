#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BVWeaponBase.generated.h"

class UBVWeaponDefinition;
class UStaticMeshComponent;
class USpotLightComponent;

/**
 * Visual/physical representation of one weapon. Behaviour (ammo, states,
 * traces) lives in UBVWeaponComponent; this actor only carries the mesh,
 * a muzzle point and an optional flashlight spot light.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVWeaponBase : public AActor
{
	GENERATED_BODY()

public:
	ABVWeaponBase();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetWeaponDefinition(UBVWeaponDefinition* Definition);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetFlashlightEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetDroppedPhysicsEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	FVector GetMuzzleWorldLocation() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<USceneComponent> MuzzleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<USpotLightComponent> FlashlightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<UBVWeaponDefinition> WeaponDefinition;

protected:
	virtual void BeginPlay() override;
};
