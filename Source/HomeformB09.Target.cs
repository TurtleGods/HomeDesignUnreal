using UnrealBuildTool;
public class HomeformB09Target : TargetRules
{
    public HomeformB09Target(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("HomeformB09");
    }
}
