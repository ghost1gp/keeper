// Reproduce un UIWWeaponSoundBank (alias de IW) para el arma del jugador local, por su propio bus
// (/Game/_main/audio/mix/SMX_IWWeaponFire: compresor + limitador armados en tiempo de ejecución, cvars snd_iw*).
// No comparte nada con el sistema anterior (AMW19Character::PlayFireSounds / SMX_WeaponFire).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IWWeaponSoundBank.h"
#include "IWShotMixer.h"
#include "Sound/QuartzQuantizationUtilities.h"
#include "IWWeaponAudioComponent.generated.h"

class UAudioComponent;

class USoundBase;
class USoundConcurrency;
class USoundSubmix;
class USubmixEffectDynamicsProcessorPreset;
class USubmixEffectSubmixEQPreset;
class UQuartzClockHandle;

struct FIWFireContext
{
	bool bADS = false;
	bool bFirstShotOfPull = false;
	bool bSemiAuto = false;
	int32 AmmoLeftAfterShot = 1;
	FVector ListenerLocation = FVector::ZeroVector;
	// 60 / RPM del arma. > 0 = los disparos seguidos se agendan con Quartz a la cadencia exacta (snd_iwSched).
	float ShotIntervalSec = 0.f;
};

// Qué papeles sonaron (contadores de las pruebas automáticas).
struct FIWFireResult
{
	int32 Played = 0;
	bool bFirst = false;
	bool bLast = false;
	bool bAtmo = false;
};

// Un disparo agendado con Quartz (todas sus capas en el mismo tick). Si el reloj de audio salta más allá del tick antes de
// procesar el comando (tirón del audio), Quartz lo pasaría al siguiente múltiplo: segundos después sonaría un disparo
// fantasma. Si no arrancó a su hora + margen, se cancela.
UCLASS()
class KEEPER_API UIWScheduledShot : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void OnQuartzEvent(EQuartzCommandDelegateSubType EventType, FName Name);

	UPROPERTY()
	TArray<TWeakObjectPtr<UAudioComponent>> Voices;
	double DeadlineGameSec = 0.0;
	double TargetMs = 0.0;
	bool bStarted = false;
};

UCLASS(ClassGroup = (Audio))
class KEEPER_API UIWWeaponAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIWWeaponAudioComponent();
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	FIWFireResult PlayFire(const UIWWeaponSoundBank* Bank, const FIWFireContext& Ctx);
	// Precarga (sincrónica) todos los wav del banco. PlayFire lo hace solo la primera vez que ve un banco.
	void PrimeBank(const UIWWeaponSoundBank* Bank);
	bool PlayDryFire(const UIWWeaponSoundBank* Bank, bool bADS);

private:
	// TargetMs >= 0: arranca exacto (a la muestra) en ese tick del reloj Quartz; < 0: ya.
	bool PlayAlias(const UIWWeaponSoundBank* Bank, int32 AliasIndex, bool bADS, float ExtraGainDb, double TargetMs = -1.0);
	UQuartzClockHandle* GetClock();
	// Tick (ms del reloj) en que debe sonar este disparo, o < 0 para sonar ya.
	double ScheduleShot(const FIWFireContext& Ctx);
	// PCM del wav para el mezclador exacto (se copia una vez y se comparte entre componentes).
	static FIWShotPcmPtr GetPcm(USoundWave* Wave, class FAudioDevice* Dev);
	USoundBase* PickVariation(const TArray<TObjectPtr<USoundBase>>& Variations, int32 Key);
	USoundConcurrency* GetConcurrency(int32 AliasIndex, int32 MaxVoices, float FadeSec);
	// Bank: aplica su BusEQ (o el de snd_iwEQ). nullptr = deja el EQ como está.
	USoundSubmix* GetBus(const UIWWeaponSoundBank* Bank = nullptr);
	bool IsIndoor(const UIWWeaponSoundBank* Bank, const FVector& From) const;

	UPROPERTY(Transient)
	TObjectPtr<USoundSubmix> Bus;
	UPROPERTY(Transient)
	TObjectPtr<UIWShotMixerPreset> ShotMixer;
	// Disparo en armado para el mezclador exacto (nullptr = vía de PlaySound2D).
	FIWShot* BuildingShot = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<USubmixEffectSubmixEQPreset> EQ;
	FString AppliedEQKey;
	UPROPERTY(Transient)
	TObjectPtr<USubmixEffectDynamicsProcessorPreset> Compressor;
	UPROPERTY(Transient)
	TObjectPtr<USubmixEffectDynamicsProcessorPreset> Limiter;
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<USoundConcurrency>> Concurrency;
	// Reloj Quartz de 1 ms por tick que corre siempre: los disparos de una ráfaga se agendan en ticks absolutos
	// (Ancla + n * intervalo), así la cadencia no depende del cuadro del juego ni del búfer de audio.
	UPROPERTY(Transient)
	TObjectPtr<UQuartzClockHandle> Clock;
	double SchedAnchorMs = 0.0;
	double SchedIntervalMs = 0.0;
	int32 SchedIndex = 0;
	bool bSchedActive = false;
	float SchedFrameMsMax = 0.f;
	double SchedLastNowMs = 0.0;
	// Disparo agendado en curso (lo arman PlayFire / PlayAlias) y los que esperan confirmar que arrancaron.
	UPROPERTY(Transient)
	TObjectPtr<UIWScheduledShot> CurrentShot;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UIWScheduledShot>> PendingShots;
	FTimerHandle PendingSweepTimer;
	void SweepPendingShots();
	TSet<TWeakObjectPtr<const UIWWeaponSoundBank>> PrimedBanks;

	TMap<int32, int32> LastVariation;
	TWeakObjectPtr<const UIWWeaponSoundBank> LastBank;
	int32 BusDeviceId = INDEX_NONE;
	double LastShotTime = -1.0;
	int32 ChainShots = 0;
};
