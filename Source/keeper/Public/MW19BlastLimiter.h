// MW19BlastLimiter.h
// Limitador del bus de explosiones (SMX_Blast). Las capas de una explosión de IW suman unos 12 dB por encima de la escala: MW19 las aplasta
// contra el techo y por eso suenan densas durante medio segundo. Baja la ganancia en ~2 ms, la devuelve en 80 y redondea lo que se pasa.
// El motor no trae un techo de verdad (Docs/WEAPON_AUDIO.md). Ver Docs/EQUIPMENT.md, sección Sonido.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundEffectSubmix.h"
#include "MW19BlastLimiter.generated.h"

USTRUCT()
struct FMW19BlastLimiterSettings
{
	GENERATED_BODY()
	UPROPERTY()
	float Ceiling = 0.95f;
	/** Ganancia de entrada, antes del techo. El volumen de un sonido suelto no pasa de 4 en el motor. */
	UPROPERTY()
	float Drive = 1.f;
	/** Nivel medio (120 ms) que la suma no pasa: varias armas a la vez se aprietan entre ellas en vez de tapar la propia. 0 = sin tope. */
	UPROPERTY()
	float Dense = 0.f;
	UPROPERTY()
	float AttackMs = 2.f;
	UPROPERTY()
	float ReleaseMs = 80.f;
};

class FMW19BlastLimiter : public FSoundEffectSubmix
{
public:
	virtual void Init(const FSoundEffectSubmixInitData& InitData) override { SampleRate = InitData.SampleRate; }
	virtual void OnPresetChanged() override;
	virtual void OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) override;

private:
	FMW19BlastLimiterSettings S;
	float SampleRate = 48000.f;
	float Gain = 1.f;
	float Power = 0.f;
};

UCLASS()
class KEEPER_API UMW19BlastLimiterPreset : public USoundEffectSubmixPreset
{
	GENERATED_BODY()

public:
	EFFECT_PRESET_METHODS(MW19BlastLimiter)

	UPROPERTY()
	FMW19BlastLimiterSettings Settings;
};
