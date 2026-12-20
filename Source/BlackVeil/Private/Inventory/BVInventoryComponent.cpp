#include "Inventory/BVInventoryComponent.h"

UBVInventoryComponent::UBVInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBVInventoryComponent::AddItem(FName ItemId, int32 Count)
{
	if (ItemId.IsNone() || Count == 0)
	{
		return;
	}
	const int32 NewCount = FMath::Max(0, GetItemCount(ItemId) + Count);
	ItemCounts.Add(ItemId, NewCount);
	OnInventoryChanged.Broadcast(ItemId, NewCount);
}

bool UBVInventoryComponent::RemoveItem(FName ItemId, int32 Count)
{
	if (ItemId.IsNone() || Count <= 0 || GetItemCount(ItemId) < Count)
	{
		return false;
	}
	const int32 NewCount = GetItemCount(ItemId) - Count;
	ItemCounts.Add(ItemId, NewCount);
	OnInventoryChanged.Broadcast(ItemId, NewCount);
	return true;
}

int32 UBVInventoryComponent::GetItemCount(FName ItemId) const
{
	const int32* Found = ItemCounts.Find(ItemId);
	return Found ? *Found : 0;
}

bool UBVInventoryComponent::HasItem(FName ItemId, int32 MinimumCount) const
{
	return GetItemCount(ItemId) >= FMath::Max(1, MinimumCount);
}

void UBVInventoryComponent::SetItemCount(FName ItemId, int32 Count)
{
	if (ItemId.IsNone())
	{
		return;
	}
	const int32 Clamped = FMath::Max(0, Count);
	ItemCounts.Add(ItemId, Clamped);
	OnInventoryChanged.Broadcast(ItemId, Clamped);
}

void UBVInventoryComponent::ClearAll()
{
	ItemCounts.Empty();
	OnInventoryChanged.Broadcast(NAME_None, 0);
}

void UBVInventoryComponent::ImportCounts(const TMap<FName, int32>& Counts)
{
	ItemCounts.Reset();
	for (const TPair<FName, int32>& Pair : Counts)
	{
		if (!Pair.Key.IsNone())
		{
			ItemCounts.Add(Pair.Key, FMath::Max(0, Pair.Value));
		}
	}
	OnInventoryChanged.Broadcast(NAME_None, 0);
}
