#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/BVTypes.h"
#include "BVWeaponBase.generated.h"

class UBVWeaponDefinition;
class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;
class USpotLightComponent;
class UPointLightComponent;

/**
 * Visual/physical representation of one weapon. Behaviour (ammo, states,
 * traces) lives in UBVWeaponComponent; this actor only carries the mesh,
 * a muzzle point and an optional flashlight spot light.
 *
 * Presentation (Phase 013): when the definition has no assigned mesh yet,
 * a procedural modular viewmodel is built from engine basic shapes with a
 * recognisable silhouette per weapon category (receiver, barrel, magazine,
 * grip, stock, sights, muzzle device). Assigning a real mesh to the
 * definition hides the procedural group automatically, so final art never
 * requires code changes. FP arms are provisional shapes attached to the
 * procedural group and are labelled as such in documentation.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVWeaponBase : public AActor
{
	GENERATED_BODY()

public:
	ABVWeaponBase();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetWeaponDefinition(UBVWeaponDefinition* Definition);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetFlashlightEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	void SetDroppedPhysicsEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	FVector GetMuzzleWorldLocation() const;

	/** Short muzzle flash + light pulse. Called only for accepted shots. */
	UFUNCTION(BlueprintCallable, Category = "BV|Weapon|FX")
	void PlayMuzzleFlash();

	// U2: toggles procedural attachment parts (optic/scope/foregrip/suppressor).
	// Called by the weapon component after equip/attach/detach. No-op when a
	// real mesh asset replaces the procedural presentation.
	UFUNCTION(BlueprintCallable, Category = "BV|Weapon|Attachments")
	void SetAttachmentPresentation(bool bHasOptic, bool bHasScope, bool bHasForegrip, bool bHasSuppressor);

	UFUNCTION(BlueprintCallable, Category = "BV|Weapon")
	bool IsUsingProceduralPresentation() const { return bUsingProcedural; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<USceneComponent> MuzzleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<USpotLightComponent> FlashlightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon")
	TObjectPtr<UBVWeaponDefinition> WeaponDefinition;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon|Presentation")
	TObjectPtr<USceneComponent> ProceduralRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon|FX")
	TObjectPtr<UStaticMeshComponent> MuzzleFlashComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Weapon|FX")
	TObjectPtr<UPointLightComponent> MuzzleFlashLight;

protected:
	virtual void BeginPlay() override;

private:
	bool bUsingProcedural = true;
	bool bProceduralBuilt = false;
	EBVWeaponCategory BuiltCategory = EBVWeaponCategory::Equipment;
	float MuzzleFlashRemainingSeconds = 0.0f;
	float MuzzleFlashDurationSeconds = 0.055f;

	// HOTFIX 018: engine basic-shape meshes resolved once in the
	// constructor (the only place FObjectFinder is legal) and reused by
	// the runtime presentation builders, which must never call
	// FObjectFinder outside a constructor (assert crash at equip).
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedCubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedCylinderMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedSphereMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedConeMesh;

	TArray<TObjectPtr<UStaticMeshComponent>> PolymerParts;
	TArray<TObjectPtr<UStaticMeshComponent>> MetalParts;
	TArray<TObjectPtr<UStaticMeshComponent>> AllPartComponents;

	// HOTFIX 023A: first-person arms (owner-only, never dropped with the
	// weapon), emissive sight parts, and reciprocation (slide/bolt).
	TArray<TObjectPtr<UStaticMeshComponent>> ArmParts;
	TArray<TObjectPtr<UStaticMeshComponent>> RedDotParts;
	TArray<TObjectPtr<UStaticMeshComponent>> SightDotParts;
	TArray<TObjectPtr<UStaticMeshComponent>> ReciprocatingParts;

	// U2: attachment part buckets (classified by part name in MakePart).
	TArray<TObjectPtr<UStaticMeshComponent>> OpticParts;
	TArray<TObjectPtr<UStaticMeshComponent>> ScopeParts;
	TArray<TObjectPtr<UStaticMeshComponent>> ForegripParts;
	TArray<TObjectPtr<UStaticMeshComponent>> SuppressorParts;
	bool bPresentationOptic = false;
	bool bPresentationScope = false;
	bool bPresentationForegrip = false;
	bool bPresentationSuppressor = false;
	TArray<FVector> ReciprocatingBaseLocations;
	float SlideOffsetCm = 0.0f;
	float SlideVelocityCm = 0.0f;

	UStaticMesh* ResolveBasicMesh(UStaticMesh* CachedMesh, const TCHAR* Path);
	UStaticMeshComponent* MakePart(FName Name, UStaticMesh* Mesh, const FVector& Location,
		const FRotator& Rotation, const FVector& Scale, bool bMetal);
	void BuildProceduralPresentation(EBVWeaponCategory Category, FName WeaponId);
	void BuildRifleSilhouette(bool bCompact, bool bIsShotgun, bool bIsPrecision);
	void BuildPistolSilhouette();
	void BuildMeleeSilhouette(); // U2: knife
	void BuildThrowableSilhouette(); // U2: grenade in hand
	void ApplyAttachmentPartVisibility();
	void RegisterReciprocatingPart(UStaticMeshComponent* Part);
	void ConfigurePresentationVisibility();
	void ApplyPresentationMaterials();
};
