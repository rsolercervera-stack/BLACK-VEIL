#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h" // FParse::Param (HOTFIX 016 IWYU)
#include "Save/BVSaveSubsystem.h"

UBVGameInstance::UBVGameInstance()
{
}

void UBVGameInstance::Init()
{
	Super::Init();

	bSmokeTestActive = FParse::Param(FCommandLine::Get(), TEXT("BVSmokeTest"));
	if (bSmokeTestActive || FParse::Param(FCommandLine::Get(), TEXT("BVNoMenu")))
	{
		bStartInMainMenu = false;
	}
	if (bSmokeTestActive)
	{
		UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL smoke test mode (-BVSmokeTest): main menu skipped, checkpoint report will be written."));
	}

	// Apply the persisted settings once at boot so saved gameplay values
	// (sensitivity, volumes, scalability levels) take effect immediately.
	if (UBVSettingsSubsystem* SettingsSubsystem = GetBVSettingsSubsystem())
	{
		SettingsSubsystem->ApplySettingsToGameUserSettings();
	}

	UE_LOG(LogBlackVeil, Log, TEXT("BLACK VEIL GameInstance initialised. Subsystems: Settings=%s Save=%s"),
		GetBVSettingsSubsystem() ? TEXT("OK") : TEXT("MISSING"),
		GetBVSaveSubsystem() ? TEXT("OK") : TEXT("MISSING"));
}

UBVSettingsSubsystem* UBVGameInstance::GetBVSettingsSubsystem() const
{
	return GetSubsystem<UBVSettingsSubsystem>();
}

UBVSaveSubsystem* UBVGameInstance::GetBVSaveSubsystem() const
{
	return GetSubsystem<UBVSaveSubsystem>();
}
