#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BVGameMode.generated.h"

/**
 * Single-player game mode. Deliberately based on AGameModeBase (not AGameMode)
 * because BLACK VEIL is offline single-player first; preparing networking later
 * is done through component/gameplay separation, not a match state machine.
 */
UCLASS(Blueprintable, BlueprintType, config = Game)
class BLACKVEIL_API ABVGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABVGameMode();

	/** Spawns/wires the configured test-character spawner if one is placed in the level config. */
	virtual void BeginPlay() override;
};
