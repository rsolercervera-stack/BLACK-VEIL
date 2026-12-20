#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AISenseTypes.h"
#include "GenericTeamAgentInterface.h"
#include "Core/BVTypes.h"
#include "Damage/BVHitInfo.h"
#include "BVAIController.generated.h"

class UBVPerceptionComponent;
class UBVMoraleComponent;
class ABVCharacterBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVAIStateChanged, EBVAIState, NewState);

/**
 * BLACK VEIL AI controller.
 * Perception-driven (sight + hearing) with temporal memory of the last
 * stimulus: the AI only knows what it can sense or what gameplay told it.
 * No omniscient knowledge of the player position. Body state gates behaviour:
 * an incapacitated pawn stops, clears focus and never attacks.
 */
UCLASS(Blueprintable, BlueprintType, config = Game)
class BLACKVEIL_API ABVAIController : public AAIController
{
	GENERATED_BODY()

public:
	ABVAIController();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPossess(APawn* InPawn) override;

	// IGenericTeamAgentInterface (via AController)
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;
	virtual const FGenericTeamId& GetGenericTeamId() const override;
	virtual void SetGenericTeamId(const FGenericTeamId& TeamID) override;

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void SetAIState(EBVAIState NewState);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	EBVAIState GetAIState() const { return CurrentState; }

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void SetFollowTarget(AActor* NewTarget, const FVector& WorldOffset);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void SetSquadOrder(EBVSquadOrder Order, AActor* FocusActor);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void HandleSquadOrderChanged(EBVSquadOrder Order, AActor* FocusActor);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void CommandInvestigatePoint(const FVector& Point);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void CommandFleeFrom(const FVector& ThreatLocation);

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void CommandSurrender();

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	void StopAllBehavior();

	UFUNCTION(BlueprintCallable, Category = "BV|AI")
	bool HasLineOfSightTo(AActor* Target) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Perception")
	float SightRadius = 1600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Perception")
	float LoseSightRadius = 2200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Perception")
	float HearingRadius = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Perception")
	float MemoryDurationSeconds = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Combat")
	float AttackIntervalSeconds = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|AI|Combat")
	float EngageRangeCentimeters = 2500.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI")
	TObjectPtr<UBVPerceptionComponent> BVPerceptionComponent;

	UPROPERTY(BlueprintAssignable, Category = "BV|AI|Events")
	FOnBVAIStateChanged OnAIStateChanged;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI")
	EBVAIState CurrentState = EBVAIState::Idle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI")
	FVector LastKnownStimulusLocation = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI")
	float TimeSinceLastStimulus = 999.0f;

private:
	TWeakObjectPtr<AActor> CurrentStimulusActor;
	TWeakObjectPtr<AActor> FollowTargetActor;
	FVector FollowWorldOffset = FVector::ZeroVector;
	float SensorTimerSeconds = 0.0f;
	float AttackTimerSeconds = 0.0f;
	FGenericTeamId TeamId = FGenericTeamId(2);

	UFUNCTION()
	void HandleTargetPerceptionUpdated(FAITargetID TargetID, FTargetPerceptionUpdateData Data);

	UFUNCTION()
	void HandlePawnDamaged(FBVHitInfo HitInfo, EBVRegionState ResultingState);

	UFUNCTION()
	void HandlePawnIncapacitated(EBVBodyRegion CausingRegion);

	UFUNCTION()
	void HandleMoraleFleeRequested();

	UFUNCTION()
	void HandleMoraleSurrenderRequested();

	UFUNCTION()
	void HandleSquadOrderChanged(EBVSquadOrder Order, AActor* FocusActor);

	bool IsHostileTowards(const AActor* Other) const;
	bool IsCivilianPawn() const;
	ABVCharacterBase* GetBVPawn() const;
	UBVMoraleComponent* GetMoraleComponent() const;
	void ProcessSensorTick(float DeltaSeconds);
	void TryAttackCurrentTarget(float DeltaSeconds);
	void StartFleeMovement(const FVector& ThreatLocation);
};
