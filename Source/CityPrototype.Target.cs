using UnrealBuildTool;

public class CityPrototypeTarget : TargetRules
{
    public CityPrototypeTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("CityPrototype");
    }
}
