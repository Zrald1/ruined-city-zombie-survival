// Ruined City -- primary game module rules (Stage 1 frozen dependency set).
using UnrealBuildTool;

public class MyProject : ModuleRules
{
	public MyProject(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// All stage-1 systems share this set (public so every RC header sees sibling APIs).
		// SlateCore ships alongside Slate (its required companion); everything else is the frozen list.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"Niagara",
			"Chaos",
			"UMG",
			"Slate",
			"SlateCore",
			"AudioMixer",
			"AudioExtensions",
			"AnimGraphRuntime",
			"SoldierKit",
			"TP_FirstPerson"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
