#pragma once

#include "CoreMinimal.h"
#include "Perception/AIPerceptionComponent.h"
#include "BVPerceptionComponent.generated.h"

/**
 * Thin AIPerceptionComponent subclass: the single place where BLACK VEIL
 * perception components are created, so sense configuration stays consistent
 * across enemy/ally/civilian controllers.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVPerceptionComponent : public UAIPerceptionComponent
{
	GENERATED_BODY()

public:
	UBVPerceptionComponent();
};
