#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

/**
 * Editor-only module. Runtime code never depends on it.
 * Prototype content generation is driven by Tools/Editor/generate_prototype_content.py
 * (Unreal Python); a native editor toolbar command is a later phase once the
 * local Windows build is validated.
 */
class FBlackVeilEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
