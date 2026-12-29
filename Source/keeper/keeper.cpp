// Copyright Epic Games, Inc. All Rights Reserved.

#include "keeper.h"
#include "Modules/ModuleManager.h"
#include "MW19Frontend.h"
#include "Private/MW19GpuGuard.h"
#include "Private/MW19LoadingScreen.h"
#include "Private/MW19Options.h"
#include "Private/MW19Prefetch.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

DEFINE_LOG_CATEGORY(LogKeeper);

class FKeeperGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// Los materiales IW9 de IWToUE incluyen /IWToUE/NOGConvert.usf. El plugin registra esa ruta solo en su
		// módulo de editor, así que con -game (o el juego standalone) no existe y los materiales caen al gris
		// por defecto. En el editor la registra el plugin (registrarla dos veces dispara un check).
		if (!GIsEditor && !AllShaderSourceDirectoryMappings().Contains(TEXT("/IWToUE")))
		{
			const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("IWToUE/Shaders"));
			if (FPaths::DirectoryExists(Dir))
			{
				AddShaderSourceDirectoryMapping(TEXT("/IWToUE"), Dir);
			}
		}
		MW19GpuGuard::Register();
		MW19Loading::Register();
		MW19Options::Register();
		AMW19Frontend::Register();
		MW19Prefetch::Start();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE( FKeeperGameModule, keeper, "keeper" );
