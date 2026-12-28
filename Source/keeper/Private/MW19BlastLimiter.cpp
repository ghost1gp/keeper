// MW19BlastLimiter.cpp
#include "MW19BlastLimiter.h"

void FMW19BlastLimiter::OnPresetChanged()
{
	GET_EFFECT_SETTINGS(MW19BlastLimiter);
	S = Settings;
}

void FMW19BlastLimiter::OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
	const int32 Ch = InData.NumChannels, N = InData.NumFrames;
	const float* X = InData.AudioBuffer->GetData();
	float* Y = OutData.AudioBuffer->GetData();
	if (InData.NumChannels != OutData.NumChannels || Ch <= 0) return;
	const float Back = FMath::Exp(-1.f / (FMath::Max(S.ReleaseMs, 1.f) * 0.001f * SampleRate)), Down = 1.f - FMath::Exp(-1.f / (FMath::Max(S.AttackMs, 0.05f) * 0.001f * SampleRate));
	const float Top = FMath::Max(S.Ceiling, 0.1f);
	for (int32 f = 0; f < N; ++f, X += Ch, Y += Ch)
	{
		// La misma ganancia para todos los canales: la imagen estéreo no se mueve.
		float Peak = 0.f;
		for (int32 c = 0; c < Ch; ++c) Peak = FMath::Max(Peak, FMath::Abs(X[c]));
		Gain = 1.f + (Gain - 1.f) * Back;
		const float Need = Peak > Top ? Top / Peak : 1.f;
		if (Need < Gain) Gain += (Need - Gain) * Down;
		for (int32 c = 0; c < Ch; ++c)
		{
			const float V = X[c] * Gain, R = FMath::Abs(V) / Top;
			Y[c] = R < 0.2f ? V : V / FMath::Pow(1.f + R * R * R * R * R, 0.2f);
		}
	}
}
