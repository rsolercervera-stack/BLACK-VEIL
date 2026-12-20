using UnrealBuildTool;

public class BlackVeil : ModuleRules
{
	public BlackVeil(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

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
			"UMG",
			"Slate",
			"SlateCore",
			"PhysicsCore"
		});

		// NOTE (Session 004 packaging audit): "AnimGraph" was removed here.
		// AnimGraph is an EDITOR-ONLY module and cannot be linked by the
		// BlackVeil (Game) target, so it made the standalone build fail at
		// module-load time. No runtime source uses AnimGraph/AnimNode types:
		// UBVCharacterAnimInstance derives from UAnimInstance (Engine module,
		// runtime-safe). Keep this list free of editor-only modules.

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json"
		});
	}
}
