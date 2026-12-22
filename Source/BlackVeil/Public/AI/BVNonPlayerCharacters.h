#pragma once

#include "CoreMinimal.h"
#include "Characters/BVCharacterBase.h"
#include "AI/BVMoraleComponent.h"
#include "Weapons/BVWeaponComponent.h"
#include "BVNonPlayerCharacters.generated.h"

/** Hostile character. Behaviour lives in ABVAIController + damage/physics components. */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVEnemyCharacter : public ABVCharacterBase
{
	GENERATED_BODY()

public:
	ABVEnemyCharacter();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Components")
	TObjectPtr<UBVMoraleComponent> MoraleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Components")
	TObjectPtr<UBVWeaponComponent> WeaponComponent;
};

/** SPECTER teammate (ATLAS / ECHO / ROOK defaults are data, set per instance). */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVAllyCharacter : public ABVCharacterBase
{
	GENERATED_BODY()

public:
	ABVAllyCharacter();

	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Squad")
	FText Callsign;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Squad")
	EBVPersonality Personality = EBVPersonality::Disciplined;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Components")
	TObjectPtr<UBVMoraleComponent> MoraleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Components")
	TObjectPtr<UBVWeaponComponent> WeaponComponent;
};

/** Adult civilian / neutral character. Never hostile; flees and can be rescued. */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVCivilianCharacter : public ABVCharacterBase
{
	GENERATED_BODY()

public:
	ABVCivilianCharacter();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|AI|Components")
	TObjectPtr<UBVMoraleComponent> MoraleComponent;
};
