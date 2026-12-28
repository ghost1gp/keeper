// MW19Prefetch.cpp — ver el header.
#include "MW19Prefetch.h"
#include "CoreMinimal.h"
#include "keeper.h"

#if PLATFORM_WINDOWS
#include "Async/Async.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <psapi.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
	/** Lo que usa una partida, de lo más a lo menos importante. En un juego empaquetado está todo dentro del ejecutable. */
	const TCHAR* const PrefetchModules[] = {
		TEXT("keeper"), TEXT("Chaos"), TEXT("PhysicsCore"), TEXT("Engine"), TEXT("Core"), TEXT("CoreUObject"), TEXT("AudioMixer"), TEXT("AudioMixerXAudio2"), TEXT("SignalProcessing"),
		TEXT("AnimGraphRuntime"), TEXT("AnimationCore"), TEXT("GeometryCore"), TEXT("ChaosSolverEngine"), TEXT("Renderer"), TEXT("RenderCore"), TEXT("RHI"), TEXT("RHICore"), TEXT("D3D12RHI"),
		TEXT("NavigationSystem"), TEXT("Navmesh"), TEXT("AIModule"), TEXT("NetCore"), TEXT("IrisCore"), TEXT("EnhancedInput"), TEXT("Slate"), TEXT("SlateCore"), TEXT("InputCore"),
		TEXT("ApplicationCore"), TEXT("Landscape"), TEXT("MovieScene"), TEXT("AnimationData"), TEXT("SoundFieldRendering"), TEXT("Synthesis") };

	/** PrefetchVirtualMemory y su tabla: Unreal compila para Windows 7 y los encabezados no la muestran (existe desde Windows 8). */
	struct FPrefetchRange { void* At; SIZE_T Bytes; };
	using FPrefetchFn = BOOL(WINAPI*)(HANDLE, ULONG_PTR, FPrefetchRange*, ULONG);

	/** Trae a memoria las secciones de un módulo y toca cada página, así queda asignada al proceso. Devuelve los bytes. */
	uint64 PrefetchModule(HMODULE Module)
	{
		const uint8* Base = (const uint8*)Module;
		const IMAGE_NT_HEADERS* Nt = (const IMAGE_NT_HEADERS*)(Base + ((const IMAGE_DOS_HEADER*)Base)->e_lfanew);
		const IMAGE_SECTION_HEADER* Sec = IMAGE_FIRST_SECTION(Nt);
		static const FPrefetchFn Prefetch = (FPrefetchFn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "PrefetchVirtualMemory");
		uint64 Bytes = 0;
		uint32 Sum = 0;
		for (int32 i = 0; i < Nt->FileHeader.NumberOfSections; ++i)
		{
			// Código, constantes y tablas; lo que se escribe es de cada proceso y ya está.
			if ((Sec[i].Characteristics & IMAGE_SCN_MEM_WRITE) || !(Sec[i].Characteristics & IMAGE_SCN_MEM_READ) || (Sec[i].Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
			FPrefetchRange R{ (void*)(Base + Sec[i].VirtualAddress), Sec[i].Misc.VirtualSize };
			if (Prefetch) Prefetch(GetCurrentProcess(), 1, &R, 0);
			for (uint64 At = 0; At < R.Bytes; At += 4096) Sum += *((const volatile uint8*)R.At + At);
			Bytes += R.Bytes;
		}
		return Bytes + (Sum == 0xFFFFFFFFu ? 1 : 0);
	}
}

void MW19Prefetch::Start()
{
	static bool bDone = false;
	if (bDone || IsRunningCommandlet()) return;
	bDone = true;
	AsyncThread([]
	{
		const double T0 = FPlatformTime::Seconds();
		uint64 Bytes = 0;
		int32 N = 0;
#if IS_MONOLITHIC
		Bytes += PrefetchModule(GetModuleHandleW(nullptr));
		N = 1;
#else
		for (const TCHAR* Name : PrefetchModules)
		{
			if (HMODULE M = GetModuleHandleW(*FString::Printf(TEXT("UnrealEditor-%s.dll"), Name))) { Bytes += PrefetchModule(M); ++N; }
		}
#endif
		UE_LOG(LogKeeper, Display, TEXT("[PRELOAD] código de %d módulos (%.0f MB) leído en %.2f s"), N, Bytes / 1048576.0, FPlatformTime::Seconds() - T0);
	}, 0, TPri_BelowNormal);
}
#else
void MW19Prefetch::Start() {}
#endif
