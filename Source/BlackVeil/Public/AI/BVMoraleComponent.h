#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/BVTypes.h"
#include "BVMoraleComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVMoraleChanged, float, Morale01);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBVMoraleFleeRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBVMoraleSurrenderRequested);

/**
 * Fictional morale (gameplay state, not a real-world model). Personality
 * modifies how quickly morale reacts and which breaking point is crossed
 * first: fleeing or surrendering. AIController subscribes to the events.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVMoraleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVMoraleComponent();

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	void ApplyMoraleDelta(float Delta, FName ReasonId);

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	void NotifyDamaged(float Severity01);

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	void NotifyAllyIncapacitated();

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	void NotifyLoudStimulus(float Strength01);

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	void ResetMorale();

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	bool ShouldFlee() const { return Morale01 <= FleeThreshold; }

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	bool ShouldSurrender() const { return Morale01 <= SurrenderThreshold; }

	UFUNCTION(BlueprintCallable, Category = "BV|AI|Morale")
	float GetMorale01() const { return Morale01; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Morale")
	EBVPersonality Personality = EBVPersonality::Disciplined;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Morale")
	float FleeThreshold = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Morale")
	float SurrenderThreshold = 0.10f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Morale")
	float Morale01 = 1.0f;

	UPROPERTY(BlueprintAssignable, Category = "BV|AI|Morale|Events")
	FOnBVMoraleChanged OnMoraleChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|AI|Morale|Events")
	FOnBVMoraleFleeRequested OnFleeRequested;

	UPROPERTY(BlueprintAssignable, Category = "BV|AI|Morale|Events")
	FOnBVMoraleSurrenderRequested OnSurrenderRequested;

private:
	bool bFleeAnnounced = false;
	bool bSurrenderAnnounced = false;
	float GetPersonalitySensitivity() const;
	void SetMorale01(float NewValue, FName ReasonId);
};
