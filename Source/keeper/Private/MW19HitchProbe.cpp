// MW19HitchProbe.cpp
// Prueba: qué estaba haciendo el juego en un cuadro lento. Un hilo aparte mira la pila del hilo del juego cada medio milisegundo y, si el cuadro pasó
// del límite, escribe [HITCH] con el árbol de funciones y los ms de cada una. "Hueco" = lo más largo que pasó sin poder mirar (el proceso entero parado). El motor instalado no trae símbolos: sus nombres salen de las funciones que
// exporta cada DLL (la más cercana por debajo), así que son aproximados; los de este módulo son exactos.
#include "CoreMinimal.h"
#include "keeper.h"

#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
#include <atomic>
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformStackWalk.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Misc/CoreDelegates.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <psapi.h>
#include <dbghelp.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
	constexpr int32 ProbeDepth = 64, ProbeMax = 1200;

	struct FProbeSample { double At; uint32 N; uint64 Pc[ProbeDepth]; };

	/** Funciones exportadas de un módulo, por dirección. */
	struct FProbeModule
	{
		uint64 From = 0, To = 0;
		FString Name;
		TArray<TPair<uint64, const char*>> Exports;
	};

	/** Pila de otro hilo sin DbgHelp: StackWalk64 tardaba milisegundos con el hilo parado y ella misma alargaba el cuadro. */
	uint32 ProbeStack(HANDLE Thread, uint64* Out)
	{
		uint32 N = 0;
		if (SuspendThread(Thread) == (DWORD)-1) return 0;
		__try
		{
			CONTEXT C;
			memset(&C, 0, sizeof(C));
			C.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
			if (GetThreadContext(Thread, &C))
			{
				while (N < (uint32)ProbeDepth && C.Rip != 0)
				{
					Out[N++] = C.Rip;
					DWORD64 Base = 0;
					if (PRUNTIME_FUNCTION F = RtlLookupFunctionEntry(C.Rip, &Base, nullptr))
					{
						PVOID Handler = nullptr;
						DWORD64 Frame = 0;
						RtlVirtualUnwind(UNW_FLAG_NHANDLER, Base, C.Rip, F, &C, &Handler, &Frame, nullptr);
					}
					else
					{
						C.Rip = *(DWORD64*)C.Rsp;
						C.Rsp += 8;
					}
				}
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER) {}
		ResumeThread(Thread);
		return N;
	}

	class FHitchProbe : public FRunnable
	{
	public:
		std::atomic<float> LimitMs{ 0.f };
		void Start()
		{
			if (Thread) return;
			FPlatformStackWalk::InitStackWalking();
			FCoreDelegates::OnBeginFrame.AddLambda([this] { FrameStart.store(FPlatformTime::Seconds()); ++Frame; });
			Thread = FRunnableThread::Create(this, TEXT("MW19HitchProbe"), 256 * 1024, TPri_Highest);
		}
		virtual uint32 Run() override
		{
			TArray<FProbeSample> Now;
			Now.Reserve(ProbeMax);
			uint64 Seen = 0;
			double Began = 0.0;
			HANDLE Game = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0, GGameThreadId);
			HANDLE Timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
			while (Game && Timer)
			{
				LARGE_INTEGER Due;
				Due.QuadPart = -5000; // 0,5 ms
				SetWaitableTimer(Timer, &Due, 0, nullptr, nullptr, 0);
				WaitForSingleObject(Timer, 100);
				const float Limit = LimitMs.load();
				if (Limit <= 0.f) { FPlatformProcess::SleepNoStats(0.1f); continue; }
				const uint64 F = Frame.load();
				if (F != Seen)
				{
					const double Ms = (FrameStart.load() - Began) * 1000.0;
					if (Now.Num() && Ms > Limit && Ms < 3000.0) Print(Now, Seen, Ms);
					Now.Reset();
					Seen = Frame.load();
					Began = FrameStart.load();
				}
				if (Began <= 0.0 || Now.Num() >= ProbeMax) continue;
				FProbeSample& S = Now.AddDefaulted_GetRef();
				S.At = FPlatformTime::Seconds();
				FMemory::Memzero(S.Pc);
				S.N = ProbeStack(Game, S.Pc);
			}
			return 0;
		}

	private:
		FRunnableThread* Thread = nullptr;
		std::atomic<uint64> Frame{ 0 };
		std::atomic<double> FrameStart{ 0.0 };
		TArray<FProbeModule> Modules;
		TMap<uint64, FString> Names;

		void LoadModules()
		{
			TArray<HMODULE> L;
			L.SetNumZeroed(2048);
			DWORD Bytes = 0;
			if (!EnumProcessModules(GetCurrentProcess(), L.GetData(), L.Num() * sizeof(HMODULE), &Bytes)) return;
			for (uint32 i = 0; i < FMath::Min<uint32>(Bytes / sizeof(HMODULE), L.Num()); ++i)
			{
				MODULEINFO Info;
				WCHAR Path[512];
				if (!GetModuleInformation(GetCurrentProcess(), L[i], &Info, sizeof(Info)) || !GetModuleBaseNameW(GetCurrentProcess(), L[i], Path, 512)) continue;
				FProbeModule& M = Modules.AddDefaulted_GetRef();
				M.From = (uint64)Info.lpBaseOfDll;
				M.To = M.From + Info.SizeOfImage;
				M.Name = FString(Path).Replace(TEXT("UnrealEditor-"), TEXT("")).Replace(TEXT(".dll"), TEXT(""));
				const uint8* Base = (const uint8*)M.From;
				const IMAGE_NT_HEADERS* Nt = (const IMAGE_NT_HEADERS*)(Base + ((const IMAGE_DOS_HEADER*)Base)->e_lfanew);
				const IMAGE_DATA_DIRECTORY& D = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
				if (D.Size == 0) continue;
				const IMAGE_EXPORT_DIRECTORY* E = (const IMAGE_EXPORT_DIRECTORY*)(Base + D.VirtualAddress);
				const DWORD* Fn = (const DWORD*)(Base + E->AddressOfFunctions);
				const DWORD* Nm = (const DWORD*)(Base + E->AddressOfNames);
				const WORD* Ord = (const WORD*)(Base + E->AddressOfNameOrdinals);
				M.Exports.Reserve(E->NumberOfNames);
				for (DWORD k = 0; k < E->NumberOfNames; ++k) M.Exports.Emplace(M.From + Fn[Ord[k]], (const char*)(Base + Nm[k]));
				M.Exports.Sort([](const TPair<uint64, const char*>& A, const TPair<uint64, const char*>& B) { return A.Key < B.Key; });
			}
		}
		const FString& NameOf(uint64 Pc)
		{
			if (const FString* N = Names.Find(Pc)) return *N;
			FString Out = FString::Printf(TEXT("%llx"), Pc);
			for (const FProbeModule& M : Modules)
			{
				if (Pc < M.From || Pc >= M.To) continue;
				Out = M.Name + TEXT("!?");
				if (M.Name == TEXT("keeper"))
				{
					ANSICHAR B[1024];
					B[0] = 0;
					FPlatformStackWalk::ProgramCounterToHumanReadableString(0, Pc, B, 1024);
					FString T = ANSI_TO_TCHAR(B);
					int32 K = T.Find(TEXT("!"));
					if (K != INDEX_NONE) T = T.Mid(K + 1);
					K = T.Find(TEXT(" ["));
					if (K != INDEX_NONE) T = T.Left(K);
					Out = TEXT("keeper!") + T.Left(110);
					break;
				}
				const int32 i = Algo::UpperBoundBy(M.Exports, Pc, [](const TPair<uint64, const char*>& X) { return X.Key; }) - 1;
				if (!M.Exports.IsValidIndex(i)) break;
				char Un[512];
				Un[0] = 0;
				UnDecorateSymbolName(M.Exports[i].Value, Un, 512, UNDNAME_NAME_ONLY);
				Out = FString::Printf(TEXT("%s!%s+%llx"), *M.Name, *FString(ANSI_TO_TCHAR(Un)).Left(90), Pc - M.Exports[i].Key);
				break;
			}
			return Names.Add(Pc, Out);
		}

		struct FNode { FString Name; double Ms = 0.0; TArray<TUniquePtr<FNode>> Kids; };
		static void PrintNode(const FNode& N, int32 Depth, double Min)
		{
			for (const TUniquePtr<FNode>& K : N.Kids)
			{
				if (K->Ms < Min) continue;
				// Las cadenas de un solo hijo del motor se saltean: solo ocupan lugar.
				const bool bChain = K->Kids.Num() == 1 && K->Kids[0]->Ms > K->Ms * 0.97 && !K->Name.StartsWith(TEXT("keeper!"));
				if (!bChain) UE_LOG(LogKeeper, Display, TEXT("[HITCH] %s%5.1f %s"), *FString::ChrN(FMath::Min(Depth, 30) * 2, ' '), K->Ms, *K->Name);
				PrintNode(*K, bChain ? Depth : Depth + 1, Min);
			}
		}
		void Print(const TArray<FProbeSample>& L, uint64 F, double Ms)
		{
			if (Modules.Num() == 0) LoadModules();
			FNode Root;
			double Gap = 0.0;
			for (int32 i = 0; i < L.Num(); ++i)
			{
				const double Step = (i + 1 < L.Num() ? L[i + 1].At - L[i].At : 0.0005) * 1000.0;
				Gap = FMath::Max(Gap, Step);
				FNode* N = &Root;
				for (int32 k = (int32)L[i].N - 1; k >= 0; --k)
				{
					if (L[i].Pc[k] == 0) continue;
					FString Name = NameOf(L[i].Pc[k]);
					int32 Plus;
					if (Name.FindLastChar(TEXT('+'), Plus)) Name.LeftInline(Plus);
					TUniquePtr<FNode>* Kid = N->Kids.FindByPredicate([&Name](const TUniquePtr<FNode>& X) { return X->Name == Name; });
					if (!Kid) { Kid = &N->Kids.Add_GetRef(MakeUnique<FNode>()); (*Kid)->Name = Name; }
					N = Kid->Get();
					N->Ms += Step;
				}
			}
			UE_LOG(LogKeeper, Display, TEXT("[HITCH] === cuadro %llu: %.1f ms, %d muestras, hueco %.1f ms"), F, Ms, L.Num(), Gap);
			PrintNode(Root, 0, FMath::Max(Ms * 0.05, 2.0));
		}
	};
	FHitchProbe GHitchProbe;
}

static FAutoConsoleCommand GHitchProbeCommand(TEXT("cg_hitchProbe"), TEXT("Prueba: [HITCH] qué hacía el juego en los cuadros de más de tantos ms: cg_hitchProbe <ms> (0 = apagar)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		GHitchProbe.LimitMs.store(Args.Num() ? FCString::Atof(*Args[0]) : 25.f);
		GHitchProbe.Start();
	}));
#endif
