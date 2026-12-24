// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

using UnrealBuildTool;

// The game chooses its XR runtime. No dependency on a vendor plugin or a running headset.
public class DreamGUIXR : ModuleRules
{
	public DreamGUIXR(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PrivateDependencyModuleNames.Add("PhysicsCore");
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "HeadMountedDisplay",
			"DreamGUI", "DreamGUIInput", "DreamGUIExtensions"
		});
	}
}
