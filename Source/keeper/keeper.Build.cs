// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class keeper : ModuleRules
{
	public keeper(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "RenderCore", "AudioMixer", "Synthesis", "AnimGraphRuntime", "AnimationCore", "AssetRegistry", "Slate", "SlateCore", "ApplicationCore" });

		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore", "RHI", "NavigationSystem", "MoviePlayer" });

		// Herramientas de editor (cg_importWeaponAnims): solo en builds con editor.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetRegistry", "AnimGraph", "BlueprintGraph", "Kismet", "MeshDescription", "StaticMeshDescription" });
		}

		// Prueba de cuadros lentos (cg_hitchProbe): módulos cargados y nombres de función.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.AddRange(new string[] { "psapi.lib", "dbghelp.lib" });
		}

		// keeper.h (log category) lives at the module root, outside Public/Private
		PrivateIncludePaths.Add(ModuleDirectory);

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
