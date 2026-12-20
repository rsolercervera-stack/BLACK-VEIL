#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "BVPlayerState.generated.h"

/** Player identity data that survives pawn respawns within a session. */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ABVPlayerState();

	UPROPERTY(BlueprintReadWrite, Category = "BV|Player")
	FName ProfileId = TEXT("Profile_1");

	UPROPERTY(BlueprintReadWrite, Category = "BV|Player")
	bool bDeveloperModeEnabled = true;
};
