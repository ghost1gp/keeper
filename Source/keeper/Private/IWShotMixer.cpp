#include "IWShotMixer.h"
#include "keeper.h"

TSharedRef<FIWShotMixerCore, ESPMode::ThreadSafe> FIWShotMixerCore::Get(uint32 DeviceId)
{
	static FCriticalSection Lock;
	static TMap<uint32, TSharedRef<FIWShotMixerCore, ESPMode::ThreadSafe>> Cores;
	FScopeLock Scope(&Lock);
	if (const TSharedRef<FIWShotMixerCore, ESPMode::ThreadSafe>* Found = Cores.Find(DeviceId))
	{
		return *Found;
	}
	return Cores.Add(DeviceId, MakeShared<FIWShotMixerCore, ESPMode::ThreadSafe>());
}

void FIWShotMixerCore::Post(FIWShot&& Shot)
{
	Pending.Enqueue(MoveTemp(Shot));
}

void FIWShotMixerCore::StartShot(const FIWShot& Shot, float SampleRate)
{
	// Lo mínimo que hace falta antes del ataque: el clic (solo del primer tiro) va 9 ms antes que el estampido; las otras capas
	// casi no tienen nada antes de su ataque.
	const double MinAttack = (double)Frame + (Shot.bChain ? 0.003 : 0.010) * SampleRate;
	const double Fresh = (double)Frame + FMath::Max(Shot.LeadSec, 0.010f) * SampleRate;
	const double Interval = Shot.IntervalSec * SampleRate;
	FChain& C = Chains.FindOrAdd(Shot.OwnerKey);
	double Attack = Fresh;
	double SlipMs = 0.0;
	bool bNewAnchor = true;
	if (Shot.bChain && Interval > 0.0 && FMath::IsNearlyEqual(C.Interval, Interval, 0.5))
	{
		const double Target = C.Anchor + (C.Index + 1) * Interval;
		// Más de 60 ms de adelanto no es temblor: el juego y el audio se desfasaron (pausa, tirón) y se ancla de nuevo.
		if (Target >= MinAttack && Target <= Fresh + 0.060 * SampleRate)
		{
			Attack = Target;
			++C.Index;
			bNewAnchor = false;
		}
		else
		{
			Attack = Target < MinAttack ? MinAttack : Fresh;
			SlipMs = (Attack - Target) / SampleRate * 1000.0;
		}
	}
	if (bNewAnchor)
	{
		C.Anchor = Attack;
		C.Interval = Interval;
		C.Index = 0;
	}
	if (Shot.bDebug)
	{
		UE_LOG(LogKeeper, Display, TEXT("[IWMIX] ataque %.2f ms margen %.1f ms%s"), Attack / SampleRate * 1000.0, (Attack - (double)Frame) / SampleRate * 1000.0,
			SlipMs != 0.0 ? *FString::Printf(TEXT(" CORRIDO %.1f ms"), SlipMs) : (bNewAnchor ? TEXT(" ancla") : TEXT("")));
	}

	for (const FIWShotLayer& L : Shot.Layers)
	{
		if (!L.Pcm.IsValid() || L.Pcm->NumFrames < 2)
		{
			continue;
		}
		FVoice V;
		V.Pcm = L.Pcm;
		V.Gain = L.Gain;
		V.Key = L.VoiceKey;
		if (L.HighPassHz > 0.f)
		{
			// Butterworth.
			const float K = FMath::Tan(PI * FMath::Min(L.HighPassHz, 0.45f * SampleRate) / SampleRate);
			const float N = 1.f / (1.f + UE_SQRT_2 * K + K * K);
			V.B0 = N;
			V.A1 = 2.f * (K * K - 1.f) * N;
			V.A2 = (1.f - UE_SQRT_2 * K + K * K) * N;
		}
		const double Pitch = FMath::Max((double)L.Pitch, 0.01);
		V.Step = Pitch * L.Pcm->SampleRate / SampleRate;
		// El comienzo del archivo cae acá (fraccional); si ya pasó, se entra al archivo más adelante (todavía es silencio).
		const double Start = Attack + L.DelaySec * SampleRate - L.AttackSec / Pitch * SampleRate;
		V.StartFrame = FMath::Max((int64)FMath::CeilToDouble(Start), Frame);
		V.Pos = ((double)V.StartFrame - Start) * V.Step;
		if (L.MaxVoices > 0)
		{
			// Las voces del alias por encima del tope se apagan, de la más vieja a la más nueva, cuando ataca la nueva.
			int32 Alive = 0;
			for (const FVoice& O : Voices)
			{
				Alive += (O.Key == L.VoiceKey && O.FadeStart == MAX_int64) ? 1 : 0;
			}
			for (FVoice& O : Voices)
			{
				if (Alive < L.MaxVoices)
				{
					break;
				}
				if (O.Key == L.VoiceKey && O.FadeStart == MAX_int64)
				{
					O.FadeStart = (int64)Attack;
					O.FadeFrames = FMath::Max((int32)(L.StealFadeSec * SampleRate), 32);
					--Alive;
				}
			}
		}
		Voices.Add(MoveTemp(V));
	}
}

void FIWShotMixerCore::Render(float* Out, int32 NumFrames, int32 NumChannels, float SampleRate)
{
	bRunning = true;
	FIWShot Shot;
	while (Pending.Dequeue(Shot))
	{
		StartShot(Shot, SampleRate);
	}
	for (int32 v = Voices.Num() - 1; v >= 0; --v)
	{
		FVoice& V = Voices[v];
		const int32 First = (int32)FMath::Clamp<int64>(V.StartFrame - Frame, 0, NumFrames);
		const int16* S = V.Pcm->Samples.GetData();
		const int32 Ch = V.Pcm->NumChannels;
		const int32 Last = V.Pcm->NumFrames - 1;
		const int32 ROff = Ch > 1 ? 1 : 0;
		bool bDone = false;
		for (int32 i = First; i < NumFrames; ++i)
		{
			const int32 I1 = (int32)V.Pos;
			if (I1 >= Last)
			{
				bDone = true;
				break;
			}
			float G = V.Gain / 32768.f;
			const int64 F = Frame + i;
			if (F >= V.FadeStart)
			{
				const float A = 1.f - (float)(F - V.FadeStart) / (float)V.FadeFrames;
				if (A <= 0.f)
				{
					bDone = true;
					break;
				}
				G *= A;
			}
			// Interpolación cúbica (Hermite, 4 puntos): con lineal, el tono variable apagaba los agudos.
			const float T = (float)(V.Pos - I1);
			const int32 I0 = FMath::Max(I1 - 1, 0), I2 = I1 + 1, I3 = FMath::Min(I1 + 2, Last);
			auto Read = [&](int32 c)
			{
				const float Y0 = S[I0 * Ch + c], Y1 = S[I1 * Ch + c], Y2 = S[I2 * Ch + c], Y3 = S[I3 * Ch + c];
				const float C1 = 0.5f * (Y2 - Y0);
				const float C2 = Y0 - 2.5f * Y1 + 2.f * Y2 - 0.5f * Y3;
				const float C3 = 0.5f * (Y3 - Y0) + 1.5f * (Y1 - Y2);
				return ((C3 * T + C2) * T + C1) * T + Y1;
			};
			const float Lv = V.HighPass(0, Read(0)) * G;
			const float Rv = ROff ? V.HighPass(1, Read(1)) * G : Lv;
			float* P = Out + i * NumChannels;
			if (NumChannels > 1)
			{
				P[0] += Lv;
				P[1] += Rv;
			}
			else
			{
				P[0] += 0.5f * (Lv + Rv);
			}
			V.Pos += V.Step;
		}
		if (bDone)
		{
			Voices.RemoveAt(v); // conserva el orden (la más vieja primero)
		}
	}
	Frame += NumFrames;
}

void FIWShotMixer::Init(const FSoundEffectSubmixInitData& InitData)
{
	SampleRate = InitData.SampleRate;
	Core = FIWShotMixerCore::Get(InitData.DeviceID);
}

void FIWShotMixer::OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
	const Audio::FAlignedFloatBuffer& In = *InData.AudioBuffer;
	Audio::FAlignedFloatBuffer& Out = *OutData.AudioBuffer;
	FMemory::Memcpy(Out.GetData(), In.GetData(), sizeof(float) * FMath::Min(In.Num(), Out.Num()));
	if (Core.IsValid() && InData.NumChannels == OutData.NumChannels)
	{
		Core->Render(Out.GetData(), InData.NumFrames, InData.NumChannels, SampleRate);
	}
}
