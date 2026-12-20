#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Damage/BVBodyTypes.h"
#include "BVRegionProfile.generated.h"

/**
 * Editable skeleton mapping: bone name -> logical body region, plus the
 * primary bone used for partial-physics reactions per region.
 * Skeleton bone names differ between assets; this asset is the single place
 * that adapts a skeleton to the gameplay regions. The game code never
 * hard-codes a skeleton's bone names.
 */
UCLASS(BlueprintType, Blueprintable)
class BLACKVEIL_API UBVRegionProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|Damage|Skeleton")
	TMap<FName, EBVBodyRegion> BoneToRegion;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "BV|Damage|Skeleton")
	TMap<EBVBodyRegion, FName> PrimaryBoneForRegion;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Damage|Skeleton")
	EBVBodyRegion FallbackRegion = EBVBodyRegion::Equipment;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Damage|Skeleton")
	FName RootBoneName = TEXT("pelvis");

	UFUNCTION(BlueprintCallable, Category = "BV|Damage|Skeleton")
	EBVBodyRegion ResolveRegion(FName BoneName) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage|Skeleton")
	FName GetPrimaryBoneForRegion(EBVBodyRegion Region) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage|Skeleton")
	bool HasBoneMapping(FName BoneName) const;
};
