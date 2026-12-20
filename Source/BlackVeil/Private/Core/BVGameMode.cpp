#include "Core/BVGameMode.h"
#include "Core/BVGameState.h"
#include "Core/BVPlayerController.h"
#include "Core/BVPlayerState.h"
#include "Characters/BVPlayerCharacter.h"

ABVGameMode::ABVGameMode()
{
	PlayerControllerClass = ABVPlayerController::StaticClass();
	DefaultPawnClass = ABVPlayerCharacter::StaticClass();
	PlayerStateClass = ABVPlayerState::StaticClass();
	GameStateClass = ABVGameState::StaticClass();
}

void ABVGameMode::BeginPlay()
{
	Super::BeginPlay();
}
