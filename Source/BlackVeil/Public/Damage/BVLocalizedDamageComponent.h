#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Damage/BVBodyTypes.h"
#include "Damage/BVHitInfo.h"
#include "Core/BVTypes.h"
#include "BVLocalizedDamageComponent.generated.h"

class UBVRegionProfile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnBVRegionStateChanged, EBVBodyRegion, Region, EBVRegionState, OldState, EBVRegionState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVBodyStateChanged, EBVBodyGlobalState, OldState, EBVBodyGlobalState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVIncapacitated, EBVBodyRegion, Region);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVMobilityChanged, float, MobilityFactor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVArmFunctionChanged, bool, bLeftArm, bool, bCanUse);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVHitProcessed, FBVHitInfo, HitInfo, EBVRegionState, ResultingState);

/**
 * Localised body-condition system. This is the signature system of BLACK VEIL:
 * there is intentionally NO global health bar. Each body region carries an
 * independent state; mobility, arm function and the global state are derived
 * from the region states. A hit never automatically equals death.
 *
 * Determinism: processing the same FBVHitInfo (same EventId) twice is a no-op
 * the second time, which makes automation tests reproducible.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVLocalizedDamageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVLocalizedDamageComponent();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	EBVRegionState ApplyHit(const FBVHitInfo& HitInfo);

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	EBVRegionState ApplyHitToRegion(EBVBodyRegion Region, float Intensity, int32 EventId = 0);

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	EBVBodyRegion ResolveHitRegion(const FBVHitInfo& HitInfo) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	void ResetAllRegions();

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	void SetRegionState(EBVBodyRegion Region, EBVRegionState NewState);

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	EBVRegionState GetRegionState(EBVBodyRegion Region) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	EBVBodyGlobalState GetGlobalState() const { return GlobalState; }

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	float GetMobilityFactor() const { return MobilityFactor; }

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	bool CanUseArm(bool bLeftArm) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	bool HasReliableGrip(bool bLeftArm) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	bool IsIncapacitated() const { return bIncapacitated; }

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	bool IsGroundedByInjury() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	void SetSurrendered(bool bNewSurrendered);

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	void SetRealismProfile(EBVRealismProfile NewProfile) { RealismProfile = NewProfile; }

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	TMap<EBVBodyRegion, EBVRegionState> ExportRegionStates() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Damage")
	void ImportRegionStates(const TMap<EBVBodyRegion, EBVRegionState>& States);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Damage|Profile")
	TObjectPtr<UBVRegionProfile> RegionProfile;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Damage|Profile")
	EBVRealismProfile RealismProfile = EBVRealismProfile::Tactical;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Damage|Profile")
	float CustomIntensityMultiplier = 1.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	EBVBodyGlobalState GlobalState = EBVBodyGlobalState::Normal;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	float MobilityFactor = 1.0f;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVRegionStateChanged OnRegionStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVBodyStateChanged OnBodyStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVIncapacitated OnIncapacitated;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVMobilityChanged OnMobilityChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVArmFunctionChanged OnArmFunctionChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Damage|Events")
	FOnBVHitProcessed OnHitProcessed;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	TMap<EBVBodyRegion, EBVRegionState> RegionStates;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	bool bIncapacitated = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	bool bDead = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Damage")
	bool bSurrendered = false;

private:
	TSet<int32> ProcessedEventIds;
	bool bCanUseLeftArmCached = true;
	bool bCanUseRightArmCached = true;

	EBVRegionState ApplyHitInternal(const FBVHitInfo& HitInfo);
	float GetRegionSensitivity(EBVBodyRegion Region) const;
	float GetProfileFactor() const;
	float SeverityOf(EBVRegionState State) const;
	float LegPenalty(bool bLeftLeg) const;
	void EnsureDefaults();
	void RecomputeDerivedState(EBVBodyRegion CausingRegion);
};
