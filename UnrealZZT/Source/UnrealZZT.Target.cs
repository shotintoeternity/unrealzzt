using UnrealBuildTool;
using System.Collections.Generic;

public class UnrealZZTTarget : TargetRules
{
	public UnrealZZTTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("UnrealZZT");
	}
}
