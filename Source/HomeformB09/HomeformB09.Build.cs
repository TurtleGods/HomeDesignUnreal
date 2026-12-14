using UnrealBuildTool;
public class HomeformB09 : ModuleRules
{
    public HomeformB09(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Json", "JsonUtilities", "Slate", "SlateCore", "MeshDescription", "StaticMeshDescription", "ImageWrapper", "HTTP", "EngineSettings" });
        if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("comdlg32.lib");
    }
}
