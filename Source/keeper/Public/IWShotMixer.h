// Mezclador de disparos exacto a la muestra. Es el primer efecto del bus SMX_IWWeaponFire: mezcla las capas del disparo
// dentro del mismo búfer que se está renderizando.
// PlaySound2D arranca cada voz en el borde de un búfer (1024 = 21,3 ms): una ráfaga de 75 ms salía a 64/64/85 ms. Acá cada
// disparo de la ráfaga cae en ancla + n * intervalo. El margen para absorber el temblor del cuadro y del búfer es el
// silencio que los wav de IW ya traen antes del ataque (~30 ms), así que no agrega retardo (Quartz pedía ~60 ms).
// Docs/IW_WEAPON_AUDIO.md, sección 5.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundEffectSubmix.h"
#include "IWShotMixer.generated.h"

class USoundWave;

// PCM de un wav, copiado al precargar el banco (el hilo de audio nunca toca el USoundWave).
struct FIWShotPcm
{
	TArray<int16> Samples; // intercalado
	int32 NumChannels = 1;
	int32 NumFrames = 0;
	float SampleRate = 48000.f;
};
using FIWShotPcmPtr = TSharedPtr<const FIWShotPcm, ESPMode::ThreadSafe>;

struct FIWShotLayer
{
	FIWShotPcmPtr Pcm;
	float Gain = 1.f;
	float Pitch = 1.f;
	// Segundo del archivo donde está el ataque: ese punto se alinea con el ataque del disparo sea cual sea el tono.
	float AttackSec = 0.f;
	// Retardo del ataque de esta capa respecto del ataque del disparo (negativo = antes).
	float DelaySec = 0.f;
	uint32 VoiceKey = 0; // voces del mismo alias
	int32 MaxVoices = 0;
	float StealFadeSec = 0.05f;
	float HighPassHz = 0.f; // 0 = sin filtro
};

struct FIWShot
{
	TArray<FIWShotLayer, TInlineAllocator<8>> Layers;
	uint32 OwnerKey = 0;
	bool bChain = false;       // sigue la ráfaga en curso: ancla + n * IntervalSec
	float IntervalSec = 0.f;
	float LeadSec = 0.03f;     // del pedido al ataque
	bool bDebug = false;
};

// Estado de mezcla de un dispositivo de audio. Post desde el juego; Render desde el hilo de render de audio.
class FIWShotMixerCore
{
public:
	static TSharedRef<FIWShotMixerCore, ESPMode::ThreadSafe> Get(uint32 DeviceId);

	void Post(FIWShot&& Shot);
	void Render(float* Out, int32 NumFrames, int32 NumChannels, float SampleRate);
	// true si el efecto ya renderizó en este dispositivo (si no, conviene la vía de PlaySound2D).
	bool IsRunning() const { return bRunning; }

private:
	struct FVoice
	{
		FIWShotPcmPtr Pcm;
		double Pos = 0.0;
		double Step = 1.0;
		int64 StartFrame = 0;
		int64 FadeStart = MAX_int64;
		int32 FadeFrames = 1;
		float Gain = 1.f;
		uint32 Key = 0;
		// Pasa altos de 2.º orden (B0 = 0: apagado); estado por canal.
		float B0 = 0.f, A1 = 0.f, A2 = 0.f;
		float Z1[2] = { 0.f, 0.f }, Z2[2] = { 0.f, 0.f };
		float HighPass(int32 c, float X)
		{
			if (B0 <= 0.f)
			{
				return X;
			}
			const float Y = B0 * X + Z1[c];
			Z1[c] = -2.f * B0 * X - A1 * Y + Z2[c];
			Z2[c] = B0 * X - A2 * Y;
			return Y;
		}
	};
	struct FChain
	{
		double Anchor = 0.0;
		double Interval = 0.0;
		int32 Index = 0;
	};
	void StartShot(const FIWShot& Shot, float SampleRate);

	TQueue<FIWShot, EQueueMode::Mpsc> Pending;
	TArray<FVoice> Voices;
	TMap<uint32, FChain> Chains;
	int64 Frame = 0;
	std::atomic<bool> bRunning{ false };
};

USTRUCT()
struct FIWShotMixerSettings
{
	GENERATED_BODY()
};

class FIWShotMixer : public FSoundEffectSubmix
{
public:
	virtual void Init(const FSoundEffectSubmixInitData& InitData) override;
	virtual void OnPresetChanged() override {}
	virtual void OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) override;

private:
	TSharedPtr<FIWShotMixerCore, ESPMode::ThreadSafe> Core;
	float SampleRate = 48000.f;
};

UCLASS()
class KEEPER_API UIWShotMixerPreset : public USoundEffectSubmixPreset
{
	GENERATED_BODY()

public:
	EFFECT_PRESET_METHODS(IWShotMixer)

	UPROPERTY()
	FIWShotMixerSettings Settings;
};
