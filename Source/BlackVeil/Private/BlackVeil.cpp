#include "BlackVeil.h"
#include "Core/BVLog.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogBlackVeil);
DEFINE_LOG_CATEGORY(LogBVWeapons);
DEFINE_LOG_CATEGORY(LogBVPhysics);
DEFINE_LOG_CATEGORY(LogBVDamage);
DEFINE_LOG_CATEGORY(LogBVAI);
DEFINE_LOG_CATEGORY(LogBVMissions);
DEFINE_LOG_CATEGORY(LogBVSave);
DEFINE_LOG_CATEGORY(LogBVInteraction);

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, BlackVeil, "BlackVeil");
