using UnrealBuildTool;
using System.Collections.Generic;

public class UnrealTailTarget : TargetRules
{
	public UnrealTailTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("UnrealTail");
	}
}
