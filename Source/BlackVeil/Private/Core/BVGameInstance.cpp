#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Save/BVSaveSubsystem.h"

ABVGameInstance::ABVGameInstance()
{
}

void ABVGameInstance::Init()
{
	Super::Init();
	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL GameInstance initialised. Subsystems: Settings=%s Save=%s"),
		GetBVSettingsSubsystem() ? TEXT("OK") : TEXT("MISSING"),
		GetBVSaveSubsystem() ? TEXT("OK") : TEXT("MISSING"));
}

UBVSettingsSubsystem* ABVGameInstance::GetBVSettingsSubsystem() const
{
	return GetSubsystem<UBVSettingsSubsystem>();
}

UBVSaveSubsystem* ABVGameInstance::GetBVSaveSubsystem() const
{
	return GetSubsystem<UBVSaveSubsystem>();
}
