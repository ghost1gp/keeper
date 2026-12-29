// MW19AudioEquipment.cpp
// Sonidos del equipo arrojadizo (métodos de UMW19AudioComponent): piques por superficie, explosiones por capas y distancia, humo, y el
// oído aturdido. Los reproduce el componente del jugador de esta máquina, que es el que oye. Ver Docs/EQUIPMENT.md.
#include "MW19AudioComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "MW19Options.h"
#include "keeper.h"
#include "MW19BlastLimiter.h"
#include "MW19Effects.h"
#include "MW19Equipment.h"
#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioMixerDevice.h"
#include "AudioMixerSubmix.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/SubmixEffectFilter.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

static TAutoConsoleVariable<float> CVarExplosionVolume(TEXT("snd_explosionVolume"), 1.f, TEXT("Volumen de las explosiones (todas las capas)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBounceVolume(TEXT("snd_grenadeBounceVolume"), 1.f, TEXT("Volumen de los piques de granadas y cuchillos."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDeafness(TEXT("snd_deafness"), 1.f, TEXT("Cuánto se apaga el mundo al quedar aturdido (0 = nada, 1 = como en IW)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarExplosionLog(TEXT("snd_explosionLog"), 0, TEXT("1 = [BLAST] con cada capa de una explosión, su volumen y su retardo."), ECVF_Default);

namespace
{
	const TCHAR* EquipAudio = TEXT("/Game/_main/audio/equipment/");
	/** Sube entre A y B, se mantiene y baja entre C y D (m). */
	float Window(float X, float A, float B, float C, float D) { return FMath::SmoothStep(A, B, X) * (1.f - FMath::SmoothStep(C, D, X)); }

	const TCHAR* BounceName(EMW19AudioSurface S, bool bFlashCan)
	{
		switch (S)
		{
		case EMW19AudioSurface::Dirt: return TEXT("dirt");
		case EMW19AudioSurface::Sand: case EMW19AudioSurface::Gravel: return bFlashCan ? TEXT("dirt") : TEXT("gravel");
		case EMW19AudioSurface::Mud: case EMW19AudioSurface::Water: return bFlashCan ? TEXT("dirt") : TEXT("mud");
		case EMW19AudioSurface::Grass: return TEXT("grass");
		case EMW19AudioSurface::Wood: return TEXT("wood");
		case EMW19AudioSurface::Metal: return TEXT("metal");
		case EMW19AudioSurface::Glass: return TEXT("glass");
		case EMW19AudioSurface::Carpet: case EMW19AudioSurface::Cloth: case EMW19AudioSurface::Flesh: return TEXT("carpet");
		default: return TEXT("concrete");
		}
	}
	const TCHAR* KnifeName(EMW19AudioSurface S, bool bBounce)
	{
		switch (S)
		{
		case EMW19AudioSurface::Dirt: case EMW19AudioSurface::Sand: case EMW19AudioSurface::Gravel: case EMW19AudioSurface::Mud: case EMW19AudioSurface::Grass: return TEXT("dirt");
		case EMW19AudioSurface::Wood: return TEXT("wood");
		case EMW19AudioSurface::Metal: return bBounce ? TEXT("metal_thin") : TEXT("metal");
		case EMW19AudioSurface::Glass: return TEXT("glass");
		case EMW19AudioSurface::Carpet: case EMW19AudioSurface::Cloth: return TEXT("carpet");
		default: return bBounce ? TEXT("concrete") : TEXT("rock");
		}
	}
	const TCHAR* DebrisName(EMW19Surface S)
	{
		switch (S)
		{
		case EMW19Surface::Concrete: case EMW19Surface::Plaster: case EMW19Surface::Brick: return TEXT("expl_debris_concrete");
		case EMW19Surface::Dirt: case EMW19Surface::Grass: return TEXT("expl_debris_dirt");
		case EMW19Surface::Sand: case EMW19Surface::Gravel: return TEXT("expl_debris_sand");
		case EMW19Surface::Wood: return TEXT("expl_debris_wood");
		case EMW19Surface::Metal: case EMW19Surface::MetalThin: return TEXT("expl_debris_mtl");
		case EMW19Surface::Glass: return TEXT("expl_debris_glass");
		default: return nullptr;
		}
	}
}

UMW19AudioComponent* UMW19AudioComponent::Local(const UWorld* World)
{
	const APlayerController* PC = World && GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	const APawn* P = PC ? PC->GetPawn() : nullptr;
	return P ? P->FindComponentByClass<UMW19AudioComponent>() : nullptr;
}

USoundBase* UMW19AudioComponent::EquipmentSound(const TCHAR* Group, int32 Max)
{
	return Max > 0 ? PickRandomSound(EquipAudio, Group, Max) : LoadSoundCached(FString::Printf(TEXT("%s%s.%s"), EquipAudio, Group, Group));
}

void UMW19AudioComponent::SpawnWorldSound(USoundBase* Sound, const FVector& Where, float Volume, float Pitch, float Delay, USoundAttenuation* Attenuation, float LpfHz, USoundConcurrency* Limit)
{
	UWorld* World = GetWorld();
	if (!World || !Sound || Volume < 0.005f) return;
	auto Play = [](const UWorld* W, USoundBase* S, const FVector& At, float V, float P, USoundAttenuation* A, float Lpf, USoundConcurrency* C)
	{
		UAudioComponent* AC = UGameplayStatics::SpawnSoundAtLocation(W, S, At, FRotator::ZeroRotator, V, P, 0.f, A, C, true);
		if (AC && Lpf > 0.f) { AC->SetLowPassFilterEnabled(true); AC->SetLowPassFilterFrequency(Lpf); }
	};
	if (Delay <= 0.01f) { Play(World, Sound, Where, Volume, Pitch, Attenuation, LpfHz, Limit); return; }
	FTimerHandle H;
	World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(World, [World, S = TWeakObjectPtr<USoundBase>(Sound), A = TWeakObjectPtr<USoundAttenuation>(Attenuation), C = TWeakObjectPtr<USoundConcurrency>(Limit), Where, Volume, Pitch, LpfHz, Play]()
	{
		if (S.IsValid()) Play(World, S.Get(), Where, Volume, Pitch, A.Get(), LpfHz, C.Get());
	}), Delay, false);
}

// ---------------- Piques ----------------
void UMW19AudioComponent::PlayGrenadeTouch(EMW19EquipmentKind Kind, const FVector& Where, EMW19AudioSurface Surface, float Speed, bool bRest)
{
	const float Vol = CVarBounceVolume.GetValueOnGameThread(), Pitch = FMath::FRandRange(0.96f, 1.04f);
	if (Kind == EMW19EquipmentKind::ThrowingKnife)
	{
		if (Surface == EMW19AudioSurface::Flesh)
		{
			PlaySpatial(EquipmentSound(TEXT("phy_knife_flesh"), 0), Where, 0.9f * Vol, Pitch, ImpactAttenuation, true);
			return;
		}
		const bool bBounce = !bRest;
		if (bRest && Speed < 200.f) return; // frenado en el piso: ya sonó al picar
		const FString Group = FString::Printf(TEXT("phys_knife_%s%s"), bBounce ? TEXT("bounce_") : TEXT(""), KnifeName(Surface, bBounce));
		PlaySpatial(EquipmentSound(*Group, 5), Where, FMath::GetMappedRangeValueClamped(FVector2f(80.f, 1500.f), FVector2f(0.18f, 0.75f), Speed) * Vol, Pitch, FootstepSprintAttenuation, true);
		return;
	}
	const bool bCan = Kind == EMW19EquipmentKind::Flash || Kind == EMW19EquipmentKind::Stun || Kind == EMW19EquipmentKind::Smoke;
	const TCHAR* Surf = BounceName(Surface, bCan);
	if (bRest && Speed < 80.f)
	{
		// Se asienta: el traqueteo de la espoleta (los archivos vienen muy bajos).
		PlaySpatial(EquipmentSound(*FString::Printf(TEXT("rattle_%s"), Surf), 4), Where, 1.6f * Vol, Pitch, FootstepSprintAttenuation, true);
		return;
	}
	const TCHAR* Hard = Speed > 600.f ? TEXT("hard") : Speed > 250.f ? TEXT("med") : TEXT("soft");
	USoundBase* S = EquipmentSound(*FString::Printf(TEXT("bounce_%s_%s_%s"), bCan ? TEXT("flash") : TEXT("frag"), Surf, Hard), 4);
	if (!S) S = EquipmentSound(*FString::Printf(TEXT("bounce_%s_%s_med"), bCan ? TEXT("flash") : TEXT("frag"), Surf), 4);
	// La "hard" de la lata viene 6 dB más fuerte que la de la granada.
	const float Level = FMath::GetMappedRangeValueClamped(FVector2f(60.f, 1300.f), FVector2f(0.3f, 0.95f), Speed) * (bCan && Speed > 600.f ? 0.6f : 1.f);
	PlaySpatial(S, Where, Level * Vol, Pitch, FootstepSprintAttenuation, true);
}

UAudioComponent* UMW19AudioComponent::StartGrenadeLoop(EMW19EquipmentKind Kind, USceneComponent* On)
{
	const bool bKnife = Kind == EMW19EquipmentKind::ThrowingKnife;
	if (!On || (!bKnife && Kind != EMW19EquipmentKind::Semtex)) return nullptr;
	USoundBase* S = EquipmentSound(bKnife ? TEXT("weap_throwing_knife_travel_lp") : TEXT("weap_semtex_beep_2sec"), bKnife ? 1 : 0);
	return S ? UGameplayStatics::SpawnSoundAttached(S, On, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, bKnife ? 0.8f : 0.45f, 1.f, 0.f, FootstepSprintAttenuation, nullptr, true) : nullptr;
}

void UMW19AudioComponent::PlayEquipmentPickup(EMW19EquipmentKind Kind)
{
	const bool bKnife = Kind == EMW19EquipmentKind::ThrowingKnife;
	if (USoundBase* S = EquipmentSound(bKnife ? TEXT("pu_throwing_knife") : TEXT("iw8_gren_pickup_frag"), 0)) UGameplayStatics::PlaySound2D(GetWorld(), S, 0.5f);
}

static const TCHAR* const DropAudio = TEXT("/Game/_main/audio/drop/");

void UMW19AudioComponent::PlayWeaponDrop(const UWeaponReceiverDataAsset* Gun, const FVector& Where, EMW19AudioSurface Surface, float Speed)
{
	if (!Gun || Gun->IsMelee()) return;
	const TCHAR* Name = TEXT("concrete");
	switch (Surface)
	{
	case EMW19AudioSurface::Dirt: case EMW19AudioSurface::Gravel: Name = TEXT("dirt"); break;
	case EMW19AudioSurface::Sand: Name = TEXT("sand"); break;
	case EMW19AudioSurface::Mud: Name = TEXT("mud"); break;
	case EMW19AudioSurface::Water: Name = TEXT("water"); break;
	case EMW19AudioSurface::Grass: Name = TEXT("grass"); break;
	case EMW19AudioSurface::Wood: Name = TEXT("wood_solid"); break;
	case EMW19AudioSurface::Metal: Name = TEXT("metal"); break;
	case EMW19AudioSurface::Carpet: case EMW19AudioSurface::Cloth: case EMW19AudioSurface::Flesh: Name = TEXT("carpet"); break;
	default: break;
	}
	const FString Group = FString::Printf(TEXT("weap_drop_metal_%s_%s"), Gun->WeaponClass == EMW19WeaponClass::SMG ? TEXT("smg") : TEXT("ar"), Name);
	USoundBase* S = Surface == EMW19AudioSurface::Water ? LoadSoundCached(FString::Printf(TEXT("%s%s.%s"), DropAudio, *Group, *Group)) : PickRandomSound(DropAudio, Group, 4);
	PlaySpatial(S, Where, FMath::GetMappedRangeValueClamped(FVector2f(60.f, 450.f), FVector2f(0.12f, 0.42f), Speed), FMath::FRandRange(0.96f, 1.04f), FootstepSprintAttenuation, true);
}

void UMW19AudioComponent::PlayWeaponPickup(const UWeaponReceiverDataAsset* Gun, const FVector& Where, bool bOwn)
{
	if (!Gun) return;
	const TCHAR* Name = Gun->WeaponClass == EMW19WeaponClass::SMG ? TEXT("iw8_weap_pickup_medium") : TEXT("iw8_weap_pickup_large");
	USoundBase* Layers[] = { LoadSoundCached(FString::Printf(TEXT("%s%s.%s"), DropAudio, Name, Name)), PickRandomSound(DropAudio, TEXT("iw8_weap_pickup_rattle"), 5) };
	for (USoundBase* S : Layers)
	{
		if (!S) continue;
		if (bOwn) UGameplayStatics::PlaySound2D(GetWorld(), S, 0.28f);
		else PlaySpatial(S, Where, 0.4f, 1.f, FootstepWalkAttenuation, true);
	}
}

void UMW19AudioComponent::PlayAmmoPickup()
{
	if (USoundBase* S = LoadSoundCached(FString::Printf(TEXT("%siw8_ammo_pickup.iw8_ammo_pickup"), DropAudio))) UGameplayStatics::PlaySound2D(GetWorld(), S, 0.3f);
}

void UMW19AudioComponent::PlayEquipmentCue(USoundBase* Sound, const FVector& Where, float Volume)
{
	if (Sound) PlaySpatial(Sound, Where, Volume, FMath::FRandRange(0.97f, 1.03f), FootstepWalkAttenuation, true);
}

// ---------------- Explosiones ----------------
USoundSubmix* UMW19AudioComponent::GetLimitedBus(const TCHAR* Name, TObjectPtr<UMW19BlastLimiterPreset>& Limiter, int32& ForDevice, float Ceiling, float Drive, float Dense)
{
	UWorld* World = GetWorld();
	USoundSubmix* Bus = LoadObject<USoundSubmix>(nullptr, *FString::Printf(TEXT("/Game/_main/audio/mix/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const FAudioDeviceHandle Device = World ? World->GetAudioDevice() : FAudioDeviceHandle();
	if (!Bus || !Device.IsValid()) return nullptr;
	if (ForDevice != (int32)Device.GetDeviceID())
	{
		ForDevice = (int32)Device.GetDeviceID();
		if (!Limiter)
		{
			Limiter = NewObject<UMW19BlastLimiterPreset>(this);
			Limiter->Settings.Ceiling = Ceiling;
			Limiter->Settings.Drive = Drive;
			Limiter->Settings.Dense = Dense;
		}
		UAudioMixerBlueprintLibrary::ClearSubmixEffects(this, Bus);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Bus, Limiter);
	}
	return Bus;
}

void UMW19AudioComponent::PlayExplosion(EMW19EquipmentKind Kind, const FVector& Where, EMW19Surface Surface, float Late)
{
	UWorld* World = GetWorld();
	if (!World) return;
	if (!BlastNearAttenuation)
	{
		// Cerca: entera hasta 6 m y apagada a los 100. Lejos: los archivos "dist" ya vienen con el aire puesto, casi no caen.
		BlastNearAttenuation = CreateLogAttenuation(600.f, 9400.f, 2500.f, 9000.f, 20000.f, 2500.f);
		BlastFarAttenuation = CreateLogAttenuation(3500.f, 46000.f, 9000.f, 40000.f, 20000.f, 3000.f);
	}
	// Los archivos de IW traen ~22 ms antes del golpe: se descuentan de lo que tarda el sonido en llegar.
	const float D = float(FVector::Dist(GetListenerLocation(), Where)), M = D / 100.f, Travel = FMath::Max(D / 34300.f - 0.022f, 0.f);
	USoundSubmix* Bus = GetBlastBus();
	float Gain = 1.f, Lpf = 0.f;
	ComputeAcousticObstruction(Where + FVector(0, 0, 40.f), Gain, Lpf);
	const FMW19AcousticEnv Env = QueryAcousticEnvironment(Where + FVector(0, 0, 60.f), true);
	const float Master = CVarExplosionVolume.GetValueOnGameThread(), Pitch = FMath::FRandRange(0.97f, 1.03f);
	// Through: cuánto de la capa atraviesa las paredes igual (los graves y las colas doblan la esquina).
	auto Layer = [&](const TCHAR* Group, int32 Max, float Vol, bool bFar, float Extra = 0.f, float Through = 0.f)
	{
		const float V = Vol * Master * FMath::Lerp(Gain, 1.f, Through);
		if (V < 0.02f) return;
		if (CVarExplosionLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[BLAST] %s vol %.2f a los %.0f ms (%.0f m, obstrucción %.2f, techo %d)"), Group, V, (Travel + Extra) * 1000.f, M, Gain, Env.bIndoor ? 1 : 0);
		USoundBase* S = EquipmentSound(Group, Max);
		if (S && Bus) { S->bEnableBaseSubmix = true; S->SoundSubmixObject = Bus; }
		SpawnWorldSound(S, Where, V, Pitch, Travel + Extra, bFar ? BlastFarAttenuation : BlastNearAttenuation, Through > 0.6f ? 0.f : Lpf);
	};
	const bool bSmoke = Kind == EMW19EquipmentKind::Smoke;
	if (!bSmoke || Late < 0.5f)
	{
		// Volúmenes ajustados contra la semtex de la captura de Ghost (blsim: error de 40 a 9). Suman mucho más que la escala a propósito:
		// el limitador del bus los aplasta como MW19. Por eso la distancia tiene que bajarlos rápido o de lejos sonaría igual de fuerte.
		const float Air = FMath::Min(1.f, FMath::Pow(8.f / FMath::Max(M, 0.5f), 0.9f)), Near = (1.f - FMath::SmoothStep(35.f, 85.f, M)) * Air;
		if (Kind == EMW19EquipmentKind::Frag || Kind == EMW19EquipmentKind::Semtex)
		{
			const bool bMetal = Surface == EMW19Surface::Metal || Surface == EMW19Surface::MetalThin;
			const bool bGround = Surface == EMW19Surface::Dirt || Surface == EMW19Surface::Sand || Surface == EMW19Surface::Gravel || Surface == EMW19Surface::Grass;
			Layer(TEXT("frag_expl_trans"), 7, 0.5f * Near, false);
			Layer(bMetal ? TEXT("frag_expl_body_mtl") : bGround ? TEXT("frag_expl_body_sand") : TEXT("frag_expl_body"), 8, 3.2f * Near, false);
			Layer(TEXT("frag_expl_crack"), 6, 3.1f * Near, false);
			Layer(TEXT("frag_expl_lfe"), 5, 2.5f * Near, false, 0.f, 0.7f);
			Layer(TEXT("frag_expl_swt"), 7, 3.7f * Near * (1.f - FMath::SmoothStep(12.f, 40.f, M)), false);
			if (const TCHAR* Debris = DebrisName(Surface)) Layer(Debris, 6, 0.3f * (1.f - FMath::SmoothStep(15.f, 45.f, M)), false, 0.2f);
			if (Env.bIndoor) Layer(TEXT("frag_expl_env_int"), 4, 2.6f * Air * (1.f - FMath::SmoothStep(50.f, 110.f, M)), false, 0.f, 0.5f);
			else Layer(TEXT("frag_expl_env_ext"), 7, 2.6f * Air * (1.f - FMath::SmoothStep(60.f, 140.f, M)) * (0.4f + 0.6f * Env.Openness), true, 0.f, 0.8f);
			Layer(TEXT("frag_expl_med_dist"), 8, 1.3f * Window(M, 22.f, 45.f, 75.f, 130.f), true, 0.f, 0.6f);
			Layer(TEXT("frag_expl_dist"), 4, 1.1f * Window(M, 60.f, 110.f, 170.f, 300.f), true, 0.f, 0.7f);
			Layer(TEXT("frag_expl_far_dist"), 7, 0.8f * FMath::SmoothStep(140.f, 240.f, M), true, 0.f, 0.8f);
		}
		else if (bSmoke)
		{
			Layer(TEXT("smoke_expl_trans"), 4, 0.3f * Near, false);
			Layer(TEXT("smoke_expl_body"), 6, 0.42f * Near, false);
			Layer(TEXT("smoke_expl_smoke_pop"), 6, 0.5f * Near, false);
			Layer(TEXT("smoke_expl_tone"), 6, 0.2f * Near, false);
			Layer(TEXT("smoke_expl_lfe"), 0, 0.35f * Near, false, 0.f, 0.6f);
			Layer(Env.bIndoor ? TEXT("smoke_expl_env_int") : TEXT("smoke_expl_env_ext"), 4, 0.3f * Near, false, 0.02f, 0.5f);
			Layer(TEXT("smoke_expl_dist"), 5, 0.5f * FMath::SmoothStep(35.f, 80.f, M), true, 0.f, 0.6f);
		}
		else
		{
			const bool bStun = Kind == EMW19EquipmentKind::Stun;
			Layer(bStun ? TEXT("concussion_expl_trans") : TEXT("flash_expl_trans"), 4, 1.1f * Near, false);
			Layer(bStun ? TEXT("concussion_expl_body") : TEXT("flash_expl_body"), 4, 1.7f * Near, false);
			Layer(bStun ? TEXT("concussion_expl_lfe") : TEXT("flash_expl_lfe"), 0, 1.4f * Near, false, 0.f, 0.7f);
			if (Env.bIndoor) Layer(TEXT("flash_expl_env_int"), 4, 0.8f * Near, false, 0.02f, 0.5f);
			Layer(bStun ? TEXT("concussion_expl_dist") : TEXT("flash_expl_dist"), 5, 0.75f * FMath::SmoothStep(35.f, 80.f, M), true, 0.f, 0.6f);
		}
	}
	if (!bSmoke) return;
	// La lata sigue largando humo 5,25 s (smoke_grenade.gsc) y se apaga con su cola.
	const float Left = 5.25f - Late;
	if (Left < 0.3f) return;
	if (UAudioComponent* Hiss = PlaySpatial(EquipmentSound(TEXT("smoke_grenade_smoke_lp"), 0), Where, 0.5f * Master, 1.f, FootstepSprintAttenuation, true))
	{
		Hiss->FadeIn(0.15f);
		FTimerHandle H;
		World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(Hiss, [Hiss]() { Hiss->FadeOut(0.5f, 0.f); }), Left, false);
		SpawnWorldSound(EquipmentSound(TEXT("smoke_grenade_smoke_tail"), 0), Where, 0.6f * Master * Gain, 1.f, FMath::Max(Left - 0.1f, 0.f), FootstepSprintAttenuation, Lpf);
	}
}

// snd_testExplosion <frag|semtex|flash|stun|smoke> <m>: solo el sonido, arriba de la cámara (sin paredes en el medio), para medir niveles.
static FAutoConsoleCommandWithWorldAndArgs GTestExplosionCommand(TEXT("snd_testExplosion"), TEXT("Solo el sonido de una explosión a esa distancia: snd_testExplosion <frag|semtex|flash|stun|smoke> <m>."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		UMW19AudioComponent* A = UMW19AudioComponent::Local(World);
		if (!PC || !PC->PlayerCameraManager || !A || Args.Num() < 2) return;
		const FString& K = Args[0];
		const EMW19EquipmentKind Kind = K == TEXT("smoke") ? EMW19EquipmentKind::Smoke : K == TEXT("flash") ? EMW19EquipmentKind::Flash : K == TEXT("stun") ? EMW19EquipmentKind::Stun : EMW19EquipmentKind::Frag;
		A->PlayExplosion(Kind, PC->PlayerCameraManager->GetCameraLocation() + FVector(0, 0, FCString::Atof(*Args[1]) * 100.f), EMW19Surface::Concrete, 0.f);
	}));

// snd_dumpBuses: cada submezcla del proyecto, de quién cuelga y si está sonando. Un bus sin padre no se oye.
static FAutoConsoleCommandWithWorldAndArgs GDumpBusesCommand(TEXT("snd_dumpBuses"), TEXT("Lista las submezclas: padre, hijas, voces, efectos y si suenan."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		Audio::FMixerDevice* Device = World ? static_cast<Audio::FMixerDevice*>(World->GetAudioDeviceRaw()) : nullptr;
		if (!Device) return;
		for (TObjectIterator<USoundSubmixBase> It; It; ++It)
		{
			const Audio::FMixerSubmixPtr M = Device->GetSubmixInstance(*It).Pin();
			if (!M) { UE_LOG(LogKeeper, Display, TEXT("[BUS] %s sin instancia"), *It->GetPathName()); continue; }
			const Audio::FMixerSubmixPtr P = M->GetParentSubmix().Pin();
			UE_LOG(LogKeeper, Display, TEXT("[BUS] %s id %u padre %s (%u) hijas %d voces %d cadenas %d suena %d"), *It->GetPathName(), M->GetId(), P ? *P->GetName() : TEXT("-"), P ? P->GetId() : 0u, M->GetChildren().Num(), M->GetNumSourceVoices(), M->GetNumChainEffects(), M->IsRenderingAudio() ? 1 : 0);
		}
	}));

// ---------------- Oído aturdido ----------------
void UMW19AudioComponent::SetDeafness(float Amount, float Tone)
{
	Amount = FMath::Clamp(Amount * CVarDeafness.GetValueOnGameThread(), 0.f, 1.f);
	Tone = FMath::Clamp(Tone, 0.f, 1.f);
	UWorld* World = GetWorld();
	if (!World || (FMath::IsNearlyEqual(Amount, LastDeafness, 0.004f) && FMath::IsNearlyEqual(Tone, LastDeafTone, 0.004f))) return;
	LastDeafness = Amount;
	LastDeafTone = Tone;
	// Todo el mundo pasa por SMX_World (la submezcla por defecto del proyecto); el pitido va directo a la salida, por SMX_Direct.
	static TWeakObjectPtr<USoundSubmix> WorldMix;
	if (!WorldMix.IsValid()) WorldMix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/_main/audio/mix/SMX_World.SMX_World"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (USoundSubmix* Mix = WorldMix.Get())
	{
		if (Amount > 0.004f)
		{
			if (!DeafFilter)
			{
				DeafFilter = NewObject<USubmixEffectFilterPreset>(this);
				bDeafFilterOn = false;
			}
			FSubmixEffectFilterSettings S = DeafFilter->GetSettings();
			S.FilterType = ESubmixFilterType::LowPass;
			S.FilterAlgorithm = ESubmixFilterAlgorithm::StateVariable;
			S.FilterFrequency = 18000.f * FMath::Pow(600.f / 18000.f, Amount);
			S.FilterQ = 0.8f;
			DeafFilter->SetSettings(S);
			if (!bDeafFilterOn) { UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Mix, DeafFilter); bDeafFilterOn = true; }
		}
		else if (bDeafFilterOn && DeafFilter)
		{
			UAudioMixerBlueprintLibrary::RemoveSubmixEffect(this, Mix, DeafFilter);
			bDeafFilterOn = false;
		}
		Mix->SetSubmixOutputVolume(this, FMath::Lerp(1.f, 0.4f, Amount) * MW19Options::Gain(EMW19Opt::VolEffects));
	}
	if (Tone > 0.01f)
	{
		if (!DeafTone)
		{
			if (USoundBase* S = EquipmentSound(TEXT("weap_flashbang_tone"), 0)) DeafTone = UGameplayStatics::SpawnSound2D(World, S, 0.0001f, 1.f, 0.f, nullptr, false, false);
		}
		if (DeafTone) DeafTone->SetVolumeMultiplier((MW19Options::On(EMW19Opt::SoftTinnitus) ? 0.1f : 0.4f) * Tone);
	}
	else if (DeafTone) { DeafTone->FadeOut(0.15f, 0.f); DeafTone->bAutoDestroy = true; DeafTone = nullptr; }
}
