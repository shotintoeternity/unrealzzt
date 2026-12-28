using UnrealBuildTool;

public class UnrealZZT : ModuleRules
{
	public UnrealZZT(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Locals named World and Title sit beside members of those names.
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;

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
			"CascadeRuntime",
			"AudioMixer",
			"AudioExtensions",
		});
	}
}
