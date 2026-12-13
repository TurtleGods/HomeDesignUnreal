using UnrealBuildTool;
public class HomeformB09EditorTarget : TargetRules
{
    public HomeformB09EditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("HomeformB09");
    }
}
