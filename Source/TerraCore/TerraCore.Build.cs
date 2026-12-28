using UnrealBuildTool;
public class TerraCore : ModuleRules
{
    public TerraCore(ReadOnlyTargetRules Target) : base(Target)
    {
        // Pure C++: no shared PCH, no unity merging of anonymous namespaces.
        PCHUsage = PCHUsageMode.NoPCHs;
        bUseUnity = false;
        OptimizeCode = CodeOptimization.Always;
        PublicIncludePaths.Add(ModuleDirectory);
        PrivateDependencyModuleNames.Add("Core");
    }
}