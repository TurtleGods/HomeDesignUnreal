using UnrealBuildTool;
public class HomeformB09 : ModuleRules
{
    public HomeformB09(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Json", "JsonUtilities", "Slate", "SlateCore", "MeshDescription", "StaticMeshDescription", "ImageWrapper", "HTTP", "EngineSettings" });
        PrivateDependencyModuleNames.Add("Sockets");
        if (Target.Platform == UnrealTargetPlatform.Win64)
            PublicSystemLibraries.AddRange(new[] { "comdlg32.lib", "bcrypt.lib", "advapi32.lib" });
    }
}
