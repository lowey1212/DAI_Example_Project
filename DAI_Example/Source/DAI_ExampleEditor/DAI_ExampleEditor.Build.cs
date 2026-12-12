using UnrealBuildTool;

public class DAI_ExampleEditor : ModuleRules
{
	public DAI_ExampleEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "PropertyEditor", "SlateCore" });
	}
}
