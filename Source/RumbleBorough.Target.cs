using UnrealBuildTool;

public class RumbleBoroughTarget : TargetRules
{
	public RumbleBoroughTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("RumbleBorough");
	}
}
