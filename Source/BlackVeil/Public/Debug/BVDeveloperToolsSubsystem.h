#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BVDeveloperToolsSubsystem.generated.h"

class ABVResettableProp;
class ABVTestCharacter;
class ABVCharacterBase;
class ABVTrainingTarget;

/**
 * Development-only laboratory controls (F1 menu + exec commands).
 * Everything here is a no-op in Shipping: the player controller gates calls,
 * and this subsystem refuses to act when UE_BUILD_SHIPPING is defined.
 * Metrics that cannot be measured are reported as N/D, never invented.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVDeveloperToolsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	ABVTestCharacter* SpawnTestCharacterAtNextSpawnPoint();

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void ResetAllTestCharacters();

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void ResetLaboratory();

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void RegisterResettableProp(ABVResettableProp* Prop);

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void RegisterTestCharacter(ABVTestCharacter* Character);

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void RegisterTrainingTarget(ABVTrainingTarget* Target);

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void ResetAllTargets();

	/** Enables the weapon component's per-shot diagnostics on the player pawn. */
	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void SetFireDiagnosticsEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	bool IsFireDiagnosticsEnabled() const { return bFireDiagnosticsEnabled; }

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	ABVTestCharacter* GetLastTestCharacter() const { return LastTestCharacter.Get(); }

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void SetSimulationTimeScale(float NewTimeScale);

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	float GetSimulationTimeScale() const { return SimulationTimeScale; }

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void ToggleFreeCamera();

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	bool IsFreeCameraOn() const { return bFreeCameraOn; }

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	void ResetPlayerBody();

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	FText GetBodyDebugSummary() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Dev|Lab")
	bool IsDevelopmentBuild() const;

private:
	TArray<TWeakObjectPtr<ABVResettableProp>> ResettableProps;
	TArray<TWeakObjectPtr<ABVTestCharacter>> TestCharacters;
	TArray<TWeakObjectPtr<ABVTrainingTarget>> TrainingTargets;
	bool bFireDiagnosticsEnabled = false;
	TWeakObjectPtr<ABVTestCharacter> LastTestCharacter;
	TWeakObjectPtr<ABVCharacterBase> CachedPlayerCharacter;

	float SimulationTimeScale = 1.0f;
	bool bFreeCameraOn = false;
	float StoredGravityScale = 1.0f;
	int32 FallbackSpawnCounter = 0;

	ABVCharacterBase* GetPlayerCharacterCached();
	FTransform GetFallbackSpawnTransform() const;
	void PruneInvalidEntries();
};
