#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/BVTypes.h"
#include "BVMissionDefinition.generated.h"

USTRUCT(BlueprintType)
struct BLACKVEIL_API FBVObjectiveDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FName ObjectiveId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	EBVObjectiveType Type = EBVObjectiveType::Custom;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	bool bOptional = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	int32 Priority = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	TArray<FName> PrerequisiteObjectiveIds;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FName CheckpointId = NAME_None;
};

/** Data-only mission definition (objectives graph). Runtime state lives in UBVMissionSubsystem. */
UCLASS(BlueprintType, Blueprintable)
class BLACKVEIL_API UBVMissionDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FName MissionId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Mission")
	TArray<FBVObjectiveDefinition> Objectives;
};
