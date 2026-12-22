#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapons/BVWeaponDefinition.h"
#include "Core/BVTypes.h"
#include "TimerManager.h"
#include "BVWeaponComponent.generated.h"

class ABVWeaponBase;
class ABVImpactFlashActor;
class UBVInventoryComponent;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVAmmoChanged, int32, MagazineAmmo, int32, ReserveAmmo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVWeaponStateChanged, EBVWeaponState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVWeaponEquipped, FName, WeaponId, FText, DisplayName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBVFireModeChanged, EBVFireMode, NewMode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnBVSurfaceImpact, FVector, Location, FVector, Normal, EBVSurfaceType, Surface);

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBVWeaponFiredNative, FName, FVector);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBVHitConfirmedNative, FVector);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBVWeaponDroppedNative, FName);

/**
 * Modular weapon system: one shared behaviour, data-driven definitions.
 * Owns the slot list, per-weapon magazine state, fire-mode state machine,
 * reload/equip/inspect timers and the hitscan trace used by the prototype.
 * Reserve ammunition is stored in UBVInventoryComponent; magazines live here,
 * which structurally prevents reload duplication.
 *
 * State machine guard: firing/reloading/switching are mutually exclusive.
 * Timers are cleared on drop/switch/destroy so no timer can outlive the weapon.
 */
UCLASS(ClassGroup = (BlackVeil), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVWeaponComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool EquipSlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool EquipById(FName WeaponId);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void CycleNextWeapon();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetAimingInput(bool bNewAiming);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void OnTriggerPressed();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void OnTriggerReleased();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool StartReload();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void InspectWeapon();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void CycleFireMode();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void ToggleFlashlight();

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void DropCurrentWeapon(bool bSimulateDrop);

	/** AI entry point: fires one round from the pawn toward a world point. */
	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool FireAtPoint(const FVector& TargetPoint);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool HasCurrentWeapon() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	EBVWeaponState GetWeaponState() const { return WeaponState; }

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	EBVFireMode GetCurrentFireMode() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	int32 GetMagazineAmmo() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	int32 GetReserveAmmo() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	int32 GetMagazineSize() const; // HOTFIX 023D: drives segmented mag bar

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	FName GetCurrentWeaponId() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	UBVWeaponDefinition* GetCurrentDefinition() const { return CurrentDefinition.Get(); }

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	FText GetCurrentDisplayName() const;

	/** Recent-fire bloom (0..1) decaying after the last shot. */
	float HeatBloom = 0.0f;

	/** Spread used by the trace; drives HUD crosshair expansion. */
	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	float GetCurrentSpreadDegrees() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon|Diagnostics")
	void SetFireDiagnosticsEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon|Diagnostics")
	bool IsFireDiagnosticsEnabled() const { return bFireDiagnosticsEnabled; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Weapon|Loadout")
	TArray<TObjectPtr<UBVWeaponDefinition>> WeaponDefinitions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Weapon|Loadout")
	int32 StartingSlotIndex = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	EBVWeaponState WeaponState = EBVWeaponState::Unequipped;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Weapon|Diagnostics")
	bool bFireDiagnosticsEnabled = false;

	UPROPERTY(BlueprintAssignable, Category = "BV|Weapon|Events")
	FOnBVAmmoChanged OnAmmoChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Weapon|Events")
	FOnBVWeaponStateChanged OnWeaponStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Weapon|Events")
	FOnBVWeaponEquipped OnWeaponEquipped;

	UPROPERTY(BlueprintAssignable, Category = "BV|Weapon|Events")
	FOnBVFireModeChanged OnFireModeChanged;

	UPROPERTY(BlueprintAssignable, Category = "BV|Weapon|Events")
	FOnBVSurfaceImpact OnSurfaceImpact;

	FOnBVWeaponFiredNative OnWeaponFiredNative;
	FOnBVWeaponDroppedNative OnWeaponDroppedNative;
	FOnBVHitConfirmedNative OnHitConfirmedNative;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TMap<FName, FBVWeaponInstanceState> WeaponInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	int32 CurrentSlotIndex = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<ABVWeaponBase> CurrentWeaponActor;

	UPROPERTY(Transient)
	TWeakObjectPtr<UBVWeaponDefinition> CurrentDefinition;

private:
	bool bInstancesInitialized = false;
	bool bTriggerHeld = false;
	bool bAimingInput = false;
	float AimBlendAmount = 0.0f; // HOTFIX 022: hip->ADS viewmodel blend
	bool bAttachedToCamera = false;
	float NextFireWorldTime = 0.0f;
	int32 FireEventCounter = 0;

	FTimerHandle ReloadTimerHandle;
	FTimerHandle EquipTimerHandle;
	FTimerHandle InspectTimerHandle;
	FTimerHandle BlockedStateTimerHandle;

	// Procedural sway/recoil (viewmodel only; gameplay trace is unaffected).
	float RecoilPitchDegrees = 0.0f;
	float RecoilPitchVelocity = 0.0f;
	FVector RecoilOffset = FVector::ZeroVector;
	FVector RecoilVelocity = FVector::ZeroVector;
	FVector SwayOffset = FVector::ZeroVector;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	bool bHasLastControlRotation = false;

	UBVInventoryComponent* GetInventory() const;
	FBVWeaponInstanceState* GetCurrentInstance();
	const FBVWeaponInstanceState* GetCurrentInstance() const;
	UBVWeaponDefinition* GetDefinitionForSlot(int32 SlotIndex) const;
	void EnsureDefaultDefinitions();
	void InitializeInstancesIfNeeded();
	void SetWeaponState(EBVWeaponState NewState);
	void BroadcastAmmo();
	void ClearActionTimers();
	void FinishReload();
	void FinishEquip();
	void FinishInspect();
	void FinishBlocked();
	bool CanFireInCurrentState() const;
	bool PerformTraceFire(const FVector& Origin, const FVector& Direction);
	bool ExecuteFire(const FVector& Origin, const FVector& BaseDirection);
	EBVSurfaceType ResolveSurfaceType(const FHitResult& Hit) const;
	void ApplyRecoil();
	void UpdateViewmodelTransform(float DeltaTime);
	USoundBase* ResolveSound(const TSoftObjectPtr<USoundBase>& SoftSound, const TCHAR* FallbackPath) const;
	void SpawnImpactFlash(const FHitResult& Hit, EBVSurfaceType Surface);

	TArray<TWeakObjectPtr<ABVImpactFlashActor>> ImpactFlashPool;
	int32 NextImpactFlashIndex = 0;
};
