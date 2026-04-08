using UnrealBuildTool;
using System.IO;

namespace UnrealBuildTool.Rules
{
    public class UltraPawn : ModuleRules
    {
        public UltraPawn(ReadOnlyTargetRules Target) : base(Target)
        {
            PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
            PublicDependencyModuleNames.AddRange(
                [
                    "Core",
                    "CoreUObject",
                    "Engine",
                    "InputCore",
                    "PhysicsCore",
                    "Slate",
                    "SlateCore",
                    "UMG"
                ]
            );

            if (Target.bBuildEditor == true)
            {
                PrivateDependencyModuleNames.AddRange(
                    [
                        "EditorFramework",
                        "UnrealEd"
                    ]
                );
            }
        }
    }
}
