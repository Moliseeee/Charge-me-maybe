using UnrealBuildTool;
public class HarbinCharge : ModuleRules {
    public HarbinCharge(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Json", "JsonUtilities",
            "HTTP", "Slate", "SlateCore", "ProceduralMeshComponent", "RenderCore", "RHI"
        });
    }
}
