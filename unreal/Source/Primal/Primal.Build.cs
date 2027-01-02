using UnrealBuildTool;

public class Primal : ModuleRules
{
    public Primal(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "InputCore" });
        PrivateDependencyModuleNames.AddRange(new [] { "RHI", "RenderCore", "Slate", "SlateCore", "HairStrandsCore" });
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new [] { "UnrealEd", "AssetRegistry", "MeshDescription", "StaticMeshDescription", "MeshConversion", "MeshBuilder", "TargetPlatform", "ImageCore", "PCG", "AudioEditor", "Landscape" });
    }
}
