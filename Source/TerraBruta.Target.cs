using UnrealBuildTool;
public class TerraBrutaTarget : TargetRules
{
    public TerraBrutaTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.AddRange(new[] { "TerraCore", "TerraBruta" });
    }
}