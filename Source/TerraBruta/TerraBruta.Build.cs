using UnrealBuildTool;
public class TerraBruta : ModuleRules
{
    public TerraBruta(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false; // files share short local names; joined, they clash (seen in a fresh git clone)
        PublicIncludePaths.Add(ModuleDirectory);
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "TerraCore",
            "ProceduralMeshComponent", "Niagara", "Slate", "SlateCore", "RenderCore", "RHI",
            "MeshDescription", "StaticMeshDescription", "Json", "PhysicsCore", "Chaos", "ChaosCore", "AudioExtensions"
        });
        if (Target.Platform == UnrealTargetPlatform.Win64) { PublicSystemLibraries.AddRange(new[] { "dinput8.lib", "dxguid.lib" }); } // steering wheels
        PrivateDependencyModuleNames.Add("ApplicationCore");
        RuntimeDependencies.Add("$(ProjectDir)/Data/..."); // loose files next to the packaged game
    }
}