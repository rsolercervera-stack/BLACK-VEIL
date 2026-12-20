#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BVInteractableInterface.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UBVInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

class IBVInteractableInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BV|Interaction")
	void BVInteract(AActor* Interactor);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BV|Interaction")
	bool BVCanInteract(AActor* Interactor);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BV|Interaction")
	FText BVGetInteractionPrompt();

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "BV|Interaction")
	float BVGetInteractionDurationSeconds();
};
