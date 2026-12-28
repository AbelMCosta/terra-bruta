using UnrealBuildTool;
public class TerraBruta : ModuleRules
{
    public TerraBruta(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicIncludePaths.Add(ModuleDirectory);
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "TerraCore",
            "ProceduralMeshComponent", "Niagara", "Slate", "SlateCore", "RenderCore", "RHI",
            "MeshDescription", "StaticMeshDescription", "Json", "PhysicsCore", "Chaos", "ChaosCore"
        });
        RuntimeDependencies.Add("$(ProjectDir)/Data/..."); // loose files next to the packaged game
    }
}