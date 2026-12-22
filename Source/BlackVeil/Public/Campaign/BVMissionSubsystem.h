#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Campaign/BVMissionDefinition.h"
#include "Save/BVSaveGame.h"
#include "BVMissionSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVObjectiveStateChanged, FName, ObjectiveId, EBVObjectiveState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVMissionCompleted, FName, MissionId);

/**
 * Runtime mission state machine over a UBVMissionDefinition graph.
 * Progress is keyed by stable objective IDs (never by Level Blueprint or by
 * actor pointers), which is what makes SaveGame/checkpoint restore possible.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVMissionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	bool StartMission(UBVMissionDefinition* Definition);

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	void SetObjectiveState(FName ObjectiveId, EBVObjectiveState NewState);

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	bool CompleteObjective(FName ObjectiveId);

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	bool FailObjective(FName ObjectiveId);

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	EBVObjectiveState GetObjectiveState(FName ObjectiveId) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	TArray<FName> GetActiveObjectiveIds() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	FText GetCurrentObjectiveSummary() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	bool IsMissionComplete() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	void SetCheckpoint(FName CheckpointId);

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	FName GetCurrentCheckpointId() const { return CurrentCheckpointId; }

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	void ExportSnapshot(FBVMissionSnapshot& OutSnapshot) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Mission")
	void ImportSnapshot(const FBVMissionSnapshot& Snapshot);

	UPROPERTY(BlueprintAssignable, Category = "BV|Mission|Events")
	FOnBVObjectiveStateChanged OnObjectiveStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Mission|Events")
	FOnBVMissionCompleted OnMissionCompleted;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Mission")
	TObjectPtr<UBVMissionDefinition> ActiveDefinition;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Mission")
	TMap<FName, EBVObjectiveState> ObjectiveStates;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Mission")
	FName CurrentCheckpointId = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Mission")
	bool bMissionCompletedAnnounced = false;

private:
	const FBVObjectiveDefinition* FindDefinition(FName ObjectiveId) const;
	void RefreshAvailability();
	void AnnounceIfComplete();
};
