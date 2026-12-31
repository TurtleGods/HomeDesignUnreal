using UnrealBuildTool;
public class HomeformB09 : ModuleRules
{
    public HomeformB09(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Json", "JsonUtilities", "Slate", "SlateCore", "MeshDescription", "StaticMeshDescription", "ImageWrapper", "HTTP", "EngineSettings" });
        PrivateDependencyModuleNames.AddRange(new[] { "Sockets", "PCG", "GeometryScriptingCore" });
        RuntimeDependencies.Add("$(ProjectDir)/Content/Homeform/UI/PigeonWhite.svg", StagedFileType.NonUFS);
        if (Target.Platform == UnrealTargetPlatform.Win64)
            PublicSystemLibraries.AddRange(new[] { "gdi32.lib", "shell32.lib", "comdlg32.lib", "bcrypt.lib", "advapi32.lib" });
    }
}
