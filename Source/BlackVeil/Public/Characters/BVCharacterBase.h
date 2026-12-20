#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Damage/BVHitInfo.h"
#include "Core/BVTypes.h"
#include "Movement/BVMovementComponent.h"
#include "GenericTeamAgentInterface.h"
#include "BVCharacterBase.generated.h"

class UBVLocalizedDamageComponent;
class UBVPhysicalReactionComponent;
class UBVCharacterConditionComponent;
class UBVInventoryComponent;

/**
 * Common character foundation for player, allies, enemies, civilians and lab
 * test characters. Owns the body-condition stack:
 *   UBVLocalizedDamageComponent  -> what is wrong with each body region
 *   UBVPhysicalReactionComponent -> how the body physically reacts
 *   UBVCharacterConditionComponent -> stamina/fatigue
 * Capsule-only characters (no skeleton yet) use the same logic with the
 * documented provisional fallback in the reaction component.
 */
UCLASS(Blueprintable, BlueprintType, Abstract)
class BLACKVEIL_API ABVCharacterBase : public ACharacter, public IBVDamageableInterface, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	ABVCharacterBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;

	// IGenericTeamAgentInterface: exposes EBVTeam to AI perception affiliation tests.
	virtual FGenericTeamId GetGenericTeamId() const override;
	virtual void SetGenericTeamId(const FGenericTeamId& TeamID) override;
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

	// IBVDamageableInterface
	virtual EBVRegionState ApplyBVHit_Implementation(FBVHitInfo HitInfo) override;

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	virtual void ResetBodyState();

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	bool CanAct() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	bool IsIncapacitated() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	UBVLocalizedDamageComponent* GetDamageComponent() const { return DamageComponent; }

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	UBVPhysicalReactionComponent* GetPhysicalReactionComponent() const { return PhysicalReactionComponent; }

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	UBVCharacterConditionComponent* GetConditionComponent() const { return ConditionComponent; }

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	UBVInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	UBVMovementComponent* GetBVMovementComponent() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Character")
	float GetStandingCapsuleHalfHeight() const { return StandingCapsuleHalfHeight; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Character")
	EBVTeam TeamId = EBVTeam::Neutral;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Character")
	FName PersistentId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Character")
	bool bBlockActionsWhenIncapacitated = true;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Character|Components")
	TObjectPtr<UBVLocalizedDamageComponent> DamageComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Character|Components")
	TObjectPtr<UBVPhysicalReactionComponent> PhysicalReactionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Character|Components")
	TObjectPtr<UBVCharacterConditionComponent> ConditionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Character|Components")
	TObjectPtr<UBVInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Character")
	bool bMovementDisabledByBody = false;

	float StandingCapsuleHalfHeight = 88.0f;

	FGenericTeamId GenericTeamIdValue = FGenericTeamId(0);
	void SyncGenericTeamIdFromEnum();

	UFUNCTION()
	void HandleBodyIncapacitated(EBVBodyRegion CausingRegion);

	UFUNCTION()
	void HandleArmFunctionChanged(bool bLeftArm, bool bCanUse);

	void DropHeldWeaponIfGripLost(bool bLeftArm);
};
