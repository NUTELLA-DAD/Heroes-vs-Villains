using UnrealBuildTool;

public class RumbleBoroughEditorTarget : TargetRules
{
	public RumbleBoroughEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("RumbleBorough");
	}
}
