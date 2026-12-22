#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "BVGameState.generated.h"

/** Shared world state visible to gameplay systems: mission id and elapsed mission time. */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ABVGameState();

	UPROPERTY(BlueprintReadWrite, Category = "BV|Campaign")
	FName ActiveMissionId = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Campaign")
	FName ActiveCheckpointId = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Campaign")
	float MissionElapsedSeconds = 0.0f;
};
