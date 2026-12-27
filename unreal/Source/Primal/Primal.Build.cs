using UnrealBuildTool;

public class Primal : ModuleRules
{
    public Primal(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "PrimalPCH.h";
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "InputCore" });
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new [] { "UnrealEd", "AssetRegistry", "MeshDescription", "StaticMeshDescription", "MeshConversion", "MeshBuilder", "TargetPlatform", "ImageCore" });
    }
}
