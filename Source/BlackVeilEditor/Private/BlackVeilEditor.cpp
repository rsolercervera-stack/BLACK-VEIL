#include "BlackVeilEditor.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_GAME_MODULE(FBlackVeilEditorModule, BlackVeilEditor);

void FBlackVeilEditorModule::StartupModule()
{
	// Intentionally small: content generation lives in the documented Python
	// tool so it can also run headless from PowerShell on the owner PC.
	UE_LOG(LogTemp, Log, TEXT("BLACK VEIL Editor module loaded. Prototype content: Tools/Editor/generate_prototype_content.py"));
}

void FBlackVeilEditorModule::ShutdownModule()
{
}
