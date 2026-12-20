#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Damage/BVHitInfo.h"
#include "TimerManager.h"
#include "BVPhysicalReactionComponent.generated.h"

class ABVCharacterBase;

UENUM(BlueprintType)
enum class EBVPhysicsReactionState : uint8
{
	Animated			UMETA(DisplayName = "Animated"),
	HitReaction			UMETA(DisplayName = "Hit Reaction"),
	PartialPhysics		UMETA(DisplayName = "Partial Physics"),
	BalanceCorrection	UMETA(DisplayName = "Balance Correction"),
	Stumbling			UMETA(DisplayName = "Stumbling"),
	Falling				UMETA(DisplayName = "Falling"),
	FullRagdoll			UMETA(DisplayName = "Full Ragdoll"),
	Grounded			UMETA(DisplayName = "Grounded"),
	Incapacitated		UMETA(DisplayName = "Incapacitated"),
	Recovery			UMETA(DisplayName = "Recovery"),
	GetUp				UMETA(DisplayName = "Get Up"),
	InactiveRagdoll		UMETA(DisplayName = "Inactive Ragdoll")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVPhysicsStateChanged, EBVPhysicsReactionState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVHitFlinch, EBVBodyRegion, Region, float, Intensity);

/**
 * Physics reaction layer (progressive phases from the master directive):
 *  Phase 1: localised flinch / stumble / full ragdoll with capsule handling.
 *  Phase 2: partial simulation below one bone (arms), timed and released.
 *  Phase 3+: balance/get-up hooks are exposed as states; full active-ragdoll
 *  balancing is intentionally NOT faked before a valid skeleton exists.
 * All impulses are clamped. Bodies are velocity-checked for NaN and settled
 * bodies stop being a gameplay blocker (Grounded state) instead of vibrating.
 */
UCLASS(ClassGroup = (BlackVeil), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVPhysicalReactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVPhysicalReactionComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	void ReactToHit(const FBVHitInfo& HitInfo, EBVRegionState ResultingRegionState, EBVBodyGlobalState ResultingGlobalState);

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	bool EnterFullRagdoll(const FVector& Impulse, const FVector& HitLocation, FName HitBone);

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	void EnterPartialPhysics(FName BoneName, float DurationSeconds);

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	bool TryRecoverFromRagdoll();

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	bool ResetToAnimatedPerformingGetUpCheck();

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	void SetReactionState(EBVPhysicsReactionState NewState);

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	EBVPhysicsReactionState GetReactionState() const { return ReactionState; }

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	bool IsInFullRagdoll() const { return ReactionState == EBVPhysicsReactionState::FullRagdoll || ReactionState == EBVPhysicsReactionState::Grounded; }

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	bool CanRecoverNow() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Physics")
	void StopAllPhysicsReactions();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	float MaxImpulseMagnitude = 650.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	float MaxBodySpeed = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	float SettleSpeedThreshold = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	float SettleDurationSeconds = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	int32 MaxSimultaneousFullRagdolls = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Physics|Limits")
	float FullRagdollIntensityThreshold = 0.85f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Physics")
	EBVPhysicsReactionState ReactionState = EBVPhysicsReactionState::Animated;

	UPROPERTY(BlueprintAssignable, Category = "BV|Physics|Events")
	FOnBVPhysicsStateChanged OnPhysicsStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Physics|Events")
	FOnBVHitFlinch OnHitFlinch;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Physics")
	bool bHasValidPhysicsBody = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Physics")
	float RagdollSeconds = 0.0f;

private:
	TWeakObjectPtr<ABVCharacterBase> OwnerCharacter;
	TWeakObjectPtr<USkeletalMeshComponent> MeshComponent;
	FName PartialPhysicsBone = NAME_None;
	FVector PreRagdollCapsuleLocation = FVector::ZeroVector;
	float SettleTimerSeconds = 0.0f;
	float VelocityClampTimerSeconds = 0.0f;
	bool bCountedInGlobalRagdollBudget = false;
	FTimerHandle PartialPhysicsTimerHandle;
	FTimerHandle StumbleTimerHandle;

	void ResolveMesh();
	FName GetRootBone(FBVHitInfo* OutInfo = nullptr) const;
	bool CheckHeadroomAt(const FVector& CapsuleLocation) const;
	bool TraceGroundBelow(const FVector& FromLocation, FVector& OutGroundPoint) const;
	void FinishPartialPhysics();
	void FinishStumble();
	void ApplyClampedImpulse(const FVector& DesiredImpulse, const FVector& Location, FName Bone);
	void ReleaseGlobalRagdollBudget();
};
