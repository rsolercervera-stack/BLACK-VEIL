#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BVInventoryComponent.generated.h"

/**
 * Minimal deterministic item counter owned by a character/pawn.
 * Weapon reserve ammunition lives here; magazines live in the weapon
 * component. This separation prevents magazine duplication on reload.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVInventoryComponent();

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	void AddItem(FName ItemId, int32 Count);

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	bool RemoveItem(FName ItemId, int32 Count);

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	int32 GetItemCount(FName ItemId) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	bool HasItem(FName ItemId, int32 MinimumCount = 1) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	void SetItemCount(FName ItemId, int32 Count);

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	void ClearAll();

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	TMap<FName, int32> ExportCounts() const { return ItemCounts; }

	UFUNCTION(BlueprintCallable, Category = "BV|Inventory")
	void ImportCounts(const TMap<FName, int32>& Counts);

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVInventoryChanged, FName, ItemId, int32, NewCount);
	UPROPERTY(BlueprintAssignable, Category = "BV|Inventory")
	FOnBVInventoryChanged OnInventoryChanged;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Inventory")
	TMap<FName, int32> ItemCounts;
};
