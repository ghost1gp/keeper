// Copyright Epic Games, Inc. All Rights Reserved.
#include "MW19GpuGuard.h"
#include "keeper.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"

namespace MW19GpuGuard
{
	/** Cuadros dibujados antes de devolver Lumen a la cola paralela (los cierres vistos fueron todos en el primero). */
	static constexpr int32 SafeFrames = 90;
	static int32 FramesSinceLoad = 0;
	static bool bParallel = false;

	static void SetParallel(bool bOn)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.AsyncCompute"))) Var->Set(bOn ? 1 : 0, ECVF_SetByCode);
		bParallel = bOn;
		UE_LOG(LogKeeper, Display, TEXT("[GPU] Lumen %s"), bOn ? TEXT("en la cola paralela") : TEXT("fuera de la cola paralela (carga)"));
	}

	static void OnLoad()
	{
		FramesSinceLoad = 0;
		if (bParallel) SetParallel(false);
	}

	static bool Tick(float)
	{
		if (!bParallel && ++FramesSinceLoad >= SafeFrames) SetParallel(true);
		return true;
	}

	void Register()
	{
		if (IsRunningCommandlet() || IsRunningDedicatedServer()) return;
		FCoreUObjectDelegates::PreLoadMapWithContext.AddLambda([](const FWorldContext&, const FString&) { OnLoad(); });
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddLambda([](UWorld*) { OnLoad(); });
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
	}
}
