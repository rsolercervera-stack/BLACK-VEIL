#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/BVTypes.h"
#include "BVWeaponDefinition.generated.h"

class UStaticMesh;
class USoundBase;

/**
 * Data-only weapon definition. All gameplay numbers are fictional tuning
 * values for BLACK VEIL, not real-world ballistic data. One definition asset
 * per weapon; behaviour is shared by UBVWeaponComponent.
 */
UCLASS(BlueprintType, Blueprintable)
class BLACKVEIL_API UBVWeaponDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|Weapon|Identity")
	FName WeaponId = TEXT("VXR-4");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|Weapon|Identity")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|Weapon|Identity")
	EBVWeaponCategory Category = EBVWeaponCategory::AssaultRifle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float VirtualWeight = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	int32 MagazineSize = 30;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	int32 StartingReserveAmmo = 120;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float RoundsPerMinute = 700.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float ReloadDurationSeconds = 1.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float EmptyReloadDurationSeconds = 2.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float EquipDurationSeconds = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	float AimTransitionSeconds = 0.18f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	EBVFireMode DefaultFireMode = EBVFireMode::FullAuto;

	// U2: links this definition to a JSON weapon in Content/BlackVeil/Data
	// (UBVWeaponDataSubsystem). NAME_None means "use WeaponId". When a JSON
	// entry exists, its damage profile, spread/recoil patterns, ballistics
	// type and handling numbers drive the component at runtime.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Data")
	FName WeaponDataId = NAME_None;

	// U2: mirrored from the JSON ballistics section for definitions built
	// from JSON (legacy DA assets leave these at defaults and keep working).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Data|Ballistics")
	FName BallisticsType = TEXT("hitscan");

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Data|Ballistics")
	int32 Pellets = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Data|Ballistics")
	float WeaponRangeMeters = 0.0f; // <= 0: legacy 120 m trace

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	bool bSupportsAuto = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Gameplay")
	bool bSupportsSemi = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Spread")
	float BaseSpreadDegrees = 1.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Spread")
	float AimSpreadMultiplier = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Spread")
	float MoveSpreadMultiplier = 2.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Damage")
	float NormalizedDamageIntensity = 0.55f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Damage")
	float ImpactImpulseStrength = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|FX")
	float VisualRecoilPitchDegrees = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|FX")
	float VisualRecoilBackCentimeters = 2.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<UStaticMesh> WeaponMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<UStaticMesh> WorldMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<USoundBase> FireSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<USoundBase> ReloadSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<USoundBase> DryFireSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	TSoftObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	FVector ViewmodelLocation = FVector(38.0f, 16.0f, -17.0f); // HOTFIX 022: hipfire lower-right; whole silhouette ahead of the camera

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Weapon|Assets")
	FRotator ViewmodelRotation = FRotator::ZeroRotator;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	float GetFireIntervalSeconds() const
	{
		return (RoundsPerMinute > 0.0f) ? (60.0f / RoundsPerMinute) : 0.1f;
	}
};

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVWeaponInstanceState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon")
	FName WeaponId = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon")
	int32 MagazineAmmo = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon")
	EBVFireMode CurrentFireMode = EBVFireMode::SemiAuto;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon")
	bool bFlashlightOn = false;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon")
	bool bInitialized = false;

	// U2: attachment ids fitted to this weapon (one per attachment slot).
	UPROPERTY(BlueprintReadWrite, Category = "BV|Weapon|Attachments")
	TArray<FName> AttachedAttachmentIds;
};
