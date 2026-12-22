#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BVInteractionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVInteractionFocusChanged, const FText&, Prompt, bool, bHasFocus);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVInteractionProgressChanged, float, Progress01);

/**
 * Centre-screen interaction trace.
 * Runs on a throttled timer (not every frame). The first blocking hit decides
 * focus, so interaction through walls is impossible. Instant interactions
 * execute on press; timed interactions need the key held and cancel cleanly
 * when released or when focus is lost.
 */
UCLASS(ClassGroup = (BlackVeil), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVInteractionComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	bool TryBeginInteract();

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	void CancelHoldInteract();

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	void RefreshFocusNow();

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	bool HasFocus() const { return FocusedActor.IsValid(); }

	UFUNCTION(BlueprintCallable, Category = "BV|Interaction")
	FText GetFocusedPrompt() const { return FocusedPrompt; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	float MaxInteractDistance = 220.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Interaction")
	float TraceIntervalSeconds = 0.1f;

	UPROPERTY(BlueprintAssignable, Category = "BV|Interaction|Events")
	FOnBVInteractionFocusChanged OnInteractionFocusChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Interaction|Events")
	FOnBVInteractionProgressChanged OnInteractionProgressChanged;

private:
	TWeakObjectPtr<AActor> FocusedActor;
	TWeakObjectPtr<AActor> HoldTargetActor;
	FText FocusedPrompt;
	float TraceTimerSeconds = 0.0f;
	float HoldElapsedSeconds = 0.0f;
	bool bHoldingInteract = false;

	void UpdateFocus();
	void SetFocus(AActor* NewActor, const FText& Prompt);
	void CompleteHoldInteract();
};
