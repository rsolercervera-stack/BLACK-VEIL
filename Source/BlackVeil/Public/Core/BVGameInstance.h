#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "BVGameInstance.generated.h"

class UBVSettingsSubsystem;
class UBVSaveSubsystem;
class UBVMissionDefinition;

/**
 * BLACK VEIL game instance. Owns access to the cross-world subsystems
 * (settings and save) and keeps the small amount of global runtime state
 * that must survive level travel: the currently loaded mission definition
 * and the rotating save-slot counter.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UBVGameInstance();

	virtual void Init() override;

	UFUNCTION(BlueprintCallable, Category = "BV|Core")
	UBVSettingsSubsystem* GetBVSettingsSubsystem() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Core")
	UBVSaveSubsystem* GetBVSaveSubsystem() const;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Core")
	TObjectPtr<UBVMissionDefinition> ActiveMissionDefinition;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Core")
	int32 RotatingSaveSlotCounter = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Core")
	FName ActiveMissionId = NAME_None;
};
