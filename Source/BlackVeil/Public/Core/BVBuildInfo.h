#pragma once

#include "CoreMinimal.h"

/**
 * Static product identity for BLACK VEIL.
 *
 * Build-specific values (build number, content profile, included maps) are
 * injected at packaging time through BUILD_INFO.json in the project dir
 * (see Tools/Automation/BuildBlackVeilBeta.ps1). The constants below are the
 * documented fallbacks used in the editor and in unpackaged runs, so the
 * menus always show an honest version instead of inventing data.
 */
namespace BVBuildInfo
{
	constexpr const TCHAR* ProductName = TEXT("BLACK VEIL");
	constexpr const TCHAR* Version = TEXT("0.1.0-beta");
	constexpr const TCHAR* LabMapPackage = TEXT("/Game/BlackVeil/Maps/Development/L_PhysicsLab");
	constexpr const TCHAR* TrainingMapPackage = TEXT("/Game/BlackVeil/Maps/Development/L_TrainingRange");
	constexpr const TCHAR* BuildInfoFileName = TEXT("BUILD_INFO.json");
	constexpr const TCHAR* ChangelogFileName = TEXT("CHANGELOG_BETA.txt");
}
