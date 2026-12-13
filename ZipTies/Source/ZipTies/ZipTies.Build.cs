using UnrealBuildTool;

public class ZipTies : ModuleRules
{
    public ZipTies(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore",
            "UnrealEd", "BlueprintGraph", "GraphEditor", "Json", "JsonUtilities"
        });
    }
}
