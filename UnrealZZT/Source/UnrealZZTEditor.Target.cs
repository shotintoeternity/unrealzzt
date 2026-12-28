using UnrealBuildTool;
using System.Collections.Generic;

public class UnrealZZTEditorTarget : TargetRules
{
	public UnrealZZTEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("UnrealZZT");
	}
}
