#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BVSaveSubsystem.generated.h"

class UBVSaveGame;

/**
 * Rotating-slot SaveGame writer/reader.
 * Two alternating slots ("BlackVeil_Save_0/1") are used so a corrupted or
 * interrupted write keeps the previous good save available. Integrity is
 * validated by version + timestamp before a load is handed to gameplay.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 CurrentSaveVersion = 1;
	static constexpr int32 NumRotatingSlots = 2;

	UFUNCTION(BlueprintCallable, Category = "BV|Save")
	bool SaveToRotatingSlot(UBVSaveGame* SaveData);

	UFUNCTION(BlueprintCallable, Category = "BV|Save")
	UBVSaveGame* LoadMostRecentValidSave() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Save")
	bool DoesAnySaveExist() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Save")
	FString GetSlotName(int32 SlotIndex) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Save")
	bool ValidateSaveData(const UBVSaveGame* SaveData) const;

private:
	bool LoadSlot(int32 SlotIndex, UBVSaveGame*& OutSave) const;
};
