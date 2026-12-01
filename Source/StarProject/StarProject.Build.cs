using UnrealBuildTool;

public class StarProject : ModuleRules
{
    public StarProject(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false; // Scene translation units have independent file-local names.
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.Add("RHI");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "ProceduralMeshComponent" });
        if (Target.Configuration != UnrealTargetConfiguration.Shipping)
        {
            PrivateDependencyModuleNames.Add("RHI");
        }
    }
}
