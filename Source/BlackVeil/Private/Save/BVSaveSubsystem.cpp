#include "Save/BVSaveSubsystem.h"
#include "Core/BVLog.h"
#include "Save/BVSaveGame.h"
#include "Kismet/GameplayStatics.h"

FString UBVSaveSubsystem::GetSlotName(int32 SlotIndex) const
{
	return FString::Printf(TEXT("BlackVeil_Save_%d"), FMath::Clamp(SlotIndex, 0, NumRotatingSlots - 1));
}

bool UBVSaveSubsystem::ValidateSaveData(const UBVSaveGame* SaveData) const
{
	if (!SaveData)
	{
		return false;
	}
	// Future saves with a higher version are rejected cleanly instead of crashing.
	if (SaveData->SaveVersion > CurrentSaveVersion || SaveData->SaveVersion < 1)
	{
		UE_LOG(LogBVSave, Warning, TEXT("BLACK VEIL save rejected: unsupported version %d (expected <= %d)."),
			SaveData->SaveVersion, CurrentSaveVersion);
		return false;
	}
	return true;
}

bool UBVSaveSubsystem::LoadSlot(int32 SlotIndex, UBVSaveGame*& OutSave) const
{
	OutSave = nullptr;
	const FString SlotName = GetSlotName(SlotIndex);
	if (!UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		return false;
	}
	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(SlotName, 0);
	OutSave = Cast<UBVSaveGame>(Loaded);
	return OutSave && ValidateSaveData(OutSave);
}

bool UBVSaveSubsystem::DoesAnySaveExist() const
{
	UBVSaveGame* Ignored = nullptr;
	return LoadSlot(0, Ignored) || LoadSlot(1, Ignored);
}

UBVSaveGame* UBVSaveSubsystem::LoadMostRecentValidSave() const
{
	UBVSaveGame* Slot0 = nullptr;
	UBVSaveGame* Slot1 = nullptr;
	const bool bHas0 = LoadSlot(0, Slot0);
	const bool bHas1 = LoadSlot(1, Slot1);

	if (bHas0 && bHas1)
	{
		return (Slot1->SavedAtUtc > Slot0->SavedAtUtc) ? Slot1 : Slot0;
	}
	if (bHas0)
	{
		return Slot0;
	}
	if (bHas1)
	{
		return Slot1;
	}
	return nullptr;
}

bool UBVSaveSubsystem::SaveToRotatingSlot(UBVSaveGame* SaveData)
{
	if (!ValidateSaveData(SaveData))
	{
		UE_LOG(LogBVSave, Error, TEXT("BLACK VEIL refusing to write an invalid save object."));
		return false;
	}

	// Choose the older (or missing) slot so the newest good save survives a failed write.
	UBVSaveGame* Slot0 = nullptr;
	UBVSaveGame* Slot1 = nullptr;
	const bool bHas0 = LoadSlot(0, Slot0);
	const bool bHas1 = LoadSlot(1, Slot1);

	int32 TargetSlot = 0;
	if (bHas0 && bHas1)
	{
		TargetSlot = (Slot0->SavedAtUtc <= Slot1->SavedAtUtc) ? 0 : 1;
	}
	else if (bHas0)
	{
		TargetSlot = 1;
	}
	else if (bHas1)
	{
		TargetSlot = 0;
	}

	SaveData->SaveVersion = CurrentSaveVersion;
	SaveData->SavedAtUtc = FDateTime::UtcNow();

	const FString SlotName = GetSlotName(TargetSlot);
	const bool bSaved = UGameplayStatics::SaveGameToSlot(SaveData, SlotName, 0);
	UE_LOG(LogBVSave, Log, TEXT("BLACK VEIL save written to slot %s -> %s"), *SlotName, bSaved ? TEXT("OK") : TEXT("FAILED"));
	return bSaved;
}
