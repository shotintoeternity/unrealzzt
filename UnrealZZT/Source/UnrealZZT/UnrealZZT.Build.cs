using UnrealBuildTool;

public class UnrealZZT : ModuleRules
{
	public UnrealZZT(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"WebSockets", "HTTP",
			"Json",
			"Slate",
			"SlateCore",
			"ProceduralMeshComponent",
			"AudioMixer",
			"AudioExtensions",
		});
	}
}
