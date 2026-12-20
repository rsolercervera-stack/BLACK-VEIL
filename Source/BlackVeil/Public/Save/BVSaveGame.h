#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Settings/BVGameSettings.h"
#include "Damage/BVBodyTypes.h"
#include "BVSaveGame.generated.h"

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVObjectiveSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FName ObjectiveId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	EBVObjectiveState State = EBVObjectiveState::Hidden;
};

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVMissionSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FName MissionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TArray<FBVObjectiveSnapshot> Objectives;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FName CheckpointId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	float MissionTimeSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	int32 CiviliansProtected = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	int32 CiviliansHarmed = 0;
};

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVCharacterSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FName PersistentId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TMap<EBVBodyRegion, EBVRegionState> RegionStates;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	EBVBodyGlobalState GlobalState = EBVBodyGlobalState::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FRotator Rotation = FRotator::ZeroRotator;
};

/**
 * Single SaveGame payload. Stores stable IDs only: never direct pointers to
 * runtime actors, and never the exact simulated physics state of the level.
 */
UCLASS(BlueprintType)
class BLACKVEIL_API UBVSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	int32 SaveVersion = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FString ProfileName = TEXT("Profile_1");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FDateTime SavedAtUtc;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FBVGameSettings Settings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	FBVMissionSnapshot Mission;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TArray<FBVCharacterSnapshot> Characters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TMap<FName, int32> InventoryItems;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TMap<FName, int32> WeaponMagazines;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TMap<FName, int32> WeaponReserveAmmo;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TArray<FName> CompletedEventIds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Save")
	TMap<FName, bool> RelevantDoorStates;
};
