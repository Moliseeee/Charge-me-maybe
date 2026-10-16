#include "Modules/ModuleManager.h"
#include "ShaderCore.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
class FHarbinChargeModule : public FDefaultGameModuleImpl {
public:
    virtual void StartupModule()override{
        const FString Shaders=FPaths::Combine(FPaths::ProjectDir(),TEXT("Shaders"));
        if(IFileManager::Get().DirectoryExists(*Shaders))AddShaderSourceDirectoryMapping(TEXT("/LabGlass"),Shaders);
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FHarbinChargeModule, HarbinCharge, "HarbinCharge");
