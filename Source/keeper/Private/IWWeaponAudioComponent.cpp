#include "IWWeaponAudioComponent.h"
#include "keeper.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Sound/AudioSettings.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectEQ.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "CollisionQueryParams.h"
#include "Quartz/QuartzSubsystem.h"
#include "Quartz/AudioMixerClockHandle.h"

// ---------------- cvars del sistema de alias de IW ----------------
static TAutoConsoleVariable<float> CVarIWVolume(TEXT("snd_iwVolume"), 1.f, TEXT("Escala general del sistema de alias de IW."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWBurstScale(TEXT("snd_iwBurstScale"), 1.f, TEXT("Escala de la caída en ráfaga de todos los alias (0 = sin caída)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWDebug(TEXT("snd_iwDebug"), 0, TEXT("1 = registra cada alias que suena ([IWSND])."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarIWSolo(TEXT("snd_iwSolo"), TEXT(""), TEXT("Calibración: solo suenan los alias de estos papeles (fire, mech, lfe, first, last, lowammo, atmo, refl, dryfire; separados por coma o /; / sirve en cg_autoTest, que corta en comas y +). Vacío o all = todos."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWComp(TEXT("snd_iwComp"), 0, TEXT("1 = bus del sistema IW con compresor y limitador. 0 = lineal: las caídas en ráfaga del banco se midieron capa por capa en MW19 y ya incluyen su dinámica (2026-12-26)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWCompThreshold(TEXT("snd_iwCompThreshold"), -16.f, TEXT("Umbral del compresor del bus IW (dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWCompRatio(TEXT("snd_iwCompRatio"), 4.f, TEXT("Relación del compresor del bus IW."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWCompAttack(TEXT("snd_iwCompAttack"), 10.f, TEXT("Ataque del compresor del bus IW (ms)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWCompRelease(TEXT("snd_iwCompRelease"), 40.f, TEXT("Liberación del compresor del bus IW (ms)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWCompGain(TEXT("snd_iwCompGain"), 0.f, TEXT("Ganancia de salida del compresor del bus IW (dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWLimitThreshold(TEXT("snd_iwLimitThreshold"), 6.f, TEXT("Techo del limitador del bus IW (dBFS). 6 = sin limitar: el estampido del video de MW19 llega recortado (factor de cresta ~1 dB), no limitado; con -1 el limitador bajaba todo el ataque 4 dB. Medido 2026-12-11."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWLimitRelease(TEXT("snd_iwLimitRelease"), 50.f, TEXT("Liberación del limitador del bus IW (ms)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWLimitAttack(TEXT("snd_iwLimitAttack"), 1.f, TEXT("Ataque del limitador del bus IW (ms). Muy corto + sin anticipación = recorta como un clipper (el estampido del video de MW19 llega recortado: factor de cresta ~1 dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWLimitLookahead(TEXT("snd_iwLimitLookahead"), 5.f, TEXT("Anticipación del limitador del bus IW (ms)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarIWEQ(TEXT("snd_iwEQ"), TEXT(""), TEXT("Calibración: reemplaza el BusEQ del banco. Bandas frecuencia:dB:octavas separadas por / (p. ej. 550:-3:1.5/90:3:1); off = plano; vacío = el del banco."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarIWRoleGain(TEXT("snd_iwRoleGain"), TEXT(""), TEXT("Calibración: dB extra por papel, papel:dB separados por / (p. ej. atmo:2/fire:-1). Vacío = ninguno."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWExact(TEXT("snd_iwExact"), 1, TEXT("1 = mezclador propio exacto a la muestra (IWShotMixer): cadencia pareja, sin retardo extra. 0 = PlaySound2D / Quartz (snd_iwSched)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWForceSpace(TEXT("snd_iwForceSpace"), 0, TEXT("Calibración: 0 = interior o exterior según el lugar; 1 = siempre exterior; 2 = siempre interior."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWSched(TEXT("snd_iwSched"), 0, TEXT("1 = los disparos de una ráfaga suenan a la cadencia exacta del arma (Quartz, a la muestra) con un retardo fijo (~60 ms con búfer de 1024: el PlayQuantized de UE tarda 3-4 búferes en llegar al reloj); 0 = cada disparo suena apenas llega (cadencia con el temblor del cuadro y del búfer de audio)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIWSchedLeadMs(TEXT("snd_iwSchedLeadMs"), 0.f, TEXT("Margen (ms) del agendado de snd_iwSched sobre el reloj de audio. 0 = automático (búfer + cuadro)."), ECVF_Default);

namespace
{
	// Ganancia que devuelve un mono 2D a nivel completo en cada canal, según cómo lo reparte el mezclador.
	float MonoUpmixCompensation()
	{
		switch (GetDefault<UAudioSettings>()->MonoChannelUpmixMethod)
		{
		case EMonoChannelUpmixMethod::Linear: return 2.f;
		case EMonoChannelUpmixMethod::EqualPower: return UE_SQRT_2;
		default: return 1.f;
		}
	}

	// PlatformHeadroomDB = -3 (WindowsEngine.ini) se aplica a cada voz del motor; el mezclador propio no pasa por ahí.
	constexpr float VoiceHeadroomComp = 1.4125f;

	const TCHAR* RoleName(EIWAliasRole R)
	{
		switch (R)
		{
		case EIWAliasRole::Fire: return TEXT("fire");
		case EIWAliasRole::Mech: return TEXT("mech");
		case EIWAliasRole::LFE: return TEXT("lfe");
		case EIWAliasRole::FirstShot: return TEXT("first");
		case EIWAliasRole::LastShot: return TEXT("last");
		case EIWAliasRole::LowAmmo: return TEXT("lowammo");
		case EIWAliasRole::Atmo: return TEXT("atmo");
		case EIWAliasRole::Reflection: return TEXT("refl");
		case EIWAliasRole::DryFire: return TEXT("dryfire");
		default: return TEXT("other");
		}
	}
}

UIWWeaponAudioComponent::UIWWeaponAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UIWWeaponAudioComponent::OnRegister()
{
	Super::OnRegister();
	// El bus se arma antes del primer disparo: insertar los efectos en el mismo cuadro del tiro dejaba ese tiro casi mudo.
	GetBus();
	// El reloj de agendado también arranca antes: el primer disparo necesita su estimación de tiempo.
	GetClock();
}

void UIWWeaponAudioComponent::OnUnregister()
{
	if (Clock)
	{
		if (UQuartzSubsystem* QS = GetWorld() ? UQuartzSubsystem::Get(GetWorld()) : nullptr)
		{
			UQuartzClockHandle* H = Clock;
			QS->DeleteClockByHandle(this, H);
		}
		Clock = nullptr;
	}
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PendingSweepTimer);
	}
	PendingShots.Reset();
	bSchedActive = false;
	Super::OnUnregister();
}

UQuartzClockHandle* UIWWeaponAudioComponent::GetClock()
{
	UWorld* World = GetWorld();
	if (Clock || !World || !World->IsGameWorld())
	{
		return Clock;
	}
	UQuartzSubsystem* QS = UQuartzSubsystem::Get(World);
	if (!QS)
	{
		return nullptr;
	}
	static int32 Generation = 0;
	const FName Name(*FString::Printf(TEXT("IWWeaponFire_%u_%d"), GetUniqueID(), ++Generation));
	Clock = QS->CreateNewClock(this, Name, FQuartzClockSettings(), true);
	if (Clock)
	{
		// Tick (= 1/32) de 1 ms: los disparos se agendan en ms absolutos desde que arrancó el reloj.
		UQuartzClockHandle* H = Clock;
		Clock->SetMillisecondsPerTick(this, FQuartzQuantizationBoundary(), FOnQuartzCommandEventBP(), H, 1.f);
		Clock->StartClock(this, H);
	}
	return Clock;
}

double UIWWeaponAudioComponent::ScheduleShot(const FIWFireContext& Ctx)
{
	UWorld* World = GetWorld();
	if (CVarIWSched.GetValueOnGameThread() == 0 || Ctx.ShotIntervalSec <= 0.f || !World)
	{
		bSchedActive = false;
		return -1.0;
	}
	UQuartzClockHandle* C = GetClock();
	const FAudioDeviceHandle Dev = World->GetAudioDevice();
	// Hora del reloj vista desde el juego: se actualiza una vez por búfer renderizado. Un comando que sale ahora se procesa
	// en el próximo búfer, que empieza entre NowMs y NowMs + BufMs.
	const double NowMs = C ? (double)C->GetEstimatedRunTime(this) * 1000.0 : 0.0;
	if (!C || !Dev.IsValid() || NowMs <= 0.0)
	{
		bSchedActive = false;
		return -1.0;
	}
	// Después de ~1 h el tick deja de ser exacto en float: se renueva el reloj entre ráfagas.
	if (NowMs > 3600000.0 && (!bSchedActive || Ctx.bFirstShotOfPull || ChainShots == 0))
	{
		if (UQuartzSubsystem* QS = UQuartzSubsystem::Get(World))
		{
			UQuartzClockHandle* H = Clock;
			QS->DeleteClockByHandle(this, H);
		}
		Clock = nullptr;
		GetClock();
		bSchedActive = false;
		return -1.0;
	}
	SchedLastNowMs = NowMs;
	const double BufMs = 1000.0 * Dev->GetBufferLength() / FMath::Max(Dev->GetSampleRate(), 1.f);
	// El disparo n llega hasta un cuadro tarde respecto de su hora ideal (el arma arrastra el resto entre tiros): el margen
	// cubre el peor cuadro reciente.
	SchedFrameMsMax = FMath::Max(World->GetDeltaSeconds() * 1000.f, SchedFrameMsMax * 0.98f);
	const float LeadCvar = CVarIWSchedLeadMs.GetValueOnGameThread();
	// Medido (2026-12-11, búfer 1024): el comando de PlayQuantized llega al reloj hasta ~3-4 búferes después (hilo de audio
	// por cuadro + init de la fuente + render); con menos margen pierde el tick.
	const double LeadMs = LeadCvar > 0.f ? (double)LeadCvar : 2.0 * BufMs + 1.5 * SchedFrameMsMax + 5.0;
	const double IntervalMs = Ctx.ShotIntervalSec * 1000.0;
	if (bSchedActive && !Ctx.bFirstShotOfPull && ChainShots > 0 && FMath::IsNearlyEqual(IntervalMs, SchedIntervalMs, 0.01))
	{
		const double Target = FMath::RoundToDouble(SchedAnchorMs + (SchedIndex + 1) * IntervalMs);
		if (Target - NowMs > BufMs + 1.0)
		{
			++SchedIndex;
			return Target;
		}
		// Llegó tarde (tirón): con TransportRelative un tick ya pasado saltaría al siguiente múltiplo; se re-ancla.
		if (CVarIWDebug.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[IWSND] agenda: disparo %d tarde (%.1f ms de margen), se re-ancla"), SchedIndex + 1, Target - NowMs);
		}
	}
	bSchedActive = true;
	SchedIndex = 0;
	SchedIntervalMs = IntervalMs;
	SchedAnchorMs = FMath::CeilToDouble(NowMs + BufMs + LeadMs);
	return SchedAnchorMs;
}

USoundSubmix* UIWWeaponAudioComponent::GetBus(const UIWWeaponSoundBank* Bank)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (!Bus)
	{
		Bus = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/_main/audio/mix/SMX_IWWeaponFire.SMX_IWWeaponFire"));
		if (!Bus)
		{
			UE_LOG(LogKeeper, Warning, TEXT("[IWSND] falta /Game/_main/audio/mix/SMX_IWWeaponFire (Scripts/audio/iw_weapon_bank.py): suena sin bus."));
			return nullptr;
		}
		ShotMixer = NewObject<UIWShotMixerPreset>(this, TEXT("IWShotMixer"));
		EQ = NewObject<USubmixEffectSubmixEQPreset>(this, TEXT("IWFireEQ"));
		Compressor = NewObject<USubmixEffectDynamicsProcessorPreset>(this, TEXT("IWFireCompressor"));
		Limiter = NewObject<USubmixEffectDynamicsProcessorPreset>(this, TEXT("IWFireLimiter"));
	}
	const FAudioDeviceHandle Device = World->GetAudioDevice();
	const int32 DeviceId = Device.IsValid() ? (int32)Device.GetDeviceID() : INDEX_NONE;
	if (DeviceId != INDEX_NONE && DeviceId != BusDeviceId)
	{
		BusDeviceId = DeviceId;
		UAudioMixerBlueprintLibrary::ClearSubmixEffects(this, Bus);
		// Las capas del disparo nacen dentro del bus: sin voces de entrada, el motor lo daría por callado y lo apagaría.
		FAudioDeviceHandle(Device)->SetSubmixAutoDisable(Bus, false);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Bus, ShotMixer);
		// EQ antes del compresor: el color de la mezcla entra a la dinámica igual que en el juego original.
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Bus, EQ);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Bus, Compressor);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Bus, Limiter);
		UE_LOG(LogKeeper, Display, TEXT("[IWSND] bus SMX_IWWeaponFire armado en el dispositivo %d"), DeviceId);
	}
	// Se leen en cada disparo: calibración en vivo por consola.
	const bool bBypass = CVarIWComp.GetValueOnGameThread() == 0;
	if (Bank)
	{
		// EQ del banco, o el de snd_iwEQ ("f:dB:oct/..."; off = plano). Solo se reenvía si cambió.
		const FString Over = CVarIWEQ.GetValueOnGameThread().TrimStartAndEnd();
		TArray<FIWBusEQBand> Bands;
		if (Over.IsEmpty())
		{
			Bands = Bank->BusEQ;
		}
		else if (!Over.Equals(TEXT("off"), ESearchCase::IgnoreCase))
		{
			TArray<FString> Parts;
			Over.ParseIntoArray(Parts, TEXT("/"));
			for (const FString& P : Parts)
			{
				TArray<FString> F;
				P.ParseIntoArray(F, TEXT(":"));
				if (F.Num() >= 2)
				{
					FIWBusEQBand B;
					B.FrequencyHz = FCString::Atof(*F[0]);
					B.GainDb = FCString::Atof(*F[1]);
					B.BandwidthOctaves = F.Num() >= 3 ? FCString::Atof(*F[2]) : 1.f;
					Bands.Add(B);
				}
			}
		}
		FString Key;
		for (const FIWBusEQBand& B : Bands)
		{
			Key += FString::Printf(TEXT("%.1f:%.2f:%.2f/"), B.FrequencyHz, B.GainDb, B.BandwidthOctaves);
		}
		if (Key != AppliedEQKey)
		{
			AppliedEQKey = Key;
			FSubmixEffectSubmixEQSettings ES;
			for (const FIWBusEQBand& B : Bands)
			{
				FSubmixEffectEQBand E;
				E.Frequency = FMath::Clamp(B.FrequencyHz, 20.f, 20000.f);
				E.Bandwidth = FMath::Clamp(B.BandwidthOctaves, 0.1f, 2.f);
				E.GainDb = FMath::Clamp(B.GainDb, -30.f, 20.f);
				E.bEnabled = true;
				ES.EQBands.Add(E);
			}
			EQ->SetSettings(ES);
			if (CVarIWDebug.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[IWSND] EQ del bus: %s"), Key.IsEmpty() ? TEXT("plano") : *Key);
			}
		}
	}
	{
		FSubmixEffectDynamicsProcessorSettings S = Compressor->GetSettings();
		S.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Compressor;
		S.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
		S.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Average;
		S.ThresholdDb = CVarIWCompThreshold.GetValueOnGameThread();
		S.Ratio = FMath::Max(CVarIWCompRatio.GetValueOnGameThread(), 1.f);
		S.KneeBandwidthDb = 6.f;
		S.LookAheadMsec = 2.f;
		S.AttackTimeMsec = FMath::Max(CVarIWCompAttack.GetValueOnGameThread(), 0.1f);
		S.ReleaseTimeMsec = FMath::Max(CVarIWCompRelease.GetValueOnGameThread(), 1.f);
		S.OutputGainDb = CVarIWCompGain.GetValueOnGameThread();
		S.bBypass = bBypass;
		Compressor->SetSettings(S);
	}
	{
		FSubmixEffectDynamicsProcessorSettings L = Limiter->GetSettings();
		L.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
		L.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
		L.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
		L.ThresholdDb = CVarIWLimitThreshold.GetValueOnGameThread();
		L.KneeBandwidthDb = 0.f;
		L.LookAheadMsec = FMath::Max(CVarIWLimitLookahead.GetValueOnGameThread(), 0.f);
		L.bAnalogMode = false;
		L.AttackTimeMsec = FMath::Max(CVarIWLimitAttack.GetValueOnGameThread(), 0.01f);
		L.ReleaseTimeMsec = FMath::Max(CVarIWLimitRelease.GetValueOnGameThread(), 1.f);
		L.OutputGainDb = 0.f;
		L.bBypass = bBypass;
		Limiter->SetSettings(L);
	}
	return Bus;
}

USoundConcurrency* UIWWeaponAudioComponent::GetConcurrency(int32 AliasIndex, int32 MaxVoices, float FadeSec)
{
	if (MaxVoices <= 0)
	{
		return nullptr;
	}
	TObjectPtr<USoundConcurrency>& Slot = Concurrency.FindOrAdd(AliasIndex);
	if (!Slot)
	{
		Slot = NewObject<USoundConcurrency>(this);
	}
	Slot->Concurrency.MaxCount = MaxVoices;
	Slot->Concurrency.bLimitToOwner = true;
	Slot->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
	Slot->Concurrency.VoiceStealReleaseTime = FMath::Max(FadeSec, 0.f);
	return Slot;
}

USoundBase* UIWWeaponAudioComponent::PickVariation(const TArray<TObjectPtr<USoundBase>>& Variations, int32 Key)
{
	if (Variations.Num() == 0)
	{
		return nullptr;
	}
	int32& Last = LastVariation.FindOrAdd(Key, INDEX_NONE);
	int32 Index = FMath::RandRange(0, Variations.Num() - 1);
	if (Variations.Num() > 1 && Index == Last)
	{
		Index = (Index + FMath::RandRange(1, Variations.Num() - 1)) % Variations.Num();
	}
	Last = Index;
	return Variations[Index];
}

bool UIWWeaponAudioComponent::IsIndoor(const UIWWeaponSoundBank* Bank, const FVector& From) const
{
	UWorld* World = GetWorld();
	if (!World || !Bank || Bank->IndoorCeilingDistance <= 0.f)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IWAtmoIndoor), false, GetOwner());
	TArray<AActor*> Attached;
	if (GetOwner())
	{
		GetOwner()->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
	}
	FHitResult Hit;
	return World->LineTraceSingleByChannel(Hit, From, From + FVector::UpVector * Bank->IndoorCeilingDistance, ECC_Visibility, Params);
}

FIWShotPcmPtr UIWWeaponAudioComponent::GetPcm(USoundWave* Wave, FAudioDevice* Dev)
{
	static TMap<TWeakObjectPtr<USoundWave>, FIWShotPcmPtr> Cache;
	if (!Wave)
	{
		return nullptr;
	}
	if (const FIWShotPcmPtr* Found = Cache.Find(Wave))
	{
		return *Found;
	}
	TSharedPtr<FIWShotPcm, ESPMode::ThreadSafe> P = MakeShared<FIWShotPcm, ESPMode::ThreadSafe>();
#if WITH_EDITOR
	{
		TArray<uint8> Raw;
		uint32 Rate = 0;
		uint16 Ch = 0;
		if (Wave->GetImportedSoundWaveData(Raw, Rate, Ch) && Rate > 0 && Ch > 0)
		{
			P->Samples.SetNumUninitialized(Raw.Num() / sizeof(int16));
			FMemory::Memcpy(P->Samples.GetData(), Raw.GetData(), P->Samples.Num() * sizeof(int16));
			P->SampleRate = (float)Rate;
			P->NumChannels = Ch;
		}
	}
#endif
	if (P->Samples.Num() == 0)
	{
		// Juego empaquetado: el PCM que deja la precarga completa (PrimeBank). Una voz del motor se lo puede haber llevado ya.
		if (!Wave->RawPCMData && Dev && !Wave->IsStreaming())
		{
			Dev->Precache(Wave, true, true, true);
		}
		if (Wave->RawPCMData && Wave->RawPCMDataSize > 0)
		{
			P->Samples.SetNumUninitialized(Wave->RawPCMDataSize / sizeof(int16));
			FMemory::Memcpy(P->Samples.GetData(), Wave->RawPCMData, P->Samples.Num() * sizeof(int16));
			P->SampleRate = Wave->GetSampleRateForCurrentPlatform();
			P->NumChannels = FMath::Max(Wave->NumChannels, 1);
		}
	}
	if (P->Samples.Num() == 0 || P->NumChannels < 1 || P->NumChannels > 2)
	{
		return nullptr;
	}
	P->NumFrames = P->Samples.Num() / P->NumChannels;
	Cache.Add(Wave, P);
	return P;
}

bool UIWWeaponAudioComponent::PlayAlias(const UIWWeaponSoundBank* Bank, int32 AliasIndex, bool bADS, float ExtraGainDb, double TargetMs)
{
	const FIWSoundAlias& A = Bank->Aliases[AliasIndex];
	const TArray<TObjectPtr<USoundBase>>& Vars = (bADS && A.VariationsADS.Num() > 0) ? A.VariationsADS : A.Variations;
	const int32 Key = AliasIndex * 2 + ((bADS && A.VariationsADS.Num() > 0) ? 1 : 0);
	USoundBase* Sound = PickVariation(Vars, Key);
	const float BaseVol = (bADS && A.VolumeADS >= 0.f) ? A.VolumeADS : A.Volume;
	const float RandDb = A.VolumeRandomDb > 0.f ? FMath::FRandRange(-A.VolumeRandomDb, A.VolumeRandomDb) : 0.f;
	// Unreal reparte un mono 2D en los dos canales según Audio Settings > MonoChannelUpmixMethod (en este proyecto Linear:
	// -6 dB por canal). Los volúmenes del banco están medidos con el mono a nivel completo en el centro (como se oye en la
	// mezcla estéreo de IW): se compensa para que mono y estéreo queden parejos.
	const USoundWave* Wave = Cast<USoundWave>(Sound);
	const float MonoComp = (Bank->bMonoFullLevel && Wave && Wave->NumChannels == 1) ? MonoUpmixCompensation() : 1.f;
	// Calibración: snd_iwRoleGain "atmo:2/fire:-1" suma dB por papel (cadera y ADS) sin rearmar el banco.
	float RoleDb = 0.f;
	{
		const FString RG = CVarIWRoleGain.GetValueOnGameThread();
		if (!RG.IsEmpty())
		{
			TArray<FString> Parts;
			RG.ParseIntoArray(Parts, TEXT("/"));
			for (const FString& P : Parts)
			{
				FString Name, Db;
				if (P.Split(TEXT(":"), &Name, &Db) && Name.TrimStartAndEnd().Equals(RoleName(A.Role), ESearchCase::IgnoreCase))
				{
					RoleDb += FCString::Atof(*Db);
				}
			}
		}
	}
	const float FullVol = Bank->Volume * FMath::Max(CVarIWVolume.GetValueOnGameThread(), 0.f) * BaseVol * FMath::Pow(10.f, (ExtraGainDb + RandDb + RoleDb) / 20.f);
	// Vía de PlaySound2D: compensa el reparto del mono y el headroom que el motor le aplica a cada voz.
	const float Vol = FullVol * MonoComp * VoiceHeadroomComp;
	if (!Sound || Vol <= 0.f)
	{
		return false;
	}
	const bool bPitchADS = bADS && A.PitchMinADS > 0.f && A.PitchMaxADS > 0.f;
	const float P0 = bPitchADS ? A.PitchMinADS : A.PitchMin;
	const float P1 = bPitchADS ? A.PitchMaxADS : A.PitchMax;
	const float Pitch = FMath::FRandRange(FMath::Min(P0, P1), FMath::Max(P0, P1));
	if (BuildingShot && Wave && GetWorld())
	{
		const FAudioDeviceHandle Dev = GetWorld()->GetAudioDevice();
		if (FIWShotPcmPtr Pcm = GetPcm(const_cast<USoundWave*>(Wave), Dev.GetAudioDevice()))
		{
			FIWShotLayer& L = BuildingShot->Layers.AddDefaulted_GetRef();
			L.Pcm = Pcm;
			L.Gain = FullVol;
			L.Pitch = Pitch;
			// Sin AttackSec se alinea el comienzo del archivo (más StartOffsetSec) con el pedido del disparo.
			L.AttackSec = A.AttackSec > 0.f ? A.AttackSec : Bank->LeadSec * Pitch + A.StartOffsetSec;
			L.DelaySec = A.DelaySec;
			L.VoiceKey = HashCombine(GetUniqueID(), HashCombine(Bank->GetUniqueID(), AliasIndex));
			L.MaxVoices = A.MaxVoices;
			L.StealFadeSec = A.VoiceStealFadeSec;
		L.HighPassHz = A.HighPassHz;
			if (CVarIWDebug.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[IWSND] t=%.4f %-7s %s vol %.3f (%+.1f dB ráfaga) pitch %.3f exacto"), GetWorld()->GetTimeSeconds(), RoleName(A.Role), *Sound->GetName(), FullVol, ExtraGainDb, Pitch);
			}
			return true;
		}
	}
	USoundConcurrency* Conc = GetConcurrency(AliasIndex, A.MaxVoices, A.VoiceStealFadeSec);
	if (CVarIWDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[IWSND] t=%.4f %-7s %s vol %.3f (%+.1f dB ráfaga) pitch %.3f tick %.0f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f,
			RoleName(A.Role), *Sound->GetName(), Vol, ExtraGainDb, Pitch, TargetMs);
	}
	// Los assets del banco ya vienen ruteados a SMX_IWWeaponFire (Scripts/audio/iw_weapon_bank.py); acá solo se asegura
	// que el bus tenga su cadena armada en este dispositivo y el EQ de este banco.
	GetBus(Bank);
	const float Start = FMath::Max(A.StartOffsetSec, 0.f);
	if (TargetMs >= 0.0 && Clock && GetWorld())
	{
		// Agendado con Quartz: arranca exacto en el tick (el retardo del alias también entra exacto, sin timer).
		UAudioComponent* AC = NewObject<UAudioComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this);
		AC->bAutoActivate = false;
		AC->bAutoDestroy = true;
		AC->bAllowSpatialization = false;
		AC->SetSound(Sound);
		AC->SetVolumeMultiplier(Vol);
		AC->SetPitchMultiplier(Pitch);
		if (Conc)
		{
			AC->ConcurrencySet.Add(Conc);
		}
		AC->RegisterComponentWithWorld(GetWorld());
		FQuartzQuantizationBoundary B(EQuartzCommandQuantization::Tick, (float)FMath::RoundToDouble(TargetMs + FMath::Max(A.DelaySec, 0.f) * 1000.0),
			EQuarztQuantizationReference::TransportRelative, true);
		FOnQuartzCommandEventBP OnEvent;
		if (CurrentShot)
		{
			CurrentShot->Voices.Add(AC);
			OnEvent.BindUFunction(CurrentShot, GET_FUNCTION_NAME_CHECKED(UIWScheduledShot, OnQuartzEvent));
		}
		UQuartzClockHandle* H = Clock;
		AC->PlayQuantized(this, H, B, OnEvent, Start);
		return true;
	}
	if (A.DelaySec > KINDA_SMALL_NUMBER && GetWorld())
	{
		TWeakObjectPtr<UIWWeaponAudioComponent> WeakThis(this);
		TWeakObjectPtr<USoundBase> WeakSound(Sound);
		TWeakObjectPtr<USoundConcurrency> WeakConc(Conc);
		FTimerHandle H;
		GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakThis, WeakSound, WeakConc, Vol, Pitch, Start]()
		{
			if (WeakThis.IsValid() && WeakSound.IsValid())
			{
				UGameplayStatics::PlaySound2D(WeakThis.Get(), WeakSound.Get(), Vol, Pitch, Start, WeakConc.Get(), WeakThis->GetOwner());
			}
		}), A.DelaySec, false);
		return true;
	}
	UGameplayStatics::PlaySound2D(this, Sound, Vol, Pitch, Start, Conc, GetOwner());
	return true;
}

FIWFireResult UIWWeaponAudioComponent::PlayFire(const UIWWeaponSoundBank* Bank, const FIWFireContext& Ctx)
{
	FIWFireResult R;
	if (!Bank || !GetWorld())
	{
		return R;
	}
	PrimeBank(Bank);
	// Ráfaga: cuenta disparos seguidos (separados por menos de BurstGapSec). Un arma distinta empieza de cero.
	const double Now = GetWorld()->GetTimeSeconds();
	if (LastBank.Get() != Bank || LastShotTime < 0.0 || Now - LastShotTime > Bank->BurstGapSec)
	{
		ChainShots = 0;
	}
	else
	{
		++ChainShots;
	}
	LastShotTime = Now;
	LastBank = Bank;
	const float Ramp = FMath::Clamp((float)ChainShots / (float)FMath::Max(Bank->BurstRampShots, 1), 0.f, 1.f) * FMath::Max(CVarIWBurstScale.GetValueOnGameThread(), 0.f);
	// Mezclador exacto: las capas se juntan en un solo pedido y la cadencia la pone el hilo de audio. Si el efecto todavía no
	// renderizó en este dispositivo (o el wav no tiene PCM), cae a la vía de PlaySound2D.
	GetBus(Bank);
	FIWShot Shot;
	const TSharedRef<FIWShotMixerCore, ESPMode::ThreadSafe> Core = FIWShotMixerCore::Get((uint32)BusDeviceId);
	const bool bExact = CVarIWExact.GetValueOnGameThread() != 0 && Bus && Core->IsRunning();
	if (bExact)
	{
		Shot.OwnerKey = GetUniqueID();
		Shot.IntervalSec = Ctx.ShotIntervalSec;
		// En la ráfaga: el gatillo sigue apretado y el tiro llega a menos de un intervalo y medio del anterior.
		Shot.bChain = !Ctx.bFirstShotOfPull && !Ctx.bSemiAuto && ChainShots > 0;
		Shot.LeadSec = Bank->LeadSec;
		Shot.bDebug = CVarIWDebug.GetValueOnGameThread() != 0;
	}
	TGuardValue<FIWShot*> BuildGuard(BuildingShot, bExact ? &Shot : nullptr);
	// Todas las capas del disparo arrancan en el mismo tick (o ya, sin agendado).
	const double TargetMs = bExact ? -1.0 : ScheduleShot(Ctx);
	if (TargetMs >= 0.0)
	{
		CurrentShot = NewObject<UIWScheduledShot>(this);
		// Hora del juego en que ya debería haber arrancado (el reloj de audio y el del juego corren a la par) + margen
		// para un audio que se atrasa sin saltar.
		CurrentShot->DeadlineGameSec = Now + (TargetMs - SchedLastNowMs) / 1000.0 + 0.25;
		CurrentShot->TargetMs = TargetMs;
	}

	const bool bLastRound = Ctx.AmmoLeftAfterShot == 0;
	const bool bLowAmmo = Ctx.AmmoLeftAfterShot < Bank->LowAmmoRounds;
	bool bIndoorKnown = false, bIndoor = false;
	for (int32 i = 0; i < Bank->Aliases.Num(); ++i)
	{
		const FIWSoundAlias& A = Bank->Aliases[i];
		if (!A.bEnabled)
		{
			continue;
		}
		const FString Solo = CVarIWSolo.GetValueOnGameThread();
		if (!Solo.IsEmpty() && !Solo.Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			TArray<FString> Roles;
			const TCHAR* Seps[] = { TEXT(","), TEXT("/") };
			Solo.ParseIntoArray(Roles, Seps, 2);
			if (!Roles.Contains(RoleName(A.Role)))
			{
				continue;
			}
		}
		bool bPass = false;
		switch (A.Trigger)
		{
		case EIWAliasTrigger::EveryShot: bPass = true; break;
		case EIWAliasTrigger::FirstShotOfPull: bPass = Ctx.bFirstShotOfPull; break;
		case EIWAliasTrigger::FollowUpShot: bPass = !Ctx.bFirstShotOfPull; break;
		case EIWAliasTrigger::LastRound: bPass = bLastRound; break;
		case EIWAliasTrigger::LowAmmo: bPass = bLowAmmo; break;
		case EIWAliasTrigger::DryFire: bPass = false; break;
		}
		if (!bPass || (A.bSkipOnLastRound && bLastRound))
		{
			continue;
		}
		if ((A.FireMode == EIWAliasFireMode::SemiOnly && !Ctx.bSemiAuto) || (A.FireMode == EIWAliasFireMode::AutoOnly && Ctx.bSemiAuto))
		{
			continue;
		}
		if (A.Space != EIWAliasSpace::Any)
		{
			if (!bIndoorKnown)
			{
				const int32 Force = CVarIWForceSpace.GetValueOnGameThread();
				bIndoor = Force == 0 ? IsIndoor(Bank, Ctx.ListenerLocation) : Force == 2;
				bIndoorKnown = true;
			}
			if ((A.Space == EIWAliasSpace::Interior) != bIndoor)
			{
				continue;
			}
		}
		const float Drop = (Ctx.bADS && A.BurstDropDbADS >= 0.f) ? A.BurstDropDbADS : A.BurstDropDb;
		if (PlayAlias(Bank, i, Ctx.bADS, -Drop * Ramp, TargetMs))
		{
			++R.Played;
			R.bFirst |= A.Role == EIWAliasRole::FirstShot;
			R.bLast |= A.Role == EIWAliasRole::LastShot;
			R.bAtmo |= A.Role == EIWAliasRole::Atmo;
		}
	}
	if (Shot.Layers.Num() > 0)
	{
		Core->Post(MoveTemp(Shot));
	}
	const FString LastShotName = CurrentShot ? CurrentShot->GetName() : FString();
	if (CurrentShot)
	{
		if (CurrentShot->Voices.Num() > 0)
		{
			PendingShots.Add(CurrentShot);
			if (!GetWorld()->GetTimerManager().IsTimerActive(PendingSweepTimer))
			{
				GetWorld()->GetTimerManager().SetTimer(PendingSweepTimer, this, &UIWWeaponAudioComponent::SweepPendingShots, 0.1f, true);
			}
		}
		CurrentShot = nullptr;
	}
	if (CVarIWDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[IWSND] disparo %s%s quedan %d, seguidos %d (rampa %.2f)%s: %d alias %s"), Ctx.bADS ? TEXT("ADS") : TEXT("cadera"),
			Ctx.bFirstShotOfPull ? TEXT(" primero") : TEXT(""), Ctx.AmmoLeftAfterShot, ChainShots, Ramp, bIndoorKnown ? (bIndoor ? TEXT(" interior") : TEXT(" exterior")) : TEXT(""), R.Played, *LastShotName);
	}
	return R;
}

void UIWScheduledShot::OnQuartzEvent(EQuartzCommandDelegateSubType EventType, FName Name)
{
	if (CVarIWDebug.GetValueOnGameThread() != 0 && (EventType == EQuartzCommandDelegateSubType::CommandOnFailedToQueue || EventType == EQuartzCommandDelegateSubType::CommandOnCanceled))
	{
		UE_LOG(LogKeeper, Display, TEXT("[IWSND] quartz %s evento %d"), *GetName(), (int32)EventType);
	}
	if (EventType == EQuartzCommandDelegateSubType::CommandOnAboutToStart || EventType == EQuartzCommandDelegateSubType::CommandOnStarted)
	{
		bStarted = true;
	}
}

void UIWWeaponAudioComponent::PrimeBank(const UIWWeaponSoundBank* Bank)
{
	UWorld* World = GetWorld();
	if (Bank && World)
	{
		GetBus(Bank); // EQ del banco puesto antes del primer disparo
	}
	if (!Bank || !World || PrimedBanks.Contains(Bank))
	{
		return;
	}
	FAudioDeviceHandle Dev = World->GetAudioDevice();
	if (!Dev.IsValid())
	{
		return;
	}
	PrimedBanks.Add(Bank);
	int32 N = 0;
	for (const FIWSoundAlias& A : Bank->Aliases)
	{
		for (const TArray<TObjectPtr<USoundBase>>* Vars : { &A.Variations, &A.VariationsADS })
		{
			for (USoundBase* S : *Vars)
			{
				// Precache con descompresión forzada hace check(RawPCMData == nullptr): un wav ya descomprimido
				// (otro alias con el mismo wav, otro componente tras reaparecer, el sistema viejo) crashea el editor.
				USoundWave* W = Cast<USoundWave>(S);
				if (W && W->RawPCMData == nullptr && !W->IsStreaming())
				{
					Dev->Precache(W, true, true, true);
					++N;
				}
				if (W && !GetPcm(W, Dev.GetAudioDevice()))
				{
					UE_LOG(LogKeeper, Warning, TEXT("[IWSND] %s sin PCM: suena por la vía de PlaySound2D"), *W->GetName());
				}
			}
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[IWSND] banco %s precargado: %d wav"), *Bank->GetName(), N);
}

void UIWWeaponAudioComponent::SweepPendingShots()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	for (int32 i = PendingShots.Num() - 1; i >= 0; --i)
	{
		UIWScheduledShot* S = PendingShots[i];
		if (!S || S->bStarted)
		{
			PendingShots.RemoveAtSwap(i);
			continue;
		}
		if (Now > S->DeadlineGameSec)
		{
			int32 Stopped = 0;
			for (const TWeakObjectPtr<UAudioComponent>& V : S->Voices)
			{
				if (V.IsValid())
				{
					V->Stop();
					++Stopped;
				}
			}
			UE_LOG(LogKeeper, Display, TEXT("[IWSND] agenda: %s no arrancó a su hora (tick %.0f, reloj %.0f): %d capas canceladas"), *S->GetName(), S->TargetMs, Clock ? Clock->GetEstimatedRunTime(this) * 1000.0 : -1.0, Stopped);
			PendingShots.RemoveAtSwap(i);
		}
	}
	if (PendingShots.Num() == 0)
	{
		World->GetTimerManager().ClearTimer(PendingSweepTimer);
	}
}

bool UIWWeaponAudioComponent::PlayDryFire(const UIWWeaponSoundBank* Bank, bool bADS)
{
	bool bAny = false;
	if (!Bank)
	{
		return false;
	}
	for (int32 i = 0; i < Bank->Aliases.Num(); ++i)
	{
		const FIWSoundAlias& A = Bank->Aliases[i];
		if (A.bEnabled && A.Trigger == EIWAliasTrigger::DryFire)
		{
			bAny |= PlayAlias(Bank, i, bADS, 0.f);
		}
	}
	return bAny;
}
