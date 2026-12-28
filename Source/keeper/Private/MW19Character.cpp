// MW19Character.cpp
#include "MW19Character.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UnrealClient.h"
#include "Misc/ScopeExit.h"
#include "GameFramework/WorldSettings.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "WorldPartition/WorldPartition.h"
#include "AssetRegistry/AssetData.h"
#include "keeper.h"
#include "MW19MovementComponent.h"
#include "MW19AudioComponent.h"
#include "IWWeaponAudioComponent.h"
#include "IWWeaponSoundBank.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponComponent.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19ArmsMeshComponent.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "WeaponAnimSet.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/GameModeBase.h"
#include "MW19Ragdoll.h"
#include "Sound/SoundBase.h"
#include "Kismet/KismetMathLibrary.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/InputSettings.h"
#include "RenderCore.h"
#include "HAL/IConsoleManager.h"
#include "MW19HUD.h"
#include "MW19Match.h"
#include "MW19WeaponMotion.h"
#include "MW19TargetDummy.h"
#include "GameFramework/HUD.h"
#include "MW19WeaponPickup.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Net/UnrealNetwork.h"
#include "InputAction.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "UObject/UObjectIterator.h"
#include "MW19BodyAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "MW19Tracer.h"
#include "MW19Effects.h"
#include "MW19Casing.h"
#include "Components/AudioComponent.h"
#include "Engine/DamageEvents.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectReverb.h"
#include "SubmixEffects/SubmixEffectFilter.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioDevice.h"
#include "AudioDevice.h"

// Variable de consola con prioridad sobre el stat del arma: -1 (por defecto) = usar FWeaponFeelStats del arma equipada.
static TAutoConsoleVariable<float> CVarElbowCompressionChar(TEXT("cg_elbowCompression"), -1.f, TEXT("Cuánto se corre el objetivo del codo izquierdo por cada cm que el retroceso empuja el arma hacia el cuerpo. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIWFire(TEXT("snd_iwFire"), 1,
	TEXT("1 = las armas con IWSoundBank en su Data Asset suenan con el sistema de alias de IW; 0 = todas con el sistema anterior (A/B)."), ECVF_Default);
static float FeelOv(const TAutoConsoleVariable<float>& C, float StatValue)
{
	const float V = C.GetValueOnGameThread();
	return V >= 0.f ? V : StatValue;
}

// ---- Animaciones de postura de IW (tirarse y arrastrarse cuerpo a tierra) ----
// En IW, para rifles, estas animaciones genéricas solo mueven tag_ads (el viewmodel entero) y tag_camera (la cámara);
// los datos salen de los .seanim con Scripts/anim/seanim_to_inl.ps1. Video de referencia: jump-crouch-prone-to-implement.mp4.
#include "MW19StanceAnimData.inl"
static TAutoConsoleVariable<float> CVarSlidePitchCenterTime(TEXT("cg_slidePitchCenterTime"), 0.28f,
	TEXT("Segundos del comienzo del slide en que el pitch de la cámara se lleva suave al horizonte (0 = apagado). El mouse sigue sumando encima."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchCenterMin(TEXT("cg_slidePitchCenterMin"), 5.f,
	TEXT("Grados de inclinación (arriba o abajo) a partir de los que el slide centra el pitch."), ECVF_Default);
static TAutoConsoleVariable<float> CVarKickAttackMs(TEXT("cg_kickAttackMs"), 18.f,
	TEXT("Ataque del golpe de cada tiro (ms): los impulsos de velocidad de la mira y del viewmodel entran con curva S en este tiempo (~2-3 cuadros) en vez de enteros en el cuadro del disparo. Mismo total. 0 = antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarKickOrganic(TEXT("cg_kickOrganic"), 0.04f,
	TEXT("Variación orgánica del golpe entre tiros consecutivos: amplitud (fracción) de un ruido suave (no al azar puro) sobre el golpe y su duración de ataque. Media 1. 0 = apagado."), ECVF_Default);
// Micro-asentamiento al encarar la mira justo después de esprintar o deslizarse: oscilación amortiguada solo del viewmodel
// (no toca la vista ni el punto de impacto, no bloquea el disparo).
static TAutoConsoleVariable<float> CVarAdsSettleFromMove(TEXT("cg_adsSettleFromMove"), 1.f,
	TEXT("Asentamiento del arma al entrar en ADS desde sprint/slide: escala (0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettleTime(TEXT("cg_adsSettleTime"), 0.2f,
	TEXT("Asentamiento ADS: duración (s) de la oscilación (un ciclo; se apaga del todo a 1,3x)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettleWindow(TEXT("cg_adsSettleWindow"), 0.3f,
	TEXT("Asentamiento ADS: segundos después del sprint/slide en los que apuntar todavía cuenta como 'desde movimiento'."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettleAt(TEXT("cg_adsSettleAt"), 0.7f,
	TEXT("Asentamiento ADS: arranca cuando la transición de ADS llega a esta fracción (el arma llegando al hombro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettlePitch(TEXT("cg_adsSettlePitch"), 0.4f,
	TEXT("Asentamiento ADS: grados que cabecea hacia abajo el arma en el primer lóbulo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettleRoll(TEXT("cg_adsSettleRoll"), 0.5f,
	TEXT("Asentamiento ADS: grados de roll en el primer lóbulo (lado al azar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSettleDrop(TEXT("cg_adsSettleDrop"), 0.15f,
	TEXT("Asentamiento ADS: cm que baja el arma en el primer lóbulo."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarAdsSettleLog(TEXT("cg_adsSettleLog"), 0, TEXT("Pruebas: [ADSSETTLE] por cuadro mientras dura el asentamiento."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchCenterMinTrigger(TEXT("cg_slidePitchCenterMinTrigger"), -28.f,
	TEXT("El centrado del slide solo se activa si al empezar el slide el pitch está por debajo de este valor (grados, negativo = abajo). Mirando al frente o un poco abajo el pitch no se toca. 90 = siempre (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchCenterTarget(TEXT("cg_slidePitchCenterTarget"), -8.f,
	TEXT("Pitch fijo al que lleva el centrado del slide con cg_slidePitchCenterMode 0 (0 = horizonte)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSlidePitchCenterMode(TEXT("cg_slidePitchCenterMode"), 1,
	TEXT("Centrado del slide: 1 = el pitch que pone la mira, desde la altura real de los ojos agachado, en la altura de los ojos de un jugador de pie a cg_slidePitchCenterDist (casi el horizonte, un poco arriba); 0 = pitch fijo cg_slidePitchCenterTarget (antes, -8)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchCenterDist(TEXT("cg_slidePitchCenterDist"), 1500.f,
	TEXT("cm a los que se mira la altura de referencia en el centrado del slide (cg_slidePitchCenterMode 1)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchCenterRefZ(TEXT("cg_slidePitchCenterRefZ"), -1.f,
	TEXT("Altura (cm sobre el piso) a la que apunta el centrado del slide. -1 = la de los ojos de pie del propio personaje."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSlidePitchLog(TEXT("cg_slidePitchLog"), 0,
	TEXT("1 = [SLIDEPITCH] al empezar el slide (alturas de ojos, pitch inicial y objetivo) y cada cuadro mientras centra."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStanceAnim(TEXT("cg_stanceAnim"), 1.f, TEXT("Escala de las animaciones de postura de IW (tirarse, arrastrarse). 0 = apagadas."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStanceAdsSign(TEXT("cg_stanceAdsSign"), 1.f, TEXT("Signo del desplazamiento de tag_ads sobre el arma: 1 = el arma sigue a tag_ads (coincide con el video), -1 = al revés."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCrawlLoopMode(TEXT("cg_crawlLoopMode"), 1, TEXT("Arrastre: 1 = el loop se suma encima del final de crawl_in (coincide con el video), 0 = el loop reemplaza la pose (el arma se va de pantalla)."), ECVF_Default);
// Pose del arma agachado, igual para todas las armas: calibrada contra jump-crouch-prone-to-implement.mp4 (40-47 s) con
// Scripts/anim/crouch_pose_calib.ps1 (sin respiración, promedio Kastov y M4). Video: poste (-18, +21) y alza (-25, +42) px
// a 1080p al agacharse; keeper: Kastov (-20, +23) / (-28, +44), M4 (-18, +21) / (-24, +36).
static TAutoConsoleVariable<float> CVarCrouchGunX(TEXT("cg_crouchGunX"), 0.f, TEXT("Agachado: desplazamiento del viewmodel hacia adelante (cm), todas las armas."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchGunY(TEXT("cg_crouchGunY"), -0.41f, TEXT("Agachado: desplazamiento del viewmodel a la derecha (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchGunZ(TEXT("cg_crouchGunZ"), -1.27f, TEXT("Agachado: desplazamiento del viewmodel hacia arriba (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchGunPitch(TEXT("cg_crouchGunPitch"), 0.27f, TEXT("Agachado: giro del viewmodel alrededor del ojo, cabeceo (grados, + = arriba)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchGunYaw(TEXT("cg_crouchGunYaw"), -0.32f, TEXT("Agachado: giro del viewmodel alrededor del ojo, guiñada (grados, + = derecha)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchGunRoll(TEXT("cg_crouchGunRoll"), 0.f, TEXT("Agachado: canteo del viewmodel (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsCantDeg(TEXT("cg_adsCantDeg"), 0.f, TEXT("ADS: canteo del arma sobre la línea de mira al apuntar (grados; 0 = derecha, pedido de Ghost; antes 1,65). Todas las armas."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsCantTime(TEXT("cg_adsCantTime"), 0.3f, TEXT("ADS: segundos en que el canteo llega al total después de apuntar (MW19 ~0,3)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrawlLoopScale(TEXT("cg_crawlLoopScale"), 1.f, TEXT("Escala del loop de arrastre (f/l/r)."), ECVF_Default);
// Con las traslaciones del .inl tal cual (x2,54 desde el .seanim) el arma tapaba la pantalla al avanzar (tope en y=84 a
// 1080p; MW19 380) y se salía de cuadro de costado: ya venían en cm. Ajuste contra jump-crouch-prone-to-implement.mp4
// (17,6-20 s, guión, base del alza y tapa en 6 cuadros): traslación 1/2,54 y giro 0,75 (error 508 -> ~117 px).
static TAutoConsoleVariable<float> CVarCrawlTransScale(TEXT("cg_crawlTransScale"), 0.3937f, TEXT("Arrastre: escala de las traslaciones de crawl_in y los loops (arma y cámara). 0,3937 = 1/2,54."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrawlRotScale(TEXT("cg_crawlRotScale"), 0.75f, TEXT("Arrastre: escala del giro del viewmodel en crawl_in y los loops."), ECVF_Default);
static TAutoConsoleVariable<float> CVarJumpAnim(TEXT("cg_jumpAnim"), 1.f, TEXT("Escala de iw8_vm_default_jump (arma al despegar). 0 = apagada."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLandAnim(TEXT("cg_landAnim"), 1.f, TEXT("Escala de iw8_vm_default_land (arma al aterrizar). 0 = apagada."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLandAnimRefSpeed(TEXT("cg_landAnimRefSpeed"), 13.f, TEXT("Velocidad de caída (m/s) con la que el aterrizaje sale entero; menos, proporcional (tope 1,5x)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarJumpAnimAds(TEXT("cg_jumpAnimAds"), 0.f, TEXT("Fracción de las animaciones de salto/aterrizaje que queda en ADS."), ECVF_Default);
namespace MW19Stance
{
	struct FClip { const float* D; int32 N; };
	static const FClip Drop{ GStanceProneDrop, GStanceProneDropFrames };
	static const FClip CrawlIn{ GStanceCrawlIn, GStanceCrawlInFrames };
	static const FClip CrawlF{ GStanceCrawlF, GStanceCrawlFFrames };
	static const FClip CrawlL{ GStanceCrawlL, GStanceCrawlLFrames };
	static const FClip JumpC{ GStanceJump, GStanceJumpFrames };
	static const FClip LandC{ GStanceLand, GStanceLandFrames };
	static const FClip CrawlR{ GStanceCrawlR, GStanceCrawlRFrames };
	static float Duration(const FClip& C) { return (C.N - 1) / 30.f; }
	static FTransform Read(const float* P) { return FTransform(FQuat(P[3], P[4], P[5], P[6]).GetNormalized(), FVector(P[0], P[1], P[2])); }
	static FTransform Blend(const FTransform& A, const FTransform& B, float W)
	{
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), W), FMath::Lerp(A.GetLocation(), B.GetLocation(), W));
	}
	// Muestrea el clip a TimeSec (30 fps). bLoop: vuelve al principio. Ads = tag_ads, Cam = tag_camera.
	static void Sample(const FClip& C, float TimeSec, bool bLoop, FTransform& Ads, FTransform& Cam)
	{
		float F = TimeSec * 30.f;
		F = bLoop ? FMath::Fmod(FMath::Fmod(F, (float)C.N) + C.N, (float)C.N) : FMath::Clamp(F, 0.f, (float)(C.N - 1));
		const int32 I0 = FMath::FloorToInt(F);
		const int32 I1 = bLoop ? (I0 + 1) % C.N : FMath::Min(I0 + 1, C.N - 1);
		const float A = F - I0;
		Ads = Blend(Read(C.D + I0 * 14), Read(C.D + I1 * 14), A);
		Cam = Blend(Read(C.D + I0 * 14 + 7), Read(C.D + I1 * 14 + 7), A);
	}
	static FTransform Compose(const FTransform& A, const FTransform& B) { return FTransform(A.GetRotation() * B.GetRotation(), A.GetLocation() + B.GetLocation()); }
	static FTransform Scale(const FTransform& A, float S) { return Blend(FTransform::Identity, A, S); }
}

static TAutoConsoleVariable<int32> CVarADSFireFromSight(TEXT("cg_adsFireFromSight"), 1,
	TEXT("Ghost (revisando el video M4 ADS 2026-11-28 cuadro a cuadro): la bala sale del poste delantero. 1 = en ADS el tiro sale de la mira delantera (tag_weapon_focus) con el eje del arma tal como se ve en pantalla. 0 = siempre desde la cámara al centro."), ECVF_Default);
// Una sola lectura acústica de sala para todo el disparo (UMW19AudioComponent::QueryAcousticEnvironment, la misma de
// impactos y pasos): interior/exterior para el aire (atmo), la cola distante y los ecos simples.
static TAutoConsoleVariable<int32> CVarFireAcousticEnv(TEXT("snd_fireAcousticEnv"), 1,
	TEXT("1 = el disparo usa la lectura acústica de UMW19AudioComponent (interior/exterior, eco de sala). 0 = trazas propias de antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReflScale(TEXT("snd_reflScale"), 0.35f, TEXT("Multiplica el volumen de las reflexiones del disparo. Video 2026-11-30 00-38-53: con 0,35 la cola temprana de la M4 queda como MW19 (-12 dB del golpe; con 0,7 era -9)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReflWidth(TEXT("snd_reflWidth"), 0.05f, TEXT("Ancho estéreo de las reflexiones (1 = desde la pared real, 0 = todas al frente). MW19: el arma propia suena casi mono (corr L/R 0,99-1,00)."), ECVF_Default);
// Valores del arma: FWeaponFeelStats::ADSSightSagPerShotDeg / ADSSightSagMaxDeg / ADSSightSagReturnSec (-1 = el arma).
static TAutoConsoleVariable<float> CVarADSSightSagPerShot(TEXT("cg_adsSightSagPerShot"), -1.f, TEXT("ADS: grados que baja la mira con cada tiro (MW19 según Ghost: el poste delantero se despega ~10 px del centro; el alza trasera se mueve más porque el arma cabecea alrededor del poste). -1 = el del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSSightSagMax(TEXT("cg_adsSightSagMax"), -1.f, TEXT("ADS: máximo que baja la mira (grados). -1 = el del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSSightSagReturn(TEXT("cg_adsSightSagReturn"), -1.f, TEXT("ADS: constante de tiempo (s) con la que la mira vuelve al centro al dejar de disparar (en ráfaga: 1,5 s). -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSwayGunLag(TEXT("cg_idleSwayGunLag"), -1.f, TEXT("ADS quieto: constante de tiempo (s) con que el arma sigue al sway idle de la vista. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSwayGunLagScale(TEXT("cg_idleSwayGunLagScale"), -1.f, TEXT("ADS quieto: fracción de la deriva (filtrada) que el arma gira en contra de la vista. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSwayGunLagScaleY(TEXT("cg_idleSwayGunLagScaleY"), -1.f, TEXT("Igual que cg_idleSwayGunLagScale para el eje vertical. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTracers(TEXT("cg_tracers"), 1, TEXT("Trazadoras: 0 = no, 1 = en las balas de cg_tracerRounds."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerLength(TEXT("cg_tracerLength"), 300.f, TEXT("Largo visible de la trazadora (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerSpeedScale(TEXT("cg_tracerSpeedScale"), 1.f, TEXT("Velocidad de la trazadora respecto de la bala (más lenta = se ve más)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerMinTime(TEXT("cg_tracerMinTime"), 0.07f, TEXT("Tiempo mínimo (s) que tarda la trazadora en llegar (a pocos metros la bala real llega en menos de un cuadro y no se vería)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerStartDepth(TEXT("cg_tracerStartDepth"), 100.f, TEXT("Distancia al ojo (cm) donde nace la trazadora, sobre la línea de la boca del cañón tal como se ve."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerSkip(TEXT("cg_tracerSkip"), 700.f, TEXT("cm desde el cañón donde empieza a verse la trazadora."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBulletGravityScale(TEXT("bg_bulletGravityScale"), 1.f, TEXT("Gravedad de las balas respecto de la del mundo (1 = caída real)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBulletDrag(TEXT("bg_bulletDrag"), 0.f, TEXT("Arrastre de las balas (1/s; 0 = sin resistencia del aire)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBulletLifetime(TEXT("bg_bulletLifetime"), 3.f, TEXT("Segundos máximos de vuelo de una bala."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBulletDefaultSpeed(TEXT("bg_bulletDefaultSpeed"), 600.f, TEXT("Velocidad (m/s) si el arma no tiene BulletVelocity."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCasings(TEXT("cg_casings"), 1, TEXT("Casquillos eyectados (0 = no)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPenetrationScale(TEXT("cg_penetrationScale"), 1.f,
	TEXT("Escala del poder de penetración de todas las armas (0 = sin wallbang)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPenetrationLog(TEXT("cg_penetrationLog"), 1, TEXT("1 = log [WALLBANG] de cada capa atravesada o que frena la bala."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarTracerRounds(TEXT("cg_tracerRounds"), TEXT("all"), TEXT("Balas trazadoras: all = todas (MW19); o las del cargador contando desde lleno, separadas por coma (10,20,30)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAtmoScale(TEXT("snd_atmoScale"), 1.f, TEXT("Escala de la capa de aire del ambiente por tiro (FireSounds.AtmoExterior / AtmoInterior)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTailCutFade(TEXT("snd_tailCutFade"), 0.25f, TEXT("Fundido (s) con el que se apaga una cola abierta vieja cuando hay más de snd_tailVoices."), ECVF_Default);
// Bus del arma del jugador (2026-12-10): SMX_WeaponFire (asset) con una cadena DSP nativa armada en tiempo de ejecución
// (UAudioMixerBlueprintLibrary::AddSubmixEffect): compresor rápido que junta las capas (estampido + LFE + mecánica) en un
// solo golpe y limitador suave que evita la saturación en ráfaga. Los wavs de IW vienen todos normalizados a 0 dB y sin la
// cadena dinámica del motor IW: sumados pegaban picos de +4..+8 dBFS y sonaban secos. Valores leídos en cada tiro (en vivo).
static TAutoConsoleVariable<int32> CVarWeaponComp(TEXT("snd_weaponComp"), 1, TEXT("1 = capas cercanas del arma por compresor + limitador (SMX_WeaponFire); 0 = efectos en bypass."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompThreshold(TEXT("snd_weaponCompThreshold"), -14.f, TEXT("Compresor del arma: umbral (dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompRatio(TEXT("snd_weaponCompRatio"), 4.f, TEXT("Compresor del arma: relación."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompKnee(TEXT("snd_weaponCompKnee"), 6.f, TEXT("Compresor del arma: ancho de la rodilla (dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompAttack(TEXT("snd_weaponCompAttack"), 4.f, TEXT("Compresor del arma: ataque (ms). 4 ms deja pasar el transitorio del estampido."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompRelease(TEXT("snd_weaponCompRelease"), 70.f, TEXT("Compresor del arma: liberación (ms). ~70 ms: suelta entre tiros a 800-900 RPM."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponCompGain(TEXT("snd_weaponCompGain"), 3.f, TEXT("Compresor del arma: ganancia de compensación (dB)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponLimitThreshold(TEXT("snd_weaponLimitThreshold"), -6.f, TEXT("Limitador del arma: techo (dBFS). Medido: el limitador nativo deja pasar ~5 dB en el transitorio del tiro (con lookahead 5 ms), así que -6 da picos reales de ~-1 dBFS."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponLimitKnee(TEXT("snd_weaponLimitKnee"), 3.f, TEXT("Limitador del arma: rodilla (dB; > 0 = limitador suave)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponLimitRelease(TEXT("snd_weaponLimitRelease"), 50.f, TEXT("Limitador del arma: liberación (ms)."), ECVF_Default);
// Envío a reverb (SMX_WeaponReverb: pasa-altos + SubmixEffectReverb) con nivel y sala según QueryAcousticEnvironment.
static TAutoConsoleVariable<int32> CVarWeaponReverb(TEXT("snd_weaponReverb"), 1, TEXT("1 = envío del estampido a la reverb de sala (SMX_WeaponReverb) según interior/exterior."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReverbSendIndoor(TEXT("snd_reverbSendIndoor"), 0.3f, TEXT("Nivel de envío a reverb en interior (lineal, escala con el encierro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReverbSendOutdoor(TEXT("snd_reverbSendOutdoor"), 0.12f, TEXT("Nivel de envío a reverb en exterior (lineal, sube en cañón urbano)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReverbHPF(TEXT("snd_reverbHPF"), 250.f, TEXT("Pasa-altos (Hz) antes de la reverb: el sub no se embarra en la sala."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarReverbLog(TEXT("snd_reverbLog"), 0, TEXT("1 = log [WPNREVERB] cuando cambia la sala de la reverb del arma."), ECVF_Default);
// Micro-variación de pitch por disparo (misma para todas las capas del tiro): rompe el efecto metralleta en ráfaga.
static TAutoConsoleVariable<float> CVarFirePitchVar(TEXT("snd_firePitchVar"), 0.025f, TEXT("Variación aleatoria de pitch por disparo (fracción; 0,025 = ±2,5 %)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsAfterRaiseLead(TEXT("cg_adsAfterRaiseLead"), 0.5f, TEXT("Con el ADS apretado al cambiar de arma, el ADS entra cuando a la subida del arma le quedan estos segundos (0,5: entra a los ~1,1 s, cuando la subida visible terminó; con 0,1 esperaba al asentamiento, 1,55 s)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSwayPlayerTurnOnly(TEXT("cg_swayPlayerTurnOnly"), 1, TEXT("1 = el sway (idle, arrastre al girar) solo reacciona al giro del jugador, no al retroceso. 0 = como antes."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSndDebugLayers(TEXT("snd_debugLayers"), 0, TEXT("1 = escribe [SNDLAYER] con cada capa de sonido del arma que suena (tiempo de juego y real)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotFade(TEXT("snd_shotFade"), -1.f, TEXT("Corte de la cola propia del estampido (s; 0 = entero). -1 = ShotFadeSec del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarShotVoices(TEXT("snd_shotVoices"), 6, TEXT("Estampidos (y LFE) del jugador sonando a la vez; los más viejos se apagan con fundido."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarReflVoices(TEXT("snd_reflVoices"), 12, TEXT("Reflexiones sonando a la vez."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTailVoices(TEXT("snd_tailVoices"), 3, TEXT("Colas abiertas (Distant) sonando a la vez en ráfaga."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDistantScale(TEXT("snd_distantScale"), 0.5f, TEXT("Multiplica el volumen de la cola abierta (Distant). MW19: la cola cae -40 dB al 1,0 s (con 1 keeper tardaba 2,4 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMechScale(TEXT("snd_mechScale"), 1.f, TEXT("Multiplica mecánica, primer tiro, pocas balas y último tiro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSustainDb(TEXT("snd_sustainDb"), -1.f, TEXT("dB que baja el estampido desde el 2º tiro de la ráfaga. -1 = el del Data Asset."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFlinchScale(TEXT("bg_viewKickScale"), 0.2f, TEXT("Flinch: kick base = daño * esto (motor IW, CoD4: 0,2)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFlinchMin(TEXT("bg_viewKickMin"), 5.f, TEXT("Flinch: kick base mínimo (grados, motor IW: 5)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFlinchMax(TEXT("bg_viewKickMax"), 90.f, TEXT("Flinch: kick base máximo (grados, motor IW: 90)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFlinchVm(TEXT("cg_flinchViewmodel"), -1.f, TEXT("Flinch: escala de la sacudida del arma (torso) al recibir daño. 0 = solo el giro de la mira."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFlinchWeaponScale(TEXT("cg_flinchWeaponScale"), -1.f, TEXT("Flinch: escala del tipo de arma (MW19 GSC: rifles/default 0,05, pistola 0,25, DMR 0,2, k98 0,08, sniper 0,85). -1 = FlinchWeaponScale del arma."), ECVF_Default);

// snd_setSubmixParent <hijo> <padre>: cambia el padre de una submezcla (asset). Lo usa Scripts/audio/weapon_fire_mix_1210.py
// porque ParentSubmix es de solo lectura desde Python; el script guarda el asset después.
static FAutoConsoleCommand GSetSubmixParentCommand(
	TEXT("snd_setSubmixParent"),
	TEXT("snd_setSubmixParent <ruta submezcla hija> <ruta submezcla padre>: cambia el padre (marca el asset para guardar)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 2) return;
		USoundSubmix* Child = LoadObject<USoundSubmix>(nullptr, *Args[0]);
		USoundSubmixBase* Parent = LoadObject<USoundSubmixBase>(nullptr, *Args[1]);
		if (Child && Parent)
		{
			Child->SetParentSubmix(Parent, true);
			UE_LOG(LogKeeper, Display, TEXT("[WPNMIX] %s -> padre %s"), *Child->GetName(), *Parent->GetName());
		}
	}));

// cg_testFlinch <daño>: aplica el flinch al personaje local como si recibiera ese daño (para medir sin que nadie dispare).
static FAutoConsoleCommandWithWorldAndArgs GTestFlinchCommand(
	TEXT("cg_testFlinch"),
	TEXT("Prueba: aplica el flinch de <daño> al personaje local (no quita vida)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) return;
		const float Damage = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 34.f;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			if (It->IsLocalHuman()) It->ApplyFlinch(Damage);
		}
	}));

static void AddInventoryMappingContext(APawn* Pawn, UInputMappingContext* Context);

// Registro por cuadro del disparo en el log (Saved/Logs/keeper.log), activo por defecto para analizar pruebas en el editor.
// Los tres valores del kick (resorte, variación de ritmo, duración mínima) son del arma: FWeaponFeelStats::AimKickSpring /
// AimKickSpringJitter / AimKickMinTimeSec. Las variables valen -1 (= el arma) y otro valor los pisa para probar.
static TAutoConsoleVariable<float> CVarKickSpring(TEXT("cg_kickSpring"), -1.f, // M4: 0.8 (Ghost 2026-11-27: con 2.2 entre tiro y tiro se sentía robótico)
	TEXT("Rigidez del resorte del kick de la mira (omega = valor / KickSmoothingMs). Más alto = sube más rápido. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarKickSpringJitter(TEXT("cg_kickSpringJitter"), -1.f,
	TEXT("Variación al azar del ritmo de subida de cada tiro (0.12 = ±12%). -1 = la del arma."), ECVF_Default);
// Ghost 2026-11-29: el resorte de 4 ms metía el 83% del kick en el cuadro del tiro (escalones, "a patadas").
static TAutoConsoleVariable<float> CVarKickSpread(TEXT("cg_kickSpread"), -1.f,
	TEXT("Kick de la mira repartido en esta fracción del intervalo entre tiros (1 = hasta el próximo tiro; >1 se solapan y la subida es continua). 0 = resorte viejo (KickSmoothingMs)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarKickPunch(TEXT("cg_kickPunch"), -1.f,
	TEXT("Cuánto del kick se concentra al principio de su tramo (0 = parejo, 1 = golpe fuerte al inicio)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarKickMinTime(TEXT("cg_kickMinTime"), -1.f,
	TEXT("Duración mínima (s) del tramo de kick de un tiro. -1 = la del arma."), ECVF_Default);

static TAutoConsoleVariable<float> CVarAdsDepthOverride(TEXT("cg_adsDepthOverride"), -999.f,
	TEXT("Prueba: distancia extra de la mira al ojo en ADS (cm) en vez de la del Data Asset. -999 = usar el Data Asset."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsViewmodelFovOverride(TEXT("cg_adsViewmodelFovOverride"), 0.f,
	TEXT("Prueba: FOV del arma en ADS en vez del del Data Asset (se aplica al equipar). 0 = usar el Data Asset."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarFireLog(TEXT("cg_fireLog"), 1,
	TEXT("1 = escribe [FIRELOG] por cuadro mientras se dispara (y 1.2 s después): giro de mira, kick, sacudida de cámara y posición del arma en pantalla."), ECVF_Default);

static TAutoConsoleVariable<float> CVarFPCameraForward(TEXT("cg_fpCameraForwardOffset"), 12.f,
	TEXT("cm que la cámara (y el viewmodel, que cuelga de ella) va adelante del centro de la cápsula, en el plano (ejes del actor). Saca los brazos FP por delante de la cabeza y el torso TP (ocultos al dueño pero con sombra). El encuadre del arma no cambia."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPBodyCamFollow(TEXT("cg_fpBodyCamFollow"), 0.f,
	TEXT("Fracción del corrimiento de la cámara (cg_fpCameraForwardOffset) que acompaña el cuerpo FP. 0 (2026-12-07) = el cuerpo FP queda exactamente donde el TP y sus pies sobre su sombra."), ECVF_Default);

AMW19Character::AMW19Character(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UMW19MovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	// Boom en 0 (primera persona: no orbita, solo posiciona la cámara a la altura de los ojos)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 0.f;
	CameraBoom->bUsePawnControlRotation = true;

	FirstPersonCamera = CreateDefaultSubobject<UMW19CameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(CameraBoom);
	FirstPersonCamera->bUsePawnControlRotation = false;

	// Los brazos cuelgan de la CÁMARA, no del cuerpo. Así giran 1:1 con hacia donde mires,
	// sin las limitaciones de rotación que tiene el mesh de cuerpo completo (bUseControllerRotationPitch = false).
	// Brazos: malla propia que al final de cada cuadro vuelve a pegar la mano izquierda al arma (MW19ArmsMeshComponent).
	FirstPersonArmsMesh = CreateDefaultSubobject<UMW19ArmsMeshComponent>(TEXT("FirstPersonArmsMesh"));
	FirstPersonArmsMesh->SetupAttachment(FirstPersonCamera);
	// Solo el dueño ve sus brazos en 1P (el resto de jugadores ve el cuerpo completo).
	FirstPersonArmsMesh->SetOnlyOwnerSee(true);
	FirstPersonArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArmsMesh->CastShadow = false;

	// CLAVE: los brazos se proyectan con el FOV de viewmodel (FirstPersonFieldOfView) igual
	// que el arma. Antes SOLO las piezas del arma estaban marcadas FirstPerson y los brazos
	// no — arma a 70° y brazos a 100° de FOV, por eso nunca calzaban entre sí. Ahora todo el
	// viewmodel comparte la misma proyección, en la MISMA pasada que el mundo (misma luz,
	// sombras, AA y motion blur), como el viewmodel de Call of Duty.
	FirstPersonArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	// Cabeza del cuerpo de tercera persona: sigue la pose del cuerpo (SetLeaderPoseComponent en BeginPlay). Mismo trato
	// que el cuerpo para el dueño (OwnerNoSee), pero con sombra aunque esté oculta (bCastHiddenShadow) y en la luz
	// indirecta de Lumen (bAffectIndirectLightingWhileHidden). Sin colisión: los impactos se resuelven contra la cápsula/cuerpo.
	HeadMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(GetMesh());
	HeadMesh->SetOwnerNoSee(true);
	HeadMesh->bCastHiddenShadow = true;
	HeadMesh->bAffectIndirectLightingWhileHidden = true;
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetGenerateOverlapEvents(false);
	HeadMesh->bReceivesDecals = false;
	DefaultHeadMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/_main/placeholder/agents/white_dummy/head_c_jup_mp_mike_28_LOD0/head_c_jup_mp_mike_28_LOD0.head_c_jup_mp_mike_28_LOD0")));

	// Cuerpo en primera persona (ver el header): solo lo ve el dueño, sin sombra ni colisión. Arranca apagado; UpdateFPBody lo
	// prende cuando el personaje es local.
	MantleComponent = CreateDefaultSubobject<UMW19MantleComponent>(TEXT("MantleComponent"));
	AudioComponent = CreateDefaultSubobject<UMW19AudioComponent>(TEXT("AudioComponent"));
	FPBodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FPBodyMesh"));
	FPBodyMesh->SetupAttachment(GetMesh());
	FPBodyMesh->SetOnlyOwnerSee(true);
	FPBodyMesh->SetCastShadow(false);
	FPBodyMesh->bCastHiddenShadow = false;
	FPBodyMesh->bAffectDynamicIndirectLighting = false;
	FPBodyMesh->bAffectDistanceFieldLighting = false;
	FPBodyMesh->bVisibleInRayTracing = false;
	FPBodyMesh->bVisibleInReflectionCaptures = false;
	FPBodyMesh->bVisibleInRealTimeSkyCaptures = false;
	FPBodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPBodyMesh->SetGenerateOverlapEvents(false);
	FPBodyMesh->bReceivesDecals = false;
	FPBodyMesh->SetVisibility(false);
	FPBodyMesh->SetComponentTickEnabled(false);

	// Impactos por hueso: las balas van por el canal Bullet. La cápsula lo ignora (si no, todo tiro pegaría en la cápsula y
	// no habría hueso) y el cuerpo lo bloquea con los cuerpos de su Physics Asset.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	// El cuerpo TP anima aunque el dueño no lo vea (su sombra y reflejo tienen que moverse).
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Huesos de los agentes de IW -> zona de daño (los dos lados). Lo que no esté acá lo resuelve ResolveHitZone por nombre.
	{
		struct FZ { const TCHAR* Bone; EWeaponHitZone Zone; bool bSided; };
		const FZ Zones[] = {
			{ TEXT("j_head"), EWeaponHitZone::Head, false },
			{ TEXT("j_neck"), EWeaponHitZone::Neck, false },
			{ TEXT("j_spine4"), EWeaponHitZone::UpperTorso, false },
			{ TEXT("j_proc_spine4"), EWeaponHitZone::UpperTorso, false },
			{ TEXT("j_proc_spineupperlift"), EWeaponHitZone::UpperTorso, false },
			{ TEXT("j_spineupper"), EWeaponHitZone::UpperTorso, false },
			{ TEXT("j_proc_spinelower"), EWeaponHitZone::LowerTorso, false },
			{ TEXT("j_spinelower"), EWeaponHitZone::LowerTorso, false },
			{ TEXT("j_mainroot"), EWeaponHitZone::LowerTorso, false },
			{ TEXT("j_shoulder"), EWeaponHitZone::UpperArms, true },
			{ TEXT("j_elbow"), EWeaponHitZone::LowerArms, true },
			{ TEXT("j_wrist"), EWeaponHitZone::LowerArms, true },
			{ TEXT("j_hip"), EWeaponHitZone::UpperLegs, true },
			{ TEXT("j_hiptwist"), EWeaponHitZone::UpperLegs, true },
			{ TEXT("j_knee"), EWeaponHitZone::LowerLegs, true },
			{ TEXT("j_ankle"), EWeaponHitZone::LowerLegs, true },
		};
		for (const FZ& Z : Zones)
		{
			if (Z.bSided)
			{
				BoneToHitZone.Add(*FString::Printf(TEXT("%s_le"), Z.Bone), Z.Zone);
				BoneToHitZone.Add(*FString::Printf(TEXT("%s_ri"), Z.Bone), Z.Zone);
			}
			else
			{
				BoneToHitZone.Add(Z.Bone, Z.Zone);
			}
		}
	}

	WeaponComponent = CreateDefaultSubobject<UMW19WeaponComponent>(TEXT("WeaponComponent"));

	// Loadout de prueba: la primaria la da el Blueprint (EquipWeapon); la secundaria, esta (se puede cambiar en el BP).
	DefaultSecondaryWeapon = TSoftObjectPtr<UWeaponReceiverDataAsset>(FSoftObjectPath(TEXT("/Game/_main/DA_Weapon_AR15.DA_Weapon_AR15")));
	DefaultMeleeWeapon = TSoftObjectPtr<UWeaponReceiverDataAsset>(FSoftObjectPath(TEXT("/Game/_main/DA_Weapon_Knife.DA_Weapon_Knife")));
	FistsWeapon = TSoftObjectPtr<UWeaponReceiverDataAsset>(FSoftObjectPath(TEXT("/Game/_main/DA_Weapon_Fists.DA_Weapon_Fists")));
	DefaultLethal = TSoftObjectPtr<UMW19EquipmentDataAsset>(FSoftObjectPath(TEXT("/Game/_main/DA_Equip_Frag.DA_Equip_Frag")));
	DefaultTactical = TSoftObjectPtr<UMW19EquipmentDataAsset>(FSoftObjectPath(TEXT("/Game/_main/DA_Equip_Flash.DA_Equip_Flash")));
	bReplicates = true;

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	// El mesh de cuerpo completo (heredado de ACharacter) no debería verlo el jugador local en 1P;
	// si tenés un mesh de cuerpo para que te vean OTROS jugadores en multiplayer, dejalo con
	// SetOwnerNoSee(true) en vez de ocultarlo del todo. Si es un juego single-player sin necesidad
	// de cuerpo visible para nadie, podés directamente ocultar GetMesh() en BeginPlay.
}

UMW19MovementComponent* AMW19Character::GetMW19Movement() const
{
	return Cast<UMW19MovementComponent>(GetCharacterMovement());
}

// Grabación de input (MW19InputRecorder.cpp): en cada Input_* se ignora el input real durante una repetición y, si se está
// grabando, se guarda la llamada con su valor.
#define MW19_REC(Type, Val) if (ShouldIgnoreRealInput()) return; RecordInputEvent(EMW19RecInput::Type, Val);

static TAutoConsoleVariable<float> CVarMaxFrameTime(TEXT("cg_maxFrameTime"), 0.05f,
	TEXT("Tope (s) del tiempo que avanza el mundo en un cuadro (WorldSettings MaxUndilatedFrameTime). Un cuadro lento (carga de una zona del mapa: 100-240 ms) ya no termina de golpe las mezclas de animación. 0 = el del motor (0,4 s)."), ECVF_Default);

void AMW19Character::PreloadGameplayAssets()
{
	// Una vez por proceso: carga en memoria todo lo que el juego pide por ruta o recién al usarlo (efectos, sonidos, gestos y
	// animaciones de las armas). Antes se cargaba en el cuadro en que se usaba cada cosa por primera vez y el juego se
	// congelaba: primer disparo 0,56 + 0,85 s, primera recarga, recarga en vacío, cambio a la M4 1,85 s (medido en la
	// grabación de Ghost del 2026-11-29). Quedan en memoria todo el juego (~72 MB).
	static bool bDone = false;
	if (bDone) return;
	bDone = true;
	const double T0 = FPlatformTime::Seconds();
	const TCHAR* Folders[] = { TEXT("/Game/_main/fx"), TEXT("/Game/_main/audio"), TEXT("/Game/_main/placeholder/anim/gesture"), TEXT("/Game/_main/placeholder/anim/wp"), TEXT("/Game/_main/placeholder/weapon/equip"), TEXT("/Game/_main/ui") };
	// Fuera de un juego empaquetado (modo juego desde el editor) el registro todavía se está escaneando al empezar la
	// partida: sin esto encontraba 2 assets de unos 1500.
	{
		TArray<FString> Paths;
		for (const TCHAR* Folder : Folders) Paths.Add(Folder);
		IAssetRegistry::GetChecked().ScanPathsSynchronous(Paths, /*bForceRescan*/ false);
	}
	int32 N = 0;
	for (const TCHAR* Folder : Folders)
	{
		TArray<FAssetData> Assets;
		IAssetRegistry::GetChecked().GetAssetsByPath(FName(Folder), Assets, /*bRecursive*/ true);
		for (const FAssetData& A : Assets)
		{
			if (UObject* O = A.GetAsset()) { O->AddToRoot(); ++N; }
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[PRELOAD] %d assets de efectos, sonido y animaciones cargados en %.2f s"), N, FPlatformTime::Seconds() - T0);
	UMW19BodyAnimInstance::LoadClips();
}

static TAutoConsoleVariable<int32> CVarTPBodyAnim(TEXT("cg_tpBodyAnim"), 1,
	TEXT("1 = el cuerpo de tercera persona usa UMW19BodyAnimInstance (clips iw9_mp_ de /Game/_main/placeholder/anim/tp); 0 = el AnimClass del BP."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarOwnerBodyShadow(TEXT("cg_ownerBodyShadow"), 1,
	TEXT("1 = el cuerpo y la cabeza propios (ocultos para el dueño) proyectan sombra; 0 = la cabeza hace lo que diga el BP para el cuerpo (CastHiddenShadow)."), ECVF_Default);

TArray<TWeakObjectPtr<AMW19Character>> FMW19Characters::All;

FMW19Characters& FMW19Characters::operator++()
{
	Now = nullptr;
	while (!Now && Next < All.Num())
	{
		AMW19Character* C = All[Next++].Get();
		if (C && C->GetWorld() == World) Now = C;
	}
	return *this;
}

void AMW19Character::BeginPlay()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_BeginPlay);
	FMW19Characters::All.AddUnique(this);
	Super::BeginPlay();
	// Sistema de alias de IW: el componente (y su bus) se crea al empezar, no en el primer disparo.
	if (!IWWeaponAudio)
	{
		IWWeaponAudio = NewObject<UIWWeaponAudioComponent>(this, TEXT("IWWeaponAudio"));
		IWWeaponAudio->RegisterComponent();
	}
	if (MantleComponent) MantleComponent->OnMantleEnded.AddUniqueDynamic(this, &AMW19Character::HandleMantleEnded);
	if (MantleComponent) MantleComponent->OnMantleStarted.AddUniqueDynamic(this, &AMW19Character::HandleMantleStartedAudio);
	if (HasAuthority())
	{
		Health = MaxHealth;
	}
	PreloadGameplayAssets();
	// Cabeza: malla por defecto si el BP no puso una, y la pose del cuerpo. Los agentes de IW traen la cabeza con su propio
	// esqueleto (j_head, cara...) pero los huesos compartidos (j_spine4, j_neck, j_head) se llaman igual que en el cuerpo:
	// el leader pose los copia por nombre y los de la cara quedan en su pose de referencia.
	if (HeadMesh && GetMesh())
	{
		if (!HeadMesh->GetSkeletalMeshAsset() && !DefaultHeadMesh.IsNull())
		{
			HeadMesh->SetSkeletalMeshAsset(DefaultHeadMesh.LoadSynchronous());
		}
		HeadMesh->SetLeaderPoseComponent(GetMesh());
		CheckHeadAnchor(TEXT("BeginPlay"), true);
		const bool bShadow = CVarOwnerBodyShadow.GetValueOnGameThread() != 0;
		// Sin la sombra del cuerpo, la de la cabeza sola flotaría: las dos van juntas.
		GetMesh()->bCastHiddenShadow = bShadow || GetMesh()->bCastHiddenShadow;
		HeadMesh->bCastHiddenShadow = GetMesh()->bCastHiddenShadow;
		GetMesh()->MarkRenderStateDirty();
		HeadMesh->MarkRenderStateDirty();
		if (USkeletalMesh* HM = HeadMesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& HR = HM->GetRefSkeleton();
			int32 Shared = 0;
			for (int32 i = 0; i < HR.GetNum(); ++i) { if (GetMesh()->GetBoneIndex(HR.GetBoneName(i)) != INDEX_NONE) ++Shared; }
			UE_LOG(LogKeeper, Display, TEXT("[HEAD] %s: %d huesos, %d compartidos con el cuerpo (leader pose)"), *HM->GetName(), HR.GetNum(), Shared);
		}
	}
	// Cuerpo de tercera persona: ABP_Body apuntaba al esqueleto de otro agente (ghost) y solo tenía un idle, por eso el cuerpo
	// y su sombra quedaban quietos. Lo anima UMW19BodyAnimInstance (locomoción, ADS, acciones replicadas, pitch).
	if (GetMesh() && CVarTPBodyAnim.GetValueOnGameThread() != 0)
	{
		GetMesh()->SetAnimInstanceClass(UMW19BodyAnimInstance::StaticClass());
	}
	if (FireTraceChannel != ECC_GameTraceChannel1 && IsLocalHuman())
	{
		UE_LOG(LogKeeper, Warning, TEXT("[HITZONE] FireTraceChannel = %d, no Bullet: los tiros no van a traer el hueso de los cuerpos"), (int32)FireTraceChannel.GetValue());
	}
	// Tope del tiempo de cuadro: con un cuadro de 190 ms la transición sprint -> slide de los brazos se hacía entera de golpe
	// (mano y arma saltaban 15-22 cm). Con 50 ms el juego va un poco lento en ese cuadro en vez de saltar.
	if (IsLocalHuman())
	{
		if (AWorldSettings* WS = GetWorldSettings())
		{
			const float Max = CVarMaxFrameTime.GetValueOnGameThread();
			if (Max > 0.f) WS->MaxUndilatedFrameTime = Max;
		}
	}

	// Inventario: el Blueprint ya equipó la primaria en Super::BeginPlay (EquipWeapon). La secundaria va al slot 1.
	if (HasAuthority())
	{
		EnsureWeaponSlots();
		if (!WeaponSlots[1].HasWeapon())
		{
			if (SpawnLoadout.IsSet()) GiveWeaponWithParts(SpawnLoadout.Secondary, SpawnLoadout.SecondaryParts, 1);
			else if (UWeaponReceiverDataAsset* Secondary = DefaultSecondaryWeapon.LoadSynchronous())
			{
				GiveWeapon(Secondary, 1, -1, -1);
			}
		}
		GiveMeleeSlots(SpawnLoadout.Melee);
		if (SpawnLoadout.Lethal) LethalItem = SpawnLoadout.Lethal;
		if (SpawnLoadout.Tactical) TacticalItem = SpawnLoadout.Tactical;
		SetEquipment(LethalItem ? LethalItem.Get() : DefaultLethal.LoadSynchronous(), TacticalItem ? TacticalItem.Get() : DefaultTactical.LoadSynchronous());
	}
	EnsureInventoryInput();
	AddInventoryMappingContext(this, InventoryMappingContext);

	// Consola de desarrollo estilo CoD en la tecla "¿" (teclado latinoamericano; en el de España
	// esa misma tecla es "¡"). Windows nombra esas teclas por su carácter, así que agregamos los dos.
	// La tecla por defecto (Tilde / º) sigue funcionando. No existe en builds Shipping.
	if (UInputSettings* InputSettings = GetMutableDefault<UInputSettings>())
	{
		InputSettings->ConsoleKeys.AddUnique(FKey(TEXT("\u00BF"))); // ¿
		InputSettings->ConsoleKeys.AddUnique(FKey(TEXT("\u00A1"))); // ¡
	}

	// HUD provisorio (retícula + munición). Solo si el GameMode no define un HUD propio, para no
	// pisar uno que se arme más adelante.
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (IsLocalHuman() && (!PC->GetHUD() || PC->GetHUD()->GetClass() == AHUD::StaticClass()))
		{
			PC->ClientSetHUD(AMW19HUD::StaticClass());
		}
	}

	// Guardamos el offset Z que ya tenías ajustado a mano en el Camera Boom (tu altura de ojo
	// de pie) — es a donde vuelve la cámara al salir de Prone.
	if (CameraBoom)
	{
		StandingCameraBoomZOffset = CameraBoom->GetRelativeLocation().Z;
	}

	// Bajamos el near clip plane global para que el arma no se "corte" en ADS (ver comentario
	// en el header, junto a la propiedad NearClipPlane).
	if (UWorld* World = GetWorld())
	{
		// Directo a las globales del render: el comando de consola (r.SetNearClipPlane) no acepta
		// menos de 1 cm, y el nombre que se usaba antes (r.SetNearClippingPlane) no existía, así que
		// el plano quedaba en el default (10 cm) y el viewmodel comprimido desaparecía.
		SetNearClipPlaneGlobals(FMath::Max(NearClipPlane, 0.01f));
	}

	ApplyViewmodelDepthScale();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				// Selector de fuego en la B (como en MW) si el contexto todavía no lo tiene.
				if (FireModeAction)
				{
					bool bMapped = false;
					for (const FEnhancedActionKeyMapping& M : DefaultMappingContext->GetMappings()) { bMapped |= (M.Action == FireModeAction); }
					if (!bMapped) DefaultMappingContext->MapKey(FireModeAction, EKeys::B);
				}
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}

	if (FirstPersonArmsMesh)
	{
		if (ArmsAnimInstanceClass)
		{
			FirstPersonArmsMesh->SetAnimInstanceClass(ArmsAnimInstanceClass);
		}

		// Posición fija manual: ajustá el Location/Rotation de "First Person Arms Mesh" en el
		// editor (Details panel del componente en BP_MW19Character) hasta que el hueso
		// j_spine4 quede visualmente en el origen de la cámara. Ya NO se calcula por código —
		// después de varios problemas con cálculos automáticos de offset de huesos en esta
		// sesión, preferimos lo 100% seguro: sin código, sin posibilidad de un resultado raro.
		ArmsBaseRelativeTransform = FirstPersonArmsMesh->GetRelativeTransform();
		ArmsPreAlignRelativeTransform = ArmsBaseRelativeTransform;
	}

	// Tick post-animación de los brazos (alineación de ADS + foco fijo al disparar).
	PostArmsAnimTick.bCanEverTick = true;
	PostArmsAnimTick.bStartWithTickEnabled = true;
	PostArmsAnimTick.TickGroup = TG_PrePhysics;
	PostArmsAnimTick.Target = this;
	PostArmsAnimTick.RegisterTickFunction(GetLevel());
	PostArmsAnimTick.AddPrerequisite(this, PrimaryActorTick);
	if (FirstPersonArmsMesh)
	{
		PostArmsAnimTick.AddPrerequisite(FirstPersonArmsMesh, FirstPersonArmsMesh->PrimaryComponentTick);
	}
}

// Cada aparición de la persona de esta máquina arranca en negro, como en MW19 (AMW19HUD::DrawSpawnFade). Es el mejor momento para juntar la basura de
// objetos: ese cuadro largo (~0,1 s) no se ve, y así no cae en medio de un tiroteo (la partida estira el plazo automático).
void AMW19Character::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (!IsLocalHuman()) return;
	SpawnFadeStart = GetWorld()->GetTimeSeconds();
	if (GEngine) GEngine->ForceGarbageCollection(true);
}

void AMW19Character::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownInputRecorder();
	if (GetWorld() && GetWorld()->bIsTearingDown) CarryAutoTest();		// el motor destruye primero el cuerpo del jugador: no llega como LevelTransition
	PostArmsAnimTick.UnRegisterTickFunction();
	PostArmsAnimTick.Target = nullptr;
	FMW19Characters::All.RemoveAll([this](const TWeakObjectPtr<AMW19Character>& C) { return !C.IsValid() || C.Get() == this; });
	Super::EndPlay(EndPlayReason);
}

void FMW19PostArmsAnimTickFunction::ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent)
{
	if (TickType != LEVELTICK_ViewportsOnly && IsValid(Target))
	{
		Target->PostArmsAnimationUpdate(DeltaTime * Target->CustomTimeDilation);
	}
}

// Las mallas del arma (receiver y piezas: cargador, cerrojo...) toman el tiempo de su clip en SyncWeaponAnimation, que corre
// acá, después de la animación de los brazos. Sin orden de tick explícito podían evaluarse antes y mostrar la pose del cuadro
// anterior: en movimientos rápidos (inspect, recarga) el cargador quedaba un cuadro atrás de la mano.
static TAutoConsoleVariable<int32> CVarWeaponTickAfterArms(TEXT("cg_weaponTickAfterArms"), 1,
	TEXT("1 = las mallas del arma se evalúan después de sincronizar su clip con los brazos (mismo cuadro). 0 = sin orden (antes)."), ECVF_Default);

void AMW19Character::UpdateWeaponTickOrder()
{
	const bool bOn = CVarWeaponTickAfterArms.GetValueOnGameThread() != 0;
	if (TickOrderWeapon.Get() == CurrentWeapon && bTickOrderOn == bOn)
	{
		return;
	}
	auto Apply = [this](AMW19WeaponActor* W, bool bAdd)
	{
		if (!W) return;
		for (USkeletalMeshComponent* Comp : W->GetAllMeshComponents())
		{
			if (!Comp) continue;
			if (bAdd) Comp->PrimaryComponentTick.AddPrerequisite(this, PostArmsAnimTick);
			else Comp->PrimaryComponentTick.RemovePrerequisite(this, PostArmsAnimTick);
		}
	};
	if (bTickOrderOn) Apply(TickOrderWeapon.Get(), false);
	TickOrderWeapon = CurrentWeapon;
	bTickOrderOn = bOn;
	if (bOn) Apply(CurrentWeapon, true);
}

void AMW19Character::PostArmsAnimationUpdate(float DeltaTime)
{
	if (!bFirstPersonLive) return;
	UpdateWeaponTickOrder();
	UpdateArmsADSAlignment(DeltaTime);
	ApplySlideWeaponDelta();
	ApplyGunKick(DeltaTime);
	ApplyViewmodelInertia(DeltaTime);
	ClampADSFrontPost();
	LogFireFrame(DeltaTime);

	// La referencia de la compresión de profundidad depende de dónde quedó el arma.
	if (CurrentWeapon)
	{
		CurrentWeapon->UpdateDepthCompressionReferencePoint();
		// El arma (cargador, cerrojo...) sigue la acción de los brazos con su propio clip.
		if (const UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
		{
			if (WeaponComponent) CurrentWeapon->SetDisplayedAmmo(WeaponComponent->GetAmmoInMagazine());
			CurrentWeapon->SyncWeaponAnimation(AnimInst, AnimInst->GetAnimSet());
			UpdateActionSoundCues(AnimInst);
		}
	}
}

UMW19WeaponAnimInstance* AMW19Character::GetArmsAnimInstance() const
{
	return FirstPersonArmsMesh ? Cast<UMW19WeaponAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()) : nullptr;
}

static TAutoConsoleVariable<float> CVarSlideFireTime(TEXT("cg_slideFireTime"), 1.f,
	TEXT("Segundos de slide a partir de los cuales se puede disparar desde la cadera (pedido de Ghost). Antes, el gatillo no responde."), ECVF_Default);

// Pruebas: por cuadro, cómo quedó lo que se vio en el cuadro anterior (al empezar el Tick ya está todo evaluado): cuánto se
// separa el j_gun del arma del j_gun de los brazos, las muñecas en el espacio del arma y el desvío procedural del viewmodel.
static TAutoConsoleVariable<int32> CVarGripLog(TEXT("cg_gripLog"), 0, TEXT("Pruebas: [GRIPLOG] por cuadro (arma contra j_gun de los brazos, muñecas, capas procedurales)."), ECVF_Default);

static void MaybeLogHeadAlive(AMW19Character* C, float Dt);

void AMW19Character::ReleaseKickAttacks(float DeltaTime)
{
	for (int32 i = KickAttacks.Num() - 1; i >= 0; --i)
	{
		FKickAttack& K = KickAttacks[i];
		K.T += DeltaTime;
		// Curva S (smoothstep) del impulso acumulado: arranca y termina redondeado.
		const float A = FMath::Clamp(K.T / FMath::Max(K.Len, 0.001f), 0.f, 1.f);
		const float Cur = A * A * (3.f - 2.f * A);
		const float F = Cur - K.Done;
		K.Done = Cur;
		AimKickVelocity += K.Aim * F; GunKickVel += K.Gun * F; VmKickPosVel += K.Pos * F; HipWristVel += K.Wrist * F; VmKickRollVel += K.Roll * F;
		if (A >= 1.f) KickAttacks.RemoveAtSwap(i);
	}
}

// Los brazos y el arma de primera persona solo los ve quien mira por esos ojos. En los demás personajes quedan sueltos de la cámara, ocultos y sin
// tick: con 11 bots eran ~2800 transformaciones por cuadro de cartuchos y piezas que nadie ve. La animación de los brazos sigue corriendo: de ella
// salen los tiempos de recarga, cambio de arma y golpes.
void AMW19Character::UpdateFirstPersonLive()
{
	if (!FirstPersonArmsMesh || !FirstPersonCamera) return;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bLive = IsLocalHuman() || (PC && PC->IsLocalController() && PC->GetViewTarget() == this);
	const bool bChanged = bLive != bFirstPersonLive;
	if (!bChanged && (bLive || CurrentWeapon == FirstPersonOffWeapon.Get())) return;
	bFirstPersonLive = bLive;
	FirstPersonOffWeapon = bLive ? nullptr : CurrentWeapon.Get();
	if (bChanged && bLive) FirstPersonArmsMesh->AttachToComponent(FirstPersonCamera, FAttachmentTransformRules::KeepRelativeTransform);
	else if (bChanged) FirstPersonArmsMesh->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
	FirstPersonArmsMesh->SetHiddenInGame(!bLive, /*bPropagateToChildren*/ true);
	if (!CurrentWeapon) return;
	for (USkeletalMeshComponent* M : CurrentWeapon->GetAllMeshComponents()) if (M) M->SetComponentTickEnabled(bLive);
}

void AMW19Character::Tick(float DeltaTime)
{
	ReleaseKickAttacks(DeltaTime);
	MaybeLogHeadAlive(this, DeltaTime);
	if (CVarGripLog.GetValueOnGameThread() != 0 && CurrentWeapon && CurrentWeapon->ReceiverMeshComp && FirstPersonArmsMesh
		&& FirstPersonArmsMesh->GetBoneIndex(TEXT("j_gun")) != INDEX_NONE && CurrentWeapon->ReceiverMeshComp->GetBoneIndex(CurrentWeapon->GripAlignBoneName) != INDEX_NONE)
	{
		const FTransform ArmsGun = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_gun"));
		const FTransform WpnGun = CurrentWeapon->ReceiverMeshComp->GetSocketTransform(CurrentWeapon->GripAlignBoneName);
		const float GapCm = FVector::Dist(ArmsGun.GetLocation(), WpnGun.GetLocation());
		const float GapDeg = FMath::RadiansToDegrees(ArmsGun.GetRotation().AngularDistance(WpnGun.GetRotation()));
		auto InGun = [&](const TCHAR* B) { return FirstPersonArmsMesh->GetBoneIndex(B) != INDEX_NONE ? ArmsGun.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(B)) : FVector::ZeroVector; };
		const FVector WL = InGun(TEXT("j_wrist_le")), WR = InGun(TEXT("j_wrist_ri"));
		const FTransform Rel = FirstPersonArmsMesh->GetRelativeTransform();
		const float ProcCm = FVector::Dist(Rel.GetLocation(), ArmsBaseRelativeTransform.GetLocation());
		const float ProcDeg = FMath::RadiansToDegrees(Rel.GetRotation().AngularDistance(ArmsBaseRelativeTransform.GetRotation()));
		const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
		// Cargador (j_mag1, lo anima el clip del arma) en el espacio de la muñeca izquierda.
		FVector Mag = FVector::ZeroVector, MagG = FVector::ZeroVector;
		if (const USkeletalMeshComponent* MagComp = FindViewmodelBoneComponent(TEXT("j_mag1")))
		{
			if (MagComp != FirstPersonArmsMesh && FirstPersonArmsMesh->GetBoneIndex(TEXT("j_wrist_le")) != INDEX_NONE)
			{
				Mag = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_le")).InverseTransformPosition(MagComp->GetSocketLocation(TEXT("j_mag1")));
				MagG = ArmsGun.InverseTransformPosition(MagComp->GetSocketLocation(TEXT("j_mag1")));
			}
		}
		FVector Mag2 = FVector::ZeroVector;
		if (const USkeletalMeshComponent* Mag2Comp = FindViewmodelBoneComponent(TEXT("j_mag2")))
		{
			if (Mag2Comp != FirstPersonArmsMesh) Mag2 = ArmsGun.InverseTransformPosition(Mag2Comp->GetSocketLocation(TEXT("j_mag2")));
		}
		// Piezas móviles del receiver (cerrojo / manija de carga) en el espacio del arma: dónde se ven al sonar el foley.
		FVector Bolt = FVector::ZeroVector;
		for (const TCHAR* B : { TEXT("j_bolt"), TEXT("j_charge"), TEXT("j_chargehandle"), TEXT("j_bolt_carrier") })
		{
			if (const USkeletalMeshComponent* BC = FindViewmodelBoneComponent(B))
			{
				if (BC != FirstPersonArmsMesh) { Bolt = ArmsGun.InverseTransformPosition(BC->GetSocketLocation(B)); break; }
			}
		}
		const UAnimSingleNodeInstance* WSNI = CurrentWeapon->ReceiverMeshComp->GetSingleNodeInstance();
		const UAnimationAsset* WClip = WSNI ? WSNI->GetAnimationAsset() : nullptr;
		UE_LOG(LogKeeper, Display, TEXT("[GRIPLOG] %.4f act=%d t=%.3f gap=%.3f %.3f wl=%.2f %.2f %.2f wr=%.2f %.2f %.2f proc=%.3f %.3f play=%.3f %.3f %.3f front=%.3f %.3f mag=%.2f %.2f %.2f magg=%.2f %.2f %.2f bolt=%.2f %.2f %.2f mag2=%.2f %.2f %.2f wclip=%s wt=%.3f"),
			GetWorld()->GetTimeSeconds(), AI ? (int32)AI->CurrentAction : -1, AI ? AI->ActionTimeElapsed : 0.f, GapCm, GapDeg,
			WL.X, WL.Y, WL.Z, WR.X, WR.Y, WR.Z, ProcCm, ProcDeg, GunPlay.X, GunPlay.Y, GunPlay.Z, GunFront.X, GunFront.Y, Mag.X, Mag.Y, Mag.Z,
			MagG.X, MagG.Y, MagG.Z, Bolt.X, Bolt.Y, Bolt.Z, Mag2.X, Mag2.Y, Mag2.Z, WClip ? *WClip->GetName() : TEXT("-"), WSNI ? WSNI->GetCurrentTime() : -1.f);
	}
	if (!RecPreTickHandle.IsValid() && IsLocalHuman()) SetupInputRecorder();
	Super::Tick(DeltaTime);
	StepBullets(DeltaTime);
	if (bDead)
	{
		TickDeath(DeltaTime);
		// El autotest sigue (capturas de la cámara de muerte) solo mientras este cuerpo es el del jugador.
		if (IsLocalHuman()) TickAutoTest(DeltaTime);
		return;
	}
	UpdateFirstPersonLive();
	TickHealth(DeltaTime);
	UpdateWeaponFeel(DeltaTime);
	// Balas del cargador visibles = munición del HUD.
	if (CurrentWeapon && WeaponComponent && bFirstPersonLive)
	{
		CurrentWeapon->SetVisibleRounds(WeaponComponent->GetAmmoInMagazine());
	}

	TickAutoTest(DeltaTime);
	TickWeaponSwitch(DeltaTime);
	TickMelee(DeltaTime);
	TickEquipment(DeltaTime);
	UpdateActionCamera();
	UpdateTPAnimState(DeltaTime);
	TickRemoteFire(DeltaTime);
	TickMantleNet(DeltaTime);
	// Trepando no se apunta (vuelve solo al terminar si se sigue apretando: el bloque de ADS de abajo lo reaplica).
	if (IsMantling() && bCommittedAimState) CommitAimState(false);
	UpdateFPBody();
	UpdateSlideAnimation();
	UpdateEquipmentGesture();
	if (bSlideCancelJump && GetCharacterMovement() && GetCharacterMovement()->IsFalling()) bSlideCancelJump = false;
	UpdatePickupFocus(DeltaTime);

	// Los brazos arrancan cada frame en su transform base; el sway y la pared se suman abajo y la
	// alineación de ADS se aplica DESPUÉS de la animación (PostArmsAnimTick → UpdateArmsADSAlignment).
	if (FirstPersonArmsMesh && bFirstPersonLive)
	{
		FirstPersonArmsMesh->SetRelativeTransform(ArmsBaseRelativeTransform);
	}
	DrawAimAlignmentDebug();

	if (WeaponComponent)
	{
		// Postura para el spread de cadera / sway, y detección de fin de slide (slide-to-fire).
		if (UMW19MovementComponent* Move = GetMW19Movement())
		{
			const EMW19MovementState State = Move->GetMovementState();
			const bool bSliding = State == EMW19MovementState::Sliding;
			const bool bWasSliding = PreviousMovementStateRaw == static_cast<uint8>(EMW19MovementState::Sliding);
			if (bSliding)
			{
				SlideElapsed = (bWasSliding ? SlideElapsed : 0.f) + DeltaTime;
			}
			else if (!bWasSliding)
			{
				SlideElapsed = 0.f; // fuera del slide queda en cero: si no, el primer cuadro del siguiente dejaba disparar
			}
			// Slide-to-fire solo si se corta antes de que se pueda disparar: pasado cg_slideFireTime el arma ya está lista.
			if (bWasSliding && !bSliding && SlideElapsed < CVarSlideFireTime.GetValueOnGameThread() - 0.05f)
			{
				WeaponComponent->NotifyActionEnded(EWeaponActionToFire::Slide);
			}
			PreviousMovementStateRaw = static_cast<uint8>(State);
			TickSlidePitchCenter(DeltaTime, bSliding, bWasSliding);

			const float WalkRef = FMath::Max(Move->WalkSpeed * Move->GetWeaponSpeedMultiplier(), 1.f);
			const float MoveAlpha = Move->Velocity.Size2D() / WalkRef;
			WeaponComponent->SetStanceState(
				FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f,
				MoveAlpha, bIsCrouched, Move->IsProne(), Move->IsFalling(), bSliding);
			// Sprint y super sprint comparten EMW19MovementState::Sprinting.
			WeaponComponent->SetStanceSprinting(State == EMW19MovementState::Sprinting);

			// Velocidad y giro para atenuar el sway idle (bg_weaponmotion_idle_*).
			float TurnDegPerSec = 0.f;
			const FRotator ControlRot = GetControlRotation();
			// Solo el giro del jugador: se mide contra la rotación que dejamos al final del cuadro pasado DESPUÉS de aplicar
			// retroceso, recuperación y sway (LastAimRotation). Antes se medía contra la rotación cruda y el retroceso contaba
			// como si movieras el mouse: al disparar el sway idle bajaba a la mitad y el arma "arrastraba" por el retroceso.
			const bool bPlayerOnly = CVarSwayPlayerTurnOnly.GetValueOnGameThread() != 0 && bHasLastAimRotation;
			const FRotator TurnRef = bPlayerOnly ? LastAimRotation : PreviousControlRotationForMotion;
			if ((bPlayerOnly || bHasPreviousControlRotationForMotion) && DeltaTime > KINDA_SMALL_NUMBER)
			{
				const FRotator Delta = (ControlRot - TurnRef).GetNormalized();
				TurnDegPerSec = FMath::Sqrt(FMath::Square(Delta.Yaw) + FMath::Square(Delta.Pitch)) / DeltaTime;
				LastTurnRateDegPerSec = FVector2D(Delta.Yaw, Delta.Pitch) / DeltaTime;
			}
			PreviousControlRotationForMotion = ControlRot;
			bHasPreviousControlRotationForMotion = true;
			WeaponComponent->SetIdleMotionInputs(Move->Velocity.Size2D() / 2.54f, TurnDegPerSec);

			if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
			{
				// Umbrales a mitad de camino entre caminar/sprint y sprint/super sprint, con las
				// velocidades reales de ESTA arma (así funcionan con cualquier valor del BP o del arma).
				const float M = Move->GetWeaponSpeedMultiplier();
				const float Walk = Move->WalkSpeed * M;
				const float Sprint = Move->SprintSpeed * M;
				const float SuperSprint = FMath::Max(Move->SuperSprintSpeed * M, Sprint + 1.f);
				AnimInst->SetLiveLocomotionThresholds((Walk + Sprint) * 0.5f, (Sprint + SuperSprint) * 0.5f);
			}
		}

		// Recuperación automática de recoil (la parte que vuelve sola al dejar de disparar)
		// + sway idle en ADS, los dos como deltas sobre la Control Rotation.
		// Kick del disparo suavizado: cada frame se aplica una fracción de lo pendiente
		// (1 - e^(-dt/tau)), así la mira sube rápido pero sin saltos secos entre tiro y tiro.
		// Resorte críticamente amortiguado (integración exacta): la mira arranca a subir suave, llega rápido y
		// frena sin pasarse. Antes era una exponencial simple (velocidad máxima en el cuadro del tiro = robótico).
		// Giro hecho por el jugador desde el cuadro anterior = rotación actual - la que dejamos nosotros al final del
		// cuadro pasado (recoil, recuperación y sway ya estaban incluidos ahí).
		if (IsLocallyControlled() && GetController())
		{
			const FRotator Now = GetController()->GetControlRotation();
			if (bHasLastAimRotation)
			{
				WeaponComponent->ApplyPlayerAimCompensation(FVector2D(
					FRotator::NormalizeAxis(Now.Yaw - LastAimRotation.Yaw), FRotator::NormalizeAxis(Now.Pitch - LastAimRotation.Pitch)));
			}
		}
		UpdateEmptyMagazine();
		// Resorte críticamente amortiguado directo sobre PendingAimKick (sin filtro de ataque previo
		// que atenúe el primer disparo). Conserva el 100% del recoil configurado en la Control Rotation.
		FVector2D KickStep = PendingAimKick;
		const float Spread = FeelOv(CVarKickSpread, CurrentFeel.AimKickSpread);
		const float SmoothingSec = WeaponComponent->GetWeaponRecoilStats().KickSmoothingMs / 1000.f;
		float Omega = 0.f;
		if (Spread > 0.f)
		{
			const float Interval = 60.f / FMath::Max(WeaponComponent->RoundsPerMinute, 1.f);
			const float Duration = FMath::Max(Interval * Spread * KickOmegaScale, FeelOv(CVarKickMinTime, CurrentFeel.AimKickMinTimeSec));
			Omega = 2.4f / FMath::Max(Duration, 0.01f);
		}
		else if (SmoothingSec > KINDA_SMALL_NUMBER)
		{
			Omega = (FeelOv(CVarKickSpring, CurrentFeel.AimKickSpring) * KickOmegaScale) / SmoothingSec;
		}
		if (Omega > KINDA_SMALL_NUMBER && DeltaTime > 0.f)
		{
			// Por eje: el pitch con su frecuencia; el yaw algo más lento (cg_recoilAxisPhase). Lo aplicado es siempre el total.
			auto Crit = [DeltaTime](double& X, double& V, float W)
			{
				const double E = FMath::Exp(-W * DeltaTime);
				const double X1 = (X + (V + X * W) * DeltaTime) * E;
				V = (V - (V + X * W) * (W * DeltaTime)) * E;
				X = X1;
			};
			const FVector2D X0 = PendingAimKick;
			Crit(PendingAimKick.X, AimKickVelocity.X, Omega * MW19WeaponMotion::GetRecoilAxisLateralScale());
			Crit(PendingAimKick.Y, AimKickVelocity.Y, Omega);
			KickStep = X0 - PendingAimKick;
		}
		else
		{
			PendingAimKick = FVector2D::ZeroVector;
			AimKickVelocity = FVector2D::ZeroVector;
		}

		const FVector2D RecoveryStep = WeaponComponent->ConsumeRecoilRecoveryDelta();
		FireLogKick = KickStep;
		FireLogAimDelta = KickStep + RecoveryStep;
		FireLogTime += DeltaTime;
		ApplyAimRecoil(KickStep + RecoveryStep + WeaponComponent->ConsumeIdleSwayDelta());
		if (IsLocallyControlled() && GetController())
		{
			LastAimRotation = GetController()->GetControlRotation();
			bHasLastAimRotation = true;
		}

		// Terminada la recarga, si el jugador sigue manteniendo apuntar, volvemos a ADS.
		// Saliendo de la pared (RetractedOut) se espera a que termine: si no, el ADS cortaba el clip y el arma saltaba 62 cm en un cuadro.
		const UMW19WeaponAnimInstance* AimAnim = GetArmsAnimInstance();
		const bool bRetractOutPlaying = AimAnim && AimAnim->CurrentAction == EMW19WeaponAction::RetractedOut && AimAnim->IsActionRunningPublic();
		// Cambiando de arma con el ADS apretado, el ADS entraba con el arma nueva todavía a mitad de la subida (Raise): el
		// poste estaba a ~1100 px del centro y el ADS lo arrastraba saltando 150-220 px por cuadro (un ADS normal, 15). Se
		// espera a que a la subida le queden menos de cg_adsAfterRaiseLead segundos (medido: Scripts/anim/switch_ads_check.ps1).
		bool bRaiseBlocksADS = false;
		if (AimAnim && AimAnim->IsActionRunningPublic() && (AimAnim->CurrentAction == EMW19WeaponAction::Raise
			|| AimAnim->CurrentAction == EMW19WeaponAction::RaiseFirst || AimAnim->CurrentAction == EMW19WeaponAction::RaiseQuick))
		{
			const float Left = (AimAnim->GetActionDuration() - AimAnim->ActionTimeElapsed) / FMath::Max(AimAnim->ActionPlayRate, 0.01f);
			bRaiseBlocksADS = bAimHeld && !bCommittedAimState && Left > CVarAdsAfterRaiseLead.GetValueOnGameThread();
		}
		// Pegado a la pared se puede apuntar (2026-12-04): apuntar saca el arma del retraído (o corta el RetractedOut) con
		// mezcla inercial y entra a ADS; mientras se apunta no se vuelve a recoger (UpdateWallObstruction).
		if (bAimHeld && !bCommittedAimState && (bWeaponRetracted || bRetractOutPlaying) && !bSwitchingWeapon && !IsUsingEquipment()
			&& (!WeaponComponent->IsReloading() || IsReloadADSEnabled()))
		{
			ExitRetractForADS();
		}
		if ((!WeaponComponent->IsReloading() || IsReloadADSEnabled()) && !bWeaponRetracted && !bSwitchingWeapon && !bRaiseBlocksADS && !Melee.bActive && !IsUsingEquipment() && bAimHeld != bCommittedAimState)
		{
			CommitAimState(bAimHeld);
		}
	}
	if (bFirstPersonLive)
	{
		UpdateWeaponSway(DeltaTime);
		UpdateWeaponBob(DeltaTime);
	}
	UpdateWallObstruction(DeltaTime);
	if (FirstPersonArmsMesh)
	{
		ArmsPreAlignRelativeTransform = FirstPersonArmsMesh->GetRelativeTransform();
		bHasArmsPreAlignTransform = true;
	}

	if (CurrentWeapon)
	{
		CurrentWeapon->UpdateDepthCompressionReferencePoint();
	}

	// Bajamos (o subimos de vuelta) el Camera Boom según si estamos tumbados — SIN esto, la
	// cámara se queda a la altura de "de pie" aunque el cuerpo esté acostado en el piso, que
	// es justo el "prone muy alto" que se veía.
	UpdateProneViewPitch(DeltaTime);
	if (CameraBoom)
	{
		if (UMW19MovementComponent* Move = GetMW19Movement())
		{
			const float TargetZ = Move->IsProne() ? ProneCameraBoomZOffset : StandingCameraBoomZOffset;
			FVector BoomRelLoc = CameraBoom->GetRelativeLocation();
			BoomRelLoc.Z = FMath::FInterpTo(BoomRelLoc.Z, TargetZ, DeltaTime, ProneCameraInterpSpeed);
			// Ojo adelante del centro de la cápsula (cg_fpCameraForwardOffset): los brazos FP cuelgan de la cámara, así que se
			// corren con ella y el encuadre del arma no cambia; quedan fuera de la cabeza y el torso TP que proyectan sombra.
			BoomRelLoc.X = CVarFPCameraForward.GetValueOnGameThread();
			CameraBoom->SetRelativeLocation(BoomRelLoc);
		}
	}

	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		if (FirstPersonCamera)
		{
			AnimInst->SetADSAlphaValue(FirstPersonCamera->GetADSAlpha());
		}
		if (UMW19MovementComponent* Move = GetMW19Movement())
		{
			AnimInst->SetWeaponSpeedMultiplierValue(Move->GetWeaponSpeedMultiplier());
		}
	}
}

// ---------------- Selector de hueso de alineación de ADS (para probar, por consola) ----------------
// Cuánto se cancela el movimiento de la mira que trae la animación de disparo en ADS (1 = mira fija, 0 = la
// animación mueve el arma como en MW, donde el guión se corre un poco abajo/izquierda en fuego sostenido).
static TAutoConsoleVariable<float> CVarAdsFireLockScale(TEXT("cg_adsFireLockScale"), -1.f,
	TEXT("Fracción del bloqueo de la mira durante el disparo en ADS (1 = fija, 0 = libre como la animación)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReloadADSDepth(TEXT("cg_reloadADSDepth"), -1.f, TEXT("Recargando en ADS: 1 = el arma queda a la distancia normal del ADS, 0 = la del clip. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReloadADSLife(TEXT("cg_reloadADSLife"), -1.f, TEXT("Recargando en ADS: cuánto del vaivén del clip queda en la mira (0 = clavada en el centro). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarReloadADSLifeLog(TEXT("cg_reloadADSLifeLog"), 0, TEXT("1 = [RELLIFE] por cuadro: posición del foco del clip recargando en ADS."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsFireDepthLock(TEXT("cg_adsFireDepthLock"), -1.f,
	TEXT("Fracción del movimiento en profundidad (hacia el ojo) de la animación de disparo en ADS que se cancela. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarAdsAlignMode(
	TEXT("cg_adsAlignMode"), 1,
	TEXT("Alineación de la mira en ADS (prueba). 0 = apagado (solo la animación), ")
	TEXT("1 = centra el hueso cg_adsAlignBone en el medio de la pantalla (mueve los brazos de costado y en altura), ")
	TEXT("2 = pone el hueso cg_adsAlignBone exactamente en la cámara (también en profundidad; para huesos de cámara del rig como tag_view o tag_camera)."),
	ECVF_Default);

static TAutoConsoleVariable<FString> CVarAdsAlignBone(
	TEXT("cg_adsAlignBone"), TEXT("tag_weapon_focus"),
	TEXT("Hueso para cg_adsAlignMode. Se busca primero en el arma (receiver y piezas) y después en los brazos. ")
	TEXT("Ej: tag_weapon_focus, tag_align_gun, tag_ads, tag_view, tag_camera, tag_sync, tag_reflex, tag_holo."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarAdsAlignDebug(
	TEXT("cg_adsAlignDebug"), 0,
	TEXT("1 = muestra en pantalla el hueso usado, dónde se encontró y cuánto se corrige."),
	ECVF_Default);

USkeletalMeshComponent* AMW19Character::FindViewmodelBoneComponent(FName BoneName) const
{
	if (BoneName.IsNone())
	{
		return nullptr;
	}
	if (CurrentWeapon)
	{
		for (USkeletalMeshComponent* Comp : CurrentWeapon->GetAllMeshComponents())
		{
			if (Comp && Comp->GetSkeletalMeshAsset() && Comp->DoesSocketExist(BoneName))
			{
				return Comp;
			}
		}
	}
	if (FirstPersonArmsMesh && FirstPersonArmsMesh->DoesSocketExist(BoneName))
	{
		return FirstPersonArmsMesh;
	}
	return nullptr;
}

FVector AMW19Character::GetViewmodelBoneInCameraAtBase(const USkeletalMeshComponent* Comp, FName BoneName) const
{
	// Hueso en el espacio del mesh de brazos (no depende de dónde estén los brazos) → espacio de
	// la cámara con los brazos en su transform base. Los brazos son hijos directos de la cámara,
	// así que su transform relativa ES el espacio de la cámara (X adelante, Y derecha, Z arriba).
	const FVector BoneInArms = FirstPersonArmsMesh->GetComponentTransform().InverseTransformPosition(Comp->GetSocketLocation(BoneName));
	return ArmsBaseRelativeTransform.TransformPosition(BoneInArms);
}

static FVector ParseVmVec(const FString& S);

void AMW19Character::UpdateArmsADSAlignment(float DeltaTime)
{
	// Corre después de la animación de los brazos de este frame. Parte de la transform que dejó el
	// Tick (base + sway + pared) y le suma una traslación en espacio de cámara:
	//   1) cg_adsAlignMode: centra cg_adsAlignBone en la pantalla (o en la cámara, modo 2).
	//   2) bLockADSFocusDuringFire: cancela el desplazamiento que la animación de disparo le da a
	//      ADSFireLockBoneName (tag_weapon_focus), para que la mira no se mueva al disparar en ADS.
	// Las dos se calculan "como si los brazos estuvieran en la base", así el sway sigue viéndose
	// encima (antes UpdateWeaponSway pisaba la corrección de alineación y no se aplicaba nunca).
	if (!FirstPersonArmsMesh || !FirstPersonCamera || !bHasArmsPreAlignTransform)
	{
		return;
	}

	const int32 Mode = CVarAdsAlignMode.GetValueOnGameThread();
	const bool bDebug = CVarAdsAlignDebug.GetValueOnGameThread() != 0;
	const float ADSAlpha = FirstPersonCamera->GetADSAlpha();

	FVector Offset = FVector::ZeroVector;

	// ---- 1) Alineación de ADS ----
	if (Mode == 0)
	{
		if (bDebug && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(9200, 0.f, FColor::Yellow, TEXT("[ADS ALIGN] apagado (cg_adsAlignMode 0)"));
		}
	}
	else
	{
		const FName BoneName(*CVarAdsAlignBone.GetValueOnGameThread());
		if (const USkeletalMeshComponent* FoundIn = FindViewmodelBoneComponent(BoneName))
		{
			const FVector BoneInCamera = GetViewmodelBoneInCameraAtBase(FoundIn, BoneName);
			// Recarga en ADS: el alineado sigue al clip como siempre (MW19, video 2026-12-02 03-11-31: la mira queda centrada y
			// se ve el fondo del cajón en el medio mientras la mano izquierda cambia el cargador).
			const FVector Correction = (Mode == 2)
				? -BoneInCamera
				: FVector(0.f, -BoneInCamera.Y, -BoneInCamera.Z);
			Offset = Correction * ADSAlpha;

			// Recargando apuntando queda el vaivén del clip: la mira se corre un poco con cada golpe del cargador y vuelve sola al
			// centro (se resta la posición lenta, así un clip que no termina centrado no la deja corrida).
			// En la mezcla de salida la pose vuelve sola del encuadre del clip al del ADS (6°): ahí no se sigue, el resto se apaga.
			const float Life = FMath::Max(FeelOv(CVarReloadADSLife, CurrentFeel.ReloadADSLife), 0.f);
			const UMW19WeaponAnimInstance* LifeAnim = GetArmsAnimInstance();
			const bool bClipLive = Life > 0.f && BoneInCamera.X > 1.f && LifeAnim && LifeAnim->IsActionPlaying()
				&& (LifeAnim->CurrentAction == EMW19WeaponAction::Reload || LifeAnim->CurrentAction == EMW19WeaponAction::ReloadEmpty);
			const FVector2D Raw(BoneInCamera.Y / FMath::Max(BoneInCamera.X, 1.f), BoneInCamera.Z / FMath::Max(BoneInCamera.X, 1.f));
			if (ReloadFocusWeight <= 0.f)
			{
				ReloadFocusSlow = Raw;
				ReloadFocusKeep = FVector2D::ZeroVector;
			}
			ReloadFocusWeight = FMath::FInterpConstantTo(ReloadFocusWeight, bClipLive ? 1.f : 0.f, DeltaTime, bClipLive ? 1.f / 0.3f : 1.f / 0.2f);
			const float LifeW = FMath::SmoothStep(0.f, 1.f, ReloadFocusWeight) * FMath::SmoothStep(0.5f, 1.f, ADSAlpha);
			if (bClipLive)
			{
				ReloadFocusSlow += (Raw - ReloadFocusSlow) * (1.f - FMath::Exp(-DeltaTime / 0.35f));
				FVector2D Keep = (Raw - ReloadFocusSlow) * Life;
				const float KeepLen = Keep.Size();
				constexpr float KeepMax = 0.035f; // ~35 px a 1080p con el FOV del viewmodel en ADS
				if (KeepLen > KINDA_SMALL_NUMBER) Keep *= KeepMax * FMath::Tanh(KeepLen / KeepMax) / KeepLen;
				ReloadFocusKeep = Keep;
				if (CVarReloadADSLifeLog.GetValueOnGameThread() != 0)
				{
					UE_LOG(LogKeeper, Display, TEXT("[RELLIFE] t=%.3f crudo %.4f %.4f lento %.4f %.4f queda %.4f %.4f"), GetWorld()->GetTimeSeconds(), Raw.X, Raw.Y, ReloadFocusSlow.X, ReloadFocusSlow.Y, Keep.X, Keep.Y);
				}
			}
			Offset.Y += ReloadFocusKeep.X * BoneInCamera.X * LifeW;
			Offset.Z += ReloadFocusKeep.Y * BoneInCamera.X * LifeW;

			if (bDebug && GEngine)
			{
				GEngine->AddOnScreenDebugMessage(9200, 0.f, FColor::Green,
					FString::Printf(TEXT("[ADS ALIGN] modo %d | hueso %s en %s | en cámara X=%.2f Y=%.2f Z=%.2f | corrección x ADS %.2f"),
						Mode, *BoneName.ToString(), *FoundIn->GetName(), BoneInCamera.X, BoneInCamera.Y, BoneInCamera.Z, ADSAlpha));
			}
		}
		else if (bDebug && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(9200, 0.f, FColor::Red,
				FString::Printf(TEXT("[ADS ALIGN] no se encontró el hueso '%s' ni en el arma ni en los brazos"), *BoneName.ToString()));
		}
	}

	float DepthCm = 0.f;
	// ---- 1b) Distancia de la mira al ojo en ADS, por arma (cm; + = más lejos). Junto con ADSViewmodelFOV fija el tamaño
	// de alza y guión en pantalla: el FOV escala los dos igual, la distancia cambia más el alza (cercana) que el guión.
	if (const UWeaponReceiverDataAsset* DepthData = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr)
	{
		const float DepthOverride = CVarAdsDepthOverride.GetValueOnGameThread();
		DepthCm = (DepthOverride > -900.f ? DepthOverride : DepthData->ADSViewmodelDepthCm) * FMath::SmoothStep(0.f, 1.f, ADSAlpha);
		// Apuntando pegado a la pared: el arma se acerca al ojo por el eje de la vista (no atraviesa la pared y el poste sigue
		// centrado). Va en DepthCm para que no entre en la referencia del foco.
		DepthCm -= WallADSPullBackDistance * WallObstructionAlpha * FMath::SmoothStep(0.f, 1.f, ADSAlpha);
		Offset.X += DepthCm;
	}

	// ---- 1c) Recarga apuntando: el clip _ads aleja el arma del ojo; la distancia la manda el ADS ----
	bool bADSSteadyPose = false;
	if (const USkeletalMeshComponent* FocusComp = FindViewmodelBoneComponent(ADSFireLockBoneName))
	{
		if (ADSFocusRefWeapon.Get() != CurrentWeapon)
		{
			ADSFocusRefWeapon = CurrentWeapon;
			bADSFocusRefValid = false;
			bADSFireLockReferenceValid = bADSFireLockRefInPose = false;
			ReloadADSDepthWeight = 0.f;
			const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
			FString Saved;
			if (Data && GConfig->GetString(TEXT("Keeper.ADSFocusRef"), *Data->GetName(), Saved, GGameIni))
			{
				ADSFocusRef = ParseVmVec(Saved);
				bADSFocusRefValid = !ADSFocusRef.IsZero();
			}
		}
		const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
		auto IsReload = [](EMW19WeaponAction A) { return A == EMW19WeaponAction::Reload || A == EMW19WeaponAction::ReloadEmpty; };
		const bool bReloadPose = AI && ((IsReload(AI->CurrentAction) && AI->IsActionPlaying()) || (IsReload(AI->PreviousAction) && AI->ActionBlendAlpha < 1.f));
		// Al terminar, la pose vuelve sola al ADS (mezcla inercial): el peso se suelta después para no dejar ver el tramo final.
		// La vuelta al ADS es una mezcla inercial de cg_reloadADSBlendOut s (MW19WeaponAnimInstance): mientras dura, el peso queda
		// en 1 (si se soltaba antes, la corrección bajaba más rápido que la pose y el arma se alejaba 0,8 cm antes de volver).
		static const IConsoleVariable* CVarBlendOut = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_reloadADSBlendOut"));
		ReloadADSHoldTimer = bReloadPose ? (CVarBlendOut ? FMath::Max(CVarBlendOut->GetFloat(), 0.f) : 0.f) : FMath::Max(ReloadADSHoldTimer - DeltaTime, 0.f);
		ReloadADSDepthWeight = (bReloadPose || ReloadADSHoldTimer > 0.f) ? 1.f : FMath::Max(ReloadADSDepthWeight - DeltaTime / 0.35f, 0.f);
		const FVector FocusAligned = GetViewmodelBoneInCameraAtBase(FocusComp, ADSFireLockBoneName) + Offset - FVector(DepthCm, 0.f, 0.f);
		bADSSteadyPose = ADSAlpha > 0.99f && ReloadADSDepthWeight <= 0.f;
		if (bADSSteadyPose && AI && !AI->IsActionPlaying() && AI->GetActionWeight() < 0.01f && ADSFireLockWeight <= 0.f && GetVelocity().Size2D() < 10.f)
		{
			ADSFocusRef = FocusAligned;
			bADSFocusRefValid = true;
		}
		else if (bADSFocusRefValid && ReloadADSDepthWeight > 0.f)
		{
			Offset.X += (ADSFocusRef.X - FocusAligned.X) * ReloadADSDepthWeight * ADSAlpha
				* FMath::Clamp(FeelOv(CVarReloadADSDepth, CurrentFeel.ReloadADSDepthLock), 0.f, 1.f);
		}
	}

	// ---- 2) Foco fijo durante la animación de disparo en ADS ----
	if (bLockADSFocusDuringFire)
	{
		const USkeletalMeshComponent* LockComp = FindViewmodelBoneComponent(ADSFireLockBoneName);
		const UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
		if (LockComp)
		{
			// Dónde queda el hueso con la alineación de este frame ya aplicada (sin sway).
			const FVector Current = GetViewmodelBoneInCameraAtBase(LockComp, ADSFireLockBoneName) + Offset;
			const bool bFireActive = ADSAlpha > KINDA_SMALL_NUMBER && AnimInst && AnimInst->IsFireAnimationActive();

			if (bFireActive)
			{
				// La referencia es la posición del último frame sin disparo (no se toca mientras dura).
				if (!bADSFireLockReferenceValid)
				{
					ADSFireLockReference = Current;
					bADSFireLockReferenceValid = true;
					bADSFireLockRefInPose = bADSSteadyPose;
				}
				ADSFireLockWeight = 1.f;
			}
			else if (ADSFireLockWeight > 0.f)
			{
				ADSFireLockWeight = ADSFireLockReleaseTime > KINDA_SMALL_NUMBER
					? FMath::Max(ADSFireLockWeight - DeltaTime / ADSFireLockReleaseTime, 0.f)
					: 0.f;
			}

			if (ADSFireLockWeight > 0.f)
			{
				// Si el disparo arrancó antes de llegar al ADS (desde la cadera o saliendo de una recarga), la referencia es la de
				// otra pose y dejaba el arma a esa distancia hasta soltar el gatillo: se usa la del ADS quieto de esta arma.
				const FVector Reference = bADSFireLockRefInPose ? ADSFireLockReference
					: (bADSFocusRefValid ? ADSFocusRef + FVector(DepthCm, 0.f, 0.f) : Current);
				FVector Delta = Current - Reference;
				if (IsShotMotionActive()) { Delta = FVector::ZeroVector; } // el clip original va entero
				const float LockYZ = FMath::Clamp(FeelOv(CVarAdsFireLockScale, CurrentFeel.FireAnimADSLock), 0.f, 1.f);
				const float LockX = FMath::Max(bADSFireLockDepth ? LockYZ : 0.f, FMath::Clamp(FeelOv(CVarAdsFireDepthLock, CurrentFeel.FireAnimADSDepthLock), 0.f, 1.f));
				Offset -= FVector(Delta.X * LockX, Delta.Y * LockYZ, Delta.Z * LockYZ) * (ADSFireLockWeight * ADSAlpha);

				if (bDebug && GEngine)
				{
					GEngine->AddOnScreenDebugMessage(9201, 0.f, FColor::Cyan,
						FString::Printf(TEXT("[ADS FIRE LOCK] %s fijo | desplazamiento cancelado X=%.2f Y=%.2f Z=%.2f | peso %.2f"),
							*ADSFireLockBoneName.ToString(), Delta.X, Delta.Y, Delta.Z, ADSFireLockWeight * ADSAlpha));
				}
			}
			else
			{
				ADSFireLockReference = Current;
				bADSFireLockReferenceValid = true;
				bADSFireLockRefInPose = bADSSteadyPose;
			}
		}
		else if (bDebug && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(9201, 0.f, FColor::Red,
				FString::Printf(TEXT("[ADS FIRE LOCK] no se encontró el hueso '%s'"), *ADSFireLockBoneName.ToString()));
		}
	}

	FTransform Final = ArmsPreAlignRelativeTransform;
	Final.AddToTranslation(Offset);
	ApplyPitchAim(Final, ADSAlpha);
	ApplyADSSightLock(Final, ADSAlpha, DeltaTime);
	FirstPersonArmsMesh->SetRelativeTransform(Final);
}

// Mantiene alineadas el alza y el guión en ADS mientras te movés: el bob, el stride y la animación de
// caminar en ADS mueven/giran el arma y la mira trasera se separaba de la delantera (lo vio el
// usuario caminando hacia adelante y hacia atrás). Se guarda la dirección "alza -> guión" con el
// arma quieta en ADS y, al moverse, se gira el arma alrededor del guión para volver a esa dirección.
// cg_adsSightLock 0..1 = intensidad (0 = apagado).
static TAutoConsoleVariable<float> CVarReloadADSSightLock(TEXT("cg_reloadADSSightLock"), -1.f, TEXT("Recargando en ADS: cuánto se endereza la inclinación del clip (1 = como en el ADS quieto). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReloadADSRollScale(TEXT("cg_reloadADSRollScale"), -1.f, TEXT("Recargando en ADS: cuánto del roll del clip queda (respecto del de antes de recargar). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarReloadADSRollSmooth(TEXT("cg_reloadADSRollSmooth"), -1.f, TEXT("Recargando en ADS: tiempo (s) del resorte que suaviza el roll del clip (0 = sin filtro). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsSightLock(
	TEXT("cg_adsSightLock"), 1.f,
	TEXT("Mantiene alineadas alza y guión en ADS al moverse (0 = apagado, 1 = completo)."), ECVF_Default);
// Desfase dinámico alza/poste (Ghost 2026-12-03: "se perdió el desfase entre miras al moverse o girar en ADS"). Medido con
// cg_autoTest + [POSELOG] (scratchpad gap.ps1): con el bloqueo entero la Kastov caminando daba 0,1-0,3 px de oscilación
// alza-poste y la M4 0,1 (las dos miras pegadas); sin bloqueo, la Kastov 21 px (MW19: 17-20).
static TAutoConsoleVariable<float> CVarAdsSightLockMove(TEXT("cg_adsSightLockMove"), -1.f,
	TEXT("Caminando en ADS: cuánto queda del bloqueo alza/poste (1 = miras pegadas, 0 = el alza se balancea libre). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsTurnGap(TEXT("cg_adsTurnGap"), -1.f,
	TEXT("Girando en ADS: grados que el arma se atrasa alrededor del poste por cada 100 grados/s (el alza se corre). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsTurnGapMax(TEXT("cg_adsTurnGapMax"), -1.f,
	TEXT("Girando en ADS: tope (grados) del atraso alrededor del poste. -1 = stats del arma."), ECVF_Default);

static TAutoConsoleVariable<float> CVarAdsRearRiseMove(TEXT("cg_adsRearRiseMove"), -1.f,
	TEXT("Caminando en ADS: px (1080p) que el alza sube respecto del poste (miras alineadas). -1 = stats del arma."), ECVF_Default);

void AMW19Character::ApplyADSSightLock(FTransform& InOutArmsRel, float ADSAlpha, float DeltaTime)
{
	float Strength = FMath::Clamp(CVarAdsSightLock.GetValueOnGameThread(), 0.f, 1.f) * FMath::SmoothStep(0.5f, 1.f, ADSAlpha);
	static const FName FrontBone(TEXT("tag_weapon_focus"));
	const UWeaponReceiverDataAsset* SightData = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	const FName RearBone = (SightData && !SightData->ADSRearSightBone.IsNone()) ? SightData->ADSRearSightBone : FName(TEXT("tag_reflex"));
	// Miras de hierro: el alza se alinea exacto con el guión (referencia fija 0,0), no con la relación de la animación.
	const bool bAlignRearToFront = SightData && SightData->bADSAlignRearToFront;
	// Entra en 0,3 s (con 0,15 el alza se corría 12 px respecto del poste en el primer tramo de la recarga) y sale en 0,15 s,
	// cuando la pose ya volvió al ADS (la mezcla de salida la sostiene ReloadADSHoldTimer).
	ReloadADSTiltWeight = FMath::FInterpConstantTo(ReloadADSTiltWeight, ReloadADSDepthWeight >= 1.f ? 1.f : 0.f, DeltaTime, ReloadADSDepthWeight >= 1.f ? 1.f / 0.3f : 1.f / 0.15f);
	if (!bAlignRearToFront)
	{
		Strength *= FMath::Lerp(1.f, FMath::Clamp(FeelOv(CVarReloadADSSightLock, CurrentFeel.ReloadADSSightLock), 0.f, 1.f), FMath::SmoothStep(0.f, 1.f, ReloadADSTiltWeight));
	}
	else
	{
		// Miras de hierro alineadas: el alza se suelta un poco del poste mientras se recarga (MW19: el poste se corre dentro del aro).
		Strength *= 1.f - 0.5f * FMath::Clamp(FeelOv(CVarReloadADSLife, CurrentFeel.ReloadADSLife), 0.f, 1.f) * FMath::SmoothStep(0.f, 1.f, ReloadADSTiltWeight);
	}
	const UMW19WeaponAnimInstance* GapAnim = GetArmsAnimInstance();
	const bool bGapFiring = GapAnim && GapAnim->IsFireAnimationActive();
	// Caminando: el alza se balancea con el paso alrededor del poste (el bloqueo se afloja). Disparando o recargando vuelve
	// entero, como antes (el feeling de disparo no cambia). Entra y sale en 0,25 s.
	{
		const float MoveTarget = (bGapFiring || ReloadADSDepthWeight > 0.f) ? 0.f : FMath::SmoothStep(20.f, 120.f, MoveGateSpeed);
		ADSMoveGapWeight = FMath::FInterpConstantTo(ADSMoveGapWeight, MoveTarget, DeltaTime, 1.f / 0.25f);
		Strength *= FMath::Lerp(1.f, FMath::Clamp(FeelOv(CVarAdsSightLockMove, CurrentFeel.ADSSightLockMoving), -1.f, 1.f), FMath::SmoothStep(0.f, 1.f, ADSMoveGapWeight));
	}
	// Girando: el arma se atrasa alrededor del poste (resorte del sway: se queda atrás y al frenar se pasa un poco y vuelve).
	{
		const FVector2D Rate = DeltaTime > KINDA_SMALL_NUMBER ? TurnGapLookDeg / DeltaTime : FVector2D::ZeroVector;
		TurnGapLookDeg = FVector2D::ZeroVector;
		const float K = FeelOv(CVarAdsTurnGap, CurrentFeel.ADSTurnGapDeg) / 100.f;
		const float Max = FMath::Max(FeelOv(CVarAdsTurnGapMax, CurrentFeel.ADSTurnGapMaxDeg), 0.f);
		const FVector2D Target(FMath::Clamp(-Rate.X * K, -Max, Max), FMath::Clamp(-Rate.Y * K, -Max, Max));
		const float W = 2.f * PI * FMath::Max(CurrentFeel.SwayFreqHz, 0.1f);
		const float Z = FMath::Clamp(CurrentFeel.SwayDamping, 0.05f, 2.f);
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		for (int32 i = 0; i < N; ++i)
		{
			ADSTurnGapVel += ((Target - ADSTurnGap) * (W * W) - ADSTurnGapVel * (2.f * Z * W)) * (Dts / N);
			ADSTurnGap += ADSTurnGapVel * (Dts / N);
		}
	}
	// Se aplica al final (después del bloqueo), girando alrededor del poste: la mira delantera y la bala no se mueven.
	auto ApplyTurnGap = [&](const FVector& FrontCam)
	{
		const float GapW = FMath::SmoothStep(0.5f, 1.f, ADSAlpha) * (1.f - FMath::SmoothStep(0.f, 1.f, ReloadADSTiltWeight));
		if (GapW <= 0.f || ADSTurnGap.IsNearlyZero(1e-5f)) return;
		const FQuat Q = FRotator(ADSTurnGap.Y * GapW, ADSTurnGap.X * GapW, 0.f).Quaternion();
		InOutArmsRel.SetLocation(FrontCam + Q.RotateVector(InOutArmsRel.GetLocation() - FrontCam));
		InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
	};
	// Recargando en ADS: el roll del clip pasa por un resorte crítico y se escala respecto del de antes de recargar, girando
	// alrededor del eje de la vista por el guión (la mira delantera no se mueve). Sin esto la recarga vacía de la Kastov rolaba
	// 14° -> 1° a 130°/s y la normal arrancaba con 2,5° en un solo frame (medido con [RELADS], cg_testCamLog 1).
	auto ApplyReloadRoll = [&](const FVector& FrontCam)
	{
		const float W = FMath::SmoothStep(0.f, 1.f, ReloadADSDepthWeight) * FMath::SmoothStep(0.5f, 1.f, ADSAlpha);
		const USkeletalMeshComponent* WC = FindViewmodelBoneComponent(TEXT("tag_weapon"));
		if (!WC) { bReloadRollActive = false; return; }
		const FQuat ArmsWorldInv = FirstPersonArmsMesh->GetComponentQuat().Inverse();
		const float Raw = (InOutArmsRel.GetRotation() * (ArmsWorldInv * WC->GetSocketQuaternion(TEXT("tag_weapon")))).Rotator().Roll;
		const float Smooth = FMath::Max(FeelOv(CVarReloadADSRollSmooth, CurrentFeel.ReloadADSRollSmooth), 0.f);
		const float Scale = FMath::Clamp(FeelOv(CVarReloadADSRollScale, CurrentFeel.ReloadADSRollScale), 0.f, 1.f);
		if (W <= 0.f)
		{
			// Fuera de la recarga el filtro sigue al roll del arma: al arrancar parte del de este momento (sin salto).
			bReloadRollActive = false;
			ReloadRollBase = ReloadRollFilt = Raw;
			ReloadRollVel = 0.f;
			return;
		}
		bReloadRollActive = true;
		if (Smooth > KINDA_SMALL_NUMBER)
		{
			const float Omega = 2.f / Smooth;
			const float Dt = FMath::Min(DeltaTime, 0.05f);
			const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.004f), 1, 16);
			for (int32 i = 0; i < N; ++i)
			{
				ReloadRollVel += (FMath::FindDeltaAngleDegrees(ReloadRollFilt, Raw) * Omega * Omega - ReloadRollVel * 2.f * Omega) * (Dt / N);
				ReloadRollFilt += ReloadRollVel * (Dt / N);
			}
		}
		else
		{
			ReloadRollFilt = Raw;
		}
		const float Desired = ReloadRollBase + FMath::FindDeltaAngleDegrees(ReloadRollBase, ReloadRollFilt) * Scale;
		const float Delta = FMath::FindDeltaAngleDegrees(Raw, Desired) * W;
		if (FMath::Abs(Delta) < 1e-3f) return;
		const FQuat Q = FRotator(0.f, 0.f, Delta).Quaternion();
		InOutArmsRel.SetLocation(FrontCam + Q.RotateVector(InOutArmsRel.GetLocation() - FrontCam));
		InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
	};
	const USkeletalMeshComponent* FrontComp = FindViewmodelBoneComponent(FrontBone);
	const USkeletalMeshComponent* RearComp = FindViewmodelBoneComponent(RearBone);
	// La referencia se conserva entre un ADS y otro (es del arma, no del momento): si se tomara al
	// entrar a ADS caminando de costado quedaría la del arma desfasada y la mira no se alinearía hasta
	// quedarse quieto (bug reportado). Solo se descarta al cambiar de arma.
	if (ADSSightRefWeapon.Get() != CurrentWeapon)
	{
		bADSSightRefValid = false;
		ADSSightRefWeapon = CurrentWeapon;
		ADSSightRefKey = (CurrentWeapon && CurrentWeapon->GetReceiverData()) ? CurrentWeapon->GetReceiverData()->GetName() : FString();
		FString Saved;
		if (!ADSSightRefKey.IsEmpty() && GConfig->GetString(TEXT("Keeper.ADSSightRef"), *ADSSightRefKey, Saved, GGameIni))
		{
			FString A, B;
			if (Saved.Split(TEXT(" "), &A, &B))
			{
				ADSSightRefDir = ADSSightRefSaved = FVector2D(FCString::Atof(*A), FCString::Atof(*B));
				bADSSightRefValid = true;
			}
		}
	}
	if (!FrontComp || !RearComp || ADSAlpha < 0.5f)
	{
		bReloadRollActive = false;
		return;
	}

	// Huesos en espacio de los brazos -> espacio de la cámara con la transform que se va a aplicar.
	const FTransform& ArmsWorld = FirstPersonArmsMesh->GetComponentTransform();
	const FVector FrontCam = InOutArmsRel.TransformPosition(ArmsWorld.InverseTransformPosition(FrontComp->GetSocketLocation(FrontBone)));
	const FVector RearCam = InOutArmsRel.TransformPosition(ArmsWorld.InverseTransformPosition(RearComp->GetSocketLocation(RearBone)));
	if (FrontCam.X < 1.f || RearCam.X < 0.5f)
	{
		return;
	}
	// Lo que importa es cómo se ven desde el ojo: ángulo de cada mira en pantalla (yaw, pitch).
	auto ScreenAngles = [](const FVector& P) { return FVector2D(FMath::Atan2(P.Y, P.X), FMath::Atan2(P.Z, P.X)); };
	const FVector2D Dir = ScreenAngles(FrontCam) - ScreenAngles(RearCam);

	// Referencia: la dirección con el arma en ADS completo, quieto y sin disparar.
	const UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	const bool bSteady = !bAlignRearToFront && ADSAlpha > 0.98f && GetVelocity().Size2D() < 10.f && !(AnimInst && AnimInst->IsFireAnimationActive())
		&& ReloadADSDepthWeight <= 0.f; // la recarga inclina el arma: con esa pose de referencia el cajón tapaba la mira
	// Sin referencia todavía (primer ADS en movimiento): se toma con el ADS completo, nunca a mitad de la transición.
	if (bSteady)
	{
		ADSSightRefDir = bADSSightRefValid ? FMath::Lerp(ADSSightRefDir, Dir, FMath::Min(DeltaTime * 10.f, 1.f)) : Dir;
		bADSSightRefValid = true;
		// Se guarda por arma en Game.ini para que el primer ADS de la próxima partida ya la tenga.
		if (!ADSSightRefKey.IsEmpty() && FVector2D::Distance(ADSSightRefDir, ADSSightRefSaved) > 0.0002f)
		{
			ADSSightRefSaved = ADSSightRefDir;
			GConfig->SetString(TEXT("Keeper.ADSSightRef"), *ADSSightRefKey, *FString::Printf(TEXT("%.6f %.6f"), ADSSightRefDir.X, ADSSightRefDir.Y), GGameIni);
			GConfig->Flush(false, GGameIni);
		}
	}
	else if (!bADSSightRefValid && ADSAlpha > 0.98f)
	{
		// Primer ADS en movimiento y sin referencia guardada (ni en Game.ini): aproximada, hasta quedarse quieto.
		ADSSightRefDir = Dir;
		bADSSightRefValid = true;
	}
	if (bAlignRearToFront)
	{
		// En reposo alza y poste alineados. Caminando, en MW el aro queda ~11 px más arriba que el poste.
		const float VFov = !FirstPersonCamera ? 60.f : (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f)
			? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
		const float RisePx = FeelOv(CVarAdsRearRiseMove, CurrentFeel.ADSRearRiseMovePx) * FMath::SmoothStep(0.f, 1.f, ADSMoveGapWeight);
		ADSSightRefDir = FVector2D(0.f, -RisePx * FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f)) / 960.f);
		bADSSightRefValid = true;
	}
	if (FMath::IsNearlyZero(Strength, 1e-4f) || !bADSSightRefValid)
	{
		ApplyReloadRoll(FrontCam);
		ApplyTurnGap(FrontCam);
		return;
	}

	// Dónde tendría que estar el alza para verse en la misma relación con el guión que en reposo, y el
	// giro (alrededor del guión) que la lleva ahí.
	const FVector2D Err = Dir - ADSSightRefDir;
	const FVector RearTarget = RearCam + FVector(0.f, Err.X * RearCam.X, Err.Y * RearCam.X);
	const FQuat Full = FQuat::FindBetweenNormals((RearCam - FrontCam).GetSafeNormal(), (RearTarget - FrontCam).GetSafeNormal());
	// Strength negativa = agranda el desfase que ya trae el paso (Kastov: -0,5 = x1,5).
	const FQuat Q(Full.GetRotationAxis(), Full.GetAngle() * Strength);
	// Giro alrededor del guión: la mira delantera queda donde estaba y la trasera vuelve a alinearse.
	InOutArmsRel.SetLocation(FrontCam + Q.RotateVector(InOutArmsRel.GetLocation() - FrontCam));
	InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
	ApplyReloadRoll(FrontCam);
	ApplyTurnGap(FrontCam);
}

void AMW19Character::DrawAimAlignmentDebug() const
{
	if (!bShowAimAlignmentDebug || !GetWorld()) return;
	if (!CurrentWeapon || !FirstPersonArmsMesh) return;
	if (!FirstPersonArmsMesh->DoesSocketExist(CameraSyncBoneName)) return;

	// Punto A: tag_weapon_focus del arma (la mira) — mismo hueso que ya usás para el eje de
	// puntería (GetAimFocusTransform).
	const FVector WeaponFocusLocation = CurrentWeapon->GetAimFocusTransform().GetLocation();

	// Punto B: tag_sync de los brazos — el punto de referencia donde tendría que caer la
	// mira para que la puntería quede centrada en cámara.
	const FVector SyncLocation = FirstPersonArmsMesh->GetSocketLocation(CameraSyncBoneName);

	const float Distance = FVector::Dist(WeaponFocusLocation, SyncLocation);

	// Esfera roja = mira del arma (tag_weapon_focus). Esfera verde = referencia de brazos
	// (tag_sync). Línea amarilla entre ambas — cuando la pose de ADS Idle esté bien calibrada,
	// las dos esferas se van a superponer casi por completo (distancia ~0).
	DrawDebugSphere(GetWorld(), WeaponFocusLocation, 0.5f, 12, FColor::Red, false, -1.f, 0, 0.15f);
	DrawDebugSphere(GetWorld(), SyncLocation, 0.5f, 12, FColor::Green, false, -1.f, 0, 0.15f);
	DrawDebugLine(GetWorld(), WeaponFocusLocation, SyncLocation, FColor::Yellow, false, -1.f, 0, 0.1f);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9100, 0.f, FColor::White,
			FString::Printf(TEXT("[AIM ALIGN] tag_weapon_focus <-> tag_sync: %.2f uu (rojo=arma, verde=brazos)"), Distance));
	}
}

static TAutoConsoleVariable<float> CVarSwaySpringFreq(TEXT("cg_swaySpringFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte del atraso del arma al girar."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSwaySpringDamping(TEXT("cg_swaySpringDamping"), -1.f, TEXT("Amortiguación del atraso del arma al girar (1 = sin rebote; menos = más overshoot)."), ECVF_Default);

void AMW19Character::UpdateWeaponSway(float DeltaTime)
{
	if (!FirstPersonArmsMesh)
	{
		LastRawLookInput = FVector2D::ZeroVector; // se acumula en Input_Look: sin brazos no se consume
		LookDegThisFrame = FVector2D::ZeroVector;
		return;
	}

	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;

	// Target proporcional al input crudo de ESTE frame — invertido (el arma "se queda atrás"
	// al girar, en vez de seguir 1:1 a la cámara). Si no hubo input nuevo desde el último
	// Tick, LastRawLookInput ya está en cero (lo resetea el propio Tick anterior), así que el
	// target naturalmente es (0,0) y el InterpTo de abajo hace que vuelva sola a su lugar.
	// En ADS el sway de giro baja a bg_weaponmotion_cinematicmotion_viewmodel_spring_ads_weight (0.1 en MW).
	const float SpringWeight = FMath::Lerp(1.f, MW19WeaponMotion::GetSpringADSWeight(), ADSAlpha);
	// El input crudo es el delta del mouse de ESTE cuadro: a más FPS, más chico (a 144 FPS el sway era 2,4 veces menor que a
	// 60). Se lleva a su equivalente a 60 FPS, así las fuerzas del BP valen lo mismo a cualquier tasa de cuadros.
	const FVector2D RawLook60 = LastRawLookInput * ((1.f / 60.f) / FMath::Max(DeltaTime, 1e-3f));
	const FVector2D TargetSway = FVector2D(
		FMath::Clamp(-RawLook60.X * SwayYawStrength, -MaxSwayAngle, MaxSwayAngle),
		FMath::Clamp(-RawLook60.Y * SwayPitchStrength, -MaxSwayAngle, MaxSwayAngle)) * SpringWeight * (1.f - 0.5f * InspectProcWeight); // inspect: sway de giro a la mitad
	// Resorte con algo de rebote (no InterpTo): el arma se atrasa al girar y al frenar se pasa un poco y vuelve
	// (overshoot), como una masa colgada del hombro. cg_swaySpringDamping 1 = sin rebote.
	const float SwayW = 2.f * PI * FMath::Max(FeelOv(CVarSwaySpringFreq, CurrentFeel.SwayFreqHz), 0.1f);
	const float SwayZ = FMath::Clamp(FeelOv(CVarSwaySpringDamping, CurrentFeel.SwayDamping), 0.05f, 2.f);
	auto SwayStep = [&](auto& X, auto& V, const auto& Target)
	{
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		const float Hs = Dts / N;
		for (int32 i = 0; i < N; ++i) { V += ((Target - X) * (SwayW * SwayW) - V * (2.f * SwayZ * SwayW)) * Hs; X += V * Hs; }
	};
	SwayStep(CurrentSwayOffset, SwayVel, TargetSway);

	// ---- Roll (inclinación) ----
	// Solo Jog (intensidad completa) o Idle (reducida) — nunca ADS, Sprint ni Super Sprint.
	// Sprint y Super Sprint comparten el mismo EMW19MovementState::Sprinting, así que un solo
	// chequeo cubre los dos.
	float RollMultiplier = 0.f;
	const UMW19MovementComponent* Move = GetMW19Movement();
	const bool bIsSprintingOrSuper = Move && Move->GetMovementState() == EMW19MovementState::Sprinting;

	if (ADSAlpha <= 0.01f && !bIsSprintingOrSuper)
	{
		const float Speed = GetVelocity().Size2D();
		const bool bIsWalkingOrJogging = Speed > 10.f; // umbral chico, solo para distinguir de "parado del todo"
		RollMultiplier = bIsWalkingOrJogging ? 1.f : IdleRollMultiplier;
	}

	const float TargetRoll = FMath::Clamp(RawLook60.X * SwayRollStrength, -MaxSwayRollAngle, MaxSwayRollAngle) * RollMultiplier;
	SwayStep(CurrentSwayRoll, SwayRollVel, TargetRoll);

	// ---- Contra-sway de giro en cadera, desde la culata (video keeper_video 13-19 s) ----
	// Por velocidad de giro del mouse en °/s (no por delta del cuadro): la boca se queda atrás y vuelve con un resorte propio,
	// más lento que el del atraso del brazo. Se aplica en ApplyGunPlay junto al yaw de la culata (solo cadera).
	{
		const MW19WeaponMotion::FHipMotionTuning HM = MW19WeaponMotion::GetHipMotionTuning();
		const FVector2D Rate = LookDegThisFrame / FMath::Max(DeltaTime, 1e-3f);
		const FVector2D TurnTarget = FVector2D(
			FMath::Clamp(-Rate.X / 100.f * HM.TurnStockYawPer100, -HM.TurnSwayMaxDeg, HM.TurnSwayMaxDeg),
			FMath::Clamp(-Rate.Y / 100.f * HM.TurnStockPitchPer100, -HM.TurnSwayMaxDeg, HM.TurnSwayMaxDeg)) * (1.f - 0.5f * InspectProcWeight);
		const float WT = 2.f * PI * HM.TurnSwayHz;
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		for (int32 i = 0; i < N; ++i)
		{
			TurnStockSwayVel += ((TurnTarget - TurnStockSway) * (WT * WT) - TurnStockSwayVel * (2.f * HM.TurnSwayDamping * WT)) * (Dts / N);
			TurnStockSway += TurnStockSwayVel * (Dts / N);
		}
	}
	LookDegThisFrame = FVector2D::ZeroVector;

	// Consumido — si Input_Look no vuelve a llamarse antes del próximo Tick (mouse quieto),
	// el target del próximo frame ya va a ser cero.
	LastRawLookInput = FVector2D::ZeroVector;

	// ---- Yaw/Pitch: pivote externo (blendea hacia la boca del cañón en ADS) ----
	// cg_swayScale: escala la salida (el resorte sigue con su estado; así cambiar el valor en juego no da saltos de velocidad).
	const float SwayScale = MW19WeaponMotion::GetSwayScale();
	const FRotator SwayRotation(CurrentSwayOffset.Y * SwayScale, CurrentSwayOffset.X * SwayScale, 0.f);
	const FQuat SwayQuat(SwayRotation);

	const FVector PivotLocalOffset = FMath::Lerp(FVector::ZeroVector, ADSSwayPivotOffset, ADSAlpha);
	const FVector PivotLocation = ArmsBaseRelativeTransform.GetLocation()
		+ ArmsBaseRelativeTransform.GetRotation().RotateVector(PivotLocalOffset);

	const FVector NewLocation = PivotLocation
		+ SwayQuat.RotateVector(ArmsBaseRelativeTransform.GetLocation() - PivotLocation);

	// El Roll NO pasa por la matemática de pivote — se aplica directo como rotación propia
	// del mesh, encima de todo lo demás (yaw/pitch del sway + rotación base).
	const FQuat RollQuat(FRotator(0.f, 0.f, CurrentSwayRoll * SwayScale));
	const FQuat NewRotation = RollQuat * SwayQuat * ArmsBaseRelativeTransform.GetRotation();

	FirstPersonArmsMesh->SetRelativeLocation(NewLocation);
	FirstPersonArmsMesh->SetRelativeRotation(NewRotation);

	// Le pasamos la rotación de sway a la AnimInstance para que el AnimGraph pueda
	// contra-rotar la muñeca (con su propio multiplicador de rigidez, ver
	// GetWristCounterRotation en MW19WeaponAnimInstance) — así la muñeca queda más rígida
	// mientras el resto del brazo sigue el sway completo.
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		AnimInst->SetSwayRotation(FRotator(CurrentSwayOffset.Y, CurrentSwayOffset.X, CurrentSwayRoll) * SwayScale);
	}
}

void AMW19Character::EquipWeapon(UWeaponReceiverDataAsset* ReceiverData)
{
	// En red el inventario lo decide el servidor: en un cliente el arma llega replicada (OnRep_WeaponInventory).
	if (!ReceiverData || !HasAuthority())
	{
		return;
	}
	// En una partida la primaria que da el Blueprint se cambia por la elegida (llega acá una sola vez, al aparecer).
	if (SpawnLoadout.IsSet() && !WeaponSlots.IsValidIndex(0))
	{
		GiveWeaponWithParts(SpawnLoadout.Primary, SpawnLoadout.PrimaryParts, 0);
		return;
	}
	GiveWeapon(ReceiverData, -1, -1, -1);
}

void AMW19Character::SpawnViewmodelWeapon(UWeaponReceiverDataAsset* ReceiverData, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, bool bPlayRaise)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_SpawnViewmodelWeapon);
	if (!ReceiverData)
	{
		return;
	}

	if (CurrentWeapon)
	{
		CurrentWeapon->Destroy();
		CurrentWeapon = nullptr;
	}

	// Owner/Instigator = este personaje: sin dueño, las flags de visibilidad por dueño
	// (OnlyOwnerSee/OwnerNoSee) no aplican al arma, y queda desacoplada del jugador local.
	FActorSpawnParameters WeaponSpawnParams;
	WeaponSpawnParams.Owner = this;
	WeaponSpawnParams.Instigator = this;
	CurrentWeapon = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform::Identity, WeaponSpawnParams);
	if (!CurrentWeapon)
	{
		return;
	}

	CurrentWeapon->SetPartOverrides(Parts);
	CurrentWeapon->InitializeWeapon(ReceiverData);
	// Banco de alias de IW: precarga sus wav al equipar (el primer uso de cada uno llegaba tarde a su tick agendado).
	if (IWWeaponAudio && ReceiverData->IWSoundBank && IsLocalHuman())
	{
		IWWeaponAudio->PrimeBank(ReceiverData->IWSoundBank);
	}
	// Viewmodel: solo lo ve el dueño (en red los demás ven el arma en las manos del cuerpo).
	CurrentWeapon->SetOwnerVisibility(true, false);

	// El arma se attachea a los BRAZOS (no al cuerpo completo) — son los brazos los que
	// siguen la cámara 1:1, así que el arma tiene que colgar de ahí.
	CurrentWeapon->AttachToHandSocket(FirstPersonArmsMesh, WeaponHandSocketName);

	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		AnimInst->SetAnimSet(ReceiverData->ArmsAnimSet);
		AnimInst->SetMeleeWeapon(ReceiverData->IsMelee());

		// Si estamos cayendo (spawn en el aire, o mitad de un salto), no reproducimos el Raise
		// todavía — se ve raro levantar el arma en el aire, y además así queda apuntar/disparar
		// disponible de entrada. Queda pendiente hasta tocar el suelo (ver Landed()).
		const bool bIsFalling = GetCharacterMovement() && GetCharacterMovement()->MovementMode == MOVE_Falling;
		if (!bPlayRaise)
		{
			AnimInst->ForceReadyState();
		}
		else if (bIsFalling)
		{
			AnimInst->ForceReadyState();
			bPendingRaiseOnLand = true;
		}
		else
		{
			AnimInst->PlayRaise(/*bFirstEquip=*/ !bHasEquippedWeaponBefore, /*bQuick=*/ false);
			bHasEquippedWeaponBefore = true;
		}
	}

	RefreshWeaponStats();

	// Arma nueva = cargador lleno + reserva inicial (RefreshWeaponStats ya fijó la capacidad).
	if (WeaponComponent)
	{
		WeaponComponent->ResetAmmoForNewWeapon();
	}

	ApplyViewmodelDepthScale();
}

void AMW19Character::Landed(const FHitResult& Hit)
{
	// Capturamos la velocidad de caída ANTES de Super::Landed() — una vez que el motor procesa
	// el aterrizaje, la componente vertical de la velocidad ya puede estar modificada/en cero.
	const float FallSpeed = FMath::Abs(GetVelocity().Z);

	Super::Landed(Hit);
	ApplyFallDamage(FallSpeed);

	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		Move->NotifyLanded(FallSpeed);
	}

	if (bPendingRaiseOnLand)
	{
		bPendingRaiseOnLand = false;
		if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
		{
			AnimInst->PlayRaise(/*bFirstEquip=*/ !bHasEquippedWeaponBefore, /*bQuick=*/ false);
		}
		bHasEquippedWeaponBefore = true;
	}
}

void AMW19Character::RefreshWeaponStats()
{
	if (!CurrentWeapon)
	{
		return;
	}

	const FWeaponAggregatedStats& Stats = CurrentWeapon->GetAggregatedStats();

	if (WeaponComponent)
	{
		WeaponComponent->ApplyStatModifiers(Stats);
	}

	const FWeaponBaseStats& Full = Stats.Full;

	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		Move->SetWeaponSpeedMultiplier(Stats.MovementSpeedMultiplier);
		Move->SetWeaponMobility(Full.Mobility.MoveSpeed, Full.Mobility.CrouchSpeed,
			Full.Mobility.SprintSpeed, Full.Mobility.ADSMoveSpeed,
			Full.Mobility.SuperSprintSpeed, Full.Mobility.SuperSprintDurationSec);
		Move->SetWeaponDirectionalSpeed(Full.Mobility.StrafeSpeedMultiplier, Full.Mobility.BackSpeedMultiplier,
			Full.Mobility.ADSStrafeSpeedMultiplier, Full.Mobility.ADSBackSpeedMultiplier);
	}

	// Tiempo de ADS del arma (ya multiplicado por las piezas en RecalculateStats).
	const float ADSTime = Full.Handling.ADSTimeMs / 1000.f;
	const float ADSInAirTime = Full.Handling.ADSInAirTimeMs / 1000.f;
	const float ADSOutTime = Full.Handling.ADSOutTimeMs / 1000.f;
	if (FirstPersonCamera)
	{
		FirstPersonCamera->SetWeaponADSTimes(ADSTime, ADSInAirTime, ADSOutTime);
		const UWeaponReceiverDataAsset* Receiver = CurrentWeapon->GetReceiverData();
		const float FovOverride = CVarAdsViewmodelFovOverride.GetValueOnGameThread();
		FirstPersonCamera->SetWeaponADSViewmodelFOV(FovOverride > 0.f ? FovOverride : (Receiver ? Receiver->ADSViewmodelFOV : 0.f));
		FirstPersonCamera->SetWeaponADSZoomFOV(Receiver ? Receiver->ADSZoomFOV : 0.f);
		FirstPersonCamera->SetWeaponHipViewmodelFOV(Receiver ? Receiver->HipViewmodelFOV : 0.f);
	}
	// Precarga de todas las variaciones de las capas de disparo y reflexiones: sin esto, la primera vez que sonaba cada
	// variación el estampido llegaba >100 ms tarde (streaming de audio). Recorre las listas por reflexión, así cualquier
	// capa nueva queda incluida. Medido con Scripts/video/audio_compare.ps1 (tiros sueltos en semiautomático).
	if (const UWeaponReceiverDataAsset* SndReceiver = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr)
	{
		auto PrimeStruct = [this](const UScriptStruct* Struct, const void* Data)
		{
			for (TFieldIterator<FArrayProperty> It(Struct); It; ++It)
			{
				const FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(It->Inner);
				if (!Inner || !Inner->PropertyClass->IsChildOf(USoundBase::StaticClass())) continue;
				FScriptArrayHelper Arr(*It, It->ContainerPtrToValuePtr<void>(Data));
				for (int32 i = 0; i < Arr.Num(); ++i)
				{
					// Una vez cada uno: quedan en memoria, y con 12 jugadores repetirlo en cada aparición costaba 4 ms.
					static TSet<TObjectKey<USoundBase>> Primed;
					USoundBase* Snd = Cast<USoundBase>(Inner->GetObjectPropertyValue(Arr.GetRawPtr(i)));
					bool bAlready = false;
					if (Snd) Primed.Add(Snd, &bAlready);
					if (Snd && !bAlready) UGameplayStatics::PrimeSound(Snd);
				}
			}
		};
		PrimeStruct(FMW19WeaponFireSounds::StaticStruct(), &SndReceiver->FireSounds);
		PrimeStruct(FMW19WeaponReflections::StaticStruct(), &SndReceiver->Reflections);
	}
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		AnimInst->SetADSTargetDuration(ADSTime);
	}
}

void AMW19Character::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
		{
			EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AMW19Character::Input_Move);
			// Al soltar todo no hay más Triggered: sin esto el "adelante" quedaba en 1 y el sprint seguía estando quieto.
			EIC->BindAction(MoveAction, ETriggerEvent::Completed, this, &AMW19Character::Input_MoveReleased);
			EIC->BindAction(MoveAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_MoveReleased);
		}
		if (LookAction) EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &AMW19Character::Input_Look);

		if (SprintAction)
		{
			EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &AMW19Character::Input_SprintPressed);
		}

		if (SlideAction) EIC->BindAction(SlideAction, ETriggerEvent::Started, this, &AMW19Character::Input_SlideOrCrouch);
		if (ProneAction) EIC->BindAction(ProneAction, ETriggerEvent::Started, this, &AMW19Character::Input_Prone);
		if (JumpMantleAction) EIC->BindAction(JumpMantleAction, ETriggerEvent::Started, this, &AMW19Character::Input_JumpOrMantle);

		if (AimAction)
		{
			EIC->BindAction(AimAction, ETriggerEvent::Started, this, &AMW19Character::Input_AimStart);
			EIC->BindAction(AimAction, ETriggerEvent::Completed, this, &AMW19Character::Input_AimStop);
			EIC->BindAction(AimAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_AimStop);
		}

		if (FireAction)
		{
			EIC->BindAction(FireAction, ETriggerEvent::Started, this, &AMW19Character::Input_FireStarted);
			EIC->BindAction(FireAction, ETriggerEvent::Triggered, this, &AMW19Character::Input_Fire);
			EIC->BindAction(FireAction, ETriggerEvent::Completed, this, &AMW19Character::Input_FireReleased);
			EIC->BindAction(FireAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_FireReleased);
		}

		if (ReloadAction) EIC->BindAction(ReloadAction, ETriggerEvent::Started, this, &AMW19Character::Input_Reload);
		if (InspectAction) EIC->BindAction(InspectAction, ETriggerEvent::Started, this, &AMW19Character::Input_Inspect);
		if (!FireModeAction) FireModeAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/_main/inputs/IA_FireMode.IA_FireMode"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (FireModeAction) EIC->BindAction(FireModeAction, ETriggerEvent::Started, this, &AMW19Character::Input_ToggleFireMode);

		// Inventario: F mantener = recoger arma del piso; rueda / Y = cambiar de arma; 1 y 2 = primaria / secundaria.
		EnsureInventoryInput();
		AddInventoryMappingContext(this, InventoryMappingContext);
		EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &AMW19Character::Input_InteractStarted);
		EIC->BindAction(InteractAction, ETriggerEvent::Completed, this, &AMW19Character::Input_InteractReleased);
		EIC->BindAction(InteractAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_InteractReleased);
		EIC->BindAction(SwitchWeaponAction, ETriggerEvent::Started, this, &AMW19Character::Input_SwitchWeapon);
		EIC->BindAction(WeaponSlot1Action, ETriggerEvent::Started, this, &AMW19Character::Input_WeaponSlot1);
		EIC->BindAction(WeaponSlot2Action, ETriggerEvent::Started, this, &AMW19Character::Input_WeaponSlot2);
		EIC->BindAction(WeaponSlot3Action, ETriggerEvent::Started, this, &AMW19Character::Input_WeaponSlot3);
		EIC->BindAction(WeaponSlot4Action, ETriggerEvent::Started, this, &AMW19Character::Input_WeaponSlot4);
		EIC->BindAction(MeleeAction, ETriggerEvent::Started, this, &AMW19Character::Input_Melee);
		EIC->BindAction(LethalAction, ETriggerEvent::Started, this, &AMW19Character::Input_LethalPressed);
		EIC->BindAction(LethalAction, ETriggerEvent::Completed, this, &AMW19Character::Input_LethalReleased);
		EIC->BindAction(LethalAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_LethalReleased);
		EIC->BindAction(TacticalAction, ETriggerEvent::Started, this, &AMW19Character::Input_TacticalPressed);
		EIC->BindAction(TacticalAction, ETriggerEvent::Completed, this, &AMW19Character::Input_TacticalReleased);
		EIC->BindAction(TacticalAction, ETriggerEvent::Canceled, this, &AMW19Character::Input_TacticalReleased);
	}
}

void AMW19Character::Input_Move(const FInputActionValue& Value)
{
	MW19_REC(Move, Value.Get<FVector2D>())
	const FVector2D MoveInput = IsMatchFrozen() ? FVector2D::ZeroVector : Value.Get<FVector2D>();

	if (!Controller) return;

	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		// Y = componente adelante/atrás del input crudo — el MovementComponent lo usa para
		// permitir sprint solo con W / W+A / W+D (nunca de costado solo o hacia atrás).
		Move->SetForwardInputValue(MoveInput.Y);
	}

	const FRotator YawRotation(0, Controller->GetControlRotation().Yaw, 0);
	const FVector ForwardDir = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDir = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	AddMovementInput(ForwardDir, MoveInput.Y);
	AddMovementInput(RightDir, MoveInput.X);
}

void AMW19Character::Input_MoveReleased()
{
	Input_Move(FInputActionValue(FVector2D::ZeroVector)); // pasa por Input_Move para que también quede grabado
}

void AMW19Character::Input_Look(const FInputActionValue& Value)
{
	MW19_REC(Look, Value.Get<FVector2D>())
	if (IsMatchOver()) return;
	FVector2D RawLookInput = Value.Get<FVector2D>();
	float YawScale = 1.f, PitchScale = 1.f;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
PRAGMA_DISABLE_DEPRECATION_WARNINGS
		if (GetDefault<UInputSettings>()->bEnableLegacyInputScales)
		{
			YawScale = PC->InputYawScale_DEPRECATED;
			PitchScale = PC->InputPitchScale_DEPRECATED;
		}
PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}
	RawLookInput = ScaleStunLook(RawLookInput, FVector2D(YawScale, PitchScale) * LookSensitivity); // aturdido gira más lento

	// Para el sway del arma, guardamos SIEMPRE el input crudo de este frame (sin importar si
	// hay suavizado de cámara activo o no) — es intencional que el sway reaccione al
	// movimiento real del mouse, no a la versión ya suavizada de la cámara.
	// Se acumula (puede llegar más de un evento por cuadro) y lo consume UpdateWeaponSway.
	LastRawLookInput += RawLookInput;

	// Grados de giro pedidos (para el desfase de miras al girar en ADS): solo el mouse, sin el recoil de la Control Rotation.
	TurnGapLookDeg += FVector2D(RawLookInput.X * YawScale, RawLookInput.Y * PitchScale) * LookSensitivity;
	LookDegThisFrame += FVector2D(RawLookInput.X * YawScale, RawLookInput.Y * PitchScale) * LookSensitivity;

	if (LookSmoothingSpeed <= 0.f)
	{
		AddControllerYawInput(RawLookInput.X * LookSensitivity);
		AddControllerPitchInput(RawLookInput.Y * LookSensitivity);
		return;
	}

	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	SmoothedLookInput = FMath::Vector2DInterpTo(SmoothedLookInput, RawLookInput, DeltaTime, LookSmoothingSpeed);

	AddControllerYawInput(SmoothedLookInput.X * LookSensitivity);
	AddControllerPitchInput(SmoothedLookInput.Y * LookSensitivity);
}

void AMW19Character::Input_SprintPressed()
{
	MW19_REC(SprintPressed, FVector2D::ZeroVector)
	if (IsMatchFrozen()) return;
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;

	// Con el gatillo apretado no se arranca a correr (la cancelación del slide sí).
	if (bFireHeld && !IsHoldingMelee() && Move->GetMovementState() != EMW19MovementState::Sliding) return;

	const bool bWasSprinting = Move->GetMovementState() == EMW19MovementState::Sprinting;

	Move->OnSprintPressed();

	// Si esta apretada apagó el sprint (toggle off), avisamos al WeaponComponent para el
	// delay de sprint-to-fire, igual que antes hacía al soltar la tecla.
	const bool bIsSprintingNow = Move->GetMovementState() == EMW19MovementState::Sprinting;
	if (bWasSprinting && !bIsSprintingNow && WeaponComponent)
	{
		WeaponComponent->NotifySprintEnded();
	}

	// Con cg_sprintReload 0 el sprint cancela la recarga (si ya se habían pasado las balas al cargador, se conservan).
	// Con 1 (MW19) la recarga sigue mientras se esprinta.
	if (!bWasSprinting && bIsSprintingNow && WeaponComponent && WeaponComponent->IsReloading() && !UMW19WeaponComponent::AllowsSprintReload())
	{
		WeaponComponent->CancelReload();
		bPendingEmptyReload = WeaponComponent->IsMagazineEmpty(); // con el cargador vacío la recarga se retoma sola al dejar de esprintar
		if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
		{
			AnimInst->ForceReadyState();
		}
		if (CurrentWeapon)
		{
			CurrentWeapon->StopReloadMontage();
		}
	}
}

void AMW19Character::Input_SlideOrCrouch()
{
	MW19_REC(SlideOrCrouch, FVector2D::ZeroVector)
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;

	if (Move->IsProne())
	{
		// Tumbado + C (Crouch) = levantarse a AGACHADO, no de pie.
		Move->TryProne();
		return;
	}

	// MW19: si venís esprintando, el botón de crouch dispara un slide; si no, agacha normal.
	// Llamamos a Crouch()/UnCrouch() nativos — pero como los sobreescribimos en
	// MW19MovementComponent para que NO resizeen la cápsula al instante, el resize real sigue
	// pasando siempre por TickCapsuleHeight() de forma suave. Necesitamos llamarlos (no solo
	// togglear el flag a mano) porque el motor tiene su propia lógica interna que sincroniza
	// bIsCrouched con bWantsToCrouch cada frame — sin pasar por Crouch()/UnCrouch(), el motor
	// revierte el flag solo, por eso agacharse dejó de funcionar cuando lo probamos a mano.
	if (Move->GetMovementState() == EMW19MovementState::Sprinting)
	{
		Move->TrySlide();
	}
	else if (Move->CancelSlide())
	{
		// MW19: apretar agacharse otra vez en el slide lo cancela y te para (también en el tramo final de la animación de
		// salida, cg_slideExitGrace, aunque el movimiento ya haya terminado).
	}
	else if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void AMW19Character::Input_Prone()
{
	MW19_REC(Prone, FVector2D::ZeroVector)
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;

	Move->TryProne();
}

void AMW19Character::Input_JumpOrMantle()
{
	MW19_REC(JumpOrMantle, FVector2D::ZeroVector)
	if (IsMatchFrozen()) return;
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move || IsMantling()) return;

	if (Move->IsProne())
	{
		// Tumbado + Espacio = levantarse DE PIE del todo (no salta en el mismo apretón).
		Move->StandUpFromProne();
		return;
	}

	// Mantle primero (en el piso o en el aire): si hay un borde trepable adelante no se salta.
	if (!bIsCrouched && TryStartMantleFromInput())
	{
		return;
	}

	// Cancel slide con salto (video de Ghost 00-10-29): corta el slide, se para y salta conservando el impulso.
	if (Move->CancelSlide())
	{
		bSlideCancelJump = true; // CanJumpInternal deja saltar aunque la cápsula siga agachada
		Move->MarkSlideJump(); // conserva solo SlideJumpSpeedScale del impulso y frena en el aire (cg_slideJumpScale)
		Jump();
		return;
	}

	if (bIsCrouched)
	{
		// Agachado + Espacio = levantarse de pie (no salta en el mismo apretón, mismo
		// criterio que con Prone — más predecible que combinar las dos acciones a la vez).
		UnCrouch();
		return;
	}

	// Salto normal (el mantle ya se probó arriba con UMW19MantleComponent; el TryMantle viejo del movimiento no se usa).
	Jump();
}

bool AMW19Character::IsMantling() const
{
	return MantleComponent && MantleComponent->IsMantling();
}

static TAutoConsoleVariable<int32> CVarMantleLog(TEXT("cg_mantleLog"), 0,
	TEXT("1 = [MANTLE] al empezar/terminar y cada 0,1 s (tier, tiempo, posición, pesos del viewmodel)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarMantleHitchLog(TEXT("cg_mantleHitchLog"), 0,
	TEXT("1 = [MANTLEDT]: ms de la detección y el arranque al apretar salto, y el tiempo de cada cuadro en los primeros 0,3 s del mantle (tirones)."), ECVF_Default);

bool AMW19Character::TryStartMantleFromInput()
{
	if (!MantleComponent || bDead || bSwitchingWeapon || IsUsingEquipment())
	{
		return false;
	}
	FMantleDetectionResult D;
	const float PressSpeed = GetVelocity().Size2D();
	const double T0 = FPlatformTime::Seconds();
	const bool bCan = MantleComponent->CanMantle(D);
	const double T1 = FPlatformTime::Seconds();
	const bool bStarted = bCan && MantleComponent->StartMantle(D, EMW19MantleDrive::Full);
	if (CVarMantleHitchLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MANTLEDT] salto: detección %.3f ms, arranque %.3f ms (%s)"), (T1 - T0) * 1000.0, (FPlatformTime::Seconds() - T1) * 1000.0,
			bStarted ? TEXT("trepa") : TEXT("no hay borde"));
		MantleHitchLogTime = bStarted ? 0.3f : 0.f;
		UE_LOG(LogKeeper, Display, TEXT("[MANTLEDT] velocidad al apretar %.0f"), PressSpeed);
	}
	if (!bStarted)
	{
		return false;
	}
	if (CVarMantleLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s: empieza tier %d %s altura %.1f cm, de %s a %s (%.2f s) | tag_origin del clip TP %s"), *GetName(), (int32)D.SelectedTier, D.bIsVault ? TEXT("por encima") : TEXT("arriba"),
			D.ObstacleHeightCm, *GetActorLocation().ToCompactString(), *D.TargetCapsuleLocation.ToCompactString(), MantleComponent->GetMantleDuration(), *MantleComponent->ClipRootTravel.ToCompactString());
	}
	if (HasAuthority())
	{
		++MantleRep.Seq;
		MantleRep.Tier = (uint8)D.SelectedTier;
		MantleRep.bVault = D.bIsVault;
	}
	else
	{
		Server_StartMantle(D);
	}
	return true;
}

void AMW19Character::Server_StartMantle_Implementation(FMantleDetectionResult Detection)
{
	if (!MantleComponent || bDead || FVector::Dist(Detection.TargetCapsuleLocation, GetActorLocation()) > 400.f)
	{
		return;
	}
	if (!MantleComponent->StartMantle(Detection, EMW19MantleDrive::FollowClient))
	{
		return;
	}
	// Ya mismo y no en el Tick: los movimientos del cliente que vienen en el mismo paquete se procesan antes de que corra el Tick, y el
	// primero en vuelo volvía corregido (el cliente bajaba ~15 cm un cuadro al arrancar la trepada).
	MantleNetGrace = 0.3f;
	ApplyMantleNetFlags(true);
	++MantleRep.Seq;
	MantleRep.Tier = (uint8)Detection.SelectedTier;
	MantleRep.bVault = Detection.bIsVault;
	if (CVarMantleLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s (servidor): tier %d del cliente, sigue su posición"), *GetName(), (int32)Detection.SelectedTier);
	}
}

void AMW19Character::HandleMantleStartedAudio(EMW19MantleTier Tier, bool bIsVault)
{
	if (!AudioComponent) return;
	int32 AudioTier = 1;
	if (Tier == EMW19MantleTier::Medium_48) AudioTier = 2;
	else if (Tier == EMW19MantleTier::High_64 || Tier == EMW19MantleTier::Extreme_72) AudioTier = 3;
	AudioComponent->PlayMantleAudio(AudioTier);
}

void AMW19Character::HandleMantleEnded(EMW19MantleTier Tier)
{
	MantleFlyGuard = 2.f;
	if (IsLocallyControlled() && !HasAuthority())
	{
		Server_EndMantle();
	}
}

void AMW19Character::Server_EndMantle_Implementation()
{
	MantleFlyGuard = 2.f;
	MantleNetGrace = FMath::Max(MantleNetGrace, 0.3f);
	if (MantleComponent) MantleComponent->FinishFromRemote();
}

void AMW19Character::OnRep_MantleRep()
{
	// Recién creado el actor (al entrar al juego o al aparecer en relevancia) llega el valor viejo: no se reproduce. El valor
	// por defecto (Seq 0) no se replica, así que no se puede esperar a una primera réplica.
	const bool bFirst = !bMantleRepSeen && GetWorld() && GetWorld()->GetTimeSeconds() - CreationTime < 1.f;
	bMantleRepSeen = true;
	if (bFirst || MantleRep.Seq == LastMantleRepSeq || !MantleComponent || IsLocallyControlled())
	{
		LastMantleRepSeq = MantleRep.Seq;
		return;
	}
	LastMantleRepSeq = MantleRep.Seq;
	MantleComponent->StartMantleVisual((EMW19MantleTier)MantleRep.Tier, MantleRep.bVault);
	if (CVarMantleLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s (remoto): tier %d %s"), *GetName(), (int32)MantleRep.Tier, MantleRep.bVault ? TEXT("por encima") : TEXT("arriba"));
	}
}

void AMW19Character::TickMantleNet(float DeltaTime)
{
	if (MantleHitchLogTime > 0.f)
	{
		MantleHitchLogTime -= DeltaTime;
		static FVector LastHitchPos = FVector::ZeroVector;
		const FVector HP = GetActorLocation();
		UE_LOG(LogKeeper, Display, TEXT("[MANTLEDT] cuadro %.1f ms (mantle t %.3f) vel horiz %.0f vert %.0f"), DeltaTime * 1000.f, MantleComponent ? MantleComponent->GetMantleTimeElapsed() : -1.f,
			FVector::Dist2D(HP, LastHitchPos) / FMath::Max(DeltaTime, 1e-4f), (HP.Z - LastHitchPos.Z) / FMath::Max(DeltaTime, 1e-4f));
		LastHitchPos = HP;
	}
	if (MantleComponent && CVarMantleLog.GetValueOnGameThread() != 0 && IsMantling())
	{
		static float Acc = 0.f;
		if ((Acc += DeltaTime) >= 0.1f)
		{
			Acc = 0.f;
			UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s: t %.2f / %.2f pos %s modo %d"), *GetName(), MantleComponent->GetMantleTimeElapsed(), MantleComponent->GetMantleDuration(),
				*GetActorLocation().ToCompactString(), GetCharacterMovement() ? (int32)GetCharacterMovement()->MovementMode.GetValue() : -1);
		}
	}
	// Posición en el segundo después del mantle (corrección del servidor = salto en estos valores).
	{
		static TMap<const AMW19Character*, float> After;
		float& A = After.FindOrAdd(this);
		if (IsMantling()) A = 1.f;
		else if (A > 0.f)
		{
			const float Prev = A;
			A -= DeltaTime;
			if (CVarMantleLog.GetValueOnGameThread() != 0 && FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(A * 4.f))
			{
				UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s: después %.2f s pos %s modo %d"), *GetName(), 1.f - A, *GetActorLocation().ToCompactString(),
					GetCharacterMovement() ? (int32)GetCharacterMovement()->MovementMode.GetValue() : -1);
			}
		}
	}
	if (MantleFlyGuard > 0.f)
	{
		MantleFlyGuard -= DeltaTime;
		UCharacterMovementComponent* CMC = GetCharacterMovement();
		if (CMC && !IsMantling() && CMC->MovementMode == MOVE_Flying)
		{
			CMC->SetMovementMode(MOVE_Walking);
			if (CVarMantleLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[MANTLE] %s: quedó en vuelo después del mantle -> caminar"), *GetName());
		}
	}
	if (!HasAuthority() || IsLocallyControlled() || !GetCharacterMovement())
	{
		return;
	}
	MantleNetGrace = IsMantling() ? 0.3f : FMath::Max(MantleNetGrace - DeltaTime, 0.f);
	ApplyMantleNetFlags(IsMantling() || MantleNetGrace > 0.f);
}

void AMW19Character::ApplyMantleNetFlags(bool bFollowClient)
{
	UCharacterMovementComponent* CMC = GetCharacterMovement();
	if (!CMC || bFollowClient == bMantleNetFlags) return;
	bMantleNetFlags = bFollowClient;
	CMC->bIgnoreClientMovementErrorChecksAndCorrection = bFollowClient;
	CMC->bServerAcceptClientAuthoritativePosition = bFollowClient;
}

void AMW19Character::Input_AimStart()
{
	MW19_REC(AimStart, FVector2D::ZeroVector)
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-DEBUG] Input_AimStart en t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
	if (IsMatchOver()) return;
	if (IsHoldingMelee())
	{
		RequestMelee(true); // cuchillo y puños no apuntan: clic derecho = el otro ataque
		return;
	}
	bAimHeld = true;

	if (bSwitchingWeapon || Melee.bActive || IsUsingEquipment())
	{
		return;
	}
	// Con el arma recogida contra la pared se apunta igual: sale del retraído con mezcla inercial.
	if (bWeaponRetracted && (!WeaponComponent || !WeaponComponent->IsReloading() || IsReloadADSEnabled()))
	{
		ExitRetractForADS();
	}
	// Durante la recarga no se entra a ADS (salvo con recarga en ADS) — el Tick lo aplica apenas termina.
	if (WeaponComponent && WeaponComponent->IsReloading() && !IsReloadADSEnabled())
	{
		return;
	}
	CommitAimState(true);
}

void AMW19Character::Input_AimStop()
{
	MW19_REC(AimStop, FVector2D::ZeroVector)
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-DEBUG] Input_AimStop en t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
	bAimHeld = false;
	CommitAimState(false);
}

// Recarga en ADS (cg_reloadADS, en MW19WeaponAnimInstance.cpp).
bool AMW19Character::IsReloadADSEnabled() const
{
	static IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_reloadADS"));
	return CV && CV->GetInt() != 0;
}

void AMW19Character::CommitAimState(bool bNewIsAiming)
{
	if (bNewIsAiming && (IsMantling() || Melee.bActive || IsHoldingMelee() || IsUsingEquipment()))
	{
		return;
	}
	if (bNewIsAiming == bCommittedAimState)
	{
		return; // ya está en ese estado, no hay nada que hacer
	}
	bCommittedAimState = bNewIsAiming;
	if (const UWeaponReceiverDataAsset* SndData = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr)
	{
		PlayWeaponSoundLayer(bNewIsAiming ? SndData->ADSUpSounds : SndData->ADSDownSounds, 1.f);
	}

	if (FirstPersonCamera) FirstPersonCamera->SetIsAiming(bNewIsAiming);
	if (WeaponComponent) WeaponComponent->SetIsAiming(bNewIsAiming);
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		AnimInst->SetIsAiming(bNewIsAiming);
	}
	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		if (bNewIsAiming)
		{
			const bool bWasSprinting = Move->GetMovementState() == EMW19MovementState::Sprinting;
			Move->SetAimingBlocksSprint(true);
			if (bWasSprinting && WeaponComponent)
			{
				WeaponComponent->NotifySprintEnded();
			}
		}
		else
		{
			Move->SetAimingBlocksSprint(false);
		}
	}
}

void AMW19Character::Input_FireStarted()
{
	MW19_REC(FireStarted, FVector2D::ZeroVector)
	if (bDead || IsMatchFrozen()) return;
	// Nuevo apretón de gatillo: se permite otra vez reaccionar al cargador vacío.
	bEmptyTriggerHandled = false;
	ShotsThisTriggerPull = 0;
	bFireHeld = true;
	if (IsHoldingMelee()) { RequestMelee(false); return; }
	// MW19: disparar corta el sprint, y el primer tiro sale cuando el arma terminó de subir (sprint-to-fire). También borra el
	// pedido que quedaba guardado (apuntando o en un slide): si no, arrancaba a correr con el gatillo apretado.
	if (UMW19MovementComponent* Move = IsUsingEquipment() ? nullptr : GetMW19Movement())
	{
		const bool bWasSprinting = Move->GetMovementState() == EMW19MovementState::Sprinting;
		Move->StopSprint();
		if (bWasSprinting && WeaponComponent)
		{
			WeaponComponent->NotifySprintEnded();
			if (UMW19WeaponAnimInstance* Arms = GetArmsAnimInstance()) Arms->CutSprint(WeaponComponent->GetSprintToFireLeft());
		}
	}
}

bool AMW19Character::CanReactToEmptyMagazine() const
{
	if (bSwitchingWeapon || IsUsingEquipment() || !CurrentWeapon || !GetWorld() || GetWorld()->GetTimeSeconds() - LastSagShotTime < CurrentFeel.EmptyReloadDelaySec)
	{
		return false;
	}
	// El clip del último disparo no frena la recarga (en cadera queda retenido mientras vuelve el empuje) ni la pose contra
	// la pared, que es un loop y no termina nunca. Cualquier otra acción (inspect, raise...) sí.
	const UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	return !AnimInst || !AnimInst->IsActionPlaying() || AnimInst->IsFireFamilyAction() || bWeaponRetracted;
}

void AMW19Character::UpdateEmptyMagazine()
{
	if (!bPendingEmptyReload || !WeaponComponent)
	{
		return;
	}
	if (!WeaponComponent->IsMagazineEmpty() || WeaponComponent->IsReloading() || bSwitchingWeapon || !bAutoReloadOnEmptyTrigger || !WeaponComponent->CanReload())
	{
		bPendingEmptyReload = false; // ya se resolvió (recarga manual, otra arma) o no queda reserva: el arma vuelve a idle sola
		return;
	}
	// Con cg_sprintReload 0, esprintando espera (no le saca el sprint al jugador); con 1 recarga esprintando. Contra la
	// pared recarga igual (como apretando recargar).
	const UMW19MovementComponent* Move = GetMW19Movement();
	if ((Move && Move->GetMovementState() == EMW19MovementState::Sprinting && !UMW19WeaponComponent::AllowsSprintReload()) || !CanReactToEmptyMagazine())
	{
		return;
	}
	bPendingEmptyReload = false;
	bEmptyTriggerHandled = true;
	RequestReload();
}

void AMW19Character::Input_Fire()
{
	MW19_REC(Fire, FVector2D::ZeroVector)
	if (bDead || IsMatchFrozen()) return;
	if (!WeaponComponent || !bFireHeld || Melee.bActive || IsHoldingMelee() || IsUsingEquipment())
	{
		return;
	}

	UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();

	// ---- Cargador vacío: auto-recarga (o "clic" si no queda reserva), UNA vez por apretón ----
	if (WeaponComponent->IsMagazineEmpty() && !WeaponComponent->IsReloading())
	{
		if (bEmptyTriggerHandled)
		{
			return;
		}

		// Todavía no se puede (recién salió la última bala, cambio de arma...): se reintenta en el próximo cuadro, sin
		// dar por atendido el apretón.
		if (!CanReactToEmptyMagazine())
		{
			return;
		}

		bEmptyTriggerHandled = true;
		bPendingEmptyReload = false;
		if (ShotsThisTriggerPull == 0)
		{
			if (!PlayIWDryFireSound()) PlayDryFireSound(); // gatillo apretado de nuevo con el cargador vacío (el último tiro ya sonó con LastShot)
		}
		if (bAutoReloadOnEmptyTrigger && WeaponComponent->CanReload())
		{
			RequestReload();
		}
		else
		{
			OnDryFire();
		}
		return;
	}

	// Arma recogida contra la pared: no dispara. En el slide, recién a partir de cg_slideFireTime. Tiro a tiro: un
	// disparo por apretón.
	if (IsSlideFireBlocked() || IsMantling() || bWeaponRetracted || bSwitchingWeapon || !CurrentWeapon || (WeaponComponent->IsSemiAuto() && ShotsThisTriggerPull > 0))
	{
		return;
	}

	if (!WeaponComponent->CanFire())
	{
		return;
	}

	const FVector2D ShotRecoil = WeaponComponent->FireShot();
	if (UMW19WeaponAnimInstance* KickAnim = GetArmsAnimInstance()) KickAnim->SetFireKickDeg(FMath::Abs(ShotRecoil.Y));
	if (SlidePhase != 0) bSlideFired = true; // disparar saca el arma del gesto de slide a la pose de cadera
	const bool bLastRoundInMag = WeaponComponent->IsMagazineEmpty();
	bPendingEmptyReload = bLastRoundInMag;
	// Los tiros de un bot suenan en 3D, como los de cualquier otro (TickRemoteFire).
	if (IsLocalHuman() && !PlayIWFireSounds(ShotsThisTriggerPull == 0, WeaponComponent->GetAmmoInMagazine()))
	{
		PlayFireSounds(ShotsThisTriggerPull == 0, WeaponComponent->GetAmmoInMagazine());
	}
	++ShotsThisTriggerPull;
	++TPAnimState.FireCount; // disparo del cuerpo de tercera persona (se replica en UpdateTPAnimState)

	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] Disparo. Recoil=(%.2f, %.2f) Balas=%d/%d"),
		ShotRecoil.X, ShotRecoil.Y, WeaponComponent->GetAmmoInMagazine(), WeaponComponent->GetReserveAmmo());

	// El recoil visual lo muestra la animación — del arma (gun) Y de los brazos.
	if (CurrentWeapon)
	{
		CurrentWeapon->PlayFireMontage();
	}

	if (AnimInst)
	{
		AnimInst->PlayFire(bLastRoundInMag);
		// PlayRecoil() dispara la pose ADITIVA de retroceso encima de lo que se esté reproduciendo.
		AnimInst->PlayRecoil();
	}

	// El recoil REAL: la mira sube según el patrón de las curvas. El jugador lo compensa con el
	// mouse, y una parte (RecoilRecoveryFraction) vuelve sola al dejar de disparar.
	// No se aplica de golpe: se acumula y el Tick lo reparte en unos frames (kick suave).
	// Cada tiro con un ritmo de subida apenas distinto (±cg_kickSpringJitter): imperceptible por separado, pero la
	// ráfaga deja de verse mecánica.
	{
		const float J = FMath::Clamp(FeelOv(CVarKickSpringJitter, CurrentFeel.AimKickSpringJitter), 0.f, 0.5f);
		KickOmegaScale = FMath::FRandRange(1.f - J, 1.f + J);
	}
	// Todo el kick de la mira entra directo a PendingAimKick con impulso inicial proporcional a AimKickPunch,
	// garantizando el 100% del desplazamiento desde el primer disparo.
	{
		const float Spread = FeelOv(CVarKickSpread, CurrentFeel.AimKickSpread);
		const float SmoothingSec = WeaponComponent->GetWeaponRecoilStats().KickSmoothingMs / 1000.f;
		float Omega = 0.f;
		if (Spread > 0.f)
		{
			const float Interval = 60.f / FMath::Max(WeaponComponent->RoundsPerMinute, 1.f);
			const float Duration = FMath::Max(Interval * Spread * KickOmegaScale, FeelOv(CVarKickMinTime, CurrentFeel.AimKickMinTimeSec));
			Omega = 2.4f / FMath::Max(Duration, 0.01f);
		}
		else if (SmoothingSec > KINDA_SMALL_NUMBER)
		{
			Omega = (FeelOv(CVarKickSpring, CurrentFeel.AimKickSpring) * KickOmegaScale) / SmoothingSec;
		}
		const float Punch = FMath::Clamp(FeelOv(CVarKickPunch, CurrentFeel.AimKickPunch), 0.f, 1.f);
		// Impulsos de velocidad de este tiro: se toman, se deshacen y van a la cola del ataque (ReleaseKickAttacks).
		const FVector2D Aim0 = AimKickVelocity, Gun0 = GunKickVel;
		const FVector Pos0 = VmKickPosVel, Wrist0 = HipWristVel;
		const float Roll0 = VmKickRollVel;
		ON_SCOPE_EXIT
		{
			const float AttackSec = CVarKickAttackMs.GetValueOnGameThread() / 1000.f;
			const float Org = FMath::Clamp(CVarKickOrganic.GetValueOnGameThread(), 0.f, 0.2f);
			// Ruido suave por índice de tiro: tiros seguidos varían poco entre sí (orgánico), media 1.
			if (FMath::IsNearlyZero(KickOrganicSeed)) KickOrganicSeed = FMath::FRandRange(1.f, 100.f);
			const float N1 = FMath::PerlinNoise1D(KickOrganicSeed + KickOrganicShot * 0.37f);
			const float N2 = FMath::PerlinNoise1D(KickOrganicSeed * 1.7f + 31.f + KickOrganicShot * 0.29f);
			++KickOrganicShot;
			const float Amp = 1.f + Org * N1 * 2.f;
			// Golpe del cerrojo contra el tope trasero (cg_boltCycleKick): réplica chica del golpe visual de este tiro, que entra
			// cg_boltCycleDelayMs después por la misma cola de ataque. Nunca la mira (Aim): la trepada no cambia.
			const float Bolt = WeaponComponent && !WeaponComponent->IsSemiAuto() ? MW19WeaponMotion::GetBoltCycleKick() : 0.f;
			if (Bolt > 0.f)
			{
				FKickAttack B;
				B.Gun = (GunKickVel - Gun0) * Bolt; B.Pos = (VmKickPosVel - Pos0) * Bolt; B.Wrist = (HipWristVel - Wrist0) * Bolt;
				B.Roll = (VmKickRollVel - Roll0) * Bolt;
				B.Len = MW19WeaponMotion::GetBoltCycleAttackSec();
				B.T = -MW19WeaponMotion::GetBoltCycleDelaySec();
				KickAttacks.Add(B);
			}
			if (AttackSec > KINDA_SMALL_NUMBER)
			{
				FKickAttack K;
				K.Aim = (AimKickVelocity - Aim0) * Amp; K.Gun = (GunKickVel - Gun0) * Amp;
				K.Pos = (VmKickPosVel - Pos0) * Amp; K.Wrist = (HipWristVel - Wrist0) * Amp; K.Roll = (VmKickRollVel - Roll0) * Amp;
				K.Len = AttackSec * (1.f + Org * N2 * 4.f);
				AimKickVelocity = Aim0; GunKickVel = Gun0; VmKickPosVel = Pos0; HipWristVel = Wrist0; VmKickRollVel = Roll0;
				KickAttacks.Add(K);
			}
			else if (Org > 0.f)
			{
				AimKickVelocity = Aim0 + (AimKickVelocity - Aim0) * Amp; GunKickVel = Gun0 + (GunKickVel - Gun0) * Amp;
				VmKickPosVel = Pos0 + (VmKickPosVel - Pos0) * Amp; HipWristVel = Wrist0 + (HipWristVel - Wrist0) * Amp;
				VmKickRollVel = Roll0 + (VmKickRollVel - Roll0) * Amp;
			}
		};
		const FVector2D ShotJittered(
			ShotRecoil.X * FMath::FRandRange(0.92f, 1.08f),
			ShotRecoil.Y * FMath::FRandRange(0.92f, 1.08f));
		PendingAimKick += ShotJittered;
		if (Omega > KINDA_SMALL_NUMBER && Punch > 0.f)
		{
			AimKickVelocity += FVector2D(ShotJittered.X * MW19WeaponMotion::GetRecoilAxisLateralScale(), ShotJittered.Y) * (Punch * Omega);
		}
		AddGunKickImpulse(); // dentro del bloque: sus impulsos también pasan por el ataque
	}
	FireLogTime = 0.f;
	++FireLogShots;
	if (CVarFireLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[FIRELOG] SHOT %d t=%.4f recoil p=%.3f y=%.3f ammo=%d"), FireLogShots, GetWorld()->GetTimeSeconds(), ShotRecoil.Y, ShotRecoil.X, WeaponComponent->GetAmmoInMagazine());
	}

	// Encima, un cosquilleo mínimo de cámara para dar "punch" (solo visual).
	if (FirstPersonCamera)
	{
		// bg_recoil_gunkick_scale escala solo lo visual; ShotRecoil ya trae bg_recoil_viewkick_scale,
		// así que se lo quitamos para que los dos sean independientes.
		const float ViewKick = MW19WeaponMotion::GetViewKickScale();
		const float VisualScale = WeaponComponent->GetWeaponRecoilStats().VisualKickScale
			* MW19WeaponMotion::GetGunKickScale() / (ViewKick > KINDA_SMALL_NUMBER ? ViewKick : 1.f);
		FirstPersonCamera->AddRecoilShake(ShotRecoil.Y * VisualScale, ShotRecoil.X * VisualScale, ShotRecoil.Y, ShotRecoil.X);
		if (!WeaponComponent->IsSemiAuto())
		{
			FirstPersonCamera->QueueBoltKick(MW19WeaponMotion::GetBoltCycleKick(), MW19WeaponMotion::GetBoltCycleDelaySec());
		}
	}

	PerformFireTrace();
}

void AMW19Character::ApplyAimRecoil(const FVector2D& RecoilDegrees)
{
	if (RecoilDegrees.IsNearlyZero())
	{
		return;
	}

	// También a los bots: el retroceso les levanta la mira y la tienen que bajar ellos.
	AController* PC = GetController();
	if (!PC || !OwnsAmmoState())
	{
		return;
	}

	// Directo sobre la Control Rotation (no AddControllerPitchInput, que depende de la escala
	// de input legacy del proyecto). El límite de pitch lo sigue aplicando el CameraManager.
	FRotator ControlRot = PC->GetControlRotation();
	ControlRot.Pitch += RecoilDegrees.Y;
	ControlRot.Yaw += RecoilDegrees.X;
	PC->SetControlRotation(ControlRot);
}

void AMW19Character::RequestReload()
{
	if (!WeaponComponent || !WeaponComponent->CanReload() || bSwitchingWeapon || IsUsingEquipment() || IsHoldingMelee() || !TryCutMelee())
	{
		return;
	}

	// Con cg_sprintReload 0, recargar corta el sprint. Con 1 (MW19) se recarga esprintando: el sprint sigue y los brazos
	// hacen la recarga encima de la locomoción.
	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		if (Move->GetMovementState() == EMW19MovementState::Sprinting && !UMW19WeaponComponent::AllowsSprintReload())
		{
			Move->StopSprint();
			WeaponComponent->NotifySprintEnded();
		}
	}

	// Recarga en ADS (cg_reloadADS 1): se queda apuntando y los brazos usan el clip _ads. Con 0, como antes: la recarga
	// saca el ADS y el Tick vuelve a apuntar apenas termina.
	const bool bReloadADS = IsReloadADSEnabled();
	if (!bReloadADS)
	{
		CommitAimState(false);
	}

	// Tiempo de recarga del Data Asset del arma: manda sobre el largo del clip (que se acelera o
	// frena para coincidir). Sin tiempo definido, la recarga dura lo que dure la animación.
	const float WeaponReloadTime = WeaponComponent->GetWeaponReloadTime();
	float Duration = WeaponReloadTime;
	float ClipLength = 0.f;
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		const UWeaponAnimSet* AnimSet = AnimInst->GetAnimSet();
		if (AnimSet && AnimSet->Reload.IsValid())
		{
			// En vacío: clip reload_empty. El tiempo del Data Asset es el de la recarga táctica; la de
			// vacío se escala en la misma proporción que sus clips (dura más por la animación).
			const FMW19AnimTriplet EmptyTriplet = AnimInst->GetReloadEmptyTriplet();
			const bool bEmpty = WeaponComponent->IsMagazineEmpty() && EmptyTriplet.IsValid();
			auto Len = [](const FMW19AnimTriplet& T) { float L = 0.f; for (const UAnimSequence* S : { T.Base.Get(), T.PoseL.Get(), T.PoseR.Get() }) { if (S) L = FMath::Max(L, S->GetPlayLength()); } return L; };
			if (bEmpty && WeaponReloadTime > 0.f && Len(AnimSet->Reload) > KINDA_SMALL_NUMBER)
			{
				Duration = WeaponReloadTime * Len(EmptyTriplet) / Len(AnimSet->Reload);
			}
			AnimInst->PlayReload(Duration, bEmpty, bReloadADS && bCommittedAimState);
			ClipLength = AnimInst->GetActionDuration();
			if (Duration <= 0.f)
			{
				Duration = ClipLength;
			}
		}
	}

	if (WeaponComponent->StartReload(Duration) && CurrentWeapon)
	{
		const float MontageRate = (Duration > 0.f && ClipLength > 0.f) ? ClipLength / Duration : 1.f;
		CurrentWeapon->PlayReloadMontage(MontageRate);
	}
}

void AMW19Character::Input_Reload()
{
	MW19_REC(Reload, FVector2D::ZeroVector)
	RequestReload();
}

void AMW19Character::Input_Inspect()
{
	MW19_REC(Inspect, FVector2D::ZeroVector)
	if (bCommittedAimState || bSwitchingWeapon || IsUsingEquipment() || (WeaponComponent && WeaponComponent->IsReloading()) || !TryCutMelee())
	{
		return;
	}

	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		AnimInst->PlayInspect();
	}
}

float AMW19Character::GetDamageFalloffMultiplier(float Distance) const
{
	const float EffectiveRange = CurrentWeapon ? CurrentWeapon->GetAggregatedStats().EffectiveRange : 2000.f;
	if (Distance <= EffectiveRange)
	{
		return 1.f;
	}

	const float FalloffEnd = EffectiveRange * FMath::Max(DamageFalloffEndRangeMultiplier, 1.01f);
	const float Alpha = FMath::Clamp((Distance - EffectiveRange) / (FalloffEnd - EffectiveRange), 0.f, 1.f);
	return FMath::Lerp(1.f, MinDamageMultiplier, Alpha);
}

EWeaponHitZone AMW19Character::ResolveHitZone(FName BoneName) const
{
	if (BoneName.IsNone())
	{
		return EWeaponHitZone::None;
	}
	if (const EWeaponHitZone* Mapped = BoneToHitZone.Find(BoneName))
	{
		return *Mapped;
	}

	const FString Name = BoneName.ToString().ToLower();

	// Agentes de IW (j_*, j_proc_*, con _le/_ri): se compara la base sin el lado. Va antes que la heurística del Mannequin
	// porque ahí "hip" es pelvis y en IW j_hip es el muslo.
	if (Name.StartsWith(TEXT("j_")))
	{
		FString Base = Name;
		if (Base.EndsWith(TEXT("_le")) || Base.EndsWith(TEXT("_ri"))) Base.LeftChopInline(3);
		Base.RemoveFromStart(TEXT("j_proc_"));
		Base.RemoveFromStart(TEXT("j_"));
		if (Base.Contains(TEXT("head")) || Base.Contains(TEXT("helmet")) || Base.Contains(TEXT("jaw")) || Base.Contains(TEXT("eye"))
			|| Base.Contains(TEXT("brow")) || Base.Contains(TEXT("cheek")) || Base.Contains(TEXT("lip")) || Base.Contains(TEXT("nose")))
																			return EWeaponHitZone::Head;
		if (Base.StartsWith(TEXT("neck")))									return EWeaponHitZone::Neck;
		if (Base.StartsWith(TEXT("spinelower")) || Base.StartsWith(TEXT("mainroot")) || Base.StartsWith(TEXT("pelvis")))
																			return EWeaponHitZone::LowerTorso;
		if (Base.StartsWith(TEXT("spine")) || Base.StartsWith(TEXT("chest")) || Base.StartsWith(TEXT("clavicle")) || Base.StartsWith(TEXT("shield")))
																			return EWeaponHitZone::UpperTorso;
		if (Base.StartsWith(TEXT("shoulder")) || Base.StartsWith(TEXT("bicep")))	return EWeaponHitZone::UpperArms;
		if (Base.StartsWith(TEXT("elbow")) || Base.StartsWith(TEXT("wrist")) || Base.StartsWith(TEXT("forearm"))
			|| Base.StartsWith(TEXT("index")) || Base.StartsWith(TEXT("mid")) || Base.StartsWith(TEXT("ring")) || Base.StartsWith(TEXT("pinky"))
			|| Base.StartsWith(TEXT("thumb")) || Base.StartsWith(TEXT("meta")))	return EWeaponHitZone::LowerArms;
		if (Base.StartsWith(TEXT("hip")) || Base.StartsWith(TEXT("thigh")))	return EWeaponHitZone::UpperLegs;
		if (Base.StartsWith(TEXT("knee")) || Base.StartsWith(TEXT("ankle")) || Base.StartsWith(TEXT("ball")) || Base.StartsWith(TEXT("toe")))
																			return EWeaponHitZone::LowerLegs;
	}

	// Heurística por nombre (Mannequin de UE: head, neck_01, spine_01..05, pelvis, upperarm_l,
	// lowerarm_l, hand_l, thigh_l, calf_l, foot_l). El orden importa: "upperarm" antes que "arm".
	if (Name.Contains(TEXT("head")))										return EWeaponHitZone::Head;
	if (Name.Contains(TEXT("neck")))										return EWeaponHitZone::Neck;
	if (Name.Contains(TEXT("upperarm")) || Name.Contains(TEXT("clavicle")) || Name.Contains(TEXT("shoulder")))
																			return EWeaponHitZone::UpperArms;
	if (Name.Contains(TEXT("lowerarm")) || Name.Contains(TEXT("forearm")) || Name.Contains(TEXT("hand"))
		|| Name.Contains(TEXT("finger")) || Name.Contains(TEXT("thumb")) || Name.Contains(TEXT("index"))
		|| Name.Contains(TEXT("middle")) || Name.Contains(TEXT("ring")) || Name.Contains(TEXT("pinky")))
																			return EWeaponHitZone::LowerArms;
	if (Name.Contains(TEXT("thigh")))										return EWeaponHitZone::UpperLegs;
	if (Name.Contains(TEXT("calf")) || Name.Contains(TEXT("foot")) || Name.Contains(TEXT("ball")) || Name.Contains(TEXT("toe")))
																			return EWeaponHitZone::LowerLegs;
	if (Name.Contains(TEXT("pelvis")) || Name.Contains(TEXT("hip")) || Name == TEXT("spine_01") || Name == TEXT("spine_02"))
																			return EWeaponHitZone::LowerTorso;
	if (Name.Contains(TEXT("spine")) || Name.Contains(TEXT("chest")))		return EWeaponHitZone::UpperTorso;
	return EWeaponHitZone::None;
}

float AMW19Character::ComputeShotDamage(float DistanceCm, FName BoneName) const
{
	if (!CurrentWeapon)
	{
		return 25.f * GetDamageFalloffMultiplier(DistanceCm);
	}

	const FWeaponAggregatedStats& Stats = CurrentWeapon->GetAggregatedStats();
	const float BracketDamage = Stats.GetBracketDamageAtDistance(DistanceCm);
	const float BaseDamage = BracketDamage >= 0.f
		? BracketDamage
		: Stats.Damage * GetDamageFalloffMultiplier(DistanceCm); // arma sin tramos: modo antiguo

	return BaseDamage * Stats.Full.HitZoneMultipliers.Get(ResolveHitZone(BoneName));
}

FMW19Bullet AMW19Character::MakeBullet(const FVector& Start, const FVector& Dir, const FVector& Eye) const
{
	FMW19Bullet B;
	float SpeedMs = 0.f;
	if (CurrentWeapon)
	{
		const FWeaponBaseStats& Full = CurrentWeapon->GetAggregatedStats().Full;
		SpeedMs = Full.BulletVelocity;
		B.PenPowerTotal = B.PenPowerLeft = FMath::Max(Full.Penetration.PenetrationPowerCm, 0.f) * FMath::Max(CVarPenetrationScale.GetValueOnGameThread(), 0.f);
		B.PenMaxLayers = Full.Penetration.MaxPenetrationSurfaces;
		B.PenMinDamage = FMath::Clamp(Full.Penetration.MinPenetrationDamageFraction, 0.f, 1.f);
		B.PenSpreadDeg = FMath::Max(Full.Penetration.PenetrationSpreadDeg, 0.f);
	}
	B.Pos = B.StartPos = Start;
	B.StartDir = Dir;
	B.Vel = Dir * (SpeedMs > 0.f ? SpeedMs : CVarBulletDefaultSpeed.GetValueOnGameThread()) * 100.f;
	B.EyePos = Eye;
	B.bHasEye = true;
	return B;
}

void AMW19Character::PerformFireTrace()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_PerformFireTrace);
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] PerformFireTrace() llamado. FirstPersonCamera=%s WeaponComponent=%s"),
		FirstPersonCamera ? TEXT("válido") : TEXT("NULL"),
		WeaponComponent ? TEXT("válido") : TEXT("NULL"));

	if (!FirstPersonCamera || !WeaponComponent)
	{
		UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] PerformFireTrace cortado — falta cámara o WeaponComponent."));
		return;
	}

	// Cadera: desde la cámara con la Control Rotation (incluye el view kick; la sacudida cosmética de la cámara no
	// desvía la bala). ADS: desde la mira delantera con el eje del arma tal como se ve (pedido de Ghost: si no, la
	// mira hace una cosa en pantalla y el tiro va por otro lado).
	FVector TraceStart, CameraForward;
	GetFireOriginAndDirection(TraceStart, CameraForward);
	if (CVarFireLog.GetValueOnGameThread() != 0)
	{
		// Cuánto se aparta el tiro del centro de la pantalla (grados; + = derecha / arriba) y de dónde sale.
		const FVector Local = FirstPersonCamera->GetComponentTransform().InverseTransformVectorNoScale(CameraForward);
		const FVector Off = FirstPersonCamera->GetComponentTransform().InverseTransformPositionNoScale(TraceStart);
		UE_LOG(LogKeeper, Display, TEXT("[FIREDIR] ads=%.2f desvio yaw=%.3f pitch=%.3f origen cam=(%.1f, %.1f, %.1f) cm"),
			FirstPersonCamera->GetADSAlpha(), FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.X)), Off.X, Off.Y, Off.Z);
		// Dónde se ve la mira delantera respecto del centro, en px de una pantalla de 1080 de alto (para comparar con MW19).
		if (CurrentWeapon)
		{
			const FVector SC = FirstPersonCamera->GetComponentTransform().InverseTransformPositionNoScale(CurrentWeapon->GetAimFocusTransform().GetLocation());
			const float VmFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
			const float Focal = 960.f / FMath::Tan(FMath::DegreesToRadians(VmFov * 0.5f));
			if (SC.X > 1.f) UE_LOG(LogKeeper, Display, TEXT("[SIGHTPX] mira x=%.1f y=%.1f px (1080p, + = derecha / abajo) sag=%.2f°"), SC.Y / SC.X * Focal, -SC.Z / SC.X * Focal, ADSSightSag);
		}
	}
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] TraceStart=%s CameraForward=%s"), *TraceStart.ToString(), *CameraForward.ToString());

	// El spread ya viene calculado por el WeaponComponent (GetCurrentSpreadDeg, en grados —
	// crece con disparos consecutivos, distinto en hip-fire vs ADS). Lo aplicamos como un
	// desvío aleatorio DENTRO de un cono de ese ángulo alrededor de la dirección real de la
	// cámara — esto es lo único que hace que el disparo no sea perfectamente preciso, no el
	// recoil (que es un efecto visual/de cámara aparte).
	const float SpreadRad = FMath::DegreesToRadians(WeaponComponent->GetCurrentSpreadDeg());
	const FVector FireDirection = SpreadRad > KINDA_SMALL_NUMBER
		? FMath::VRandCone(CameraForward, SpreadRad)
		: CameraForward;

	// Balística real (pedido de Ghost): la bala es un proyectil con la velocidad del arma (stats BulletVelocity, m/s),
	// gravedad y tiempo de vuelo. Se simula por segmentos en StepBullets; el daño llega cuando el segmento choca.
	FMW19Bullet NewBullet = MakeBullet(TraceStart, FireDirection, FirstPersonCamera->GetComponentLocation());
	LastShotDir = FireDirection;
	// Punto de impacto previsto (mismo vuelo sin blancos que se muevan): para la trazadora y OnWeaponFired.
	FHitResult Hit;
	FVector HitLocation = TraceStart;
	const bool bPredictedHit = IsLocalHuman() && PredictBulletImpact(NewBullet, Hit, HitLocation);
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] Bala %.0f m/s, impacto previsto %s en %s"), NewBullet.Vel.Size() / 100.f, bPredictedHit ? TEXT("si") : TEXT("no"), *HitLocation.ToString());
	// Primer tramo en este mismo cuadro (sin un cuadro de demora a quemarropa).
	if (!StepBullet(NewBullet, GetWorld()->GetDeltaSeconds()))
	{
		ActiveBullets.Add(NewBullet);
	}
	if (!IsLocalHuman()) return; // un bot: lo que se ve del tiro sale de su arma de tercera persona (TickRemoteFire)

	// Punto visual de origen del "cañón" — tag_weapon_focus, el mismo hueso que ya usás para
	// la alineación de ADS. El disparo REAL salió de la cámara (arriba); esto es solo para
	// que la trazadora/fogonazo que armes en Blueprint salgan visualmente del arma en vez de
	// la cara del personaje, viajando hacia el mismo punto de impacto que ya calculamos.
	const FVector MuzzleWorldLocation = CurrentWeapon
		? CurrentWeapon->GetAimFocusTransform().GetLocation()
		: TraceStart;

	SpawnWeaponFireFX(FireDirection);

	// Trazadora (solo visual): del cañón (tag_flash) al impacto, a la velocidad de la bala del arma.
	if (CVarTracers.GetValueOnGameThread() > 0 && CurrentWeapon && GetWorld() && IsTracerRound())
	{
		// El arma se dibuja con su propio FOV: la trazadora arranca donde SE VE la boca del cañón (tag_flash pasado al FOV
		// del mundo, a 1 m del ojo), si no nace escondida detrás del arma.
		FVector Muzzle = CurrentWeapon->GetMuzzleTransform().GetLocation();
		if (FirstPersonCamera)
		{
			const FTransform CamT = FirstPersonCamera->GetComponentTransform();
			const FVector MC = CamT.InverseTransformPositionNoScale(Muzzle);
			const float WFov = FirstPersonCamera->FieldOfView;
			const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : WFov;
			const float Kf = FMath::Tan(FMath::DegreesToRadians(WFov * 0.5f)) / FMath::Max(FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f)), 1e-3f);
			if (MC.X > 1.f)
			{
				const FVector Ray = CamT.TransformVectorNoScale(FVector(1.f, MC.Y / MC.X * Kf, MC.Z / MC.X * Kf)).GetSafeNormal();
				Muzzle = CamT.GetLocation() + Ray * CVarTracerStartDepth.GetValueOnGameThread();
			}
		}
		// Sin impacto, HitLocation es solo el alcance del trazo (~0,35 s de vuelo): la trazadora sigue de largo hasta cg_tracerLife, como en MW19.
		const float SpeedMs = CurrentWeapon->GetAggregatedStats().Full.BulletVelocity;
		const FVector TracerEnd = Hit.bBlockingHit ? HitLocation : HitLocation + (HitLocation - TraceStart).GetSafeNormal() * 300000.f;
		const FVector ToHit = (TracerEnd - Muzzle).GetSafeNormal();
		FActorSpawnParameters SP; SP.Owner = this; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AMW19Tracer* T = GetWorld()->SpawnActor<AMW19Tracer>(AMW19Tracer::StaticClass(), Muzzle, ToHit.Rotation(), SP))
		{
			// Arranca un poco adelante del cañón: el arma se dibuja con otro FOV y la punta real no coincide al cm.
			T->Launch(Muzzle + ToHit * FMath::Min(CVarTracerSkip.GetValueOnGameThread(), FVector::Dist(Muzzle, TracerEnd) * 0.5f), TracerEnd, FMath::Min((SpeedMs > 0.f ? SpeedMs : 600.f) * 100.f * CVarTracerSpeedScale.GetValueOnGameThread(), FVector::Dist(Muzzle, TracerEnd) / FMath::Max(CVarTracerMinTime.GetValueOnGameThread(), 0.001f)), CVarTracerLength.GetValueOnGameThread());
			if (CVarFireLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[TRACER] de %s a %s (%.0f m/s)"), *Muzzle.ToCompactString(), *HitLocation.ToCompactString(), SpeedMs);
		}
	}
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-FIRE] Llamando OnWeaponFired(). MuzzleWorldLocation=%s"), *MuzzleWorldLocation.ToString());
	OnWeaponFired(MuzzleWorldLocation, HitLocation, Hit);
}

// ---------------- Balística ----------------
bool AMW19Character::IsTracerRound() const
{
	// MW19 (video 2026-12-26): todas las balas son trazadoras. Con cg_tracerRounds "10,20,30" vuelven a ser fijas del cargador, contando desde lleno:
	// bala N = capacidad - balas que quedan después del tiro. cg_tracers 0 las apaga; cg_tracerRounds las cambia.
	if (!WeaponComponent) return false;
	if (CVarTracerRounds.GetValueOnGameThread().TrimStartAndEnd().Equals(TEXT("all"), ESearchCase::IgnoreCase)) return true;
	const int32 ShotNumber = WeaponComponent->GetMagazineCapacity() - WeaponComponent->GetAmmoInMagazine();
	TArray<FString> Parts;
	CVarTracerRounds.GetValueOnGameThread().ParseIntoArray(Parts, TEXT(","), true);
	for (const FString& P : Parts)
	{
		if (FCString::Atoi(*P) == ShotNumber) return true;
	}
	return false;
}

void AMW19Character::OnBulletImpact(const FHitResult& Hit)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_OnBulletImpact);
	// El sonido lo pone UMW19AudioComponent (3D logarítmico, LPF por distancia y retardo por velocidad del sonido).
	MW19Effects::SpawnImpactFX(GetWorld(), Hit, (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal(), !AudioComponent);
	if (AudioComponent)
	{
		AudioComponent->PlayBulletImpactAtLocation(Hit, Hit.TraceStart);
	}
}

FVector AMW19Character::ViewmodelToVisualWorld(const FVector& WorldPos) const
{
	// El viewmodel se dibuja con su propio FOV: el punto del mundo que se VE en el mismo lugar de la pantalla, a la
	// misma profundidad (para que fogonazo, humo y casquillos salgan de donde se ve el arma).
	if (!FirstPersonCamera)
	{
		return WorldPos;
	}
	const FTransform CamT = FirstPersonCamera->GetComponentTransform();
	const FVector C = CamT.InverseTransformPositionNoScale(WorldPos);
	if (C.X <= 1.f)
	{
		return WorldPos;
	}
	const float WFov = FirstPersonCamera->FieldOfView;
	const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : WFov;
	const float K = FMath::Tan(FMath::DegreesToRadians(WFov * 0.5f)) / FMath::Max(FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f)), 1e-3f);
	return CamT.TransformPositionNoScale(FVector(C.X, C.Y * K, C.Z * K));
}

void AMW19Character::SpawnWeaponFireFX(const FVector& FireDirection)
{
	UWorld* World = GetWorld();
	if (!World || !FirstPersonCamera)
	{
		return;
	}
	const bool bADS = FirstPersonCamera->GetADSAlpha() > 0.5f;
	// Fogonazo + humo en la boca (tag_flash) tal como se ve.
	if (const USkeletalMeshComponent* FlashComp = FindViewmodelBoneComponent(TEXT("tag_flash")))
	{
		const FVector Muzzle = ViewmodelToVisualWorld(FlashComp->GetSocketLocation(TEXT("tag_flash")));
		MW19Effects::SpawnMuzzleFX(World, Muzzle, FireDirection, bADS, ShotsThisTriggerPull);
	}
	// Casquillo desde la ventana de expulsión (tag_brass): a la derecha, un poco arriba y atrás.
	if (CVarCasings.GetValueOnGameThread() != 0)
	{
		if (const USkeletalMeshComponent* BrassComp = FindViewmodelBoneComponent(TEXT("tag_brass")))
		{
			EjectCasing(ViewmodelToVisualWorld(BrassComp->GetSocketLocation(TEXT("tag_brass"))), GetControlRotation(), CurrentWeapon);
		}
	}
}

void AMW19Character::EjectCasing(const FVector& Where, const FRotator& View, AMW19WeaponActor* From)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_EjectCasing);
	const FVector R = FRotationMatrix(View).GetUnitAxis(EAxis::Y), U = FRotationMatrix(View).GetUnitAxis(EAxis::Z), Fw = View.Vector();
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMW19Casing* C = GetWorld()->SpawnActor<AMW19Casing>(AMW19Casing::StaticClass(), Where, FRotator(FMath::FRandRange(0.f, 360.f), View.Yaw + 90.f, 0.f), SP);
	if (!C) return;
	if (const UWeaponReceiverDataAsset* WData = From ? From->GetReceiverData() : nullptr) C->SetCasing(WData->CasingMesh, WData->CasingSoundPrefix, WData->CasingScale);
	const FVector V = R * FMath::FRandRange(220.f, 320.f) + U * FMath::FRandRange(120.f, 200.f) - Fw * FMath::FRandRange(0.f, 60.f) + GetVelocity();
	C->Launch(V, FVector(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(600.f, 1500.f), FMath::FRandRange(-300.f, 300.f)), this, From);
}

bool AMW19Character::TraceBulletSegment(const FVector& A, const FVector& B, FHitResult& OutHit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19Bullet), true, this);
	Params.AddIgnoredActor(this);
	if (CurrentWeapon)
	{
		Params.AddIgnoredActor(CurrentWeapon);
	}
	Params.bReturnPhysicalMaterial = true;
	return GetWorld()->LineTraceSingleByChannel(OutHit, A, B, FireTraceChannel, Params);
}

void AMW19Character::IntegrateBullet(FMW19Bullet& B, float Dt, FVector& OutNewPos) const
{
	// Gravedad del mundo (cm/s²) escalada + arrastre simple (1/s). Semi-implícito: estable con pasos de 1-5 ms.
	const FVector G(0.f, 0.f, (GetWorld() ? GetWorld()->GetGravityZ() : -980.f) * CVarBulletGravityScale.GetValueOnGameThread());
	B.Vel += G * Dt;
	B.Vel *= FMath::Exp(-FMath::Max(CVarBulletDrag.GetValueOnGameThread(), 0.f) * Dt);
	OutNewPos = B.Pos + B.Vel * Dt;
}

// Resistencia por cm de cada superficie, en "cm de yeso" (orden pedido: vidrio < yeso/madera < chapa < ladrillo < concreto < metal).
static float PenetrationResistance(EMW19Surface S)
{
	switch (S)
	{
	case EMW19Surface::Cloth:     return 0.1f;
	case EMW19Surface::Glass:     return 0.15f;
	case EMW19Surface::Grass:     return 0.2f;
	case EMW19Surface::Plaster:   return 0.9f;
	case EMW19Surface::Wood:      return 1.0f;
	case EMW19Surface::MetalThin: return 1.6f;
	case EMW19Surface::Brick:     return 2.6f;
	case EMW19Surface::Dirt:
	case EMW19Surface::Gravel:    return 3.0f;
	case EMW19Surface::Sand:      return 3.2f;
	case EMW19Surface::Concrete:  return 3.6f;
	case EMW19Surface::Metal:     return 7.0f;
	default:                      return 1000.f;
	}
}
static const TCHAR* SurfaceName(EMW19Surface S)
{
	static const TCHAR* N[] = { TEXT("concreto"), TEXT("yeso"), TEXT("ladrillo"), TEXT("tierra"), TEXT("arena"), TEXT("grava"), TEXT("pasto"), TEXT("madera"), TEXT("metal"), TEXT("chapa"), TEXT("vidrio"), TEXT("tela"), TEXT("carne") };
	return (uint8)S < UE_ARRAY_COUNT(N) ? N[(uint8)S] : TEXT("?");
}

bool AMW19Character::TryPenetrate(FMW19Bullet& B, const FHitResult& Hit)
{
	UPrimitiveComponent* Comp = Hit.GetComponent();
	AActor* Other = Hit.GetActor();
	if (!Comp || B.PenPowerLeft <= 0.f || B.PenLayers >= B.PenMaxLayers)
	{
		return false;
	}
	// Los cuerpos (jugadores, dummy: mallas esqueléticas con hueso) reciben el tiro; el terreno es macizo.
	if ((Other && Other->IsA(APawn::StaticClass())) || Comp->IsA<USkeletalMeshComponent>() || !Hit.BoneName.IsNone()
		|| Comp->GetClass()->GetName().Contains(TEXT("Landscape")))
	{
		return false;
	}
	const EMW19Surface Surf = MW19Effects::GetSurface(Hit);
	if (Surf == EMW19Surface::Flesh) return false;
	const float Res = PenetrationResistance(Surf);
	const bool bThinKind = Surf == EMW19Surface::Glass || Surf == EMW19Surface::Cloth || Surf == EMW19Surface::Grass || Surf == EMW19Surface::MetalThin;
	const FVector Dir = B.Vel.GetSafeNormal();
	const FVector Entry = Hit.ImpactPoint;
	// Lo más grueso que este poder podría atravesar en este material (y nunca más de 1,5 m).
	const float MaxDepth = FMath::Min(B.PenPowerLeft / Res, 150.f);

	// Salida: traza desde adentro-lejos hacia la entrada contra el MISMO componente (las caras traseras no se ven desde afuera).
	// La primera cara que encuentra yendo hacia atrás es la cara de salida más lejana dentro de MaxDepth; si arranca dentro de un
	// sólido convexo (más grueso que MaxDepth) devuelve un choque "arrancando adentro" y no alcanza.
	FCollisionQueryParams CP(SCENE_QUERY_STAT(MW19BulletExit), true);
	FHitResult ExitHit;
	float Thick = -1.f;
	const FVector Far = Entry + Dir * MaxDepth;
	if (Comp->LineTraceComponent(ExitHit, Far, Entry + Dir * 0.05f, CP) && !ExitHit.bStartPenetrating)
	{
		Thick = FVector::Dist(Entry, ExitHit.ImpactPoint);
		// Caras paralelas al tiro o la misma cara de entrada vista del otro lado: no es una salida.
		if (FVector::DotProduct(FVector(ExitHit.ImpactNormal), Dir) < 0.05f || Thick < 0.2f)
		{
			Thick = bThinKind ? 0.5f : -1.f;
			ExitHit.ImpactPoint = Entry + Dir * 0.5f;
			ExitHit.ImpactNormal = Dir;
		}
	}
	else if (bThinKind)
	{
		// Superficies finas modeladas como un plano (vidrio, lona, chapa, follaje): 1 cm.
		Thick = 1.f;
		ExitHit = Hit;
		ExitHit.ImpactPoint = Entry + Dir * 1.f;
		ExitHit.Location = ExitHit.ImpactPoint;
		ExitHit.ImpactNormal = Dir;
		ExitHit.Normal = Dir;
	}
	const float Cost = Thick >= 0.f ? Thick * Res : TNumericLimits<float>::Max();
	if (Thick < 0.f || Cost > B.PenPowerLeft)
	{
		if (CVarPenetrationLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[WALLBANG] frena en %s (%s) capa %d: %s, poder %.1f/%.1f"), *GetNameSafe(Other), SurfaceName(Surf), B.PenLayers + 1,
				Thick < 0.f ? *FString::Printf(TEXT("sin salida dentro de %.0f cm"), MaxDepth) : *FString::Printf(TEXT("grosor %.1f cm cuesta %.1f"), Thick, Cost),
				B.PenPowerLeft, B.PenPowerTotal);
		}
		return false;
	}

	// Pasa: daño proporcional al poder que queda (todo el poder = 100 %, nada = MinPenetrationDamageFraction).
	B.PenPowerLeft -= Cost;
	++B.PenLayers;
	const float PowerFrac = B.PenPowerTotal > 0.f ? FMath::Clamp(B.PenPowerLeft / B.PenPowerTotal, 0.f, 1.f) : 0.f;
	B.DamageScale = FMath::Lerp(B.PenMinDamage, 1.f, PowerFrac);
	const FVector ExitPoint = ExitHit.ImpactPoint;
	B.Traveled += FVector::Dist(B.Pos, Entry) + Thick;
	// Desvío al azar y algo de velocidad perdida (más caída del otro lado).
	const float Speed = B.Vel.Size() * FMath::Lerp(0.8f, 1.f, PowerFrac);
	const FVector NewDir = B.PenSpreadDeg > 0.f ? FMath::VRandCone(Dir, FMath::DegreesToRadians(B.PenSpreadDeg)) : Dir;
	B.Vel = NewDir * Speed;
	B.Pos = ExitPoint + NewDir * 0.1f;

	// Efectos y sonido de la entrada y de la salida (el audio ya pasa por la oclusión y el retardo del sonido).
	OnBulletImpact(Hit);
	FHitResult ExitFx = ExitHit;
	ExitFx.ImpactNormal = ExitHit.ImpactNormal;
	ExitFx.TraceStart = Entry;
	ExitFx.TraceEnd = ExitPoint + Dir * 10.f;
	ExitFx.bBlockingHit = true;
	if (!ExitFx.GetComponent()) ExitFx.Component = Comp;
	OnBulletImpact(ExitFx);
	if (CVarPenetrationLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[WALLBANG] atraviesa %s (%s) capa %d/%d: grosor %.1f cm x resist %.2f = %.1f, poder %.1f/%.1f, dano x%.2f, desvio %.2f grados, %.0f m/s"),
			*GetNameSafe(Other), SurfaceName(Surf), B.PenLayers, B.PenMaxLayers, Thick, Res, Cost, B.PenPowerLeft, B.PenPowerTotal, B.DamageScale,
			FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, NewDir), -1.0, 1.0))), Speed / 100.f);
	}
	return true;
}

static TAutoConsoleVariable<int32> CVarDamageDistFromEye(TEXT("cg_damageDistFromEye"), 1,
	TEXT("1 = la distancia de los tramos de daño es la recta del ojo del tirador al impacto. 0 = el recorrido de la bala desde el guion / la boca (antes)."), ECVF_Default);

bool AMW19Character::StepBullet(FMW19Bullet& B, float Dt)
{
	if (!GetWorld() || Dt <= 0.f)
	{
		return false;
	}
	// Tramos de como mucho 5 ms (a 900 m/s = 4,5 m): la curva de la caída queda bien seguida.
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.005f), 1, 32);
	const float H = Dt / N;
	for (int32 i = 0; i < N; ++i)
	{
		FVector NewPos;
		IntegrateBullet(B, H, NewPos);
		FHitResult Hit;
		if (TraceBulletSegment(B.Pos, NewPos, Hit))
		{
			B.Traveled += Hit.Distance;
			if (CVarFireLog.GetValueOnGameThread() != 0)
			{
				// Caída respecto de la línea recta del disparo, en el punto de impacto.
				const FVector Rel = Hit.ImpactPoint - B.StartPos;
				const FVector OnLine = B.StartPos + B.StartDir * FVector::DotProduct(Rel, B.StartDir);
				UE_LOG(LogKeeper, Display, TEXT("[BULLET] vuelo %.3f s, %.1f m, caida %.1f cm, %.0f m/s"), B.Age + H * 0.5f, B.Traveled / 100.f, (OnLine.Z - Hit.ImpactPoint.Z), B.Vel.Size() / 100.f);
			}
			// Distancia de los tramos de daño: en línea recta del ojo del tirador al impacto (la que ve el jugador y la de IW). El
			// recorrido de la bala arranca en el guion (en ADS ~70 cm delante del ojo) y en el borde de un tramo cambiaba el daño.
			if (TryPenetrate(B, Hit))
			{
				// Sigue del otro lado en el próximo tramo (lo que faltaba de este tramo, < 5 ms, se descarta).
				B.Age += H;
				continue;
			}
			if (B.bCosmetic)
			{
				OnBulletImpact(Hit);
				return true;
			}
			const float DmgDist = (B.bHasEye && CVarDamageDistFromEye.GetValueOnGameThread() != 0) ? (float)FVector::Dist(B.EyePos, Hit.ImpactPoint) : B.Traveled;
			ResolveBulletHit(Hit, B.Vel.GetSafeNormal(), DmgDist, B.DamageScale, B.PenLayers);
			return true;
		}
		B.Traveled += FVector::Dist(B.Pos, NewPos);
		// Crack supersónico / whiz-by si la bala pasa cerca del oyente (no suena en los primeros metros del propio disparo).
		// Con el sistema de alias de IW el tirador no oye el chasquido de su propia bala (como en MW19). En el sistema anterior
		// sigue sonando: el filtro de CheckAndPlayBulletWhizBy solo descarta el primer tramo (1,5 m) de la trayectoria.
		const UWeaponReceiverDataAsset* IWData = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
		const bool bOwnBulletIW = IsLocalHuman() && IWData && IWData->IWSoundBank && CVarIWFire.GetValueOnGameThread() != 0;
		if (AudioComponent && !bOwnBulletIW && B.Vel.SizeSquared() > FMath::Square(30000.f))
		{
			AudioComponent->CheckAndPlayBulletWhizBy(B.Pos, NewPos);
		}
		B.Pos = NewPos;
		B.Age += H;
		if (B.Traveled >= MaxFireRange || B.Age >= CVarBulletLifetime.GetValueOnGameThread())
		{
			return true;
		}
	}
	return false;
}

void AMW19Character::StepBullets(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_StepBullets);
	for (int32 i = ActiveBullets.Num() - 1; i >= 0; --i)
	{
		if (StepBullet(ActiveBullets[i], DeltaTime))
		{
			ActiveBullets.RemoveAtSwap(i);
		}
	}
}

bool AMW19Character::PredictBulletImpact(const FMW19Bullet& Start, FHitResult& OutHit, FVector& OutLocation) const
{
	// El mismo vuelo pero de una vez (pasos de 10 ms): dónde pegaría si nada se mueve.
	FMW19Bullet B = Start;
	const float H = 0.01f;
	const float Life = CVarBulletLifetime.GetValueOnGameThread();
	while (B.Age < Life && B.Traveled < MaxFireRange)
	{
		FVector NewPos;
		IntegrateBullet(B, H, NewPos);
		if (TraceBulletSegment(B.Pos, NewPos, OutHit))
		{
			OutLocation = OutHit.Location;
			return true;
		}
		B.Traveled += FVector::Dist(B.Pos, NewPos);
		B.Pos = NewPos;
		B.Age += H;
	}
	OutLocation = B.Pos;
	return false;
}

static TAutoConsoleVariable<int32> CVarDamageLog(TEXT("cg_damageLog"), 1,
	TEXT("1 = [DMG] por impacto: distancia recorrida por la bala en metros, tramo de daño, zona y daño aplicado."), ECVF_Default);

void AMW19Character::ResolveBulletHit(const FHitResult& Hit, const FVector& Dir, float DistanceCm, float DamageScale, int32 PenLayers)
{
	if (CVarFireLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[BULLET] impacto en %s a %.1f m (%s)"), *Hit.ImpactPoint.ToCompactString(), DistanceCm / 100.f,
			Hit.GetActor() ? *Hit.GetActor()->GetActorLabel() : TEXT("?"));
	}
	MW19Ragdoll::HitCorpse(Hit, Dir);
	if (const AMW19Character* Mate = Cast<AMW19Character>(Hit.GetActor()); Mate && !Mate->IsDead() && !AMW19GameState::AreEnemies(this, Mate)) return; // un compañero: la bala se queda ahí, sin daño ni sangre
	if (Hit.GetActor())
	{
		const float Damage = ComputeShotDamage(DistanceCm, Hit.BoneName) * DamageScale;
		LastDamageDistanceCm = DistanceCm;
		if (PenLayers > 0 && CVarPenetrationLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[WALLBANG] pega en %s (%s) tras %d capa(s) a %.1f m: dano %.1f (x%.2f de %.1f)"), *GetNameSafe(Hit.GetActor()),
				Hit.BoneName.IsNone() ? TEXT("sin hueso") : *Hit.BoneName.ToString(), PenLayers, DistanceCm / 100.f, Damage, DamageScale, ComputeShotDamage(DistanceCm, Hit.BoneName));
		}
		if (CVarDamageLog.GetValueOnGameThread() != 0)
		{
			// Distancia que recorrió la bala (cm de Unreal / 100 = metros reales; el mapa importado ya pasó pulgadas x 2,54) y el
			// tramo de daño en el que cae.
			FString Bracket = TEXT("sin tramos");
			if (CurrentWeapon)
			{
				const TArray<FWeaponDamageRangeBracket>& R = CurrentWeapon->GetAggregatedStats().Full.DamageRanges;
				for (int32 i = R.Num() - 1; i >= 0; --i)
				{
					if (DistanceCm / 100.f >= R[i].StartMeters || i == 0)
					{
						Bracket = FString::Printf(TEXT("tramo %d/%d (desde %.0f m%s): base %.0f"), i + 1, R.Num(), R[i].StartMeters,
							R.IsValidIndex(i + 1) ? *FString::Printf(TEXT(" hasta %.0f m"), R[i + 1].StartMeters) : TEXT(" en adelante"), R[i].Damage);
						break;
					}
				}
			}
			const EWeaponHitZone Zone = ResolveHitZone(Hit.BoneName);
			UE_LOG(LogKeeper, Display, TEXT("[DMG] %s: bala %.2f m (%.0f cm) | %s | %s (%s) x%.3f = %.2f de dano"), *GetNameSafe(Hit.GetActor()), DistanceCm / 100.f, DistanceCm,
				*Bracket, Hit.BoneName.IsNone() ? TEXT("(sin hueso)") : *Hit.BoneName.ToString(), *StaticEnum<EWeaponHitZone>()->GetNameStringByValue((int64)Zone), GetHitZoneMultiplier(Zone), Damage);
		}
		if (!Hit.BoneName.IsNone())
		{
			const EWeaponHitZone Zone = ResolveHitZone(Hit.BoneName);
			UE_LOG(LogKeeper, Display, TEXT("[HIT] %s hueso %s -> %s x%.2f = %.1f de dano a %.1f m"), *GetNameSafe(Hit.GetActor()), *Hit.BoneName.ToString(),
				*StaticEnum<EWeaponHitZone>()->GetNameStringByValue((int64)Zone), GetHitZoneMultiplier(Zone), Damage, DistanceCm / 100.f);
		}
		// La bala la simula el que dispara. Si es un cliente y pegó en algo replicado (otro jugador), el daño lo aplica el
		// servidor; lo local (dummy, objetos sueltos) se aplica acá.
		if (!HasAuthority() && Hit.GetActor()->GetIsReplicated())
		{
			Server_ApplyBulletDamage(Hit.GetActor(), Damage, Dir, Hit); // el hitmarker vuelve con Client_OnHitConfirmed
		}
		else
		{
			const float Applied = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Damage, Dir, Hit, GetController(), this, nullptr);
			NotifyHitConfirmed(ComputeHitMarker(Hit.GetActor(), Hit.BoneName, Applied), Hit.ImpactPoint);
		}
	}
	OnBulletImpact(Hit);
}

void AMW19Character::ExitRetractForADS()
{
	UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	const bool bRetractClip = AnimInst && (AnimInst->CurrentAction == EMW19WeaponAction::RetractedIn
		|| AnimInst->CurrentAction == EMW19WeaponAction::RetractedIdle || AnimInst->CurrentAction == EMW19WeaponAction::RetractedOut);
	if (!bWeaponRetracted && !(bRetractClip && AnimInst->IsActionRunningPublic()))
	{
		return;
	}
	UE_LOG(LogKeeper, Display, TEXT("[RETRACT] sale para apuntar (pared %.2f)"), WallObstructionAlpha);
	bWeaponRetracted = false;
	// El ADSUp que dispara CommitAimState reemplaza el clip de la pared con la mezcla inercial normal de cambio de acción
	// (TriggerAction). La subida desde la pose de pared (~75 cm más abajo) tarda ~0,17 s, sin cortes de pose.
}

static TAutoConsoleVariable<int32> CVarWallAvoidance(TEXT("cg_wallAvoidance"), 0,
	TEXT("1 = el arma se recoge (clips retracted) o se echa atrás al pegarse a una pared, y en ADS se acerca al ojo. 0 = apagado (2026-12-07, pedido de Ghost; el código queda para reactivarlo)."), ECVF_Default);

void AMW19Character::UpdateWallObstruction(float DeltaTime)
{
	if (!FirstPersonArmsMesh || !FirstPersonCamera || !GetWorld()) return;

	float TargetAlpha = 0.f;

	// Con clips retracted del arma la pared se detecta siempre (el empuje procedural sigue dependiendo de bEnableWallObstruction).
	const UMW19WeaponAnimInstance* RetractAnim = GetArmsAnimInstance();
	const bool bHasRetractAnim = RetractAnim && RetractAnim->HasActionClip(EMW19WeaponAction::RetractedIn);
	// cg_wallAvoidance 0: sin detección la pared queda en 0 y, si el arma estaba recogida, sale sola por el camino normal.
	if (CVarWallAvoidance.GetValueOnGameThread() != 0 && (bEnableWallObstruction || bHasRetractAnim) && WallCheckDistance > 0.f)
	{
		const FVector Start = FirstPersonCamera->GetComponentLocation();
		const FVector End = Start + FirstPersonCamera->GetForwardVector() * WallCheckDistance;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19WallObstruction), false, this);
		if (CurrentWeapon)
		{
			Params.AddIgnoredActor(CurrentWeapon);
		}

		FHitResult Hit;
		const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(WallCheckRadius), Params);

		if (bHit)
		{
			// Más cerca de la pared = más retracción (lineal, 0 en el borde de la traza).
			TargetAlpha = FMath::Clamp(1.f - (Hit.Distance / WallCheckDistance), 0.f, 1.f);
		}

		if (bShowWallObstructionDebug)
		{
			DrawDebugLine(GetWorld(), Start, bHit ? Hit.Location : End, bHit ? FColor::Red : FColor::Green, false, -1.f, 0, 0.3f);
		}
	}

	WallObstructionAlpha = FMath::FInterpTo(WallObstructionAlpha, TargetAlpha, DeltaTime, WallObstructionInterpSpeed);

	// Con los clips retracted_in/idle/out del arma, la pared se resuelve con animación (como en MW):
	// entra, se queda en idle mientras siga la pared y sale al despegarse. Sin disparo ni ADS mientras tanto.
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		if (AnimInst->HasActionClip(EMW19WeaponAction::RetractedIn))
		{
			const bool bBusy = AnimInst->IsActionRunningPublic();
			const EMW19WeaponAction Cur = AnimInst->GetCurrentAction();
			const bool bInRetractAnim = Cur == EMW19WeaponAction::RetractedIn || Cur == EMW19WeaponAction::RetractedIdle || Cur == EMW19WeaponAction::RetractedOut;
			const bool bReloading = WeaponComponent && WeaponComponent->IsReloading();
			UE_LOG(LogKeeper, VeryVerbose, TEXT("[RETRACT] pared %.2f retraida %d ocupado %d accion %d"), TargetAlpha, bWeaponRetracted, bBusy, (int32)Cur);
			// Apuntando (o con apuntar apretado) no se recoge: el ADS manda y el arma solo se acerca al ojo (ver
			// WallADSPullBackDistance en UpdateArmsADSAlignment). Antes la pared sacaba del ADS y lo bloqueaba.
			const bool bAimingNow = bCommittedAimState || bAimHeld || IsUsingEquipment();
			if (!bWeaponRetracted && !bAimingNow && TargetAlpha > RetractEnterAlpha && !bReloading && (!bBusy || bInRetractAnim))
			{
				bWeaponRetracted = true;
				UE_LOG(LogKeeper, Display, TEXT("[RETRACT] entra (pared %.2f)"), TargetAlpha);
				AnimInst->PlayAction(EMW19WeaponAction::RetractedIn);
			}
			else if (bWeaponRetracted && TargetAlpha < RetractExitAlpha)
			{
				bWeaponRetracted = false;
				UE_LOG(LogKeeper, Display, TEXT("[RETRACT] sale (pared %.2f)"), TargetAlpha);
				AnimInst->PlayAction(EMW19WeaponAction::RetractedOut);
			}
			else if (bWeaponRetracted && !bBusy)
			{
				AnimInst->PlayAction(EMW19WeaponAction::RetractedIdle);
			}
			return;
		}
	}
	// Sin clips de retraído: empuje procedural, solo desde la cadera (en ADS lo resuelve WallADSPullBackDistance sin bajar
	// ni inclinar el arma, que correría la mira).
	const float HipWall = WallObstructionAlpha * (1.f - FirstPersonCamera->GetADSAlpha());
	if (HipWall <= KINDA_SMALL_NUMBER || !bFirstPersonLive) return;

	// Se suma encima de la transform que ya dejó el sway este frame (espacio de la cámara:
	// X = adelante, Z = arriba). Retrae, baja e inclina el cañón hacia abajo.
	const FVector Offset(-WallPullBackDistance * HipWall, 0.f, -WallDropDistance * HipWall);
	const FQuat Tilt(FRotator(-WallPitchDown * HipWall, 0.f, 0.f));

	FirstPersonArmsMesh->SetRelativeLocation(FirstPersonArmsMesh->GetRelativeLocation() + Offset);
	FirstPersonArmsMesh->SetRelativeRotation(Tilt * FirstPersonArmsMesh->GetRelativeRotation().Quaternion());
}

void AMW19Character::ApplyViewmodelDepthScale()
{
	TArray<UMeshComponent*> ViewmodelComps;
	if (FirstPersonArmsMesh)
	{
		ViewmodelComps.Add(FirstPersonArmsMesh);
	}
	if (CurrentWeapon)
	{
		for (USkeletalMeshComponent* MeshComp : CurrentWeapon->GetAllMeshComponents())
		{
			ViewmodelComps.Add(MeshComp);
		}
	}
	if (EquipViewMesh)
	{
		ViewmodelComps.Add(EquipViewMesh);
	}

	for (UMeshComponent* Comp : ViewmodelComps)
	{
		if (!Comp) continue;
		// Crea MIDs donde haga falta y setea el parámetro SOLO en el viewmodel; el resto del
		// mundo que comparta el material maestro queda con el default 1.0 (sin efecto).
		Comp->SetScalarParameterValueOnMaterials(ViewmodelDepthScaleParamName, ViewmodelDepthScale);
		// La sombra de un mesh comprimido caería en el lugar equivocado.
		Comp->SetCastShadow(false);
	}
}

// ---------------- Sonidos de disparo ----------------
USoundBase* AMW19Character::PickSoundVariation(const TArray<TObjectPtr<USoundBase>>& Variations)
{
	if (Variations.Num() == 0)
	{
		return nullptr;
	}
	// Variación al azar sin repetir la última de esta lista.
	int32& Last = LastSoundVariation.FindOrAdd(&Variations, INDEX_NONE);
	int32 Index = FMath::RandRange(0, Variations.Num() - 1);
	if (Variations.Num() > 1 && Index == Last)
	{
		Index = (Index + FMath::RandRange(1, Variations.Num() - 1)) % Variations.Num();
	}
	Last = Index;
	return Variations[Index];
}

USoundConcurrency* AMW19Character::GetWeaponConcurrency(TObjectPtr<USoundConcurrency>& Slot, int32 MaxCount, float FadeSec)
{
	if (MaxCount <= 0)
	{
		return nullptr;
	}
	if (!Slot)
	{
		Slot = NewObject<USoundConcurrency>(this);
	}
	Slot->Concurrency.MaxCount = MaxCount;
	Slot->Concurrency.bLimitToOwner = true;
	Slot->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
	Slot->Concurrency.VoiceStealReleaseTime = FMath::Max(FadeSec, 0.f);
	return Slot;
}

void AMW19Character::PlayWeaponSoundLayer(const TArray<TObjectPtr<USoundBase>>& Variations, float Volume, USoundConcurrency* Concurrency, float FadeAfterSec,
	float Pitch, float ReverbSend)
{
	if (Volume <= 0.f || !IsLocalHuman()) // en 2D y por el bus del arma propia: nunca las de un bot
	{
		return;
	}
	if (USoundBase* Sound = PickSoundVariation(Variations))
	{
		if (CVarSndDebugLayers.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[SNDLAYER] t=%.4f real=%.4f %s vol %.2f pitch %.3f rvb %.2f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f,
				FPlatformTime::Seconds(), *Sound->GetName(), Volume, Pitch, ReverbSend);
		}
		// Capas cercanas del arma del jugador siempre por el bus del arma (SMX_WeaponFire, asset: la referencia se puede
		// guardar sin problema). snd_weaponComp 0 pone los efectos en bypass sin cambiar el ruteo.
		if (USoundSubmix* Bus = GetWeaponFireSubmix())
		{
			Sound->bEnableBaseSubmix = true;
			Sound->SoundSubmixObject = Bus;
		}
		UWorld* World = GetWorld();
		const bool bSend = ReverbSend > KINDA_SMALL_NUMBER && WeaponReverbSubmix != nullptr;
		if ((FadeAfterSec > KINDA_SMALL_NUMBER || bSend) && World)
		{
			// Con componente: envío a la reverb (antes de Play) y/o corte de cola a los FadeAfterSec.
			if (UAudioComponent* AC = UGameplayStatics::CreateSound2D(this, Sound, Volume, Pitch, 0.f, Concurrency, false, true))
			{
				if (bSend)
				{
					AC->SetSubmixSend(WeaponReverbSubmix, ReverbSend);
				}
				AC->Play();
				if (FadeAfterSec > KINDA_SMALL_NUMBER)
				{
					TWeakObjectPtr<UAudioComponent> WeakAC(AC);
					FTimerHandle H;
					World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakAC]() { if (WeakAC.IsValid()) WeakAC->FadeOut(0.1f, 0.f); }), FadeAfterSec, false);
				}
			}
			return;
		}
		UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch, 0.f, Concurrency, this);
	}
}

USoundSubmix* AMW19Character::GetWeaponFireSubmix()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (!WeaponFireSubmix)
	{
		WeaponFireSubmix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/_main/audio/mix/SMX_WeaponFire.SMX_WeaponFire"));
		WeaponReverbSubmix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/_main/audio/mix/SMX_WeaponReverb.SMX_WeaponReverb"));
		if (!WeaponFireSubmix)
		{
			UE_LOG(LogKeeper, Warning, TEXT("[WPNMIX] falta /Game/_main/audio/mix/SMX_WeaponFire (Scripts/audio/weapon_fire_mix_1210.py): el arma suena sin bus."));
			return nullptr;
		}
		WeaponFireCompressor = NewObject<USubmixEffectDynamicsProcessorPreset>(this, TEXT("WeaponFireCompressor"));
		WeaponFireLimiter = NewObject<USubmixEffectDynamicsProcessorPreset>(this, TEXT("WeaponFireLimiter"));
		WeaponReverbFilter = NewObject<USubmixEffectFilterPreset>(this, TEXT("WeaponReverbFilter"));
		WeaponReverbPreset = NewObject<USubmixEffectReverbPreset>(this, TEXT("WeaponReverbPreset"));
	}
	// Cadena en el dispositivo de audio de este mundo (una vez por dispositivo; se limpia antes por si otro personaje local
	// la había armado con sus presets).
	const FAudioDeviceHandle Device = World->GetAudioDevice();
	const int32 DeviceId = Device.IsValid() ? (int32)Device.GetDeviceID() : INDEX_NONE;
	if (DeviceId != INDEX_NONE && DeviceId != WeaponMixDeviceId)
	{
		WeaponMixDeviceId = DeviceId;
		UAudioMixerBlueprintLibrary::ClearSubmixEffects(this, WeaponFireSubmix);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, WeaponFireSubmix, WeaponFireCompressor);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, WeaponFireSubmix, WeaponFireLimiter);
		if (WeaponReverbSubmix)
		{
			UAudioMixerBlueprintLibrary::ClearSubmixEffects(this, WeaponReverbSubmix);
			UAudioMixerBlueprintLibrary::AddSubmixEffect(this, WeaponReverbSubmix, WeaponReverbFilter);
			UAudioMixerBlueprintLibrary::AddSubmixEffect(this, WeaponReverbSubmix, WeaponReverbPreset);
		}
		WeaponReverbDecayApplied = -1.f;
		UE_LOG(LogKeeper, Display, TEXT("[WPNMIX] cadena armada en el dispositivo %d: compresor + limitador%s"), DeviceId,
			WeaponReverbSubmix ? TEXT(", pasa-altos + reverb de envío") : TEXT(" (sin SMX_WeaponReverb)"));
	}
	// Los valores se leen en cada tiro: así se calibran en vivo por consola.
	const bool bBypass = CVarWeaponComp.GetValueOnGameThread() == 0;
	{
		FSubmixEffectDynamicsProcessorSettings S = WeaponFireCompressor->GetSettings();
		S.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Compressor;
		S.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
		S.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Average;
		S.ThresholdDb = CVarWeaponCompThreshold.GetValueOnGameThread();
		S.Ratio = FMath::Max(CVarWeaponCompRatio.GetValueOnGameThread(), 1.f);
		S.KneeBandwidthDb = FMath::Max(CVarWeaponCompKnee.GetValueOnGameThread(), 0.f);
		S.LookAheadMsec = 2.f;
		S.AttackTimeMsec = CVarWeaponCompAttack.GetValueOnGameThread();
		S.ReleaseTimeMsec = CVarWeaponCompRelease.GetValueOnGameThread();
		S.OutputGainDb = CVarWeaponCompGain.GetValueOnGameThread();
		S.bBypass = bBypass;
		WeaponFireCompressor->SetSettings(S);
	}
	{
		FSubmixEffectDynamicsProcessorSettings L = WeaponFireLimiter->GetSettings();
		L.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
		L.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
		L.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
		L.ThresholdDb = CVarWeaponLimitThreshold.GetValueOnGameThread();
		L.KneeBandwidthDb = FMath::Max(CVarWeaponLimitKnee.GetValueOnGameThread(), 0.f);
		L.LookAheadMsec = 5.f;
		L.bAnalogMode = false; // envolvente digital: agarra el pico sin el retardo "analógico" (con analógico pasaba ~4 dB por encima del techo)
		L.AttackTimeMsec = 1.f;
		L.ReleaseTimeMsec = CVarWeaponLimitRelease.GetValueOnGameThread();
		L.OutputGainDb = 0.f;
		L.bBypass = bBypass;
		WeaponFireLimiter->SetSettings(L);
	}
	return WeaponFireSubmix;
}

void AMW19Character::RouteToWeaponBus(USoundBase* Sound)
{
	if (Sound)
	{
		if (USoundSubmix* Bus = GetWeaponFireSubmix())
		{
			Sound->bEnableBaseSubmix = true;
			Sound->SoundSubmixObject = Bus;
		}
	}
}

float AMW19Character::UpdateWeaponReverb(const FMW19AcousticEnv* Env)
{
	if (!WeaponReverbSubmix || !WeaponReverbPreset || CVarWeaponReverb.GetValueOnGameThread() == 0)
	{
		return 0.f;
	}
	const bool bIndoor = Env && Env->bIndoor;
	const float Openness = Env ? FMath::Clamp(Env->Openness, 0.f, 1.f) : 1.f;
	// Sala: en interior la cola crece con el tamaño (pared media) y las primeras reflexiones llegan con el eco de la sala;
	// afuera, cola larga y difusa sin reflexiones tempranas fuertes (las ponen las reflexiones de IW según las paredes).
	const float MeanWallM = Env ? FMath::Min(Env->MeanWallCm, 5000.f) / 100.f : 50.f;
	const float Decay = bIndoor ? FMath::Clamp(0.35f + MeanWallM * 0.08f, 0.45f, 1.4f) : FMath::Lerp(1.9f, 1.4f, 1.f - Openness);
	if (bIndoor != bWeaponReverbIndoorApplied || FMath::Abs(Decay - WeaponReverbDecayApplied) > 0.05f)
	{
		bWeaponReverbIndoorApplied = bIndoor;
		WeaponReverbDecayApplied = Decay;
		FSubmixEffectReverbSettings R = WeaponReverbPreset->GetSettings();
		R.bBypassEarlyReflections = false;
		R.bBypassLateReflections = false;
		R.ReflectionsDelay = bIndoor ? FMath::Clamp((Env ? Env->EchoDelaySec : 0.02f) * 0.5f, 0.004f, 0.05f) : 0.03f;
		R.ReflectionsGain = bIndoor ? 0.9f : 0.15f;
		R.LateDelay = bIndoor ? 0.015f : 0.04f;
		R.LateGain = bIndoor ? 1.f : 0.7f;
		R.DecayTime = Decay;
		R.DecayHFRatio = bIndoor ? 0.7f : 0.45f;
		R.Density = bIndoor ? 0.9f : 0.5f;
		R.Diffusion = bIndoor ? 0.9f : 0.6f;
		R.GainHF = bIndoor ? 0.8f : 0.6f;
		R.AirAbsorptionGainHF = 0.99f;
		R.Gain = 1.f;
		R.WetLevel = 1.f;
		R.DryLevel = 0.f; // bus de envío: solo la cola
		R.bBypass = false;
		WeaponReverbPreset->SetSettings(R);
		FSubmixEffectFilterSettings F;
		F.FilterType = ESubmixFilterType::HighPass;
		F.FilterAlgorithm = ESubmixFilterAlgorithm::StateVariable;
		F.FilterFrequency = FMath::Max(CVarReverbHPF.GetValueOnGameThread(), 20.f);
		F.FilterQ = 0.7f;
		WeaponReverbFilter->SetSettings(F);
		if (CVarReverbLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[WPNREVERB] %s decay %.2f s, pared media %.1f m, apertura %.2f"), bIndoor ? TEXT("interior") : TEXT("exterior"),
				Decay, MeanWallM, Openness);
		}
	}
	// Envío: interior sube con el encierro (EchoGain); afuera, poco en campo abierto y más en cañón urbano.
	return bIndoor
		? CVarReverbSendIndoor.GetValueOnGameThread() * FMath::Lerp(0.6f, 1.f, Env ? FMath::Clamp(Env->EchoGain, 0.f, 1.f) : 0.5f)
		: CVarReverbSendOutdoor.GetValueOnGameThread() * FMath::Lerp(1.f, 0.5f, Openness);
}

void AMW19Character::PlayReflectionAt(USoundBase* Sound, const FVector& Location, float Volume, float DelaySec, float HighPassHz)
{
	UWorld* World = GetWorld();
	if (!Sound || !World || Volume <= 0.f)
	{
		return;
	}
	if (!ReflectionAttenuation)
	{
		// Solo espacializa (de qué lado viene); el nivel por distancia ya lo eligió el set close/med/far.
		ReflectionAttenuation = NewObject<USoundAttenuation>(this);
		ReflectionAttenuation->Attenuation.bAttenuate = false;
		ReflectionAttenuation->Attenuation.bSpatialize = true;
		ReflectionAttenuation->Attenuation.bAttenuateWithLPF = false;
	}
	TWeakObjectPtr<AMW19Character> WeakThis(this);
	TWeakObjectPtr<USoundBase> WeakSound(Sound);
	auto Play = [WeakThis, WeakSound, Location, Volume, HighPassHz]()
	{
		if (!WeakThis.IsValid() || !WeakSound.IsValid()) return;
		WeakThis->RouteToWeaponBus(WeakSound.Get());
		if (UAudioComponent* AC = UGameplayStatics::SpawnSoundAtLocation(WeakThis.Get(), WeakSound.Get(), Location, FRotator::ZeroRotator,
			Volume, 1.f, 0.f, WeakThis->ReflectionAttenuation, WeakThis->GetWeaponConcurrency(WeakThis->ReflConcurrency, CVarReflVoices.GetValueOnGameThread(), 0.1f)))
		{
			if (HighPassHz > 0.f)
			{
				AC->SetHighPassFilterEnabled(true);
				AC->SetHighPassFilterFrequency(HighPassHz);
			}
		}
	};
	if (DelaySec <= 0.002f)
	{
		Play();
		return;
	}
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(Play), DelaySec, false);
}

void AMW19Character::GetFireOriginAndDirection(FVector& OutOrigin, FVector& OutDirection) const
{
	OutOrigin = FirstPersonCamera ? FirstPersonCamera->GetComponentLocation() : GetActorLocation();
	OutDirection = GetControlRotation().Vector();
	if (!IsLocalHuman()) return; // sin viewmodel que mirar: del ojo, adonde apunta
	const float Alpha = FirstPersonCamera ? FMath::Clamp(FirstPersonCamera->GetADSAlpha(), 0.f, 1.f) : 0.f;
	if (Alpha <= KINDA_SMALL_NUMBER || !CurrentWeapon || CVarADSFireFromSight.GetValueOnGameThread() == 0)
	{
		return;
	}
	// Línea de mira: ojo -> mira delantera (tag_weapon_focus). Con el arma quieta en ADS la mira está en el centro (0°);
	// cuando el gun kick, el sway o el bob la mueven en pantalla, la bala la sigue. (El eje trasera->delantera del hueso
	// quedaba 0,17° arriba del centro con el arma quieta: la mira trasera real no coincide con tag_align_gun.)
	const FTransform Sight = CurrentWeapon->GetAimFocusTransform();
	const FTransform Cam = FirstPersonCamera->GetComponentTransform();
	// Sin el movimiento por tiro (solo visual): en rafaga la mira baja ~1 grado y en MW19 la bala sigue yendo al centro.
	const FVector AxisCam = ShotMotionCam.InverseTransformPosition(Cam.InverseTransformPositionNoScale(Sight.GetLocation()));
	if (AxisCam.X <= 1.f)
	{
		return;
	}
	// El viewmodel se dibuja con su propio FOV: el punto de pantalla donde se ve la mira se pasa al FOV del mundo, así la
	// bala va justo adonde se ve la mira.
	const float WorldFov = FirstPersonCamera->FieldOfView;
	const float VmFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f)
		? FirstPersonCamera->FirstPersonFieldOfView : WorldFov;
	const float K = FMath::Tan(FMath::DegreesToRadians(WorldFov * 0.5f)) / FMath::Max(FMath::Tan(FMath::DegreesToRadians(VmFov * 0.5f)), 1e-3f);
	const FVector ScreenDirCam(1.f, AxisCam.Y / AxisCam.X * K, AxisCam.Z / AxisCam.X * K);
	const FVector SightDir = Cam.TransformVectorNoScale(ScreenDirCam).GetSafeNormal();

	FVector SightOrigin = Sight.GetLocation();
	// Si la mira atraviesa una pared (arma contra una superficie), sale de la cámara.
	FHitResult Block;
	FCollisionQueryParams P(SCENE_QUERY_STAT(MW19FireOrigin), false, this);
	P.AddIgnoredActor(CurrentWeapon);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Block, OutOrigin, SightOrigin, FireTraceChannel, P))
	{
		SightOrigin = OutOrigin;
	}
	OutOrigin = FMath::Lerp(OutOrigin, SightOrigin, Alpha);
	OutDirection = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(OutDirection, SightDir), Alpha).RotateVector(OutDirection).GetSafeNormal();
}

void AMW19Character::ApplyFlinch(float Damage)
{
	// Flinch como el motor IW: kick = clamp(daño · bg_viewKickScale, bg_viewKickMin, bg_viewKickMax) multiplicado por
	// la escala del tipo de arma de MW19 (GSC updatedefaultflinchreduction: rifles 0,05, pistola 0,25, DMR 0,2,
	// sniper 0,85) y por (1 - FlinchResistance) del panel del arma. Con un AR sin resistencia y 34 de daño:
	// 6,8 · 0,05 = 0,34°; la Kastov (0,7) recibe el 30 % y la M4 (0,77) el 23 %. Vuelve solo (recuperación del recoil).
	const FWeaponRecoilStats* WR = WeaponComponent ? &WeaponComponent->GetWeaponRecoilStats() : nullptr;
	const float TypeScale = FeelOv(CVarFlinchWeaponScale, WR ? WR->FlinchWeaponScale : 0.05f);
	const float Resist = WR ? FMath::Clamp(WR->FlinchResistance, 0.f, 1.f) : 0.f;
	const float Raw = FMath::Clamp(Damage * CVarFlinchScale.GetValueOnGameThread(), CVarFlinchMin.GetValueOnGameThread(), CVarFlinchMax.GetValueOnGameThread());
	const float Deg = Raw * FMath::Max(TypeScale, 0.f) * (1.f - Resist);
	if (Deg <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const float Ang = FMath::DegreesToRadians(FMath::FRandRange(-60.f, 60.f)); // 0 = arriba
	const FVector2D Kick = FVector2D(FMath::Sin(Ang), FMath::Cos(Ang)) * Deg;
	PendingAimKick += Kick;
	if (WeaponComponent) WeaponComponent->AddRecoverableKick(Kick);
	// El golpe también sacude el torso: impulso al viewmodel (sale del eje y vuelve por los resortes), proporcional al
	// daño crudo (no al flinch reducido del arma) y con tope.
	{
		const float S = FMath::Clamp(Raw / 20.f, 0.15f, 1.f) * FeelOv(CVarFlinchVm, CurrentFeel.FlinchViewmodelScale);
		AddViewmodelImpulse(FVector(-FMath::FRandRange(20.f, 40.f), FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-20.f, 5.f)) * S,
			FVector(FMath::Cos(Ang) * 60.f, FMath::Sin(Ang) * 60.f, FMath::FRandRange(-90.f, 90.f)) * S);
	}
	UE_LOG(LogKeeper, Verbose, TEXT("[FLINCH] daño %.1f -> %.3f° (tipo %.3f, resistencia %.2f)"), Damage, Deg, TypeScale, Resist);
}

// ---------------- Sistema de alias de IW (aislado; ver IWWeaponAudioComponent) ----------------

bool AMW19Character::PlayIWFireSounds(bool bFirstShotOfPull, int32 AmmoLeftAfterShot)
{
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	if (!Data || !Data->IWSoundBank || CVarIWFire.GetValueOnGameThread() == 0)
	{
		return false;
	}
	if (!IWWeaponAudio)
	{
		IWWeaponAudio = NewObject<UIWWeaponAudioComponent>(this, TEXT("IWWeaponAudio"));
		IWWeaponAudio->RegisterComponent();
	}
	FIWFireContext Ctx;
	Ctx.bADS = bCommittedAimState;
	Ctx.bFirstShotOfPull = bFirstShotOfPull;
	Ctx.bSemiAuto = WeaponComponent && WeaponComponent->IsSemiAuto();
	Ctx.AmmoLeftAfterShot = AmmoLeftAfterShot;
	Ctx.ListenerLocation = FirstPersonCamera ? FirstPersonCamera->GetComponentLocation() : GetActorLocation();
	Ctx.ShotIntervalSec = WeaponComponent ? 60.f / FMath::Max(WeaponComponent->RoundsPerMinute, 1.f) : 0.f;
	const FIWFireResult R = IWWeaponAudio->PlayFire(Data->IWSoundBank, Ctx);
	++TestSndShots;
	TestSndFirst += R.bFirst ? 1 : 0;
	TestSndLastClick += R.bLast ? 1 : 0;
	TestSndAtmo += R.bAtmo ? 1 : 0;
	return true;
}

bool AMW19Character::PlayIWDryFireSound()
{
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	if (!Data || !Data->IWSoundBank || CVarIWFire.GetValueOnGameThread() == 0)
	{
		return false;
	}
	if (!IWWeaponAudio)
	{
		IWWeaponAudio = NewObject<UIWWeaponAudioComponent>(this, TEXT("IWWeaponAudio"));
		IWWeaponAudio->RegisterComponent();
	}
	++TestSndDry;
	IWWeaponAudio->PlayDryFire(Data->IWSoundBank, bCommittedAimState);
	return true;
}

void AMW19Character::PlayFireSounds(bool bFirstShotOfPull, int32 AmmoLeftAfterShot)
{
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	if (!Data)
	{
		return;
	}
	const FMW19WeaponFireSounds& S = Data->FireSounds;
	const bool bADS = bCommittedAimState;
	auto Pick = [bADS](const TArray<TObjectPtr<USoundBase>>& Hip, const TArray<TObjectPtr<USoundBase>>& ADS) -> const TArray<TObjectPtr<USoundBase>>&
	{
		return (bADS && ADS.Num() > 0) ? ADS : Hip;
	};
	// Énfasis del primer tiro: desde el 2º del apretón el estampido baja unos dB (CoD: +~5 dB en el 1º y luego estable).
	const float SustainDb = CVarSustainDb.GetValueOnGameThread() >= 0.f ? CVarSustainDb.GetValueOnGameThread() : S.SustainedShotAttenuationDb;
	const float ShotGain = bFirstShotOfPull ? 1.f : FMath::Pow(10.f, -SustainDb / 20.f);
	const float Small = S.Volume * FMath::Max(CVarMechScale.GetValueOnGameThread(), 0.f);
	// Último tiro: estampido y mecánica propios en lugar de los normales (cadena weap_*_fire_last_plr de MW19).
	const bool bLast = AmmoLeftAfterShot == 0;
	const TArray<TObjectPtr<USoundBase>>& ShotLayer = (bLast && S.LastShotFire.Num() > 0) ? S.LastShotFire : S.Shot;
	++TestSndShots;
	if (&ShotLayer == &S.LastShotFire) ++TestSndLastFire;
	// Lectura acústica de sala (techo + 8 rayos, cacheada): la misma para la reverb de envío, atmo, cola distante y ecos.
	FMW19AcousticEnv Env;
	const bool bUseEnv = AudioComponent && FirstPersonCamera && CVarFireAcousticEnv.GetValueOnGameThread() != 0;
	if (bUseEnv)
	{
		Env = AudioComponent->QueryAcousticEnvironment(FirstPersonCamera->GetComponentLocation());
	}
	// Bus del arma (compresor + limitador) armado antes de la primera capa; envío a la reverb de sala según el entorno.
	GetWeaponFireSubmix();
	const float RvbSend = UpdateWeaponReverb(bUseEnv ? &Env : nullptr);
	// Micro-variación de tono por disparo, la misma para todas las capas del tiro (estampido, sub, mecánica, clics): rompe
	// la repetición en ráfaga sin desfasar las capas entre sí.
	const float PitchVar = FMath::Clamp(CVarFirePitchVar.GetValueOnGameThread(), 0.f, 0.2f);
	const float ShotPitch = 1.f + FMath::FRandRange(-PitchVar, PitchVar);
	PlayWeaponSoundLayer(ShotLayer, S.Volume * S.ShotVolume * ShotGain, GetWeaponConcurrency(ShotConcurrency, CVarShotVoices.GetValueOnGameThread(), 0.08f),
		CVarShotFade.GetValueOnGameThread() >= 0.f ? CVarShotFade.GetValueOnGameThread() : S.ShotFadeSec, ShotPitch, RvbSend);
	// El sub no baja en ráfaga: es el "retumbe" (en full auto sonaba sin potencia). Sin envío a la reverb (embarra).
	PlayWeaponSoundLayer(S.ShotLFE, S.Volume * S.LFEVolume, GetWeaponConcurrency(LFEConcurrency, CVarShotVoices.GetValueOnGameThread(), 0.08f), 0.f, ShotPitch);
	// Ecos: con retardo (timer) para que se separen del estampido.
	auto Delayed = [this](const TArray<TObjectPtr<USoundBase>>& Layer, float Delay, float Vol)
	{
		if (Layer.Num() == 0 || Vol <= 0.f) return;
		if (Delay <= KINDA_SMALL_NUMBER || !GetWorld()) { PlayWeaponSoundLayer(Layer, Vol); return; }
		FTimerHandle Handle;
		const TArray<TObjectPtr<USoundBase>>* LayerPtr = &Layer;
		TWeakObjectPtr<AMW19Character> WeakThis(this);
		TWeakObjectPtr<const UWeaponReceiverDataAsset> WeakData(CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr);
		GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, WeakData, LayerPtr, Vol]()
		{
			if (WeakThis.IsValid() && WeakData.IsValid()) WeakThis->PlayWeaponSoundLayer(*LayerPtr, Vol);
		}), Delay, false);
	};
	// Con reflexiones reales del jugador (según las paredes), los ecos simples no se usan.
	const FMW19WeaponReflections& Refl = Data->Reflections;
	if (Refl.CloseFront.Num() + Refl.MedFront.Num() + Refl.FarFront.Num() + Refl.Distant.Num() > 0)
	{
		PlayReflections(Refl, S.Volume, bUseEnv ? &Env : nullptr);
	}
	else if (bUseEnv)
	{
		// Ecos simples según la sala: retardo de ida y vuelta a la pared media; en interior manda el cercano y el lejano
		// casi no está; afuera el cercano sube con el encajonamiento (cañón urbano) y el lejano queda entero.
		const float NearDelay = Env.EchoDelaySec > 0.f ? Env.EchoDelaySec : S.EchoNearDelay;
		const float NearGain = Env.bIndoor ? 1.f : FMath::Lerp(0.3f, 1.f, Env.EchoGain);
		const float FarGain = Env.bIndoor ? 0.35f : 1.f;
		Delayed(S.EchoNear, NearDelay, S.Volume * S.EchoNearVolume * NearGain);
		Delayed(S.EchoFar, S.EchoFarDelay, S.Volume * S.EchoFarVolume * FarGain);
	}
	else
	{
		Delayed(S.EchoNear, S.EchoNearDelay, S.Volume * S.EchoNearVolume);
		Delayed(S.EchoFar, S.EchoFarDelay, S.Volume * S.EchoFarVolume);
	}
	// Aire del ambiente (atmo de MW19): interior o exterior según el techo, cortado por el tiro siguiente.
	{
		bool bIndoor = Env.bIndoor;
		if (UWorld* World = GetWorld(); !bUseEnv && World && FirstPersonCamera)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19AtmoIndoor), false, this);
			if (CurrentWeapon) Params.AddIgnoredActor(CurrentWeapon);
			FHitResult Hit;
			const FVector Start = FirstPersonCamera->GetComponentLocation();
			bIndoor = World->LineTraceSingleByChannel(Hit, Start, Start + FVector::UpVector * Refl.IndoorCeilingDistance, ECC_Visibility, Params);
		}
		const float AV = S.Volume * S.AtmoVolume * FMath::Max(CVarAtmoScale.GetValueOnGameThread(), 0.f);
		if (USoundBase* Atmo = AV > 0.f ? PickSoundVariation(bIndoor ? S.AtmoInterior : S.AtmoExterior) : nullptr)
		{
			++TestSndAtmo;
			RouteToWeaponBus(Atmo);
			UGameplayStatics::SpawnSound2D(this, Atmo, AV, 1.f, 0.f, GetWeaponConcurrency(AtmoConcurrency, CVarTailVoices.GetValueOnGameThread(), CVarTailCutFade.GetValueOnGameThread()));
		}
	}
	const bool bLastMech = bLast && (S.LastShotMech.Num() > 0 || S.LastShotMechADS.Num() > 0);
	PlayWeaponSoundLayer(bLastMech ? Pick(S.LastShotMech, S.LastShotMechADS) : Pick(S.Mech, S.MechADS), Small * S.MechVolume, nullptr, 0.f, ShotPitch);
	if (bFirstShotOfPull)
	{
		if (S.FirstShot.Num() + S.FirstShotADS.Num() > 0) ++TestSndFirst;
		PlayWeaponSoundLayer(Pick(S.FirstShot, S.FirstShotADS), Small * S.FirstShotVolume, nullptr, 0.f, ShotPitch, RvbSend * 0.5f);
	}
	// AmmoLeftAfterShot < LowAmmoRounds: con 5, suenan las últimas 5 balas (quedan 4..0 después del tiro).
	if (AmmoLeftAfterShot < S.LowAmmoRounds)
	{
		PlayWeaponSoundLayer(Pick(S.LowAmmo, S.LowAmmoADS), Small * S.LowAmmoVolume, nullptr, 0.f, ShotPitch);
	}
	if (AmmoLeftAfterShot == 0)
	{
		if (S.LastShot.Num() + S.LastShotADS.Num() > 0) ++TestSndLastClick;
		PlayWeaponSoundLayer(Pick(S.LastShot, S.LastShotADS), Small * S.LastShotVolume, nullptr, 0.f, ShotPitch);
	}
	UE_LOG(LogKeeper, Verbose, TEXT("[SOUND] disparo %s%s quedan %d"), bADS ? TEXT("ADS") : TEXT("hip"), bFirstShotOfPull ? TEXT(" (primero)") : TEXT(""), AmmoLeftAfterShot);
}

void AMW19Character::PlayDryFireSound()
{
	if (const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr)
	{
		const FMW19WeaponFireSounds& S = Data->FireSounds;
		++TestSndDry;
		PlayWeaponSoundLayer((bCommittedAimState && S.DryFireADS.Num() > 0) ? S.DryFireADS : S.DryFire, S.Volume);
	}
}

// ---------------- Soltar el gatillo / selector de fuego ----------------
void AMW19Character::Input_FireReleased()
{
	MW19_REC(FireReleased, FVector2D::ZeroVector)
	bFireHeld = false;
	// fire_settle: el arma se acomoda al terminar la ráfaga (en cadera; en ADS no hay clip propio).
	UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	if (!AnimInst || !WeaponComponent || ShotsThisTriggerPull == 0 || bCommittedAimState || bWeaponRetracted)
	{
		return;
	}
	if (WeaponComponent->IsMagazineEmpty() || WeaponComponent->IsReloading())
	{
		return;
	}
	// El clip de disparo en curso vuelve solo y lento (HipRecovery*); fire_settle encima cortaba el empuje en un cuadro.
	if (AnimInst->IsHipFireReturning())
	{
		return;
	}
	const EMW19WeaponAction Cur = AnimInst->GetCurrentAction();
	const bool bAfterFire = Cur == EMW19WeaponAction::Fire || Cur == EMW19WeaponAction::Recoil || !AnimInst->IsActionRunningPublic();
	if (bAfterFire && AnimInst->HasActionClip(EMW19WeaponAction::FireSettle))
	{
		AnimInst->PlayAction(EMW19WeaponAction::FireSettle);
	}
}

void AMW19Character::Input_ToggleFireMode()
{
	MW19_REC(ToggleFireMode, FVector2D::ZeroVector)
	if (!WeaponComponent || WeaponComponent->IsReloading() || bWeaponRetracted || Melee.bActive || IsHoldingMelee() || IsUsingEquipment())
	{
		return;
	}
	UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	// Solo si no hay otra acción (recarga, inspect...) en curso, como en MW.
	if (AnimInst && AnimInst->IsActionRunningPublic())
	{
		const EMW19WeaponAction Cur = AnimInst->GetCurrentAction();
		if (Cur != EMW19WeaponAction::Fire && Cur != EMW19WeaponAction::ADSFire && Cur != EMW19WeaponAction::Recoil && Cur != EMW19WeaponAction::FireSettle)
		{
			return;
		}
	}
	const bool bSemi = !WeaponComponent->IsSemiAuto();
	WeaponComponent->SetSemiAuto(bSemi);
	if (AnimInst)
	{
		const EMW19WeaponAction A = bCommittedAimState
			? (bSemi ? EMW19WeaponAction::SelectSemiOnADS : EMW19WeaponAction::SelectSemiOffADS)
			: (bSemi ? EMW19WeaponAction::SelectSemiOn : EMW19WeaponAction::SelectSemiOff);
		if (AnimInst->HasActionClip(A))
		{
			AnimInst->PlayAction(A);
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[FIREMODE] %s"), bSemi ? TEXT("tiro a tiro") : TEXT("automático"));
}

// ---------------- Cañón hacia la mira al mirar arriba/abajo ----------------
static TAutoConsoleVariable<float> CVarViewmodelPitchAim(TEXT("cg_viewmodelPitchAim"), 1.f,
	TEXT("Mirando arriba/abajo en cadera, cuánto gira el arma para que el cañón apunte al centro de la pantalla (1 = del todo a ±90°)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarViewmodelPitchAimUp(TEXT("cg_viewmodelPitchAimUp"), 0.8f,
	TEXT("Mirando arriba, fracción del giro hacia el crosshair (en MW la mano derecha baja un poco el arma: casi, no del todo, vertical)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarViewmodelPitchAimDistance(TEXT("cg_viewmodelPitchAimDistance"), 2000.f,
	TEXT("Distancia (cm) del punto al que apunta el cañón, sobre el eje de la cámara."), ECVF_Default);

static bool FindGunAxisBones(const AMW19Character* C, const USkeletalMeshComponent*& FrontComp, FName& Front, const USkeletalMeshComponent*& RearComp, FName& Rear)
{
	static const FName Flash(TEXT("tag_flash")), Focus(TEXT("tag_weapon_focus")), Gun(TEXT("j_gun"));
	FrontComp = C->FindViewmodelBoneComponent(Flash); Front = Flash;
	if (!FrontComp) { FrontComp = C->FindViewmodelBoneComponent(Focus); Front = Focus; }
	RearComp = C->FindViewmodelBoneComponent(Gun); Rear = Gun;
	return FrontComp && RearComp;
}

void AMW19Character::ApplyPitchAim(FTransform& InOutArmsRel, float ADSAlpha)
{
	const float ViewPitch = FRotator::NormalizeAxis(GetControlRotation().Pitch);
	const float Strength = FMath::Clamp(CVarViewmodelPitchAim.GetValueOnGameThread(), 0.f, 1.f)
		* (ViewPitch > 0.f ? CVarViewmodelPitchAimUp.GetValueOnGameThread() : 1.f);
	const UMW19WeaponAnimInstance* PitchAI = GetArmsAnimInstance();
	const float W = Strength * FMath::SmoothStep(0.35f, 1.f, FMath::Clamp(FMath::Abs(ViewPitch) / 90.f, 0.f, 1.f))
		* (1.f - FMath::SmoothStep(0.f, 1.f, ADSAlpha))
		* (PitchAI ? 1.f - PitchAI->GetInspectPitchOff() : 1.f); // inspección: sin giro hacia la mira (cg_inspectPitchOff)
	if (W <= KINDA_SMALL_NUMBER || !FirstPersonArmsMesh)
	{
		return;
	}
	const USkeletalMeshComponent* FrontComp; const USkeletalMeshComponent* RearComp; FName Front, Rear;
	if (!FindGunAxisBones(this, FrontComp, Front, RearComp, Rear))
	{
		return;
	}
	const FTransform& ArmsWorld = FirstPersonArmsMesh->GetComponentTransform();
	const FVector F = InOutArmsRel.TransformPosition(ArmsWorld.InverseTransformPosition(FrontComp->GetSocketLocation(Front)));
	const FVector R = InOutArmsRel.TransformPosition(ArmsWorld.InverseTransformPosition(RearComp->GetSocketLocation(Rear)));
	const FVector Aim(CVarViewmodelPitchAimDistance.GetValueOnGameThread(), 0.f, 0.f);
	const FQuat Full = FQuat::FindBetweenNormals((F - R).GetSafeNormal(), (Aim - R).GetSafeNormal());
	const FQuat Q = FQuat::Slerp(FQuat::Identity, Full, W);
	InOutArmsRel.SetLocation(R + Q.RotateVector(InOutArmsRel.GetLocation() - R));
	InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
}

bool AMW19Character::GetGunScreenLine(FVector2D& OutFront, float& OutAngleDeg, float& OutCenterMissPx) const
{
	const USkeletalMeshComponent* FrontComp; const USkeletalMeshComponent* RearComp; FName Front, Rear;
	if (!FirstPersonCamera || !FindGunAxisBones(this, FrontComp, Front, RearComp, Rear))
	{
		return false;
	}
	const FTransform Cam = FirstPersonCamera->GetComponentTransform();
	const float Fov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
	const float Focal = 320.f / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
	auto Proj = [&](const FVector& W) { const FVector P = Cam.InverseTransformPosition(W); return FVector2D(320.f + P.Y / FMath::Max(P.X, 0.1f) * Focal, 180.f - P.Z / FMath::Max(P.X, 0.1f) * Focal); };
	const FVector2D F = Proj(FrontComp->GetSocketLocation(Front));
	const FVector2D R = Proj(RearComp->GetSocketLocation(Rear));
	OutFront = F;
	const FVector2D D = (F - R).GetSafeNormal();
	// Ángulo del cañón en pantalla: 0 = vertical, + = la culata está a la derecha (abajo-derecha -> arriba-izquierda).
	OutAngleDeg = FMath::RadiansToDegrees(FMath::Atan2(-D.X, -D.Y));
	const FVector2D C(320.f, 180.f);
	const FVector2D N(-D.Y, D.X);
	OutCenterMissPx = FVector2D::DotProduct(C - F, N);
	return true;
}

// ---------------- Reflexiones y foley ----------------
void AMW19Character::PlayReflections(const FMW19WeaponReflections& R, float Volume, const FMW19AcousticEnv* Env)
{
	UWorld* World = GetWorld();
	if (!World || !FirstPersonCamera)
	{
		return;
	}
	// Rayos a frente, izquierda, derecha y atrás (horizontales) y uno hacia arriba (techo = interior). Cada pared que
	// devuelve el sonido suena EN ESE PUNTO, con el retardo de ida y vuelta: 8 m ~ 47 ms, 25 m ~ 146 ms.
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19Reflections), false, this);
	if (CurrentWeapon) Params.AddIgnoredActor(CurrentWeapon);
	auto Cast = [&](const FVector& Dir, float MaxDist, FVector& OutPoint)
	{
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Start, Start + Dir * MaxDist, ECC_Visibility, Params))
		{
			OutPoint = Hit.ImpactPoint;
			return Hit.Distance;
		}
		return TNumericLimits<float>::Max();
	};
	auto Pick = [&](float D, const TArray<TObjectPtr<USoundBase>>& C, const TArray<TObjectPtr<USoundBase>>& M, const TArray<TObjectPtr<USoundBase>>& F) -> const TArray<TObjectPtr<USoundBase>>*
	{
		if (D <= R.CloseDistance) return &C;
		if (D <= R.MedDistance) return &M;
		if (D <= R.FarDistance) return &F;
		return nullptr;
	};
	const float V = Volume * R.Volume * FMath::Max(CVarReflScale.GetValueOnGameThread(), 0.f);
	const float Speed = FMath::Max(R.SpeedOfSound, 1000.f);
	struct FDirSet { FVector Dir; const TArray<TObjectPtr<USoundBase>>* C; const TArray<TObjectPtr<USoundBase>>* M; const TArray<TObjectPtr<USoundBase>>* F; };
	const FDirSet Dirs[] = {
		{ Yaw.Vector(), &R.CloseFront, &R.MedFront, &R.FarFront },
		{ Yaw.RotateVector(FVector::RightVector), &R.CloseSide, &R.MedSide, &R.FarSide },
		{ Yaw.RotateVector(-FVector::RightVector), &R.CloseSide, &R.MedSide, &R.FarSide },
		{ -Yaw.Vector(), &R.CloseRear, &R.MedRear, &R.FarRear },
	};
	FString Log;
	for (const FDirSet& D : Dirs)
	{
		FVector P;
		const float Dist = Cast(D.Dir, R.FarDistance, P);
		if (const auto* L = Pick(Dist, *D.C, *D.M, *D.F))
		{
			// Ancho estéreo: la cola de CoD es casi central (corr L/R ~0,9), así que el punto se acerca al eje de la
			// vista sin cambiar su distancia (snd_reflWidth 1 = dirección real, 0 = todo al frente).
			const FVector ToHit = (P - Start).GetSafeNormal();
			const FVector Narrow = FMath::Lerp(Yaw.Vector(), ToHit, FMath::Clamp(CVarReflWidth.GetValueOnGameThread(), 0.f, 1.f)).GetSafeNormal();
			// Dos costados con la misma lista: cada uno elige su propia variación (sin repetir).
			PlayReflectionAt(PickSoundVariation(*L), Start + (Narrow.IsNearlyZero() ? ToHit : Narrow) * Dist, V, 2.f * Dist / Speed, R.HighPassHz);
		}
		Log += FString::Printf(TEXT(" %.0f"), Dist < TNumericLimits<float>::Max() ? Dist : -1.f);
	}
	FVector Up;
	// Interior/exterior: el de la lectura acústica del disparo si la hay (misma detección que el atmo); si no, el techo propio.
	const bool bIndoor = Env ? Env->bIndoor : Cast(FVector::UpVector, R.IndoorCeilingDistance, Up) < R.IndoorCeilingDistance;
	if (!bIndoor)
	{
		// Cola del entorno abierto: 2D (viene "de todos lados"), sin sub.
		// Cada tiro corta la cola del anterior (fundido corto): en ráfaga no se apilan diez colas de 1 s, y la cola
		// entera solo se oye después del último tiro (como el "interrupt" de los alias de IW).
		// En ráfaga conviven las últimas snd_tailVoices colas (las más viejas se apagan con un fundido): el retumbe se
		// sostiene sin apilar diez colas de 1 s, y la cola entera queda sola después del último tiro.
		const float DV = Volume * R.DistantVolume * FMath::Max(CVarDistantScale.GetValueOnGameThread(), 0.f);
		if (USoundBase* Tail = DV > 0.f ? PickSoundVariation(R.Distant) : nullptr)
		{
			RouteToWeaponBus(Tail);
			UGameplayStatics::SpawnSound2D(this, Tail, DV, 1.f, 0.f, GetWeaponConcurrency(TailConcurrency, CVarTailVoices.GetValueOnGameThread(), CVarTailCutFade.GetValueOnGameThread()));
		}
	}
	if (CVarFireLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[REFL] frente/der/izq/atrás cm:%s %s%s"), *Log, bIndoor ? TEXT("interior") : TEXT("exterior"),
		Env ? *FString::Printf(TEXT(" (acústica: apertura %.2f, eco %.0f ms x%.2f)"), Env->Openness, Env->EchoDelaySec * 1000.f, Env->EchoGain) : TEXT(""));
}

void AMW19Character::UpdateActionSoundCues(const UMW19WeaponAnimInstance* AnimInst)
{
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	if (!AnimInst || !Data || Data->ActionSounds.Num() == 0)
	{
		return;
	}
	const FMW19AnimTriplet T = AnimInst->GetCurrentActionTriplet();
	const bool bRunning = AnimInst->IsActionRunningPublic() && T.Base;
	FName Clip = bRunning ? T.Base->GetFName() : NAME_None;
	// Los sonidos están cargados con el nombre del clip de cadera: la variante <clip>_ads (recarga apuntando) tiene los mismos
	// tiempos y los comparte, salvo que el arma traiga los suyos. Con un solo nombre, apuntar o soltar a mitad de la recarga
	// tampoco los repite.
	if (!Clip.IsNone() && !Data->ActionSounds.ContainsByPredicate([Clip](const FMW19ActionSoundCue& C) { return C.ClipName == Clip; }))
	{
		FString HipName = Clip.ToString();
		if (HipName.RemoveFromEnd(TEXT("_ads"))) Clip = FName(*HipName);
	}
	const float Now = AnimInst->ActionTimeElapsed;
	// Acción nueva (o la misma reiniciada): los cues desde 0 vuelven a sonar.
	const bool bNewAction = Clip != LastCueClip || Now < LastCueTime;
	if (bNewAction)
	{
		LastCueTime = -0.001f;
		LastCueClip = Clip;
	}
	if (Clip.IsNone())
	{
		return;
	}
	// cg_foleyBoltLog 1: manija de carga / cerrojo del arma (j_charging_handle o j_bolt, cm desde el inicio de la acción) en
	// cada cuadro en que se mueve y en cada foley que suena, para comprobar que el golpe del sonido cae con el movimiento.
	static IConsoleVariable* CVarFoleyBoltLog = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_foleyBoltLog"), 0,
		TEXT("1 = log [BOLT] del desplazamiento de j_charging_handle / j_bolt del arma durante las acciones y de cada foley."), ECVF_Default);
	float BoltCm = -1.f;
	if (CVarFoleyBoltLog->GetInt() != 0 && CurrentWeapon)
	{
		for (USkeletalMeshComponent* M : CurrentWeapon->GetAllMeshComponents())
		{
			for (const TCHAR* Bone : { TEXT("j_charging_handle"), TEXT("j_bolt") })
			{
				if (M && M->GetBoneIndex(Bone) != INDEX_NONE)
				{
					const FVector L = M->GetBoneTransform(M->GetBoneIndex(Bone), FTransform::Identity).GetLocation()
						- M->GetBoneTransform(0, FTransform::Identity).GetLocation();
					if (bNewAction) { FoleyBoltRest = L; FoleyBoltLast = 0.f; }
					BoltCm = FVector::Dist(L, FoleyBoltRest);
					if (FMath::Abs(BoltCm - FoleyBoltLast) > 0.2f)
					{
						UE_LOG(LogKeeper, Display, TEXT("[BOLT] %s t=%.3f %s %.2f cm"), *Clip.ToString(), Now, Bone, BoltCm);
						FoleyBoltLast = BoltCm;
					}
					break;
				}
			}
			if (BoltCm >= 0.f) break;
		}
	}
	for (const FMW19ActionSoundCue& Cue : Data->ActionSounds)
	{
		if (Cue.ClipName == Clip && Cue.Time > LastCueTime && Cue.Time <= Now)
		{
			PlayWeaponSoundLayer(Cue.Sounds, Cue.Volume);
			UE_LOG(LogKeeper, Verbose, TEXT("[FOLEY] %s t=%.3f (clip %.3f)"), *Clip.ToString(), Cue.Time, Now);
			if (BoltCm >= 0.f)
			{
				UE_LOG(LogKeeper, Display, TEXT("[BOLT] foley %s cue %.3f suena en t=%.3f, manija %.2f cm"), Cue.Sounds.Num() && Cue.Sounds[0] ? *Cue.Sounds[0]->GetName() : TEXT("-"), Cue.Time, Now, BoltCm);
			}
		}
	}
	LastCueTime = Now;
}

// =====================================================================================================================
// INVENTARIO (primaria / secundaria), CAMBIO DE ARMA Y ARMAS EN EL PISO
//
// Cómo lo hace MW19 (y cómo quedó acá):
// - Mirando un arma en el piso a poca distancia aparece su silueta y "Mantén [F] para cambiar por <arma>".
// - Manteniendo F (~0.3 s) el arma del piso reemplaza a la que tenés EN LA MANO (no a la otra), y la tuya cae al
//   piso con la munición que le quedaba (cargador + reserva). Si tenés un slot vacío, va ahí y no tirás nada.
// - El arma nueva entra con su munición y se levanta con la animación de raise.
// - Cambiar entre primaria y secundaria (rueda, 1/2, Y en mando): baja el arma actual (drop) y sube la otra (raise);
//   cada arma conserva su munición.
// - Red: el servidor decide (inventario replicado, armas del piso replicadas con su física). El jugador local
//   predice el cambio de arma (anima en el acto) y le manda al servidor su munición actual, porque el disparo es
//   local y la munición la lleva su máquina.
// =====================================================================================================================

TArray<TWeakObjectPtr<AMW19WeaponPickup>> AMW19Character::DroppedWeaponsQueue;

static TAutoConsoleVariable<int32> CVarPickupDebug(TEXT("cg_pickupDebug"), 0,
	TEXT("1 = loguea el arma enfocada y los cambios de inventario."), ECVF_Default);

void AMW19Character::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMW19Character, WeaponSlots);
	DOREPLIFETIME(AMW19Character, ActiveWeaponSlot);
	DOREPLIFETIME_CONDITION(AMW19Character, TPAnimState, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AMW19Character, MantleRep, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AMW19Character, MoveRep, COND_SkipOwner);
	DOREPLIFETIME(AMW19Character, Health);
	DOREPLIFETIME_CONDITION(AMW19Character, OutOfBoundsEnd, COND_OwnerOnly);
	DOREPLIFETIME(AMW19Character, LethalItem);
	DOREPLIFETIME(AMW19Character, TacticalItem);
	DOREPLIFETIME_CONDITION(AMW19Character, LethalCount, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AMW19Character, TacticalCount, COND_OwnerOnly);
}

void AMW19Character::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	// Acá y no en el Tick: la altura de la cápsula sale en el mismo paquete que la posición que le corresponde.
	if (const UMW19MovementComponent* Move = GetMW19Movement())
	{
		MoveRep = Move->MakeMoveRep();
	}
}

void AMW19Character::PostNetReceiveLocationAndRotation()
{
	// Primero la altura (los pies quedan donde estaban) y después la posición: el suavizado solo ve lo que se movieron los pies.
	OnRep_MoveRep();
	Super::PostNetReceiveLocationAndRotation();
}

void AMW19Character::OnRep_MoveRep()
{
	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		Move->ApplyMoveRep(MoveRep);
	}
}

void AMW19Character::EnsureWeaponSlots()
{
	if (WeaponSlots.Num() < NumWeaponSlots)
	{
		WeaponSlots.SetNum(NumWeaponSlots);
	}
	ActiveWeaponSlot = FMath::Clamp(ActiveWeaponSlot, 0, WeaponSlots.Num() - 1);
}

bool AMW19Character::OwnsAmmoState() const
{
	// El jugador local, o un bot (controlado por IA) en el servidor.
	return IsLocallyControlled() || (HasAuthority() && !IsPlayerControlled());
}

bool AMW19Character::HasEmptyWeaponSlot() const
{
	for (int32 i = 0; i < NumGunSlots; ++i)
	{
		if (!WeaponSlots.IsValidIndex(i) || !WeaponSlots[i].HasWeapon()) return true;
	}
	return false;
}

void AMW19Character::GiveMeleeSlots(UWeaponReceiverDataAsset* MeleeWeapon)
{
	EnsureWeaponSlots();
	if (MeleeWeapon || !WeaponSlots[MeleeWeaponSlot].HasWeapon())
	{
		if (!MeleeWeapon) MeleeWeapon = DefaultMeleeWeapon.LoadSynchronous();
		if (MeleeWeapon) GiveWeapon(MeleeWeapon, MeleeWeaponSlot);
	}
	if (!WeaponSlots[FistsSlot].HasWeapon())
	{
		if (UWeaponReceiverDataAsset* Fists = FistsWeapon.LoadSynchronous()) GiveWeapon(Fists, FistsSlot);
	}
}

void AMW19Character::GiveWeapon(UWeaponReceiverDataAsset* Weapon, int32 SlotIndex, int32 InAmmoInMagazine, int32 InReserveAmmo)
{
	GiveWeaponWithParts(Weapon, {}, SlotIndex, InAmmoInMagazine, InReserveAmmo);
}

void AMW19Character::GiveWeaponWithParts(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, int32 SlotIndex, int32 InAmmoInMagazine, int32 InReserveAmmo)
{
	if (!HasAuthority())
	{
		return;
	}
	EnsureWeaponSlots();
	const int32 Index = SlotIndex < 0 ? ActiveWeaponSlot : SlotIndex;
	if (!WeaponSlots.IsValidIndex(Index))
	{
		return;
	}
	FMW19WeaponSlot& S = WeaponSlots[Index];
	S.Weapon = Weapon;
	S.Parts = Parts;
	S.AmmoInMagazine = InAmmoInMagazine;
	S.ReserveAmmo = InReserveAmmo;
	S.Serial = NextWeaponSerial++;
	if (Index == ActiveWeaponSlot && !bSwitchingWeapon)
	{
		ApplyActiveWeapon(true);
	}
	ForceNetUpdate();
}

void AMW19Character::SetLoadout(UWeaponReceiverDataAsset* Primary, const TArray<TObjectPtr<UWeaponPartDataAsset>>& PrimaryParts, UWeaponReceiverDataAsset* Secondary, const TArray<TObjectPtr<UWeaponPartDataAsset>>& SecondaryParts, UWeaponReceiverDataAsset* MeleeWeapon)
{
	if (!HasAuthority() || !Primary)
	{
		return;
	}
	EnsureWeaponSlots();
	bSwitchingWeapon = false;
	ActiveWeaponSlot = 0;
	GiveMeleeSlots(MeleeWeapon);
	GiveWeaponWithParts(Secondary, SecondaryParts, 1);
	GiveWeaponWithParts(Primary, PrimaryParts, 0);
}

void AMW19Character::OnRep_WeaponInventory()
{
	// El jugador local que está bajando el arma la cambia él al terminar el drop (TickWeaponSwitch).
	if (bSwitchingWeapon)
	{
		return;
	}
	ApplyActiveWeapon(true);
}

void AMW19Character::ApplyActiveWeapon(bool bPlayRaise)
{
	EnsureWeaponSlots();
	if (Melee.bActive) EndMelee();
	if (ActiveWeaponSlot < NumGunSlots) LastGunSlot = ActiveWeaponSlot;
	const FMW19WeaponSlot& S = WeaponSlots[ActiveWeaponSlot];
	if (!S.HasWeapon())
	{
		AbortEquipment();
		if (CurrentWeapon)
		{
			CurrentWeapon->Destroy();
			CurrentWeapon = nullptr;
		}
		DisplayedWeaponSlot = ActiveWeaponSlot;
		DisplayedWeaponSerial = S.Serial;
		UpdateThirdPersonWeapon();
		return;
	}
	if (CurrentWeapon && DisplayedWeaponSlot == ActiveWeaponSlot && DisplayedWeaponSerial == S.Serial)
	{
		UpdateThirdPersonWeapon();
		return;
	}

	AbortEquipment(); // arma nueva en la mano: lo que hubiera en curso se corta
	if (WeaponComponent)
	{
		WeaponComponent->CancelReload();
	}
	SpawnViewmodelWeapon(S.Weapon, S.Parts, bPlayRaise);
	// La munición del arma (la que traía del piso o la que le quedó al guardarla). -1 = llena (ya lo hizo el spawn).
	if (OwnsAmmoState() && WeaponComponent && S.AmmoInMagazine >= 0)
	{
		WeaponComponent->SetAmmoState(S.AmmoInMagazine, S.ReserveAmmo >= 0 ? S.ReserveAmmo : WeaponComponent->GetReserveAmmo());
	}
	DisplayedWeaponSlot = ActiveWeaponSlot;
	DisplayedWeaponSerial = S.Serial;
	UpdateThirdPersonWeapon();

	if (CVarPickupDebug.GetValueOnGameThread() != 0)
	{
		const int32 OtherSlot = ActiveWeaponSlot < NumGunSlots ? 1 - ActiveWeaponSlot : GetGunSlot();
		const FMW19WeaponSlot& Other = WeaponSlots[OtherSlot];
		UE_LOG(LogKeeper, Display, TEXT("[INVENTORY] %s: slot %d = %s (balas %d + %d) | slot %d = %s"), *GetName(), ActiveWeaponSlot,
			*S.Weapon->WeaponName.ToString(), WeaponComponent ? WeaponComponent->GetAmmoInMagazine() : -1, WeaponComponent ? WeaponComponent->GetReserveAmmo() : -1,
			OtherSlot, Other.Weapon ? *Other.Weapon->WeaponName.ToString() : TEXT("(vacio)"));
	}
}

void AMW19Character::UpdateThirdPersonWeapon()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_UpdateThirdPersonWeapon);
	if (bDead)
	{
		// Muerto: el arma está en el piso (pickup), no en las manos.
		if (ThirdPersonWeapon) ThirdPersonWeapon->Destroy();
		ThirdPersonWeapon = nullptr;
		return;
	}
	USkeletalMeshComponent* Body = GetMesh();
	UWeaponReceiverDataAsset* Weapon = WeaponSlots.IsValidIndex(ActiveWeaponSlot) ? WeaponSlots[ActiveWeaponSlot].Weapon.Get() : nullptr;
	FName Socket = NAME_None;
	if (Body && Body->GetSkeletalMeshAsset())
	{
		for (const TCHAR* Candidate : { TEXT("j_gun"), TEXT("tag_weapon_right"), TEXT("tag_weapon") })
		{
			if (Body->DoesSocketExist(Candidate)) { Socket = Candidate; break; }
		}
	}
	if (!Weapon || Socket.IsNone())
	{
		if (ThirdPersonWeapon)
		{
			ThirdPersonWeapon->Destroy();
			ThirdPersonWeapon = nullptr;
		}
		return;
	}
	const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts = WeaponSlots[ActiveWeaponSlot].Parts;
	if (ThirdPersonWeapon && ThirdPersonWeapon->GetReceiverData() == Weapon && ThirdPersonWeapon->GetPartOverrides() == Parts)
	{
		return;
	}
	if (ThirdPersonWeapon)
	{
		ThirdPersonWeapon->Destroy();
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	ThirdPersonWeapon = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform::Identity, Params);
	if (ThirdPersonWeapon)
	{
		ThirdPersonWeapon->SetPartOverrides(Parts);
		ThirdPersonWeapon->InitializeWorldModel(Weapon);
		ThirdPersonWeapon->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
		ThirdPersonWeapon->SetOwnerVisibility(false, true);
		// Sombra del arma TP (2026-12-08): oculta para el dueño, pero con sombra (bCastHiddenShadow) como el cuerpo, así la
		// sombra del jugador en el piso tiene el arma en las manos. Va con la del cuerpo (cg_ownerBodyShadow).
		const bool bShadow = !Body || Body->bCastHiddenShadow || !IsLocalHuman();
		ThirdPersonWeapon->SetHiddenShadow(bShadow);
	}
}

// ---------------- Cambio de arma ----------------

void AMW19Character::RequestSwitchWeapon(int32 SlotIndex)
{
	if (!OwnsAmmoState() || bSwitchingWeapon || !WeaponComponent)
	{
		return;
	}
	if (IsUsingEquipment())
	{
		CancelEquipment(); // con una granada en la mano, cambiar de arma es guardarla
		return;
	}
	EnsureWeaponSlots();
	int32 NewSlot = SlotIndex;
	if (NewSlot < 0)
	{
		// Rueda / Y: la otra arma de fuego; con el cuchillo o los puños en la mano, la última que se usó. Sin otra, los puños.
		NewSlot = ActiveWeaponSlot < NumGunSlots ? 1 - ActiveWeaponSlot : GetGunSlot();
		if (!WeaponSlots[NewSlot].HasWeapon() && ActiveWeaponSlot >= NumGunSlots) NewSlot = 1 - NewSlot;
		if (!WeaponSlots[NewSlot].HasWeapon()) NewSlot = FistsSlot;
	}
	if (!WeaponSlots.IsValidIndex(NewSlot) || NewSlot == ActiveWeaponSlot || !WeaponSlots[NewSlot].HasWeapon() || !TryCutMelee())
	{
		return;
	}
	const int32 Mag = WeaponComponent->GetAmmoInMagazine();
	const int32 Reserve = WeaponComponent->GetReserveAmmo();
	WeaponComponent->CancelReload();
	if (CurrentWeapon) CurrentWeapon->StopReloadMontage();
	CommitAimState(false);

	// Copia local (el servidor replica lo mismo): al volver a esta arma recupera su munición.
	WeaponSlots[ActiveWeaponSlot].AmmoInMagazine = Mag;
	WeaponSlots[ActiveWeaponSlot].ReserveAmmo = Reserve;

	bSwitchingWeapon = true;
	PendingSwitchSlot = NewSlot;
	SwitchDropTimeLeft = 0.25f;
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance())
	{
		const UWeaponAnimSet* AnimSet = AnimInst->GetAnimSet();
		if (AnimSet && AnimSet->Drop.Base)
		{
			AnimInst->PlayDrop(false);
			SwitchDropTimeLeft = AnimSet->Drop.Base->GetPlayLength();
		}
	}

	if (HasAuthority())
	{
		Auth_SwitchWeapon(NewSlot, Mag, Reserve);
	}
	else
	{
		Server_SwitchWeapon(NewSlot, Mag, Reserve);
	}
}

void AMW19Character::Server_SwitchWeapon_Implementation(int32 NewSlot, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo)
{
	Auth_SwitchWeapon(NewSlot, CurrentAmmoInMagazine, CurrentReserveAmmo);
}

void AMW19Character::Auth_SwitchWeapon(int32 NewSlot, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo)
{
	EnsureWeaponSlots();
	if (!WeaponSlots.IsValidIndex(NewSlot) || NewSlot == ActiveWeaponSlot || !WeaponSlots[NewSlot].HasWeapon())
	{
		return;
	}
	WeaponSlots[ActiveWeaponSlot].AmmoInMagazine = CurrentAmmoInMagazine;
	WeaponSlots[ActiveWeaponSlot].ReserveAmmo = CurrentReserveAmmo;
	ActiveWeaponSlot = NewSlot;
	// Copia del servidor de un jugador remoto: se actualiza ya. El que está bajando el arma (local o bot) espera al drop.
	if (!bSwitchingWeapon)
	{
		ApplyActiveWeapon(true);
	}
	ForceNetUpdate();
}

void AMW19Character::TickWeaponSwitch(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_TickWeaponSwitch);
	if (!bSwitchingWeapon)
	{
		return;
	}
	SwitchDropTimeLeft -= DeltaTime;
	if (SwitchDropTimeLeft > 0.f)
	{
		return;
	}
	bSwitchingWeapon = false;
	if (WeaponSlots.IsValidIndex(PendingSwitchSlot) && WeaponSlots[PendingSwitchSlot].HasWeapon())
	{
		ActiveWeaponSlot = PendingSwitchSlot; // predicción del cliente (el servidor ya lo replica igual)
	}
	PendingSwitchSlot = -1;
	ApplyActiveWeapon(true);
}

void AMW19Character::Input_SwitchWeapon() { MW19_REC(SwitchWeapon, FVector2D::ZeroVector) RequestSwitchWeapon(-1); }
void AMW19Character::Input_WeaponSlot1() { MW19_REC(Slot1, FVector2D::ZeroVector) RequestSwitchWeapon(0); }
void AMW19Character::Input_WeaponSlot2() { MW19_REC(Slot2, FVector2D::ZeroVector) RequestSwitchWeapon(1); }
void AMW19Character::Input_WeaponSlot3() { MW19_REC(Slot3, FVector2D::ZeroVector) RequestSwitchWeapon(MeleeWeaponSlot); }
void AMW19Character::Input_WeaponSlot4() { MW19_REC(Slot4, FVector2D::ZeroVector) RequestSwitchWeapon(FistsSlot); }
void AMW19Character::Input_Melee() { MW19_REC(Melee, FVector2D::ZeroVector) RequestMelee(false); }
void AMW19Character::Input_LethalPressed() { MW19_REC(LethalPressed, FVector2D::ZeroVector) RequestEquipment(EMW19EquipmentSlot::Lethal); }
void AMW19Character::Input_LethalReleased() { MW19_REC(LethalReleased, FVector2D::ZeroVector) ReleaseEquipment(EMW19EquipmentSlot::Lethal); }
void AMW19Character::Input_TacticalPressed() { MW19_REC(TacticalPressed, FVector2D::ZeroVector) RequestEquipment(EMW19EquipmentSlot::Tactical); }
void AMW19Character::Input_TacticalReleased() { MW19_REC(TacticalReleased, FVector2D::ZeroVector) ReleaseEquipment(EMW19EquipmentSlot::Tactical); }

// ---------------- Recoger del piso ----------------

void AMW19Character::SetInteractHeld(bool bHeld)
{
	if (bHeld) Input_InteractStarted(); else Input_InteractReleased();
}

void AMW19Character::Input_InteractStarted()
{
	MW19_REC(InteractStarted, FVector2D::ZeroVector)
	bInteractHeld = true;
	bInteractConsumed = false;
	InteractHeldTime = 0.f;
}

void AMW19Character::Input_InteractReleased()
{
	MW19_REC(InteractReleased, FVector2D::ZeroVector)
	bInteractHeld = false;
	bInteractConsumed = false;
	InteractHeldTime = 0.f;
}

void AMW19Character::UpdatePickupFocus(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_UpdatePickupFocus);
	if (!IsLocalHuman() || !GetWorld())
	{
		FocusedPickup = nullptr;
		return;
	}
	FVector Eye;
	FRotator ViewRot;
	GetActorEyesViewPoint(Eye, ViewRot);
	if (FirstPersonCamera)
	{
		Eye = FirstPersonCamera->GetComponentLocation();
	}
	const FVector ViewDir = GetControlRotation().Vector();

	AMW19WeaponPickup* Best = nullptr;
	float BestAngle = TNumericLimits<float>::Max();
	for (TActorIterator<AMW19WeaponPickup> It(GetWorld()); It; ++It)
	{
		AMW19WeaponPickup* P = *It;
		if (!P || !P->WeaponData || P->IsClaimed() || P->IsActorBeingDestroyed())
		{
			continue;
		}
		const FVector To = P->GetFocusLocation() - Eye;
		const float Dist = To.Size();
		if (Dist > WeaponPickupRange || Dist < KINDA_SMALL_NUMBER)
		{
			continue;
		}
		// Muy cerca (mirando para abajo, el arma a los pies) el arma ocupa más pantalla: se acepta un ángulo mayor.
		const float MaxAngle = FMath::Max(WeaponPickupMaxAngle, FMath::RadiansToDegrees(FMath::Atan2(35.f, Dist)));
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewDir, To / Dist), -1.f, 1.f)));
		if (Angle > MaxAngle || Angle >= BestAngle)
		{
			continue;
		}
		// Que no haya una pared en el medio.
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19PickupLOS), false, this);
		Q.AddIgnoredActor(P);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, P->GetFocusLocation(), ECC_Visibility, Q))
		{
			continue;
		}
		Best = P;
		BestAngle = Angle;
	}

	if (CVarPickupDebug.GetValueOnGameThread() != 0 && Best != FocusedPickup.Get())
	{
		UE_LOG(LogKeeper, Display, TEXT("[PICKUP] enfocada: %s"), Best ? *Best->GetWeaponDisplayName().ToString() : TEXT("ninguna"));
	}
	FocusedPickup = Best;

	if (bInteractHeld && !bInteractConsumed && Best && !bSwitchingWeapon && !IsUsingEquipment())
	{
		InteractHeldTime += DeltaTime;
		if (InteractHeldTime >= WeaponPickupHoldTime)
		{
			bInteractConsumed = true;
			InteractHeldTime = 0.f;
			RequestPickupWeapon(Best);
		}
	}
	else
	{
		InteractHeldTime = 0.f;
	}
}

void AMW19Character::RequestPickupWeapon(AMW19WeaponPickup* Pickup)
{
	if (!Pickup || !OwnsAmmoState() || bSwitchingWeapon || IsUsingEquipment() || !WeaponComponent || !TryCutMelee())
	{
		return;
	}
	const int32 Mag = WeaponComponent->GetAmmoInMagazine();
	const int32 Reserve = WeaponComponent->GetReserveAmmo();
	WeaponComponent->CancelReload();
	if (CurrentWeapon) CurrentWeapon->StopReloadMontage();
	CommitAimState(false);
	if (HasAuthority())
	{
		Auth_PickupWeapon(Pickup, Mag, Reserve);
	}
	else
	{
		Server_PickupWeapon(Pickup, Mag, Reserve);
	}
}

void AMW19Character::Server_PickupWeapon_Implementation(AMW19WeaponPickup* Pickup, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo)
{
	Auth_PickupWeapon(Pickup, CurrentAmmoInMagazine, CurrentReserveAmmo);
}

void AMW19Character::Auth_PickupWeapon(AMW19WeaponPickup* Pickup, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo)
{
	if (!Pickup || !Pickup->WeaponData || Pickup->IsClaimed())
	{
		return;
	}
	// Tolerancia de red: el cliente la vio cerca; el servidor acepta un poco más de distancia.
	if (FVector::Dist(Pickup->GetFocusLocation(), GetActorLocation()) > WeaponPickupRange + 250.f)
	{
		return;
	}
	EnsureWeaponSlots();
	int32 Target = INDEX_NONE;
	for (int32 i = 0; i < NumGunSlots; ++i)
	{
		if (!WeaponSlots[i].HasWeapon()) { Target = i; break; }
	}
	const bool bReplacingHeld = Target == INDEX_NONE;
	if (bReplacingHeld)
	{
		Target = GetGunSlot(); // con el cuchillo o los puños en la mano, el arma de fuego que se estaba usando
	}
	if (!Pickup->TryClaim())
	{
		return;
	}

	FMW19WeaponSlot& Held = WeaponSlots[ActiveWeaponSlot];
	if (Held.HasWeapon())
	{
		Held.AmmoInMagazine = CurrentAmmoInMagazine;
		Held.ReserveAmmo = CurrentReserveAmmo;
	}
	if (bReplacingHeld)
	{
		// La que se cambia cae al piso con la munición que le quedaba.
		const FMW19WeaponSlot& Old = WeaponSlots[Target];
		SpawnDroppedWeaponWithParts(Old.Weapon, Old.Parts, Old.AmmoInMagazine, Old.ReserveAmmo);
	}

	FMW19WeaponSlot& New = WeaponSlots[Target];
	New.Weapon = Pickup->WeaponData;
	New.Parts = Pickup->Parts;
	New.AmmoInMagazine = Pickup->AmmoInMagazine;
	New.ReserveAmmo = Pickup->ReserveAmmo;
	New.Serial = NextWeaponSerial++;
	ActiveWeaponSlot = Target;
	UE_LOG(LogKeeper, Display, TEXT("[INVENTORY] %s recoge %s (balas %d + %d) en el slot %d%s"), *GetName(), *New.Weapon->WeaponName.ToString(),
		New.AmmoInMagazine, New.ReserveAmmo, Target, bReplacingHeld ? TEXT(" y suelta la que tenia") : TEXT(""));
	Pickup->Destroy();

	if (!bSwitchingWeapon)
	{
		ApplyActiveWeapon(true);
	}
	ForceNetUpdate();
}

AMW19WeaponPickup* AMW19Character::SpawnDroppedWeapon(UWeaponReceiverDataAsset* Weapon, int32 InAmmoInMagazine, int32 InReserveAmmo)
{
	return SpawnDroppedWeaponWithParts(Weapon, {}, InAmmoInMagazine, InReserveAmmo);
}

AMW19WeaponPickup* AMW19Character::SpawnDroppedWeaponWithParts(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, int32 InAmmoInMagazine, int32 InReserveAmmo)
{
	if (!HasAuthority() || !Weapon || !GetWorld())
	{
		return nullptr;
	}
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	const FVector Fwd = Yaw.Vector();
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	// A la altura del pecho, un poco adelante: se cae de las manos hacia adelante.
	const FVector Loc = GetActorLocation() + Fwd * 40.f + FVector(0.f, 0.f, HalfHeight * 0.35f);
	const FTransform T(FRotator(0.f, Yaw.Yaw + 75.f, 0.f), Loc);

	AMW19WeaponPickup* P = GetWorld()->SpawnActorDeferred<AMW19WeaponPickup>(AMW19WeaponPickup::StaticClass(), T, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P)
	{
		return nullptr;
	}
	P->InitPickup(Weapon, InAmmoInMagazine, InReserveAmmo, true);
	P->Parts = Parts;
	P->FinishSpawning(T);
	P->SetLifeSpan(60.f); // como en MW19 (weapons.gsc, deletepickupafterawhile)
	if (P->CollisionBox && P->CollisionBox->IsSimulatingPhysics())
	{
		P->CollisionBox->SetPhysicsLinearVelocity(GetVelocity() * 0.5f + Fwd * 160.f + FVector(0.f, 0.f, 120.f));
		P->CollisionBox->SetPhysicsAngularVelocityInDegrees(FVector(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-90.f, 90.f)));
	}

	// Tope de armas tiradas: se borra la más vieja.
	DroppedWeaponsQueue.RemoveAll([](const TWeakObjectPtr<AMW19WeaponPickup>& W) { return !W.IsValid(); });
	DroppedWeaponsQueue.Add(P);
	while (MaxDroppedWeapons > 0 && DroppedWeaponsQueue.Num() > MaxDroppedWeapons)
	{
		if (AMW19WeaponPickup* Old = DroppedWeaponsQueue[0].Get())
		{
			Old->Destroy();
		}
		DroppedWeaponsQueue.RemoveAt(0);
	}
	return P;
}

AMW19WeaponPickup* AMW19Character::DropWeaponOnDeath(const FVector& ShotDir)
{
	const int32 Slot = GetGunSlot(); // con el cuchillo o los puños en la mano, la de fuego que llevaba
	if (!HasAuthority() || !WeaponSlots.IsValidIndex(Slot)) return nullptr;
	FMW19WeaponSlot& Held = WeaponSlots[Slot];
	if (!Held.HasWeapon()) return nullptr;
	// Munición: la del componente si esta máquina la lleva (bot / jugador del servidor); si no, la última replicada del slot.
	int32 Mag = Held.AmmoInMagazine, Reserve = Held.ReserveAmmo;
	if (WeaponComponent && OwnsAmmoState() && Slot == ActiveWeaponSlot)
	{
		Mag = WeaponComponent->GetAmmoInMagazine();
		Reserve = WeaponComponent->GetReserveAmmo();
	}
	AMW19WeaponPickup* P = SpawnDroppedWeaponWithParts(Held.Weapon, Held.Parts, Mag, Reserve); // -1 = lleno / reserva inicial (como en el slot)
	if (P)
	{
		// Sale de donde estaba el arma en las manos (si hay arma TP), con la inercia del cuerpo y un empujón en la dirección del tiro.
		if (ThirdPersonWeapon)
		{
			FBox B(ForceInit);
			for (const USkeletalMeshComponent* C : ThirdPersonWeapon->GetAllMeshComponents()) { if (C) B += C->Bounds.GetBox(); }
			const FVector At = B.IsValid ? B.GetCenter() : ThirdPersonWeapon->GetActorLocation();
			P->SetActorLocationAndRotation(At, FRotator(0.f, ThirdPersonWeapon->GetActorRotation().Yaw + 90.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (P->CollisionBox && P->CollisionBox->IsSimulatingPhysics())
		{
			P->CollisionBox->SetPhysicsLinearVelocity(GetVelocity() + ShotDir.GetSafeNormal() * 120.f + FVector(0.f, 0.f, 60.f));
		}
		UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s suelta %s (balas %d + %d) en %s"), *GetName(), *Held.Weapon->WeaponName.ToString(), Mag, Reserve, *P->GetActorLocation().ToCompactString());
	}
	// El slot queda vacío (el cuerpo ya no la tiene; nadie la puede duplicar).
	Held = FMW19WeaponSlot();
	return P;
}

// ---------------- Input (creado por código) ----------------

void AMW19Character::EnsureInventoryInput()
{
	if (InventoryMappingContext)
	{
		return;
	}
	auto MakeAction = [this](const TCHAR* Name)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = EInputActionValueType::Boolean;
		return A;
	};
	InteractAction = MakeAction(TEXT("IA_Interact_Runtime"));
	SwitchWeaponAction = MakeAction(TEXT("IA_SwitchWeapon_Runtime"));
	WeaponSlot1Action = MakeAction(TEXT("IA_WeaponSlot1_Runtime"));
	WeaponSlot2Action = MakeAction(TEXT("IA_WeaponSlot2_Runtime"));
	WeaponSlot3Action = MakeAction(TEXT("IA_WeaponSlot3_Runtime"));
	WeaponSlot4Action = MakeAction(TEXT("IA_WeaponSlot4_Runtime"));
	MeleeAction = MakeAction(TEXT("IA_Melee_Runtime"));
	LethalAction = MakeAction(TEXT("IA_Lethal_Runtime"));
	TacticalAction = MakeAction(TEXT("IA_Tactical_Runtime"));
	InventoryMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Inventory_Runtime"));
	InventoryMappingContext->MapKey(InteractAction, EKeys::F);
	InventoryMappingContext->MapKey(InteractAction, EKeys::Gamepad_FaceButton_Left);
	InventoryMappingContext->MapKey(SwitchWeaponAction, EKeys::MouseScrollUp);
	InventoryMappingContext->MapKey(SwitchWeaponAction, EKeys::MouseScrollDown);
	InventoryMappingContext->MapKey(SwitchWeaponAction, EKeys::Gamepad_FaceButton_Top);
	InventoryMappingContext->MapKey(WeaponSlot1Action, EKeys::One);
	InventoryMappingContext->MapKey(WeaponSlot2Action, EKeys::Two);
	InventoryMappingContext->MapKey(WeaponSlot3Action, EKeys::Three);
	InventoryMappingContext->MapKey(WeaponSlot4Action, EKeys::Four);
	// Cuerpo a cuerpo: las teclas de MW19 en PC (E y el botón 5 del mouse), V por costumbre de otros CoD, y R3 en el control.
	for (const FKey& K : { EKeys::E, EKeys::V, EKeys::ThumbMouseButton2, EKeys::Gamepad_RightThumbstick }) InventoryMappingContext->MapKey(MeleeAction, K);
	// Equipo, también con las teclas de MW19 en PC: letal en G o apretando la rueda (R1 en el control), táctica en Q (L1).
	for (const FKey& K : { EKeys::G, EKeys::MiddleMouseButton, EKeys::Gamepad_RightShoulder }) InventoryMappingContext->MapKey(LethalAction, K);
	for (const FKey& K : { EKeys::Q, EKeys::Gamepad_LeftShoulder }) InventoryMappingContext->MapKey(TacticalAction, K);
}

static void AddInventoryMappingContext(APawn* Pawn, UInputMappingContext* Context)
{
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !Context || !PC->GetLocalPlayer())
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		if (!Subsystem->HasMappingContext(Context))
		{
			Subsystem->AddMappingContext(Context, 1);
		}
	}
}

// ---------------- Prueba sin jugador: arma en el piso delante ----------------

static FAutoConsoleCommandWithWorldAndArgs GSpawnWeaponPickupCommand(
	TEXT("cg_spawnWeapon"),
	TEXT("Pone un arma en el piso delante del jugador: cg_spawnWeapon <AR15|Kastov762|ruta /Game/...> [distancia cm] [balas cargador] [reserva]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1) return;
		APlayerController* PC = World->GetFirstPlayerController();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn || !Pawn->HasAuthority()) { UE_LOG(LogKeeper, Warning, TEXT("[PICKUP] cg_spawnWeapon solo en el servidor.")); return; }
		const FString Path = Args[0].StartsWith(TEXT("/")) ? Args[0] : FString::Printf(TEXT("/Game/_main/DA_Weapon_%s.DA_Weapon_%s"), *Args[0], *Args[0]);
		UWeaponReceiverDataAsset* Data = LoadObject<UWeaponReceiverDataAsset>(nullptr, *Path);
		if (!Data) { UE_LOG(LogKeeper, Warning, TEXT("[PICKUP] No existe %s"), *Path); return; }
		const float Dist = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 120.f;
		// 5º argumento "all": una delante de cada personaje (para probar en red con clientes).
		const bool bAll = Args.Num() > 4 && Args[4] == TEXT("all");
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			APawn* Target = *It;
			if (!bAll && Target != Pawn) continue;
			const FRotator Yaw(0.f, Target->GetControlRotation().Yaw, 0.f);
			const FTransform T(FRotator(0.f, Yaw.Yaw + 90.f, 0.f), Target->GetActorLocation() + Yaw.Vector() * Dist + FVector(0.f, 0.f, 30.f));
			AMW19WeaponPickup* P = World->SpawnActorDeferred<AMW19WeaponPickup>(AMW19WeaponPickup::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!P) continue;
			P->InitPickup(Data, Args.Num() > 2 ? FCString::Atoi(*Args[2]) : -1, Args.Num() > 3 ? FCString::Atoi(*Args[3]) : -1, false);
			P->FinishSpawning(T);
		}
	}));

// ---------------- Prueba: equipar un arma directo en un slot ----------------

static FAutoConsoleCommandWithWorldAndArgs GGiveWeaponCommand(
	TEXT("cg_giveWeapon"),
	TEXT("Equipa un arma en la mano: cg_giveWeapon <MP5|AR15|Kastov762|ruta /Game/...> [slot 0|1, por defecto el activo] [all = todos los personajes] [first = con raise_first] [DA_wp_... = pieza de la armería, una o más]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1) return;
		APlayerController* PC = World->GetFirstPlayerController();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn || !Pawn->HasAuthority()) { UE_LOG(LogKeeper, Warning, TEXT("[PICKUP] cg_giveWeapon solo en el servidor.")); return; }
		const FString Path = Args[0].StartsWith(TEXT("/")) ? Args[0] : FString::Printf(TEXT("/Game/_main/DA_Weapon_%s.DA_Weapon_%s"), *Args[0], *Args[0]);
		UWeaponReceiverDataAsset* Data = LoadObject<UWeaponReceiverDataAsset>(nullptr, *Path);
		if (!Data) { UE_LOG(LogKeeper, Warning, TEXT("[PICKUP] No existe %s"), *Path); return; }
		const int32 Slot = Args.Num() > 1 && Args[1].IsNumeric() ? FCString::Atoi(*Args[1]) : -1;
		const bool bFirst = Args.Contains(TEXT("first"));
		const bool bAll = Args.Contains(TEXT("all"));
		TArray<TObjectPtr<UWeaponPartDataAsset>> Parts;
		for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : Data->AvailableParts)
		{
			if (Args.Contains(Ref.GetAssetName())) Parts.Add(Ref.LoadSynchronous());
		}
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			if (!bAll && *It != Pawn) continue;
			if (bFirst) It->ResetFirstEquipForTest();
			It->GiveWeaponWithParts(Data, Parts, Slot);
			UE_LOG(LogKeeper, Log, TEXT("[PICKUP] %s recibe %s en slot %d"), *It->GetName(), *Data->GetName(), Slot);
		}
	}));

void AMW19Character::LogFireFrame(float DeltaTime)
{
	if (CVarFireLog.GetValueOnGameThread() == 0 || !IsLocalHuman() || FireLogTime > 1.2f || !FirstPersonCamera)
	{
		return;
	}
	FVector2D Tip(0.f, 0.f);
	float Angle = 0.f, Miss = 0.f;
	GetGunScreenLine(Tip, Angle, Miss);
	const FRotator Ctrl = GetControlRotation();
	const FRotator Shake = (FirstPersonCamera->GetComponentRotation() - Ctrl).GetNormalized();
	const FTransform Arms = FirstPersonArmsMesh ? FirstPersonArmsMesh->GetRelativeTransform() : FTransform::Identity;
	const UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	// Muñecas: izquierda en espacio de cámara (lo que se ve) y las dos en espacio de los brazos (solo animación + IK, sin el golpe).
	FVector LHand = FVector::ZeroVector, LHandArms = FVector::ZeroVector, RHandArms = FVector::ZeroVector;
	if (FirstPersonArmsMesh)
	{
		LHandArms = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_le"), RTS_Component).GetLocation();
		RHandArms = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_ri"), RTS_Component).GetLocation();
		LHand = Arms.TransformPosition(LHandArms);
	}
	UE_LOG(LogKeeper, Display, TEXT("[FIRELOG] F t=%.4f dt=%.4f since=%.3f shot=%d ads=%.2f pitch=%.3f yaw=%.3f aimd=(%.4f,%.4f) kick=(%.4f,%.4f) pend=(%.3f,%.3f) shake=(%.3f,%.3f,%.3f) tip=(%.2f,%.2f) ang=%.2f arms=(%.2f,%.2f,%.2f|%.2f,%.2f,%.2f) act=%d at=%.3f aw=%.2f lh=(%.2f,%.2f,%.2f) lha=(%.2f,%.2f,%.2f) rha=(%.2f,%.2f,%.2f) gk=%.2f wr=%.2f vz=%.2f foco=%.2f ref=%.3f,%.3f,%.3f play=(%.2f,%.2f,%.2f) vkx=%.3f sk=%.3f"),
		GetWorld()->GetTimeSeconds(), DeltaTime, FireLogTime, FireLogShots, FirstPersonCamera->GetADSAlpha(), Ctrl.Pitch, Ctrl.Yaw,
		FireLogAimDelta.Y, FireLogAimDelta.X, FireLogKick.Y, FireLogKick.X, PendingAimKick.Y, PendingAimKick.X,
		Shake.Pitch, Shake.Yaw, Shake.Roll, Tip.X, Tip.Y, Angle,
		Arms.GetLocation().X, Arms.GetLocation().Y, Arms.GetLocation().Z, Arms.Rotator().Pitch, Arms.Rotator().Yaw, Arms.Rotator().Roll,
		AnimInst ? (int32)AnimInst->CurrentAction : -1, AnimInst ? AnimInst->ActionTimeElapsed : 0.f, AnimInst ? AnimInst->GetActionWeight() : 0.f,
		LHand.X, LHand.Y, LHand.Z, LHandArms.X, LHandArms.Y, LHandArms.Z, RHandArms.X, RHandArms.Y, RHandArms.Z, GunKickAngle.Y, HipWristAngle.Y, VmKickPos.Z,
		CurrentWeapon ? FirstPersonCamera->GetComponentTransform().InverseTransformPosition(CurrentWeapon->GetAimFocusTransform().GetLocation()).X : 0.f,
		ADSFocusRef.X, ADSFocusRef.Y, ADSFocusRef.Z, GunPlay.X, GunPlay.Y, GunPlay.Z, VmKickPos.X, ShoulderKick);
}

// ---------------- Kick visual del arma por tiro ----------------
// Medido en el video de MW (M4 en ADS, 00-07-40 18.2-20.6 s): el aro del alza salta ±3 px (a 640 de ancho) en cada tiro,
// al azar y volviendo enseguida; nuestro arma quedaba quieta (±0.5 px, igual en todos los tiros = robótico).
// Es solo visual: gira el viewmodel alrededor del ojo, así alza y guión se mueven juntos (no desalinea la mira) y la
// bala sigue saliendo por la mira.
static TAutoConsoleVariable<float> CVarGunKickADS(TEXT("cg_gunKickADS"), -1.f,
	TEXT("Grados del kick visual del arma por tiro en ADS (al azar, vuelve solo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristKick(TEXT("cg_hipWristKick"), 3.f,
	TEXT("Cadera: grados que el arma pega hacia arriba en la muñeca derecha por tiro (la mano sigue al arma por el IK; el codo y el brazo absorben). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsKickRiseMs(TEXT("cg_adsKickRiseMs"), 14.f, TEXT("ADS: el golpe hacia el ojo sube en este tiempo (ms, constante de tiempo) en vez de saltar de un cuadro a otro. 0 = salto seco (como antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHipWristPivotLeft(TEXT("cg_hipWristPivotLeft"), 1,
	TEXT("Cadera: 1 = el sacudón del arma gira alrededor de la muñeca IZQUIERDA (la que sostiene el guardamanos y aguanta el retroceso; la derecha queda suelta y oscila); 0 = muñeca derecha (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristSide(TEXT("cg_hipWristSide"), 0.8f, TEXT("Cadera: cuánto del golpe de la muñeca va de costado (por la tabla de la ráfaga), respecto del de arriba."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristRoll(TEXT("cg_hipWristRoll"), 0.6f, TEXT("Cadera: torsión al azar del arma en la muñeca, respecto del golpe de arriba."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristFreq(TEXT("cg_hipWristFreq"), 12.f, TEXT("Cadera: frecuencia (Hz) del resorte de la muñeca (rápido: el sacudón es seco)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristDamping(TEXT("cg_hipWristDamping"), 0.45f, TEXT("Cadera: amortiguación del resorte de la muñeca."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipArmKickScale(TEXT("cg_hipArmKickScale"), 0.5f, TEXT("Cadera: fracción del giro del viewmodel entero desde el hombro que queda (el brazo absorbe; el golpe lo lleva la muñeca)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarGunKickHip(TEXT("cg_gunKickHip"), -1.f,
	TEXT("Grados del kick visual del arma por tiro en cadera."), ECVF_Default);
static TAutoConsoleVariable<float> CVarGunKickFreq(TEXT("cg_gunKickFreq"), -1.f,
	TEXT("Frecuencia (Hz) del resorte del kick visual."), ECVF_Default);
static TAutoConsoleVariable<float> CVarGunKickDamping(TEXT("cg_gunKickDamping"), -1.f,
	TEXT("Amortiguación del kick visual (1 = sin rebote)."), ECVF_Default);

// Retroceso del viewmodel como cadena de resortes (masa-amortiguador, ningún lerp): cada tiro inyecta VELOCIDAD a un
// resorte de posición (atrás contra el hombro, un poco arriba) y a uno de rotación (pitch arriba, yaw de una tabla de
// dispersión armada al empezar la ráfaga, algo de roll), y los resortes lo devuelven al centro solos.
// Fulcro: en cadera el hombro derecho (j_shoulder_ri / j_clavicle_ri si están, si no cg_vmPivot); en ADS el poste de
// la mira (tag_weapon_focus): MW19 cuadro a cuadro (Ghost) el poste se despega ~10 px y el alza se mueve más libre.
// Lo de atrás en X en ADS es el "eye relief": ahí el tiro no inyecta velocidad sino que mueve la posición de una (golpe
// seco medido en MW19) con un tope suave, y un resorte propio del ADS (ViewmodelPosFreqHzADS) la devuelve sin rebote.
static TAutoConsoleVariable<float> CVarVmKickBack(TEXT("cg_vmKickBack"), -1.f, TEXT("Retroceso del arma hacia el cuerpo por tiro en cadera (cm de pico aprox.)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmKickBackADS(TEXT("cg_vmKickBackADS"), -1.f, TEXT("Retroceso del arma hacia el ojo por tiro en ADS (cm, eye relief)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmKickUp(TEXT("cg_vmKickUp"), -1.f, TEXT("Salto del arma hacia arriba por tiro (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmKickRoll(TEXT("cg_vmKickRoll"), -1.f, TEXT("Roll al azar del arma por tiro en cadera (grados; en ADS x0,3)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmPosFreq(TEXT("cg_vmPosFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte de posición del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmPosDamping(TEXT("cg_vmPosDamping"), -1.f, TEXT("Amortiguación del resorte de posición (1 = sin rebote)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarVmPivot(TEXT("cg_vmPivot"), TEXT("-6,12,-16"), TEXT("Hombro (fulcro del retroceso en cadera) en espacio de cámara, cm X,Y,Z, si los brazos no tienen hueso de hombro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmPivotADSFocus(TEXT("cg_vmPivotADSFocus"), 1.f, TEXT("En ADS el fulcro va al poste de la mira (1) o queda en el hombro (0)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarVmPosFreqADS(TEXT("cg_vmPosFreqADS"), -1.f, TEXT("Frecuencia (Hz) del resorte de posición del arma en ADS (0 = la de cadera)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmPosDampingADS(TEXT("cg_vmPosDampingADS"), -1.f, TEXT("Amortiguación del resorte de posición en ADS (1 = sin rebote)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmKickBackADSMax(TEXT("cg_vmKickBackADSMax"), -1.f, TEXT("Tope suave (cm) de cuánto se acerca el arma al ojo en ADS (0 = sin tope)."), ECVF_Default);

static FVector ParseVmVec(const FString& S)
{
	TArray<FString> P; S.ParseIntoArray(P, TEXT(","), true);
	return P.Num() == 3 ? FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])) : FVector::ZeroVector;
}

// Resorte de posición del viewmodel: el de cadera mezclado con el propio del ADS según el alpha del ADS.
static void GetVmPosSpring(const FWeaponFeelStats& F, float ADSAlpha, float StiffADS, float& OutOmega, float& OutZeta)
{
	const float HipHz = FMath::Max(FeelOv(CVarVmPosFreq, F.ViewmodelPosFreqHz), 0.1f);
	const float HipZeta = FMath::Clamp(FeelOv(CVarVmPosDamping, F.ViewmodelPosDamping), 0.05f, 2.f);
	const float AdsHz = FeelOv(CVarVmPosFreqADS, F.ViewmodelPosFreqHzADS);
	if (AdsHz <= 0.f)
	{
		OutOmega = 2.f * PI * HipHz * StiffADS;
		OutZeta = HipZeta;
		return;
	}
	OutOmega = 2.f * PI * FMath::Lerp(HipHz, FMath::Max(AdsHz, 0.1f), ADSAlpha);
	OutZeta = FMath::Lerp(HipZeta, FMath::Clamp(FeelOv(CVarVmPosDampingADS, F.ViewmodelPosDampingADS), 0.05f, 2.f), ADSAlpha);
}

// Tope suave: lineal hasta el 75 % de Max y de ahí se acerca a Max sin pasarlo (pendiente continua).
static float SoftLimitCm(float D, float Max)
{
	if (Max <= 0.f || D <= 0.75f * Max)
	{
		return D;
	}
	const float Knee = 0.75f * Max, Room = Max - Knee;
	return Knee + Room * (1.f - FMath::Exp(-(D - Knee) / Room));
}

static TAutoConsoleVariable<float> CVarHipRecoveryDelay(TEXT("cg_hipRecoveryDelay"), -1.f, TEXT("Cadera: segundos desde el último tiro hasta que el arma empieza a volver. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipRecoveryOmega(TEXT("cg_hipRecoveryOmega"), -1.f, TEXT("Cadera: frecuencia (rad/s) de la vuelta a la pose base (más bajo = más lento). -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipRecoveryDamping(TEXT("cg_hipRecoveryDamping"), -1.f, TEXT("Cadera: amortiguación de la vuelta a la pose base. -1 = stats del arma."), ECVF_Default);

static TAutoConsoleVariable<float> CVarHipRiseMax(TEXT("cg_hipRiseMax"), -1.f, TEXT("Cadera: techo de lo que sube el brazo (pitch y Z) en ráfaga, en golpes de un tiro. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristRiseMax(TEXT("cg_hipWristRiseMax"), -1.f, TEXT("Cadera: techo del cabeceo sostenido de la muñeca en ráfaga, en golpes de un tiro. -1 = stats del arma."), ECVF_Default);

static TAutoConsoleVariable<float> CVarHipRiseBurstMax(TEXT("cg_hipRiseBurstMax"), -1.f, TEXT("Cadera: techo del giro del brazo y Z desde el segundo tiro de la ráfaga, en golpes de un tiro. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipWristBurstMax(TEXT("cg_hipWristBurstMax"), -1.f, TEXT("Cadera: techo del cabeceo sostenido de la muñeca desde el segundo tiro de la ráfaga, en golpes de un tiro. -1 = stats del arma."), ECVF_Default);

float AMW19Character::GetHipRecoveryAlpha() const
{
	const float Delay = FMath::Max(FeelOv(CVarHipRecoveryDelay, CurrentFeel.HipRecoveryDelaySec), 0.f);
	const float Since = GetWorld() ? (float)GetWorld()->GetTimeSeconds() - LastSagShotTime : 100.f;
	return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Since - Delay) / 0.06f, 0.f, 1.f));
}

// Cuánto entra de un golpe nuevo según lo ya acumulado en esa dirección (en cadera el arma llega a un tope blando y queda
// ahí durante la ráfaga, en vez de irse acumulando con un resorte lento). Max = desplazamiento tope.
static float HipHeadroom(float Current, float Max, float ADSAlpha)
{
	return Max > KINDA_SMALL_NUMBER ? FMath::Lerp(FMath::Clamp(1.f - Current / Max, 0.f, 1.f), 1.f, ADSAlpha) : 1.f;
}

void AMW19Character::AddGunKickImpulse()
{
	if (IsShotMotionActive())
	{
		ShotMotionFire();
		LastSagShotTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		return;
	}
	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const float Amp = FMath::Lerp(FeelOv(CVarGunKickHip, CurrentFeel.KickRotHip), FeelOv(CVarGunKickADS, CurrentFeel.KickRotADS), ADSAlpha);
	const float StiffADS = FMath::Lerp(1.f, FMath::Max(CurrentFeel.ADSStiffnessMultiplier, 0.1f), FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f);
	// En cadera: HipRecoveryOmega del arma (retorno pesado); en ADS: frecuencia propia del arma.
	const float HipOmega = FMath::Max(FeelOv(CVarHipRecoveryOmega, CurrentFeel.HipRecoveryOmega), 0.5f);
	const float StackMax = FMath::Max(CurrentFeel.HipKickStackMax, 0.1f);
	const float FirstRiseMax = FMath::Clamp(FeelOv(CVarHipRiseMax, CurrentFeel.HipRiseStackMax), 0.1f, StackMax);
	const float WristRiseMax = FMath::Clamp(FeelOv(CVarHipWristRiseMax, CurrentFeel.HipWristRiseStackMax), 0.1f, StackMax);
	const float BaseRotOmega = 2.f * PI * FMath::Max(FeelOv(CVarGunKickFreq, CurrentFeel.ViewmodelRotFreqHz), 0.1f) * StiffADS;
	const float Omega = FMath::Lerp(HipOmega, BaseRotOmega, ADSAlpha);
	float BasePosOmega, ZetaP;
	GetVmPosSpring(CurrentFeel, ADSAlpha, StiffADS, BasePosOmega, ZetaP);
	const float OmegaP = FMath::Lerp(HipOmega, BasePosOmega, ADSAlpha);
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// Tabla de dispersión lateral de la ráfaga: un paseo al azar suave, nuevo en cada ráfaga.
	if (Now - LastSagShotTime > 0.3f || VmKickBurstTable.Num() == 0)
	{
		VmKickBurstTable.SetNum(64);
		float S = FMath::FRandRange(-0.5f, 0.5f);
		for (float& V : VmKickBurstTable) { S = FMath::Clamp(S * 0.7f + FMath::FRandRange(-0.6f, 0.6f), -1.f, 1.f); V = S; }
		VmKickBurstShot = 0;
	}
	const float Side = VmKickBurstTable[VmKickBurstShot++ % VmKickBurstTable.Num()];
	// Techos verticales de cadera: 1 en el primer tiro (golpe entero) y baja tiro a tiro hacia los de ráfaga (*Burst*).
	const int32 PrevShots = VmKickBurstShot - 1;
	const float FirstShotW = FMath::Exp(-0.5f * PrevShots);
	const float RiseMax = FMath::Lerp(FMath::Clamp(FeelOv(CVarHipRiseBurstMax, CurrentFeel.HipRiseBurstMax), 0.05f, FirstRiseMax), FirstRiseMax, FirstShotW);
	// Rotación (yaw, pitch): impulso directo 100% desde el primer tiro (sin filtro previo que disipe energía).
	// Cadera: ~43 °/s equivalente en pitch/roll; ADS: ~1.3-2.0° de pitch por disparo sin bloquearse.
	const float ArmScale = FMath::Lerp(FMath::Clamp(CVarHipArmKickScale.GetValueOnGameThread(), 0.f, 1.f), 1.f, ADSAlpha);
	const float HipGunKickGain = FMath::Lerp(2.8f, 1.95f, ADSAlpha);
	const float PitchKick = FMath::FRandRange(0.75f, 1.1f) * Amp * Omega * ArmScale * HipGunKickGain;
	// Yaw y roll con la frecuencia más lenta del desfase por eje: impulso escalado igual, mismo pico.
	const float Lat = MW19WeaponMotion::GetRecoilAxisLateralScale();
	const float YawKick = Side * Amp * Omega * Lat * ArmScale * FMath::Lerp(1.2f, 1.4f, ADSAlpha);
	GunKickVel += FVector2D(YawKick * HipHeadroom(GunKickAngle.X * FMath::Sign(YawKick), Amp * ArmScale * 1.2f, ADSAlpha), PitchKick * HipHeadroom(GunKickAngle.Y, RiseMax * Amp * ArmScale * HipGunKickGain, ADSAlpha));
	{
		const float WK = CVarHipWristKick.GetValueOnGameThread() * (1.f - ADSAlpha);
		const float WOmega = 2.f * PI * FMath::Max(CVarHipWristFreq.GetValueOnGameThread(), 0.1f);
		// Arriba siempre; de costado y torcido al azar (MW19, M4 de cadera: el arma se va de costado y la muñeca izquierda rota).
		if (WK > 0.f)
		{
			const FVector Kick = FVector(Side * CVarHipWristSide.GetValueOnGameThread(), FMath::FRandRange(0.8f, 1.15f), FMath::FRandRange(-1.f, 1.f) * CVarHipWristRoll.GetValueOnGameThread()) * WK;
			// Una parte queda sostenida (HipWristHold, vuelve con HipRecovery*); el resto es el sacudón seco. Antes todo
			// volvía con el resorte de 12 Hz de la muñeca: de vuelta en la pose base ~0,1 s después del último tiro.
			const float Share = FMath::Clamp(CurrentFeel.HipWristHoldShare, 0.f, 1.f);
			// De costado y torcido no se acumula más que un golpe entero: solo el de arriba llega a HipWristRiseStackMax.
			// El techo de arriba baja tiro a tiro de WristRiseMax (primero, golpe entero) a HipWristBurstRiseMax.
			const float BurstMax = FMath::Clamp(FeelOv(CVarHipWristBurstMax, CurrentFeel.HipWristBurstRiseMax), 0.05f, WristRiseMax);
			const float MaxHold = WK * Share * FMath::Lerp(BurstMax, WristRiseMax, FirstShotW);
			const float MaxSide = WK * Share * CVarHipWristSide.GetValueOnGameThread(), MaxRoll = WK * Share * CVarHipWristRoll.GetValueOnGameThread();
			HipWristHold += Kick * Share;
			if (PrevShots > 0 && BurstMax < WristRiseMax)
			{
				HipWristHold.Y = SoftLimitCm(HipWristHold.Y, MaxHold);
			}
			HipWristHold = FVector(FMath::Clamp(HipWristHold.X, -MaxSide, MaxSide), FMath::Clamp(HipWristHold.Y, -MaxHold, MaxHold), FMath::Clamp(HipWristHold.Z, -MaxRoll, MaxRoll));
			HipWristHoldVel = FVector::ZeroVector;
			HipWristVel += Kick * ((1.f - Share) * WOmega);
		}
	}
	const float RollKick = FMath::FRandRange(-1.f, 1.f) * FeelOv(CVarVmKickRoll, CurrentFeel.KickRollHip) * FMath::Lerp(2.2f, CurrentFeel.KickRollADSScale * 1.6f, ADSAlpha);
	VmKickRollVel += RollKick * HipHeadroom(VmKickRoll * FMath::Sign(RollKick), FeelOv(CVarVmKickRoll, CurrentFeel.KickRollHip), ADSAlpha) * Omega * Lat;
	// Posición (X adelante, Y derecha, Z arriba, espacio de cámara): impulso directo en X/Z desde el primer frame.
	const float JitBack = FMath::FRandRange(0.88f, 1.12f);
	const float JitUp = FMath::FRandRange(0.88f, 1.12f);
	const float BackHip = FeelOv(CVarVmKickBack, CurrentFeel.KickBackHip) * (1.f - ADSAlpha);
	const float BackADS = FeelOv(CVarVmKickBackADS, CurrentFeel.KickBackADS) * ADSAlpha;
	const float UpKick = FeelOv(CVarVmKickUp, CurrentFeel.KickUp) * 1.45f;
	VmKickPosVel += FVector(-BackHip * JitBack * 1.45f * HipHeadroom(-VmKickPos.X, StackMax * BackHip * 1.45f, ADSAlpha),
		Side * 0.15f * FMath::FRandRange(0.85f, 1.15f), UpKick * JitUp * HipHeadroom(VmKickPos.Z, RiseMax * UpKick, ADSAlpha)) * OmegaP;
	if (BackADS > 0.f)
	{
		// SoftLimitCm amplio en ADS para que el arma patee hacia atrás (-X) en toda la ráfaga sin bloquearse.
		const float MaxADS = FMath::Max(FeelOv(CVarVmKickBackADSMax, CurrentFeel.ADSKickBackMaxCm), 6.5f) * ADSAlpha;
		const float TargetX = -SoftLimitCm(FMath::Max(-VmKickPos.X, 0.f) + BackADS * JitBack, MaxADS);
		const float DeltaX = TargetX - VmKickPos.X;
		const float RiseScale = CVarAdsKickRiseMs.GetValueOnGameThread() > 0.f ? 2.4f : 3.0f;
		VmKickPosVel.X += DeltaX * OmegaP * RiseScale;
	}
	// MW19 (M4 ADS, video 2026-11-28): en ráfaga la vista sube y el arma se queda atrás, el poste de la mira queda
	// 0-30 px (1080p) DEBAJO del centro. Cada tiro hunde la mira un poco; al soltar vuelve.
	ADSSightSagTarget = FMath::Min(ADSSightSagTarget + FeelOv(CVarADSSightSagPerShot, CurrentFeel.ADSSightSagPerShotDeg) * ADSAlpha,
		FeelOv(CVarADSSightSagMax, CurrentFeel.ADSSightSagMaxDeg));
	LastSagShotTime = Now;
	AddGunPlayImpulse();
}

void AMW19Character::AddViewmodelImpulse(const FVector& PosVelCm, const FVector& RotVelDeg)
{
	VmKickPosVel += PosVelCm;
	GunKickVel += FVector2D(RotVelDeg.Y, RotVelDeg.X);
	VmKickRollVel += RotVelDeg.Z;
}


// Animaciones de postura de IW: tirarse (prone_drop) y arrastrarse (crawl_in + loop f/l/r). Solo mueven el viewmodel
// entero (tag_ads -> VmStanceOffset, aplicado en ApplyGunKick) y la cámara (tag_camera -> StanceCamOffset).
void AMW19Character::UpdateStanceAnims(float DeltaTime)
{
	using namespace MW19Stance;
	const float AnimScale = CVarStanceAnim.GetValueOnGameThread();
	const UMW19MovementComponent* Move = GetMW19Movement();
	const bool bProne = AnimScale > 0.f && Move && Move->IsProne();
	if (bProne && !bStanceWasProne) { StanceDropTime = 0.f; }
	bStanceWasProne = bProne;
	StanceDropTime += DeltaTime;

	const FVector LocalVel = GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
	const float Speed = (float)LocalVel.Size2D();
	const bool bCrawling = bProne && Speed > 15.f;
	const float InDur = Duration(CrawlIn);
	CrawlInTime = FMath::FInterpConstantTo(CrawlInTime, bCrawling ? InDur : 0.f, DeltaTime, 1.f);
	CrawlLoopW = FMath::FInterpConstantTo(CrawlLoopW, (bCrawling && CrawlInTime >= InDur - KINDA_SMALL_NUMBER) ? 1.f : 0.f, DeltaTime, 4.f);
	const float ProneSpeed = (Move && Move->ProneSpeed > 1.f) ? Move->ProneSpeed : 150.f;
	// Hacia atrás el loop de adelante corre al revés.
	CrawlPhase += DeltaTime * (Speed / ProneSpeed) * (LocalVel.X < -1.f ? -1.f : 1.f);

	FTransform Ads = FTransform::Identity, Cam = FTransform::Identity, A, C;
	if (StanceDropTime < Duration(Drop))
	{
		Sample(Drop, StanceDropTime, false, A, C);
		Ads = A; Cam = C;
	}
	if (CrawlInTime > 0.f || CrawlLoopW > 0.f)
	{
		FTransform InA, InC;
		Sample(CrawlIn, CrawlInTime, false, InA, InC);
		FTransform Crawl = InA, CrawlCam = InC;
		if (CrawlLoopW > 0.f)
		{
			// Mezcla de los tres loops por dirección (sin loop de atrás: adelante al revés).
			// Los pesos se suavizan (~0,25 s) y sin velocidad se mantienen: si saltaran de golpe (al frenar o al cambiar de
			// dirección) el arma saltaba 13-19 cm en un cuadro, porque los loops van a poses muy distintas.
			if (Speed > 15.f)
			{
				const float TF = FMath::Abs((float)LocalVel.X), TL = FMath::Max(-(float)LocalVel.Y, 0.f), TR = FMath::Max((float)LocalVel.Y, 0.f);
				const FVector Target = FVector(TF, TL, TR) / FMath::Max(TF + TL + TR, KINDA_SMALL_NUMBER);
				CrawlDirW = FMath::VInterpConstantTo(CrawlDirW, Target, DeltaTime, 4.f);
			}
			const float WF = (float)CrawlDirW.X, WL = (float)CrawlDirW.Y, WR = (float)CrawlDirW.Z;
			const float Sum = FMath::Max(WF + WL + WR, KINDA_SMALL_NUMBER);
			FTransform FA, FC, LA, LC, RA, RC;
			Sample(CrawlF, CrawlPhase, true, FA, FC);
			Sample(CrawlL, CrawlPhase, true, LA, LC);
			Sample(CrawlR, CrawlPhase, true, RA, RC);
			FTransform LoopA = Blend(Blend(FA, LA, WL / FMath::Max(WF + WL, KINDA_SMALL_NUMBER)), RA, WR / Sum);
			FTransform LoopC = Blend(Blend(FC, LC, WL / FMath::Max(WF + WL, KINDA_SMALL_NUMBER)), RC, WR / Sum);
			const float LS = CVarCrawlLoopScale.GetValueOnGameThread();
			LoopA = MW19Stance::Scale(LoopA, LS); LoopC = MW19Stance::Scale(LoopC, LS);
			if (CVarCrawlLoopMode.GetValueOnGameThread() == 1)
			{
				Crawl = Compose(InA, MW19Stance::Scale(LoopA, CrawlLoopW));
				CrawlCam = Compose(InC, MW19Stance::Scale(LoopC, CrawlLoopW));
			}
			else
			{
				Crawl = Blend(InA, LoopA, CrawlLoopW);
				CrawlCam = Blend(InC, LoopC, CrawlLoopW);
			}
		}
		// Ajuste del arrastre (crawl_in + loops) medido contra el video, ver cg_crawlTransScale / cg_crawlRotScale.
		const float TransK = CVarCrawlTransScale.GetValueOnGameThread();
		const float RotK = CVarCrawlRotScale.GetValueOnGameThread();
		Crawl = FTransform(FQuat::Slerp(FQuat::Identity, Crawl.GetRotation(), RotK), Crawl.GetLocation() * TransK);
		CrawlCam.SetLocation(CrawlCam.GetLocation() * TransK);
		Ads = Compose(Ads, Crawl);
		Cam = Compose(Cam, CrawlCam);
	}
	Ads = MW19Stance::Scale(Ads, FMath::Max(AnimScale, 0.f));
	Cam = MW19Stance::Scale(Cam, FMath::Max(AnimScale, 0.f));

	// Salto y aterrizaje: animaciones genéricas de MW19 (iw8_vm_default_jump / _land; solo mueven tag_ads).
	{
		const bool bFalling = Move && Move->IsFalling();
		if (bFalling && !bStanceWasFalling && GetVelocity().Z > 100.f) { JumpAnimTime = 0.f; }
		if (!bFalling && bStanceWasFalling)
		{
			LandAnimTime = 0.f;
			const float FallMs = FMath::Max(-LastStanceFallZ, 0.f) / 100.f;
			LandAnimScale = FMath::Clamp(FallMs / FMath::Max(CVarLandAnimRefSpeed.GetValueOnGameThread(), 0.1f), 0.f, 1.5f);
		}
		bStanceWasFalling = bFalling;
		if (bFalling) { LastStanceFallZ = (float)GetVelocity().Z; }
		JumpAnimTime += DeltaTime; LandAnimTime += DeltaTime;
		const float ADSA = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
		const float AdsW = FMath::Lerp(1.f, FMath::Clamp(CVarJumpAnimAds.GetValueOnGameThread(), 0.f, 1.f), ADSA);
		if (JumpAnimTime < Duration(JumpC))
		{
			Sample(JumpC, JumpAnimTime, false, A, C);
			Ads = Compose(Ads, MW19Stance::Scale(A, CVarJumpAnim.GetValueOnGameThread() * AdsW));
		}
		if (LandAnimTime < Duration(LandC))
		{
			Sample(LandC, LandAnimTime, false, A, C);
			Ads = Compose(Ads, MW19Stance::Scale(A, CVarLandAnim.GetValueOnGameThread() * LandAnimScale * AdsW));
		}
	}
	const float Sign = CVarStanceAdsSign.GetValueOnGameThread() < 0.f ? -1.f : 1.f;
	VmStanceOffset = Sign < 0.f ? Ads.Inverse() : Ads;

	// Canteo del arma en ADS (video jump-crouch-prone-to-implement.mp4, 61,9-62,5 s): al llegar al ADS el arma gira de a
	// poco sobre la línea de mira (~0,3° -> 1,65° en 0,3 s, sentido horario) y la cámara queda nivelada. Todas las armas.
	{
		const float ADSA = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
		AdsCantTime = ADSA > 0.95f ? AdsCantTime + DeltaTime : FMath::Max(FMath::Min(AdsCantTime, CVarAdsCantTime.GetValueOnGameThread()) - DeltaTime, 0.f);
		const float CantDur = FMath::Max(CVarAdsCantTime.GetValueOnGameThread(), 0.01f);
		const float CantW = ADSA * FMath::Lerp(0.2f, 1.f, FMath::SmoothStep(0.f, 1.f, AdsCantTime / CantDur));
		const float CantDeg = CVarAdsCantDeg.GetValueOnGameThread() * CantW;
		if (FMath::Abs(CantDeg) > 1e-4f)
		{
			VmStanceOffset = Compose(VmStanceOffset, FTransform(FRotator(0.f, 0.f, CantDeg).Quaternion(), FVector::ZeroVector));
		}
	}

	// Pose del arma agachado (video jump-crouch-prone-to-implement.mp4, 40-47 s): igual para todas las armas. Sigue a la
	// transición de la cápsula (0 de pie, 1 agachado) y se apaga en ADS y cuerpo a tierra. Parado no cambia nada.
	{
		float CrouchA = 0.f;
		if (Move && GetCapsuleComponent())
		{
			const float Stand = Move->GetStandingCapsuleHalfHeight(), Crouch = Move->GetCrouchedHalfHeight();
			if (Stand - Crouch > 1.f) CrouchA = FMath::Clamp((Stand - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()) / (Stand - Crouch), 0.f, 1.f);
		}
		CrouchPoseProneW = FMath::FInterpConstantTo(CrouchPoseProneW, (Move && Move->IsProne()) ? 1.f : 0.f, DeltaTime, 4.f);
		const float ADSA = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
		const float W = CrouchA * (1.f - CrouchPoseProneW) * (1.f - ADSA);
		if (W > 0.f)
		{
			const FTransform CrouchT(FRotator(CVarCrouchGunPitch.GetValueOnGameThread(), CVarCrouchGunYaw.GetValueOnGameThread(), CVarCrouchGunRoll.GetValueOnGameThread()).Quaternion(),
				FVector(CVarCrouchGunX.GetValueOnGameThread(), CVarCrouchGunY.GetValueOnGameThread(), CVarCrouchGunZ.GetValueOnGameThread()));
			VmStanceOffset = Compose(VmStanceOffset, MW19Stance::Scale(CrouchT, W));
		}
	}
	if (FirstPersonCamera) { FirstPersonCamera->StanceCamOffset = Cam; }
}
static TAutoConsoleVariable<float> CVarInspectProcOff(TEXT("cg_inspectProcOff"), 1.f,
	TEXT("Inspect: cuánto se apagan la respiración, el juego de la mano y la deriva de la delantera (1 = del todo; el sway de giro queda a la mitad)."), ECVF_Default);

void AMW19Character::ApplyGunKick(float DeltaTime)
{
	if (!FirstPersonArmsMesh || DeltaTime <= 0.f)
	{
		return;
	}
	const float StiffADS = FMath::Lerp(1.f, FMath::Max(CurrentFeel.ADSStiffnessMultiplier, 0.1f), FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f);
	const float ADSAlphaK = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	// En cadera: espera (HipRecoveryDelaySec) y vuelta pesada con HipRecoveryOmega / HipRecoveryDamping del arma.
	const float HipOmega = FMath::Max(FeelOv(CVarHipRecoveryOmega, CurrentFeel.HipRecoveryOmega), 0.5f);
	const float HipZeta = FMath::Clamp(FeelOv(CVarHipRecoveryDamping, CurrentFeel.HipRecoveryDamping), 0.05f, 2.f);
	const float HipReturn = GetHipRecoveryAlpha();
	// Solo la rigidez baja durante la espera; la amortiguación sigue entera.
	const float HoldK = FMath::Lerp(FMath::Lerp(FMath::Clamp(CurrentFeel.HipHoldStiffness, 0.f, 1.f), 1.f, HipReturn), 1.f, ADSAlphaK);
	const float BaseRotOmega = 2.f * PI * FMath::Max(FeelOv(CVarGunKickFreq, CurrentFeel.ViewmodelRotFreqHz), 0.1f) * StiffADS;
	const float Omega = FMath::Lerp(HipOmega, BaseRotOmega, ADSAlphaK);
	const float Zeta = FMath::Lerp(HipZeta, FMath::Clamp(FeelOv(CVarGunKickDamping, CurrentFeel.ViewmodelRotDamping), 0.05f, 2.f), ADSAlphaK);
	float BasePosOmega, ZetaP;
	GetVmPosSpring(CurrentFeel, ADSAlphaK, StiffADS, BasePosOmega, ZetaP);
	const float OmegaP = FMath::Lerp(HipOmega, BasePosOmega, ADSAlphaK);
	ZetaP = FMath::Lerp(HipZeta, FMath::Min(ZetaP, 0.78f), ADSAlphaK);
	const float DtK = FMath::Min(DeltaTime, 0.033f); // cuadros muy largos: el resorte explícito se vuelve inestable
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DtK / 0.004f), 1, 16);
	const float H = DtK / Steps;
	// Desfase por eje (cg_recoilAxisPhase): yaw y roll vuelven más lento que el pitch (que queda en su frecuencia).
	const float OmegaL = Omega * MW19WeaponMotion::GetRecoilAxisLateralScale();
	for (int32 i = 0; i < Steps; ++i)
	{
		GunKickVel.X += (-GunKickAngle.X * (OmegaL * OmegaL * HoldK) - GunKickVel.X * (2.f * Zeta * OmegaL)) * H;
		GunKickVel.Y += (-GunKickAngle.Y * (Omega * Omega * HoldK) - GunKickVel.Y * (2.f * Zeta * Omega)) * H;
		GunKickAngle += GunKickVel * H;
		VmKickRollVel += (-VmKickRoll * (OmegaL * OmegaL * HoldK) - VmKickRollVel * (2.f * Zeta * OmegaL)) * H;
		VmKickRoll += VmKickRollVel * H;
		VmKickPosVel += (-VmKickPos * (OmegaP * OmegaP * HoldK) - VmKickPosVel * (2.f * ZetaP * OmegaP)) * H;
		VmKickPos += VmKickPosVel * H;
		const float WO = 2.f * PI * FMath::Max(CVarHipWristFreq.GetValueOnGameThread(), 0.1f);
		const float WZ = FMath::Clamp(CVarHipWristDamping.GetValueOnGameThread(), 0.05f, 2.f);
		HipWristHoldVel += (-HipWristHold * (HipOmega * HipOmega * HipReturn) - HipWristHoldVel * (2.f * HipZeta * HipOmega)) * H;
		HipWristHold += HipWristHoldVel * H;
		HipWristVel += ((HipWristHold * (1.f - ADSAlphaK) - HipWristAngle) * (WO * WO) - HipWristVel * (2.f * WZ * WO)) * H;
		HipWristAngle += HipWristVel * H;
	}
	// Tope duro en ADS (por si un impulso de cadera o de AddViewmodelImpulse se suma encima): la mira nunca pasa del
	// tope hacia el ojo. Fuera de ADS se afloja (x3) para no cortar el golpe de cadera.
	const float MaxBack = FeelOv(CVarVmKickBackADSMax, CurrentFeel.ADSKickBackMaxCm);
	if (MaxBack > 0.f && ADSAlphaK > 0.f && VmKickPos.X < -FMath::Lerp(MaxBack * 3.f, MaxBack, ADSAlphaK))
	{
		VmKickPos.X = -FMath::Lerp(MaxBack * 3.f, MaxBack, ADSAlphaK);
		VmKickPosVel.X = FMath::Max(VmKickPosVel.X, 0.f);
	}
	// Inspect: la animación sostiene el arma lejos del cuerpo y la gira; las capas procedurales (respiración, juego de la mano,
	// deriva de la delantera) seguían meciendo todo el viewmodel alrededor de pivotes que el clip está moviendo (medido con
	// cg_gripLog: 0,4-0,8 grados de media y hasta 2), y el arma parecía flotar. Se apagan en 0,2 s y vuelven al terminar.
	{
		const UMW19WeaponAnimInstance* InspAI = GetArmsAnimInstance();
		const bool bInspecting = InspAI && InspAI->CurrentAction == EMW19WeaponAction::Inspect && InspAI->IsActionRunningPublic();
		InspectProcWeight = FMath::FInterpConstantTo(InspectProcWeight, bInspecting ? FMath::Clamp(CVarInspectProcOff.GetValueOnGameThread(), 0.f, 1.f) : 0.f, DeltaTime, 1.f / 0.2f);
	}
	UpdateViewmodelBreath(DeltaTime);
	UpdateStanceAnims(DeltaTime);
	UpdateGunPlay(DeltaTime);
	UpdateAdsSettle(DeltaTime);
	UpdateHitMarkerDuck();
	// El codo absorbe el golpe de cadera; en ADS el retroceso hacia el ojo (varios cm) lo lleva el viewmodel entero,
	// así que el codo solo toma un 10 % (si no, el objetivo del codo se correría ~20 cm).
	if (UMW19WeaponAnimInstance* AI = GetArmsAnimInstance()) AI->SetRecoilCompression(-VmKickPos.X * FeelOv(CVarElbowCompressionChar, CurrentFeel.ElbowCompression) * FMath::Lerp(1.f, 0.1f, ADSAlphaK));
	// Hundimiento de la mira en ADS: el objetivo decae solo y la mira lo sigue con un suavizado corto.
	const bool bSagFiring = GetWorld() && GetWorld()->GetTimeSeconds() - LastSagShotTime < 0.15f;
	ADSSightSagTarget *= FMath::Exp(-DeltaTime / (bSagFiring ? 1.5f : FMath::Max(FeelOv(CVarADSSightSagReturn, CurrentFeel.ADSSightSagReturnSec), 0.01f)));
	ADSSightSag += (ADSSightSagTarget - ADSSightSag) * (1.f - FMath::Exp(-DeltaTime / 0.035f));
	// Sway quieto en ADS: la vista deriva con el sway idle y el arma gira en contra una fracción de esa deriva filtrada, así la
	// mira se ve ir en contra de la vista y atrasada. Medido en kastov-m4-sway-ads.mp4 (Docs/GUN_FEEL.md, "Sway quieto en ADS").
	{
		const FVector2D IdleOff = WeaponComponent ? WeaponComponent->GetIdleSwayOffset() : FVector2D::ZeroVector;
		const float Tau = FeelOv(CVarIdleSwayGunLag, CurrentFeel.IdleSwayGunLagSec);
		IdleSwayGunLP = Tau > KINDA_SMALL_NUMBER ? IdleSwayGunLP + (IdleOff - IdleSwayGunLP) * (1.f - FMath::Exp(-DeltaTime / Tau)) : IdleOff;
		IdleSwayGunCounter = -IdleSwayGunLP * FVector2D(FeelOv(CVarIdleSwayGunLagScale, CurrentFeel.IdleSwayGunLagScale), FeelOv(CVarIdleSwayGunLagScaleY, CurrentFeel.IdleSwayGunLagScaleY));
	}
	const bool bShotMotion = IsShotMotionActive();
	if (!bShotMotion && GunKickAngle.IsNearlyZero(1e-4f) && FMath::Abs(ADSSightSag) < 1e-4f && VmKickPos.IsNearlyZero(1e-4f) && FMath::Abs(VmKickRoll) < 1e-4f
		&& VmBreathPos.IsNearlyZero(1e-4f) && VmBreathRot.IsNearlyZero(1e-4f) && IdleSwayGunCounter.IsNearlyZero(1e-5f) && VmStanceOffset.Equals(FTransform::Identity, 1e-4f)
		&& HipWristAngle.IsNearlyZero(1e-4f) && GunPlay.IsNearlyZero(1e-4f) && GunFront.IsNearlyZero(1e-4f) && FMath::Abs(ShoulderKick) < 1e-4f
		&& FMath::Abs(GunHipYaw) < 1e-4f && StrafeLag.IsNearlyZero(1e-4f) && MoveLag.IsNearlyZero(1e-4f) && FMath::Abs(StrafeRoll) < 1e-4f && TurnStockSway.IsNearlyZero(1e-4f)
		&& AdsSettle.IsNearlyZero(1e-5f))
	{
		return;
	}
	FTransform Rel = FirstPersonArmsMesh->GetRelativeTransform();
	// Fulcro en espacio de cámara (los brazos cuelgan de la cámara).
	FVector Shoulder = ParseVmVec(CVarVmPivot.GetValueOnGameThread());
	for (const TCHAR* B : { TEXT("j_shoulder_ri"), TEXT("j_clavicle_ri") })
	{
		if (FirstPersonArmsMesh->GetBoneIndex(B) != INDEX_NONE)
		{
			Shoulder = Rel.TransformPosition(FirstPersonArmsMesh->GetSocketTransform(B, RTS_Component).GetLocation());
			break;
		}
	}
	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	FVector Pivot = Shoulder;
	if (ADSAlpha > 0.f && CurrentWeapon && FirstPersonCamera)
	{
		const FVector Focus = FirstPersonCamera->GetComponentTransform().InverseTransformPosition(CurrentWeapon->GetAimFocusTransform().GetLocation());
		Pivot = FMath::Lerp(Shoulder, Focus, ADSAlpha * FMath::Clamp(CVarVmPivotADSFocus.GetValueOnGameThread(), 0.f, 1.f));
	}
	// Cadera: golpe de la muñeca (HipWristAngle). Gira el viewmodel entero (brazos, manos y arma son una sola malla, así las
	// manos nunca se despegan del arma) alrededor de la muñeca derecha: el arma pega el sacudón ahí y el antebrazo/codo
	// acompañan; el giro desde el hombro (QK) es la parte del brazo, reducida en cadera (cg_hipArmKickScale).
	if (!HipWristAngle.IsNearlyZero(1e-4f) && FirstPersonArmsMesh->GetBoneIndex(TEXT("j_wrist_ri")) != INDEX_NONE)
	{
		const FName WristPivot = (CVarHipWristPivotLeft.GetValueOnGameThread() != 0 && FirstPersonArmsMesh->GetBoneIndex(TEXT("j_wrist_le")) != INDEX_NONE) ? FName(TEXT("j_wrist_le")) : FName(TEXT("j_wrist_ri"));
		const FVector Wrist = Rel.TransformPosition(FirstPersonArmsMesh->GetSocketTransform(WristPivot, RTS_Component).GetLocation());
		const FQuat QW = FRotator(HipWristAngle.Y, HipWristAngle.X, HipWristAngle.Z).Quaternion();
		Rel.SetLocation(Wrist + QW.RotateVector(Rel.GetLocation() - Wrist));
		Rel.SetRotation(QW * Rel.GetRotation());
	}
	// Kick + respiración alrededor del fulcro; el hundimiento de la mira (ADS) gira alrededor del ojo como antes.
	const float BreathKeep = 1.f - InspectProcWeight;
	const FRotator BreathRot = VmBreathRot * BreathKeep;
	// + asentamiento al entrar en ADS desde sprint/slide (AdsSettle: pitch, roll, cm de altura).
	const FQuat QK = FRotator(GunKickAngle.Y + BreathRot.Pitch + AdsSettle.X, GunKickAngle.X + BreathRot.Yaw, VmKickRoll + BreathRot.Roll + AdsSettle.Y).Quaternion();
	Rel.SetLocation(Pivot + QK.RotateVector(Rel.GetLocation() - Pivot) + VmKickPos + VmBreathPos * BreathKeep + FVector(0.f, 0.f, AdsSettle.Z));
	Rel.SetRotation(QK * Rel.GetRotation());
	if (FMath::Abs(ADSSightSag) > 1e-5f)
	{
		const FQuat QS = FRotator(-ADSSightSag, -ADSSightSag * 0.6f, 0.f).Quaternion();
		Rel.SetLocation(QS.RotateVector(Rel.GetLocation()));
		Rel.SetRotation(QS * Rel.GetRotation());
	}
	if (!VmStanceOffset.Equals(FTransform::Identity, 1e-4f))
	{
		// Animaciones de postura de IW (tag_ads): el viewmodel entero respecto del ojo.
		Rel.SetLocation(VmStanceOffset.GetRotation().RotateVector(Rel.GetLocation()) + VmStanceOffset.GetLocation());
		Rel.SetRotation(VmStanceOffset.GetRotation() * Rel.GetRotation());
	}
	if (!IdleSwayGunCounter.IsNearlyZero(1e-5f))
	{
		// Alrededor del ojo, como el hundimiento: la mira se corre en pantalla lo mismo que el ángulo.
		const FQuat QI = FRotator(IdleSwayGunCounter.Y, IdleSwayGunCounter.X, 0.f).Quaternion();
		Rel.SetLocation(QI.RotateVector(Rel.GetLocation()));
		Rel.SetRotation(QI * Rel.GetRotation());
	}
	ApplyGunPlay(Rel);
	ApplyGunFront(Rel);
	ApplyShotMotion(Rel, DeltaTime);
	FirstPersonArmsMesh->SetRelativeTransform(Rel);
}

// ---------------- Juego de la mano derecha / culata ----------------
static TAutoConsoleVariable<float> CVarGunPlay(TEXT("cg_gunPlay"), 1.f, TEXT("Escala del juego de la mano derecha / culata (0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayBackHip(TEXT("cg_playBackHip"), -1.f, TEXT("Juego: cm hacia atrás por tiro en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayBackADS(TEXT("cg_playBackADS"), -1.f, TEXT("Juego: cm hacia atrás por tiro en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayPitchHip(TEXT("cg_playPitchHip"), -1.f, TEXT("Juego: cabeceo (grados) por tiro en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayPitchADS(TEXT("cg_playPitchADS"), -1.f, TEXT("Juego: cabeceo (grados) por tiro en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayRollHip(TEXT("cg_playRollHip"), -1.f, TEXT("Juego: roll (grados) por tiro en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayRollADS(TEXT("cg_playRollADS"), -1.f, TEXT("Juego: roll (grados) por tiro en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFreq(TEXT("cg_playFreq"), -1.f, TEXT("Juego: frecuencia (Hz) del resorte. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayDamping(TEXT("cg_playDamping"), -1.f, TEXT("Juego: amortiguación del resorte. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayMoveRoll(TEXT("cg_playMoveRoll"), -1.f, TEXT("Juego: roll (grados) caminando de costado a 300 cm/s. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayMoveSway(TEXT("cg_playMoveSway"), -1.f, TEXT("Juego: balanceo orgánico (grados) al moverse. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayLookRoll(TEXT("cg_playLookRoll"), -1.f, TEXT("Juego: roll (grados) girando la vista a 180 grados/s. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayAimRoll(TEXT("cg_playAimRoll"), -1.f, TEXT("Juego: roll (grados) al subir o bajar la mira. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayMoveADS(TEXT("cg_playMoveADS"), -1.f, TEXT("Juego: fracción del movimiento que queda en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontHip(TEXT("cg_playFrontHip"), -1.f, TEXT("Juego de la delantera: grados por tiro en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontADS(TEXT("cg_playFrontADS"), -1.f, TEXT("Juego de la delantera: grados por tiro en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontSwayHip(TEXT("cg_playFrontSwayHip"), -1.f, TEXT("Juego de la delantera: deriva lenta (grados) en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontSwayADS(TEXT("cg_playFrontSwayADS"), -1.f, TEXT("Juego de la delantera: deriva lenta (grados) en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontFreq(TEXT("cg_playFrontFreq"), -1.f, TEXT("Juego de la delantera: frecuencia (Hz) del resorte. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPlayFrontDamping(TEXT("cg_playFrontDamping"), -1.f, TEXT("Juego de la delantera: amortiguación del resorte. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShoulderKickHip(TEXT("cg_shoulderKickHip"), -1.f, TEXT("Golpe al hombro: cm hacia atrás por tiro en cadera. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShoulderKickADS(TEXT("cg_shoulderKickADS"), -1.f, TEXT("Golpe al hombro: cm hacia atrás por tiro en ADS. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShoulderKickFreq(TEXT("cg_shoulderKickFreq"), -1.f, TEXT("Golpe al hombro: frecuencia (Hz) del resorte. -1 = stats del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShoulderKickDamping(TEXT("cg_shoulderKickDamping"), -1.f, TEXT("Golpe al hombro: amortiguación del resorte. -1 = stats del arma."), ECVF_Default);

void AMW19Character::AddGunPlayImpulse()
{
	const float A = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	{
		// Golpe al hombro: velocidad que da un pico de Amp cm en su resorte; reemplaza la que quedaba (no se acumula).
		// Desfase por eje: el golpe axial asienta más rápido (cg_recoilAxisShoulder); la velocidad sale de esa frecuencia: mismo pico.
		const float WS = 2.f * PI * FMath::Max(FeelOv(CVarShoulderKickFreq, CurrentFeel.ShoulderKickFreqHz), 0.1f) * MW19WeaponMotion::GetRecoilAxisShoulderScale();
		const float ZS = FMath::Clamp(FeelOv(CVarShoulderKickDamping, CurrentFeel.ShoulderKickDamping), 0.05f, 0.95f);
		const float Amp = FMath::Lerp(FeelOv(CVarShoulderKickHip, CurrentFeel.ShoulderKickHip), FeelOv(CVarShoulderKickADS, CurrentFeel.ShoulderKickADS), A);
		// Sin sorteo: no corre las secuencias al azar del juego de la mano ni de la trepada.
		ShoulderKickVel = Amp * WS * FMath::Exp(ZS / FMath::Sqrt(1.f - ZS * ZS) * FMath::Acos(ZS));
	}
	{
		const float WF = 2.f * PI * FMath::Max(FeelOv(CVarPlayFrontFreq, CurrentFeel.PlayFrontFreqHz), 0.1f);
		const float ZF = FMath::Clamp(FeelOv(CVarPlayFrontDamping, CurrentFeel.PlayFrontDamping), 0.05f, 0.95f);
		const float Amp = FMath::Lerp(FeelOv(CVarPlayFrontHip, CurrentFeel.PlayFrontHip), FeelOv(CVarPlayFrontADS, CurrentFeel.PlayFrontADS), A);
		// De costado al azar y algo más para arriba que para abajo. Reemplaza la velocidad que quedaba: en ráfaga no se acumula.
		const FVector2D Kick(GunFrontRand.FRandRange(0.4f, 1.f) * (GunFrontRand.FRand() < 0.5f ? -1.f : 1.f), GunFrontRand.FRandRange(-0.5f, 1.f));
		GunFrontVel = Kick * (Amp * WF * FMath::Exp(ZF / FMath::Sqrt(1.f - ZF * ZF) * FMath::Acos(ZF)));
	}
	const float W = 2.f * PI * FMath::Max(FeelOv(CVarPlayFreq, CurrentFeel.PlayFreqHz), 0.1f);
	const float Z = FMath::Clamp(FeelOv(CVarPlayDamping, CurrentFeel.PlayDamping), 0.05f, 0.95f);
	// Velocidad que da un pico de 1 en este resorte: los stats quedan en cm y grados de pico de un tiro.
	const float Gain = W * FMath::Exp(Z / FMath::Sqrt(1.f - Z * Z) * FMath::Acos(Z));
	// El roll de muñeca va con la frecuencia más lenta del desfase por eje: su ganancia también (mismo pico).
	const float GainRoll = MW19WeaponMotion::GetRecoilAxisLateralScale();
	// Mismo orden de sorteos que antes (la secuencia del juego no cambia); el baile en cadera solo decide el lado.
	const float BackR = GunPlayRand.FRandRange(0.85f, 1.15f);
	const float PitchR = GunPlayRand.FRandRange(0.8f, 1.2f);
	const float RollR = GunPlayRand.FRandRange(0.4f, 1.f);
	float RollSign = GunPlayRand.FRand() < 0.5f ? -1.f : 1.f;
	const MW19WeaponMotion::FHipMotionTuning HM = MW19WeaponMotion::GetHipMotionTuning();
	const float HipW = 1.f - A;
	if (HM.DanceYawDeg > 0.f && HipW > 0.f)
	{
		// Lado del tiro: tiende a alternar (baile de la culata en el hombro) y el roll de muñeca lo acompaña.
		if (GunHipDanceRand.FRand() < HM.DanceAlternate) GunHipDanceSign = -GunHipDanceSign;
		const float YawR = GunHipDanceRand.FRandRange(0.55f, 1.f);
		if (GunHipDanceRand.FRand() < HM.DanceRollCouple * HipW) RollSign = GunHipDanceSign;
		// Velocidad que da HM.DanceYawDeg de pico en el resorte lateral del juego (misma ganancia que el roll).
		GunHipYawVel = GunHipYawVel * 0.35f + GunHipDanceSign * HM.DanceYawDeg * YawR * HipW * Gain * GainRoll;
	}
	GunPlayVel += FVector(
		FMath::Lerp(FeelOv(CVarPlayBackHip, CurrentFeel.PlayBackHip), FeelOv(CVarPlayBackADS, CurrentFeel.PlayBackADS), A) * BackR,
		FMath::Lerp(FeelOv(CVarPlayPitchHip, CurrentFeel.PlayPitchHip), FeelOv(CVarPlayPitchADS, CurrentFeel.PlayPitchADS), A) * PitchR,
		FMath::Lerp(FeelOv(CVarPlayRollHip, CurrentFeel.PlayRollHip), FeelOv(CVarPlayRollADS, CurrentFeel.PlayRollADS), A) * RollR * RollSign * GainRoll) * Gain;
}

static TAutoConsoleVariable<int32> CVarHipMotionLog(TEXT("cg_hipMotionLog"), 0, TEXT("1 = [HIPMOTION] por cuadro: velocidad lateral, roll/pitch del juego, inercia de strafe y baile en cadera."), ECVF_Default);

static TAutoConsoleVariable<float> CVarMoveGateFreq(TEXT("cg_moveGateFreq"), 16.f,
	TEXT("Compuerta de movimiento del sway (rad/s del resorte crítico; 16 = mitad en ~0,1 s). 0 = rapidez cruda como antes (saltito del guión en A-D-A-D)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveGateInputFloor(TEXT("cg_moveGateInputFloor"), 150.f,
	TEXT("Compuerta de movimiento: rapidez mínima (cm/s) mientras hay input de movimiento (cubre el cruce por 0 al invertir A-D)."), ECVF_Default);

void AMW19Character::UpdateMoveGateSpeed(float DeltaTime)
{
	const float Raw = (float)GetVelocity().Size2D();
	const float W = CVarMoveGateFreq.GetValueOnGameThread();
	if (W <= 0.f || DeltaTime <= 0.f)
	{
		MoveGateSpeed = Raw;
		MoveGateSpeedVel = 0.f;
		return;
	}
	const UCharacterMovementComponent* CM = GetCharacterMovement();
	const bool bInput = CM && CM->GetCurrentAcceleration().SizeSquared2D() > 1.f;
	const float Target = bInput ? FMath::Max(Raw, CVarMoveGateInputFloor.GetValueOnGameThread()) : Raw;
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.004f), 1, 16);
	for (int32 i = 0; i < N; ++i)
	{
		MoveGateSpeedVel += ((Target - MoveGateSpeed) * (W * W) - MoveGateSpeedVel * (2.f * W)) * (Dt / N);
		MoveGateSpeed += MoveGateSpeedVel * (Dt / N);
	}
	MoveGateSpeed = FMath::Max(MoveGateSpeed, 0.f);
}

void AMW19Character::UpdateGunPlay(float DeltaTime)
{
	UpdateMoveGateSpeed(DeltaTime);
	const float A = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const float Yaw = (float)GetControlRotation().Yaw;
	const float YawRate = FMath::Clamp(FMath::FindDeltaAngleDegrees(GunPlayPrevYaw, Yaw) / DeltaTime, -360.f, 360.f);
	const float AimRate = FMath::Clamp((A - GunPlayPrevADS) / DeltaTime, -5.f, 5.f);
	GunPlayPrevYaw = Yaw;
	GunPlayPrevADS = A;
	GunPlayTime += DeltaTime;

	// Adónde tira el movimiento: inclinación al ir de costado y al girar, más ruido de Perlin que crece con la velocidad.
	const FVector LocalVel = GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
	const float Moving = FMath::Clamp((float)LocalVel.Size2D() / 300.f, 0.f, 1.5f);
	const float MoveW = FMath::Lerp(1.f, FMath::Clamp(FeelOv(CVarPlayMoveADS, CurrentFeel.PlayMoveADSScale), 0.f, 1.f), A);
	const float Sway = FeelOv(CVarPlayMoveSway, CurrentFeel.PlayMoveSwayDeg) * Moving * MoveW * MW19WeaponMotion::GetSwayScale();
	// Strafe en cadera: velocidad lateral filtrada (sin escalón al cambiar A/D) y roll más marcado; en ADS queda como antes.
	const MW19WeaponMotion::FHipMotionTuning HM = MW19WeaponMotion::GetHipMotionTuning();
	StrafeLatVel = HM.StrafeVelTau > KINDA_SMALL_NUMBER
		? StrafeLatVel + ((float)LocalVel.Y - StrafeLatVel) * (1.f - FMath::Exp(-DeltaTime / HM.StrafeVelTau)) : (float)LocalVel.Y;
	const float LatN = FMath::Clamp(StrafeLatVel / 300.f, -1.5f, 1.5f);
	const float StrafeRollScale = FMath::Lerp(HM.StrafeRollHip, 1.f, A);
	FVector Target;
	Target.X = 0.f;
	// En ADS el balanceo va solo en roll: el cabeceo despegaría el alza del guión al caminar.
	Target.Y = FMath::PerlinNoise1D(GunPlayTime * 1.3f + 5.7f) * Sway * (1.f - A);
	Target.Z = FMath::PerlinNoise1D(GunPlayTime * 1.1f + 43.9f) * Sway * 1.5f
		+ LatN * FeelOv(CVarPlayMoveRoll, CurrentFeel.PlayMoveRoll) * StrafeRollScale * MoveW * (HM.bStrafeRollSpring ? A : 1.f)
		+ YawRate / 180.f * FeelOv(CVarPlayLookRoll, CurrentFeel.PlayLookRoll) * MoveW
		- AimRate / 5.f * FeelOv(CVarPlayAimRoll, CurrentFeel.PlayAimRoll);

	const float W = 2.f * PI * FMath::Max(FeelOv(CVarPlayFreq, CurrentFeel.PlayFreqHz), 0.1f);
	const float Z = FMath::Clamp(FeelOv(CVarPlayDamping, CurrentFeel.PlayDamping), 0.05f, 0.95f);
	const float Dt = FMath::Min(DeltaTime, 0.033f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.004f), 1, 16);
	const float H = Dt / Steps;
	const float WR = W * MW19WeaponMotion::GetRecoilAxisLateralScale(); // roll (Z) más lento: desfase por eje
	for (int32 i = 0; i < Steps; ++i)
	{
		const FVector Wv(W, W, WR);
		GunPlayVel += ((Target - GunPlay) * (Wv * Wv) - GunPlayVel * (2.f * Z * Wv)) * H;
		GunPlay += GunPlayVel * H;
		// Baile en cadera: yaw desde la culata en el mismo resorte lateral del juego (WR, Z): vuelve igual que el roll.
		GunHipYawVel += (-GunHipYaw * (WR * WR) - GunHipYawVel * (2.f * Z * WR)) * H;
		GunHipYaw += GunHipYawVel * H;
	}

	// Inercia lateral de strafe en cadera: el arma se queda atrás (cm a la izquierda yendo a la derecha y la boca girada
	// hacia atrás) y, subamortiguada, cruza al otro lado al cambiar de dirección.
	{
		const float HipW = 1.f - A;
		// Esprintando manda la pose de sprint: queda solo una parte de la inercia.
		const UMW19MovementComponent* LagMove = GetMW19Movement();
		const float SprintK = LagMove && LagMove->GetMovementState() == EMW19MovementState::Sprinting ? HM.MoveSprintScale : 1.f;
		const FVector2D LagTarget = FVector2D(-HM.StrafeLagCm, -HM.StrafeLagYawDeg) * (LatN * HipW * SprintK);
		// Adelante / atrás (8 direcciones con el lateral): adelante el arma se queda atrás y baja la boca; atrás se adelanta y
		// la levanta. Moverse en cualquier dirección la baja un poco.
		StrafeFwdVel = HM.StrafeVelTau > KINDA_SMALL_NUMBER
			? StrafeFwdVel + ((float)LocalVel.X - StrafeFwdVel) * (1.f - FMath::Exp(-DeltaTime / HM.StrafeVelTau)) : (float)LocalVel.X;
		const float FwdN = FMath::Clamp(StrafeFwdVel / 300.f, -1.5f, 1.5f);
		const float SpeedN = FMath::Min(FMath::Sqrt(FwdN * FwdN + LatN * LatN), 1.5f);
		const FVector MoveTarget = FVector(
			FwdN > 0.f ? -HM.MoveFwdLagCm * FwdN : -HM.MoveBackLagCm * FwdN,
			-HM.MoveDropCm * SpeedN,
			FwdN > 0.f ? HM.MoveFwdPitchDeg * FwdN : -HM.MoveBackPitchDeg * FwdN) * (HipW * SprintK);
		// Roll de costado en cadera en su propio resorte (en ADS sigue en el del juego): al frenar se pasa al otro lado y vuelve.
		const float RollTarget = HM.bStrafeRollSpring ? LatN * FeelOv(CVarPlayMoveRoll, CurrentFeel.PlayMoveRoll) * StrafeRollScale * MoveW * HipW : 0.f;
		const float WL = 2.f * PI * HM.StrafeLagHz;
		for (int32 i = 0; i < Steps; ++i)
		{
			StrafeLagVel += ((LagTarget - StrafeLag) * (WL * WL) - StrafeLagVel * (2.f * HM.StrafeLagDamping * WL)) * H;
			StrafeLag += StrafeLagVel * H;
			MoveLagVel += ((MoveTarget - MoveLag) * (WL * WL) - MoveLagVel * (2.f * HM.StrafeLagDamping * WL)) * H;
			MoveLag += MoveLagVel * H;
			StrafeRollVel += ((RollTarget - StrafeRoll) * (WL * WL) - StrafeRollVel * (2.f * HM.StrafeRollDamping * WL)) * H;
			StrafeRoll += StrafeRollVel * H;
		}
	}
	if (CVarHipMotionLog.GetValueOnGameThread() != 0 && IsLocalHuman())
	{
		UE_LOG(LogKeeper, Display, TEXT("[HIPMOTION] t=%.3f lat=%.0f fwd=%.0f roll=%.2f pitch=%.2f strafeRoll=%.2f turnYaw=%.2f turnPitch=%.2f lagcm=%.2f lagyaw=%.2f fwdcm=%.2f dropcm=%.2f movepitch=%.2f danceyaw=%.2f ads=%.2f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f,
			StrafeLatVel, StrafeFwdVel, GunPlay.Z, GunPlay.Y, StrafeRoll, TurnStockSway.X, TurnStockSway.Y, StrafeLag.X, StrafeLag.Y, MoveLag.X, MoveLag.Y, MoveLag.Z, GunHipYaw, A);
	}

	// Parte delantera: vuelve a una deriva lenta de Perlin (no a un punto clavado).
	const float FrontSway = FMath::Lerp(FeelOv(CVarPlayFrontSwayHip, CurrentFeel.PlayFrontSwayHip), FeelOv(CVarPlayFrontSwayADS, CurrentFeel.PlayFrontSwayADS), A)
		* (1.f - A * FMath::Min(MoveGateSpeed / 150.f, 1.f)); // caminando en ADS ya está el balanceo calibrado con el video
	// (compuerta filtrada: con la rapidez cruda, al invertir A-D la deriva volvía entera 3 cuadros y el resorte de 8 Hz pegaba un tirón)
	const FVector2D FrontTarget(FMath::PerlinNoise1D(GunPlayTime * 0.7f + 151.3f) * FrontSway, FMath::PerlinNoise1D(GunPlayTime * 0.9f + 211.7f) * FrontSway);
	const float WF = 2.f * PI * FMath::Max(FeelOv(CVarPlayFrontFreq, CurrentFeel.PlayFrontFreqHz), 0.1f);
	const float ZF = FMath::Clamp(FeelOv(CVarPlayFrontDamping, CurrentFeel.PlayFrontDamping), 0.05f, 0.95f);
	for (int32 i = 0; i < Steps; ++i)
	{
		GunFrontVel += ((FrontTarget - GunFront) * (WF * WF) - GunFrontVel * (2.f * ZF * WF)) * H;
		GunFront += GunFrontVel * H;
	}

	// Golpe al hombro: resorte rápido hacia 0 (12 Hz: pico a ~20 ms, de vuelta antes del tiro siguiente a 800 RPM).
	const float WS = 2.f * PI * FMath::Max(FeelOv(CVarShoulderKickFreq, CurrentFeel.ShoulderKickFreqHz), 0.1f) * MW19WeaponMotion::GetRecoilAxisShoulderScale();
	const float ZS = FMath::Clamp(FeelOv(CVarShoulderKickDamping, CurrentFeel.ShoulderKickDamping), 0.05f, 0.95f);
	for (int32 i = 0; i < Steps; ++i)
	{
		ShoulderKickVel += (-ShoulderKick * (WS * WS) - ShoulderKickVel * (2.f * ZS * WS)) * H;
		ShoulderKick += ShoulderKickVel * H;
	}
}

void AMW19Character::UpdateAdsSettle(float DeltaTime)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (const UMW19MovementComponent* Move = GetMW19Movement())
	{
		const EMW19MovementState St = Move->GetMovementState();
		if (St == EMW19MovementState::Sprinting || St == EMW19MovementState::Sliding) AdsSettleMoveTime = Now;
	}
	const bool bAim = FirstPersonCamera && FirstPersonCamera->IsAiming();
	const float Scale = FMath::Max(CVarAdsSettleFromMove.GetValueOnGameThread(), 0.f);
	// Se arma al apretar ADS poco después del sprint/slide y arranca cuando el arma llega al hombro.
	if (bAim && !bAdsSettlePrevAim) bAdsSettleArmed = Scale > 0.f && Now - AdsSettleMoveTime <= CVarAdsSettleWindow.GetValueOnGameThread();
	if (!bAim) bAdsSettleArmed = false;
	bAdsSettlePrevAim = bAim;
	if (bAdsSettleArmed && FirstPersonCamera && FirstPersonCamera->GetADSAlpha() >= CVarAdsSettleAt.GetValueOnGameThread())
	{
		bAdsSettleArmed = false;
		AdsSettleT = 0.f;
		AdsSettleRollSign = FMath::RandBool() ? 1.f : -1.f;
	}
	if (AdsSettleT < 0.f)
	{
		AdsSettle = FVector::ZeroVector;
		return;
	}
	AdsSettleT += DeltaTime;
	const float D = FMath::Max(CVarAdsSettleTime.GetValueOnGameThread(), 0.05f);
	if (AdsSettleT >= D * 1.3f || Scale <= 0.f)
	{
		AdsSettleT = -1.f;
		AdsSettle = FVector::ZeroVector;
		return;
	}
	// Oscilación amortiguada (un ciclo en D, ζ 0,3): baja, rebota ~40 % y se apaga. Entrada y salida suaves.
	const float W = 2.f * PI / D, Zeta = 0.3f, Wd = W * FMath::Sqrt(1.f - Zeta * Zeta);
	const float TPeak = FMath::Atan2(Wd, Zeta * W) / Wd;
	const float Norm = FMath::Exp(-Zeta * W * TPeak) * FMath::Sin(Wd * TPeak);
	const float T = AdsSettleT;
	const float S = FMath::SmoothStep(0.f, 0.025f, T) * (1.f - FMath::SmoothStep(D * 0.85f, D * 1.3f, T))
		* FMath::Exp(-Zeta * W * T) * FMath::Sin(Wd * T) / FMath::Max(Norm, 0.01f) * Scale;
	AdsSettle = FVector(-CVarAdsSettlePitch.GetValueOnGameThread() * S, CVarAdsSettleRoll.GetValueOnGameThread() * AdsSettleRollSign * S,
		-CVarAdsSettleDrop.GetValueOnGameThread() * S);
	if (CVarAdsSettleLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[ADSSETTLE] t=%.4f s=%.3f pitch=%.3f roll=%.3f z=%.3f ads=%.2f"), T, S, AdsSettle.X, AdsSettle.Y, AdsSettle.Z,
			FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f);
	}
}

void AMW19Character::ApplyGunPlay(FTransform& InOutArmsRel) const
{
	const float Scale = FMath::Max(CVarGunPlay.GetValueOnGameThread(), 0.f) * (1.f - InspectProcWeight);
	// El golpe al hombro no depende de cg_gunPlay (es parte del retroceso, no del juego de la mano).
	const float Shoulder = ShoulderKick * (1.f - InspectProcWeight);
	const float HipOnly = Scale * (1.f - (FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f)); // en ADS no corren la mira
	const float HipYaw = (GunHipYaw + StrafeLag.Y + TurnStockSway.X) * HipOnly;
	const float LagCm = StrafeLag.X * HipOnly;
	const FVector MoveL = (MoveLag + FVector(0.f, 0.f, TurnStockSway.Y)) * HipOnly;
	const float RollDeg = GunPlay.Z * Scale + StrafeRoll * Scale; // el resorte del strafe ya trae el peso de cadera
	if ((Scale <= 0.f || (GunPlay.IsNearlyZero(1e-4f) && FMath::Abs(StrafeRoll) < 1e-4f)) && FMath::Abs(Shoulder) < 1e-4f && FMath::Abs(HipYaw) < 1e-4f && FMath::Abs(LagCm) < 1e-4f && MoveL.IsNearlyZero(1e-4f))
	{
		return;
	}
	const USkeletalMeshComponent* FrontComp; const USkeletalMeshComponent* RearComp; FName Front, Rear;
	if (!FindGunAxisBones(this, FrontComp, Front, RearComp, Rear))
	{
		return;
	}
	// Punto que no se mueve en pantalla: la boca en cadera, el poste de la mira en ADS (de ahí sale la bala). Ir hacia
	// atrás por la línea ojo -> ese punto (juego X y golpe al hombro) no lo corre en pantalla.
	const float A = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const FTransform& ArmsWorld = FirstPersonArmsMesh->GetComponentTransform();
	FVector PivotArms = ArmsWorld.InverseTransformPosition(FrontComp->GetSocketLocation(Front));
	if (A > 0.f && CurrentWeapon)
	{
		PivotArms = FMath::Lerp(PivotArms, ArmsWorld.InverseTransformPosition(CurrentWeapon->GetAimFocusTransform().GetLocation()), A);
	}
	const FVector Pivot = InOutArmsRel.TransformPosition(PivotArms);
	const FVector Line = Pivot.GetSafeNormal(); // del ojo al punto fijo: ir hacia atrás por acá no lo corre en pantalla
	if (Pivot.X < 1.f)
	{
		return;
	}
	const FQuat Q = FQuat(Line, FMath::DegreesToRadians(-RollDeg)) * FRotator(GunPlay.Y * Scale, 0.f, 0.f).Quaternion();
	InOutArmsRel.SetLocation(Pivot + Q.RotateVector(InOutArmsRel.GetLocation() - Pivot) - Line * (GunPlay.X * Scale + Shoulder));
	InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
	if (FMath::Abs(HipYaw) >= 1e-4f || FMath::Abs(LagCm) >= 1e-4f || !MoveL.IsNearlyZero(1e-4f))
	{
		// Baile en cadera e inercia de movimiento: yaw (costado) y cabeceo (adelante / atrás) con pivote en la culata, más el
		// corrimiento lateral, adelante / atrás y la caída.
		const FVector Stock = InOutArmsRel.TransformPosition(ArmsWorld.InverseTransformPosition(RearComp->GetSocketLocation(Rear)));
		const FQuat QY = FQuat(FVector::UpVector, FMath::DegreesToRadians(HipYaw)) * FRotator(MoveL.Z, 0.f, 0.f).Quaternion(); // + = boca arriba
		InOutArmsRel.SetLocation(Stock + QY.RotateVector(InOutArmsRel.GetLocation() - Stock) + FVector(MoveL.X, LagCm, MoveL.Y));
		InOutArmsRel.SetRotation(QY * InOutArmsRel.GetRotation());
	}
}

void AMW19Character::ApplyGunFront(FTransform& InOutArmsRel) const
{
	const float Scale = FMath::Max(CVarGunPlay.GetValueOnGameThread(), 0.f) * (1.f - InspectProcWeight);
	if (Scale <= 0.f || GunFront.IsNearlyZero(1e-4f))
	{
		return;
	}
	const USkeletalMeshComponent* FrontComp; const USkeletalMeshComponent* RearComp; FName Front, Rear;
	if (!FindGunAxisBones(this, FrontComp, Front, RearComp, Rear))
	{
		return;
	}
	// Queda quieta la parte de atrás: el agarre (j_gun) en cadera, el alza en ADS. Se mueve lo de adelante.
	const float A = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const FTransform& ArmsWorld = FirstPersonArmsMesh->GetComponentTransform();
	FVector PivotArms = ArmsWorld.InverseTransformPosition(RearComp->GetSocketLocation(Rear));
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	const FName Sight = (Data && !Data->ADSRearSightBone.IsNone()) ? Data->ADSRearSightBone : FName(TEXT("tag_reflex"));
	if (const USkeletalMeshComponent* SightComp = A > 0.f ? FindViewmodelBoneComponent(Sight) : nullptr)
	{
		PivotArms = FMath::Lerp(PivotArms, ArmsWorld.InverseTransformPosition(SightComp->GetSocketLocation(Sight)), A);
	}
	const FVector Pivot = InOutArmsRel.TransformPosition(PivotArms);
	const FQuat Q = FRotator(GunFront.Y * Scale, GunFront.X * Scale, 0.f).Quaternion();
	InOutArmsRel.SetLocation(Pivot + Q.RotateVector(InOutArmsRel.GetLocation() - Pivot));
	InOutArmsRel.SetRotation(Q * InOutArmsRel.GetRotation());
}

// Respiración y micro-sway orgánico: ruido de Perlin de baja frecuencia sobre la cadena del hombro (gira el viewmodel
// alrededor del hombro, no lo traslada en bloque), más fuerte en reposo y que en ADS baja a la escala del ADS.
static TAutoConsoleVariable<float> CVarVmBreath(TEXT("cg_vmBreath"), 1.f, TEXT("Escala de la respiración / micro-sway del arma (0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmBreathDeg(TEXT("cg_vmBreathDeg"), -1.f, TEXT("Amplitud (grados) de la respiración en cadera."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmBreathADS(TEXT("cg_vmBreathADS"), -1.f, TEXT("Respiración en ADS respecto de cadera."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVmBreathRate(TEXT("cg_vmBreathRate"), -1.f, TEXT("Ciclos por segundo de la respiración (15/min = 0,25)."), ECVF_Default);

void AMW19Character::UpdateViewmodelBreath(float DeltaTime)
{
	const float Scale = CVarVmBreath.GetValueOnGameThread();
	if (Scale <= 0.f)
	{
		VmBreathPos = FVector::ZeroVector; VmBreathRot = FRotator::ZeroRotator;
		return;
	}
	VmBreathTime += DeltaTime;
	const float T = VmBreathTime;
	const float Rate = FMath::Max(FeelOv(CVarVmBreathRate, CurrentFeel.BreathRate), 0.01f);
	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	// Moviéndose, el bob de la caminata ya mueve el arma: la respiración se nota sobre todo quieto.
	const float Speed = GetVelocity().Size2D();
	const float Still = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 300.f), FVector2f(1.f, 0.4f), Speed);
	const float A = FeelOv(CVarVmBreathDeg, CurrentFeel.BreathDeg) * Scale * Still * FMath::Lerp(1.f, FeelOv(CVarVmBreathADS, CurrentFeel.BreathADSScale), ADSAlpha);
	// Respiración: el pecho sube y baja (pitch + un poco de Z) con un ritmo casi periódico; encima ruido de Perlin lento
	// (deriva del pulso y del brazo) distinto por eje.
	const float Breath = FMath::Sin(2.f * PI * Rate * T + 0.6f * FMath::PerlinNoise1D(T * 0.13f));
	const float NP = FMath::PerlinNoise1D(T * 0.55f + 11.3f);
	const float NY = FMath::PerlinNoise1D(T * 0.47f + 37.1f);
	const float NR = FMath::PerlinNoise1D(T * 0.39f + 71.7f);
	// Latido: un pulso chiquito ~1,2 Hz.
	const float Beat = FMath::Pow(FMath::Max(FMath::Sin(2.f * PI * 1.2f * T), 0.f), 8.f);
	VmBreathRot = FRotator((Breath * 0.6f + NP * 0.8f + Beat * 0.15f) * A, NY * A, NR * A * 1.5f);
	VmBreathPos = FVector(0.f, 0.f, Breath * 0.32f * A); // 0,08 cm con los 0,25 grados de antes; baja junto con BreathDeg
}

bool AMW19Character::CanJumpInternal_Implementation() const
{
	// Salto para cancelar el slide: el motor no deja saltar agachado, pero acá la cápsula todavía se está parando.
	const UMW19MovementComponent* Move = GetMW19Movement();
	if (bSlideCancelJump || (Move && Move->IsSlideJumpPending())) // el segundo: servidor y repeticiones del cliente
	{
		return JumpIsAllowedInternal();
	}
	return Super::CanJumpInternal_Implementation();
}

static TAutoConsoleVariable<int32> CVarSlideGesture(TEXT("cg_slideGesture"), 1,
	TEXT("1 = gestos de slide de IW (iw9_vm_gesture_slide_*): brazo izquierdo por la capa del ABP (cg_addGestureLayer) y el arma con el tag_weapon del clip _rhand."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideGestureLeft(TEXT("cg_slideGestureLeft"), 0.f,
	TEXT("Peso del brazo izquierdo del clip iw9 en la entrada del slide. 0 = la mano sigue en el guardamanos, como en el video de MW19 (el clip la aleja 47-70 cm del agarre)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideGestureWeapon(TEXT("cg_slideGestureWeapon"), 1.f,
	TEXT("Cuanto del movimiento del arma del clip _rhand se aplica durante el slide (0 = el arma no se mueve)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideOutStart(TEXT("cg_slideOutStart"), 0.75f,
	TEXT("Segundos de slide en que el arma empieza a volver (MW19: 0,74-0,78 s, antes de que termine el movimiento)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideOutTime(TEXT("cg_slideOutTime"), 0.3f,
	TEXT("Segundos que tarda el arma en volver en la salida normal (MW19 ~0,3 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideCancelTime(TEXT("cg_slideCancelTime"), 0.17f,
	TEXT("Segundos que tarda el arma en volver al cancelar el slide (MW19 0,13-0,23 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideInRate(TEXT("cg_slideInRate"), 1.8f,
	TEXT("Velocidad del clip iw9 de entrada. A 1 la pose llega a los ~0,5 s; en MW19 en 0,1-0,25 s."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideInDip(TEXT("cg_slideInDip"), 1.f,
	TEXT("Cuanto de la caida de 17 cm del clip iw9 de entrada se aplica. Menos de 1 deja ver la culata cruzando la camara al pasar del sprint de keeper."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideFireExit(TEXT("cg_slideFireExit"), 0.15f,
	TEXT("Segundos en que el arma pasa de la pose del slide a la de cadera al disparar."), ECVF_Default);

bool AMW19Character::IsSlideFireBlocked() const
{
	const UMW19MovementComponent* Move = Cast<UMW19MovementComponent>(GetCharacterMovement());
	// Solo la cadera: apuntando durante el slide se dispara como siempre.
	if (FirstPersonCamera && FirstPersonCamera->GetADSAlpha() >= 0.5f) return false;
	return Move && Move->GetMovementState() == EMW19MovementState::Sliding && SlideElapsed < CVarSlideFireTime.GetValueOnGameThread();
}

// Clip del gesto por fase: 1 = entrada, 2 = loop, 3 = salida.
static UAnimSequence* LoadGestureClip(int32 Phase, bool bRight)
{
	static const TCHAR* Names[] = { TEXT(""), TEXT("iw9_vm_gesture_slide_in"), TEXT("iw9_vm_gesture_slide_loop"), TEXT("iw9_vm_gesture_slide_out") };
	if (Phase < 1 || Phase > 3) return nullptr;
	const FString Name = FString(Names[Phase]) + (bRight ? TEXT("_rhand") : TEXT(""));
	return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/_main/placeholder/anim/gesture/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void AMW19Character::UpdateSlideAnimation()
{
	SlidePoseWeight = 0.f;
	UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance();
	UMW19MovementComponent* Move = GetMW19Movement();
	SlideWeaponDelta = FTransform::Identity;
	if (!AnimInst || !Move || !GetWorld())
	{
		return;
	}
	if (UpdateMantleAnimation(AnimInst))
	{
		return;
	}
	if (SlideGestureClips.Num() < 7)
	{
		SlideGestureClips.SetNum(7);
		for (int32 P = 1; P <= 3; ++P) { SlideGestureClips[P] = LoadGestureClip(P, false); SlideGestureClips[P + 3] = LoadGestureClip(P, true); }
	}
	// Paso recortado a 1/30 s: un cuadro lento (la primera vez que se carga una zona del mapa: 100-240 ms) hacía la
	// entrada del gesto de golpe (medido: 15-25 cm en un cuadro al empezar el slide, solo la primera vez en la sesión).
	const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 1.f / 30.f);
	const bool bSliding = CVarSlideGesture.GetValueOnGameThread() != 0 && Move->GetMovementState() == EMW19MovementState::Sliding;
	AnimInst->bSlideActive = Move->GetMovementState() == EMW19MovementState::Sliding;

	// Fases: entrada (clip de 0.73 s) -> loop -> salida (clip de 0.8 s comprimido a cg_slideOutTime). Como en MW19 el arma
	// empieza a volver a los cg_slideOutStart s, antes de que termine el movimiento; cancelado (salto, sprint o agacharse)
	// vuelve en cg_slideCancelTime. Los tiempos los marca el clip _rhand (el del brazo izquierdo es un poco más corto).
	const bool bNewSlide = bSliding && !bWasSlidingAnim;
	// Cancelado: cortado antes del final o en el tramo final después de que el movimiento terminó (CancelSlide lo cuenta).
	const bool bTailCancel = Move->GetSlideCancelCount() != LastSlideCancelCount && !bSliding;
	LastSlideCancelCount = Move->GetSlideCancelCount();
	const bool bCancelled = (!bSliding && bWasSlidingAnim && SlideElapsed < 0.95f) || bTailCancel;
	bWasSlidingAnim = bSliding;
	if (bNewSlide) { SlidePhase = 1; SlidePhaseTime = 0.f; bSlideFired = false; SlideFireBlend = 0.f; }
	else if ((SlidePhase == 1 || SlidePhase == 2) && (!bSliding || SlideElapsed >= CVarSlideOutStart.GetValueOnGameThread()))
	{
		SlidePhase = 3; SlidePhaseTime = 0.f;
		SlideOutDur = FMath::Max((bCancelled ? CVarSlideCancelTime : CVarSlideOutTime).GetValueOnGameThread(), 0.05f);
	}
	else if (SlidePhase == 3)
	{
		if (bCancelled) // cancelado cuando el arma ya estaba volviendo: apura lo que falta
		{
			const float NewDur = FMath::Max(CVarSlideCancelTime.GetValueOnGameThread(), 0.05f);
			SlideOutDur = FMath::Min(SlideOutDur, NewDur);
		}
		const UAnimSequence* OutClip = SlideGestureClips[6].Get();
		SlidePhaseTime += Dt * (OutClip ? OutClip->GetPlayLength() / SlideOutDur : 1.f);
	}
	else if (SlidePhase != 0)
	{
		SlidePhaseTime += Dt * (SlidePhase == 1 ? FMath::Max(CVarSlideInRate.GetValueOnGameThread(), 0.1f) : 1.f);
	}
	auto PhaseClip = [this](bool bRight) -> UAnimSequence*
	{
		const int32 i = SlidePhase + (bRight ? 3 : 0);
		return SlidePhase != 0 && SlideGestureClips.IsValidIndex(i) ? SlideGestureClips[i].Get() : nullptr;
	};
	UAnimSequence* Right = PhaseClip(true);
	if (SlidePhase == 1 && Right && SlidePhaseTime >= Right->GetPlayLength())
	{
		SlidePhase = 2; SlidePhaseTime = 0.f; Right = PhaseClip(true);
	}
	if (SlidePhase == 2 && Right && Right->GetPlayLength() > 0.f)
	{
		SlidePhaseTime = FMath::Fmod(SlidePhaseTime, Right->GetPlayLength());
	}
	if (SlidePhase == 3 && Right && SlidePhaseTime >= Right->GetPlayLength())
	{
		SlidePhase = 0; Right = nullptr;
	}
	UAnimSequence* Left = PhaseClip(false);
	if (SlidePhase == 0 || !Left || !Right)
	{
		SlideClipDelta = FTransform::Identity; SlideBlendPhase = 0;
		bSlideFired = false; SlideFireBlend = 0.f;
		AnimInst->SetGesture(nullptr, 0.f, 0.f);
		return;
	}

	// Peso del clip del arma y de la pose/brazo izquierdo. La salida normal reproduce el clip entero (termina en cero).
	float ClipWeight = 1.f, PoseWeight = 1.f;
	if (SlidePhase == 1) ClipWeight = PoseWeight = FMath::SmoothStep(0.f, 0.15f * FMath::Max(CVarSlideInRate.GetValueOnGameThread(), 0.1f), SlidePhaseTime); // 0.15 s reales para que no salte desde el sprint
	else if (SlidePhase == 3) ClipWeight = PoseWeight = 1.f - FMath::SmoothStep(0.f, Right->GetPlayLength(), SlidePhaseTime);
	// Apuntando durante el slide el arma sube derecha a la mira (MW19): el gesto se apaga con el ADS. Disparando desde la
	// cadera también se apaga, en cg_slideFireExit segundos, y no vuelve hasta el próximo slide.
	if (bSlideFired) SlideFireBlend = FMath::Min(SlideFireBlend + Dt / FMath::Max(CVarSlideFireExit.GetValueOnGameThread(), 0.01f), 1.f);
	const float Keep = (1.f - (FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f)) * (1.f - FMath::SmoothStep(0.f, 1.f, SlideFireBlend));
	ClipWeight *= Keep;
	PoseWeight *= Keep;

	// Brazo izquierdo: sigue el clip mientras suelta el arma en la entrada (cuadros 0-14) y vuelve al IK del guardamanos
	// cuando el clip la trae de vuelta (en loop y salida la muñeca de IW queda en el arma, pero con el agarre de su rifle:
	// en la M4 quedaba la mano abierta al costado; en el video de MW19 agarra el guardamanos).
	const float LeftWeight = SlidePhase == 1 ? PoseWeight * (1.f - FMath::SmoothStep(0.4f, 0.6f, SlidePhaseTime)) : 0.f;
	AnimInst->SetGesture(Left, FMath::Min(SlidePhaseTime, Left->GetPlayLength()), LeftWeight * FMath::Clamp(CVarSlideGestureLeft.GetValueOnGameThread(), 0.f, 1.f));
	SlidePoseWeight = PoseWeight;

	// Arma: el clip _rhand trae en tag_weapon el movimiento respecto de la pose quieta (traslación en cm y rotación;
	// cero/identidad = sin cambio, como termina la salida). Se aplica a todo el viewmodel en ApplySlideWeaponDelta.
	USkeleton* Skel = Right->GetSkeleton();
	const int32 Bone = Skel ? Skel->GetReferenceSkeleton().FindBoneIndex(TEXT("tag_weapon")) : INDEX_NONE;
	if (Bone == INDEX_NONE)
	{
		return;
	}
	FTransform Raw;
	Right->GetBoneTransform(Raw, FSkeletonPoseBoneIndex(Bone), FMath::Min(SlidePhaseTime, Right->GetPlayLength()), true);
	FVector Move3 = Raw.GetTranslation();
	if (SlidePhase == 1 && Move3.Z < 0.f) // la caída del clip de entrada sacaba el arma de la pantalla ~0,17 s
	{
		const float Dip = FMath::Clamp(CVarSlideInDip.GetValueOnGameThread(), 0.f, 1.f);
		Move3.Z *= FMath::Lerp(Dip, 1.f, FMath::SmoothStep(0.35f, 0.6f, SlidePhaseTime));
	}
	FTransform Delta(Raw.GetRotation().GetNormalized(), Move3);
	// La salida no arranca donde está el loop: mezcla corta al cambiar de fase.
	if (SlidePhase != SlideBlendPhase)
	{
		SlideBlendFrom = SlideClipDelta;
		SlideBlendTime = SlideBlendPhase == 0 ? 99.f : 0.f;
		SlideBlendPhase = SlidePhase;
	}
	if (SlideBlendTime < 0.15f)
	{
		SlideBlendTime += Dt;
		FTransform From = SlideBlendFrom;
		From.BlendWith(Delta, FMath::SmoothStep(0.f, 0.15f, SlideBlendTime));
		Delta = From;
	}
	SlideClipDelta = Delta;
	Delta.BlendWith(FTransform::Identity, 1.f - FMath::Clamp(ClipWeight * CVarSlideGestureWeapon.GetValueOnGameThread(), 0.f, 1.f));
	SlideWeaponDelta = Delta;
	if (CVarPickupDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[SLIDEGEST] fase %d t=%.2f peso %.2f delta T=%s R=%s"), SlidePhase, SlidePhaseTime, ClipWeight,
			*Delta.GetTranslation().ToCompactString(), *Delta.Rotator().ToCompactString());
	}
}

static TAutoConsoleVariable<float> CVarMantleVMBlend(TEXT("cg_mantleVMBlend"), 0.12f,
	TEXT("Segundos de entrada (y de salida, x1,5) del gesto de mantle del viewmodel (antes 0,08: el arma y la cámara arrancaban con un quiebre)."), ECVF_Default);

// Mantle en el viewmodel: igual que el slide, el clip base mueve el brazo izquierdo por la capa de gesto del ABP (la mano
// apoya en el borde) y el _rhand trae en tag_weapon el movimiento del arma, que se aplica a todo el viewmodel. La calibración
// de las manos sobre el borde (GetCurrentVMHandOffset, cm en los ejes de tag_torso) se suma mientras la mano está apoyada.
static TAutoConsoleVariable<FString> CVarMantlePlantIn(TEXT("cg_mantlePlantIn"), TEXT("0.08 0.2"),
	TEXT("Mantle FP: tramo (alfa del clip, inicio fin) en que la palma izquierda entra a apoyarse en el borde."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantlePlantOut(TEXT("cg_mantlePlantOut"), TEXT("0.45 0.62"),
	TEXT("Mantle FP: tramo (alfa del clip, inicio fin) en que la palma izquierda se despega del borde."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMantleShotAtPlant(TEXT("cg_mantleShotAtPlant"), 0,
	TEXT("Prueba: 1 = saca una captura en el cuadro en que la palma izquierda termina de apoyarse en el borde."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantleCam(TEXT("cg_mantleCam"), TEXT("1 1"),
	TEXT("Mantle FP: escala del movimiento de cámara de los clips _rhand: \"giro bajada\" (giro = roll/pitch/yaw de tag_camera; bajada = tag_view, la cabeza). 0 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMantleGunlessDelta(TEXT("cg_mantleGunlessDelta"), 0.f,
	TEXT("Mantle alto (clips gunless, tiers 4-5): escala del delta de tag_weapon del _rhand sobre el viewmodel. En IW esos clips esconden el arma (j_gun gira hasta 56°), así que aplicado tal cual dejaba el arma cruzada en pantalla; 0 = no se aplica y el arma baja con cg_mantleGunStow."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantleGunStowWindow(TEXT("cg_mantleGunStowWindow"), TEXT("0 0.2 0.7 0.95"),
	TEXT("Mantle alto: tramos (alfa del clip) en que el arma baja (inicio fin) y vuelve (inicio fin)."), ECVF_Default);
static FVector2D ParseMantleWindow(const FString& S)
{
	TArray<FString> P; S.Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(P);
	return P.Num() >= 2 ? FVector2D(FCString::Atof(*P[0]), FCString::Atof(*P[1])) : FVector2D(0.f, 1.f);
}

bool AMW19Character::UpdateMantleAnimation(UMW19WeaponAnimInstance* AnimInst)
{
	const bool bOn = IsMantling() && MantleComponent->GetCurrentMantleVMClip() && MantleComponent->GetCurrentMantleVMRHandClip();
	if (!bOn)
	{
		if (bMantleAnimWasOn)
		{
			bMantleAnimWasOn = false;
			AnimInst->SetGesture(nullptr, 0.f, 0.f);
			AnimInst->LedgePlantWeight = 0.f;
			AnimInst->GunStowWeight = 0.f;
			if (FirstPersonCamera) { FirstPersonCamera->MantleViewOffset = FVector::ZeroVector; FirstPersonCamera->MantleCamLocal = FTransform::Identity; }
			SlideWeaponDelta = FTransform::Identity;
			SlidePhase = 0;
			SlideClipDelta = FTransform::Identity;
			SlideBlendPhase = 0;
		}
		return false;
	}
	bMantleAnimWasOn = true;
	UAnimSequence* Left = MantleComponent->GetCurrentMantleVMClip();
	UAnimSequence* Right = MantleComponent->GetCurrentMantleVMRHandClip();
	const float Dur = FMath::Max(MantleComponent->GetMantleDuration(), 0.05f);
	const float Elapsed = FMath::Min(MantleComponent->GetMantleTimeElapsed(), Dur);
	const float Blend = FMath::Max(CVarMantleVMBlend.GetValueOnGameThread(), 0.01f);
	const float W = FMath::SmoothStep(0.f, Blend, Elapsed) * (1.f - FMath::SmoothStep(Dur - Blend * 1.5f, Dur, Elapsed));
	const float TL = FMath::Min(Elapsed * Left->GetPlayLength() / Dur, Left->GetPlayLength());
	const float TR = FMath::Min(Elapsed * Right->GetPlayLength() / Dur, Right->GetPlayLength());
	AnimInst->SetGesture(Left, TL, W);
	SlidePoseWeight = 0.f;
	SlideWeaponDelta = FTransform::Identity;
	USkeleton* Skel = Right->GetSkeleton();
	const int32 Bone = Skel ? Skel->GetReferenceSkeleton().FindBoneIndex(TEXT("tag_weapon")) : INDEX_NONE;
	// Clips gunless (tiers 4-5): en IW el arma va escondida y el brazo derecho también trepa. Acá el delta de tag_weapon se
	// apaga (cg_mantleGunlessDelta) y el brazo derecho baja el arma fuera de cuadro (cg_mantleGunStow, en la malla de brazos).
	const bool bGunless = Right->GetName().Contains(TEXT("gunless"));
	const float A = Elapsed / Dur;
	if (Bone != INDEX_NONE)
	{
		FTransform Raw;
		Right->GetBoneTransform(Raw, FSkeletonPoseBoneIndex(Bone), TR, true);
		FTransform Delta(Raw.GetRotation().GetNormalized(), Raw.GetTranslation());
		const float DeltaW = W * (bGunless ? FMath::Clamp(CVarMantleGunlessDelta.GetValueOnGameThread(), 0.f, 1.f) : 1.f);
		Delta.BlendWith(FTransform::Identity, 1.f - DeltaW);
		SlideWeaponDelta = Delta;
	}
	AnimInst->GunStowWeight = 0.f;
	if (bGunless)
	{
		TArray<FString> P; CVarMantleGunStowWindow.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(P);
		const float Wn[4] = { P.Num() > 0 ? FCString::Atof(*P[0]) : 0.f, P.Num() > 1 ? FCString::Atof(*P[1]) : 0.2f, P.Num() > 2 ? FCString::Atof(*P[2]) : 0.7f, P.Num() > 3 ? FCString::Atof(*P[3]) : 0.95f };
		AnimInst->GunStowWeight = FMath::SmoothStep(Wn[0], FMath::Max(Wn[1], Wn[0] + 0.01f), A) * (1.f - FMath::SmoothStep(Wn[2], FMath::Max(Wn[3], Wn[2] + 0.01f), A));
	}

	// Cámara del clip _rhand. En IW la cámara es tag_view (cuelga de tag_origin; la cabeza baja hasta 14 cm en los tiers 3-5)
	// por tag_camera (cuelga de tag_view vía tag_cambone; roll hasta -7,8°, pitch ±1,8°). El arma cuelga de tag_view, así que en
	// pantalla solo se ve tag_camera: va a la vista y el viewmodel queda donde lo pone el clip. Se resta la recta entre el primer
	// y el último cuadro (los gunless terminan con la cabeza 3,9 cm abajo) para que empiece y termine en cero sin salto.
	if (FirstPersonCamera)
	{
		const FReferenceSkeleton* RS = Skel ? &Skel->GetReferenceSkeleton() : nullptr;
		const int32 CamI = RS ? RS->FindBoneIndex(TEXT("tag_camera")) : INDEX_NONE;
		const int32 ViewI = RS ? RS->FindBoneIndex(TEXT("tag_view")) : INDEX_NONE;
		FVector ViewOff = FVector::ZeroVector;
		FTransform CamLocal = FTransform::Identity;
		if (CamI != INDEX_NONE && ViewI != INDEX_NONE)
		{
			// tag_camera respecto de tag_view (cadena de locales) y tag_view en el espacio del clip.
			auto Chain = [&](int32 From, int32 Stop, float Tm)
			{
				FTransform Acc = FTransform::Identity;
				for (int32 i = From; i != INDEX_NONE && i != Stop; i = RS->GetParentIndex(i))
				{
					FTransform X; Right->GetBoneTransform(X, FSkeletonPoseBoneIndex(i), Tm, true);
					Acc = Acc * X;
				}
				return Acc;
			};
			const float Len = Right->GetPlayLength();
			// Extremos del clip (primer y último cuadro) por clip: antes se evaluaban cada cuadro con datos crudos (4 cadenas de huesos).
			struct FMantleCamEnds { FTransform C0, C1; FVector V0, V1; };
			static TMap<FObjectKey, FMantleCamEnds> CamEndsCache;
			FMantleCamEnds* Ends = CamEndsCache.Find(FObjectKey(Right));
			if (!Ends)
			{
				Ends = &CamEndsCache.Add(FObjectKey(Right), FMantleCamEnds{ Chain(CamI, ViewI, 0.f), Chain(CamI, ViewI, Len),
					Chain(ViewI, INDEX_NONE, 0.f).GetLocation(), Chain(ViewI, INDEX_NONE, Len).GetLocation() });
			}
			const FTransform C0 = Ends->C0, C1 = Ends->C1, C = Chain(CamI, ViewI, TR);
			const FVector V0 = Ends->V0, V1 = Ends->V1;
			const float LA = Len > 0.f ? TR / Len : 1.f;
			const FVector2D K = ParseMantleWindow(CVarMantleCam.GetValueOnGameThread());
			ViewOff = (Chain(ViewI, INDEX_NONE, TR).GetLocation() - FMath::Lerp(V0, V1, LA)) * float(K.Y) * W;
			ViewOff = ViewOff.BoundToCube(20.f);
			const FQuat Line = FQuat::Slerp(C0.GetRotation(), C1.GetRotation(), LA);
			const FQuat Rot = FQuat::Slerp(FQuat::Identity, (C.GetRotation() * Line.Inverse()).GetNormalized(), FMath::Clamp(float(K.X) * W, 0.f, 2.f));
			CamLocal = FTransform(Rot, (C.GetLocation() - FMath::Lerp(C0.GetLocation(), C1.GetLocation(), LA)) * float(K.Y) * W);
		}
		FirstPersonCamera->MantleViewOffset = ViewOff;
		FirstPersonCamera->MantleCamLocal = CamLocal;
	}
	// Palma izquierda sobre el borde detectado (IK al final de la malla de brazos): solo quien tiene la detección (el dueño).
	const FMantleDetectionResult& D = MantleComponent->GetLastDetectionResult();
	const FVector2D PlantIn = ParseMantleWindow(CVarMantlePlantIn.GetValueOnGameThread()), PlantOut = ParseMantleWindow(CVarMantlePlantOut.GetValueOnGameThread());
	const float Plant = FMath::SmoothStep(float(PlantIn.X), float(PlantIn.Y), A) * (1.f - FMath::SmoothStep(float(PlantOut.X), float(PlantOut.Y), A));
	const bool bHasLedge = MantleComponent->GetMantleDrive() == EMW19MantleDrive::Full && D.bValid && !D.WallNormal.IsNearlyZero();
	AnimInst->LedgePlantWeight = bHasLedge ? Plant * W : 0.f;
	AnimInst->LedgeWallPointWS = D.WallImpactPoint;
	AnimInst->LedgeIntoWS = -D.WallNormal;
	AnimInst->LedgeTopZ = D.LedgeTopPoint.Z;
	AnimInst->LedgeHandOffset = MantleComponent->GetCurrentVMHandOffset();
	float FovW = 90.f, FovVM = 90.f;
	if (FirstPersonCamera)
	{
		// La vista real (con el giro de tag_camera, que el viewmodel no tiene).
		AnimInst->LedgeCamRot = FirstPersonCamera->GetComponentQuat() * FirstPersonCamera->MantleCamLocal.GetRotation();
		AnimInst->LedgeCamLoc = FirstPersonCamera->GetComponentLocation() + FirstPersonCamera->GetComponentQuat().RotateVector(FirstPersonCamera->MantleCamLocal.GetLocation());
		FovW = FirstPersonCamera->FieldOfView;
		FovVM = FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f ? FirstPersonCamera->FirstPersonFieldOfView : FovW;
		AnimInst->LedgeFovK = FMath::Tan(FMath::DegreesToRadians(FovVM * 0.5f)) / FMath::Max(FMath::Tan(FMath::DegreesToRadians(FovW * 0.5f)), 1e-3f);
	}
	// Prueba: captura justo cuando la palma termina de apoyarse (cg_mantleShotAtPlant 1).
	{
		static float LastPlant = 0.f;
		if (CVarMantleShotAtPlant.GetValueOnGameThread() != 0 && AnimInst->LedgePlantWeight >= 0.99f && LastPlant < 0.99f)
		{
			FScreenshotRequest::RequestScreenshot(FString(), false, true);
			UE_LOG(LogKeeper, Display, TEXT("[MANTLEVM] captura al apoyar (t %.2f)"), Elapsed);
		}
		LastPlant = AnimInst->LedgePlantWeight;
	}
	if (CVarMantleLog.GetValueOnGameThread() > 1)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MANTLEVM] t %.2f (%.2f) peso %.2f clip %s %.2f / %s %.2f delta T=%s R=%s | palma: apoyo %.2f dist antes %.1f después %.2f altura %.2f"), Elapsed, A, W, *Left->GetName(), TL, *Right->GetName(), TR,
			*SlideWeaponDelta.GetTranslation().ToCompactString(), *SlideWeaponDelta.Rotator().ToCompactString(),
				AnimInst->LedgePlantWeight, AnimInst->LedgePalmDistPre, AnimInst->LedgePalmDistPost, AnimInst->LedgePalmGapZ);
		if (FirstPersonCamera)
		{
			FMinimalViewInfo View; FirstPersonCamera->GetCameraView(0.f, View);
			UE_LOG(LogKeeper, Display, TEXT("[MANTLECAM] t %.2f (%.2f) cabeza %s giro %s | vista Z %.1f (cápsula %.1f) rot %s | arma baja %.2f%s"), Elapsed, A,
				*FirstPersonCamera->MantleViewOffset.ToCompactString(), *FirstPersonCamera->MantleCamLocal.Rotator().ToCompactString(),
				View.Location.Z, GetActorLocation().Z, *View.Rotation.ToCompactString(), AnimInst->GunStowWeight, bGunless ? TEXT(" (gunless)") : TEXT(""));
		}
		// En pantalla (0..1, fuera de ese rango no se ve): la palma dibujada con el FOV del viewmodel y el borde con el del mundo.
		auto Screen = [&](const FVector& P, float Fov) -> FVector2D
		{
			const FVector V = AnimInst->LedgeCamRot.UnrotateVector(P - AnimInst->LedgeCamLoc);
			if (V.X < 1.f) return FVector2D(-9.f, -9.f);
			int32 VX = 16, VY = 9;
			if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->GetViewportSize(VX, VY);
			const float T = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
			return FVector2D(0.5f + 0.5f * V.Y / (V.X * T), 0.5f - 0.5f * V.Z / (V.X * T) * float(VX) / float(FMath::Max(VY, 1)));
		};
		const FVector2D SP = Screen(AnimInst->LedgePalmWS, FovVM), SL = Screen(AnimInst->LedgeTargetWS, FovW);
		UE_LOG(LogKeeper, Display, TEXT("[MANTLEVM]   pantalla: palma (%.3f, %.3f) borde (%.3f, %.3f) dif %.1f px | FOV mundo %.1f vm %.1f"), SP.X, SP.Y, SL.X, SL.Y,
			FVector2D::Distance(SP * FVector2D(960, 540), SL * FVector2D(960, 540)), FovW, FovVM);
	}
	return true;
}

static TAutoConsoleVariable<FString> CVarSlidePoseRot(TEXT("cg_slidePoseRot"), TEXT("-1 2 -12"), // contra el video 00-10-11 6,0 s (M4): alza ~(752,885) y guion ~(862,650) a 1080p; keeper (781,877) y (863,640)
	TEXT("Correccion fija del giro del arma durante el slide, encima del clip iw9: grados \"pitch yaw roll\" en espacio de camara, alrededor de tag_weapon."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarSlidePoseOffset(TEXT("cg_slidePoseOffset"), TEXT("0 -6.7 -0.5"),
	TEXT("Correccion fija del corrimiento del arma durante el slide, cm \"adelante derecha arriba\" en espacio de camara."), ECVF_Default);
static FVector ParseSlideVec(const FString& S) { TArray<FString> P; S.Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(P); FVector V = FVector::ZeroVector; for (int32 i = 0; i < FMath::Min(P.Num(), 3); ++i) V[i] = FCString::Atof(*P[i]); return V; }

void AMW19Character::ApplySlideWeaponDelta()
{
	if (!FirstPersonArmsMesh || FirstPersonArmsMesh->GetBoneIndex(TEXT("tag_weapon")) == INDEX_NONE)
	{
		return;
	}
	// Movimiento del clip: giro y corrimiento de tag_weapon en los ejes de tag_torso, como cuerpo rígido (los dos brazos
	// van con el arma). En espacio del componente p' = P + Q (p - P) + T, y se compone con la malla.
	if (!SlideWeaponDelta.Equals(FTransform::Identity, 1e-4))
	{
		const FVector P = FirstPersonArmsMesh->GetSocketTransform(TEXT("tag_weapon"), RTS_Component).GetLocation();
		const FQuat Torso = FirstPersonArmsMesh->GetSocketTransform(TEXT("tag_torso"), RTS_Component).GetRotation();
		const FQuat Q = Torso * SlideWeaponDelta.GetRotation() * Torso.Inverse();
		const FVector T = Torso.RotateVector(SlideWeaponDelta.GetTranslation());
		FirstPersonArmsMesh->SetRelativeTransform(FTransform(Q, P + T - Q.RotateVector(P)) * FirstPersonArmsMesh->GetRelativeTransform());
	}
	// Corrección fija contra el video, con el peso del gesto.
	if (SlidePoseWeight > 0.f)
	{
		const FVector R = ParseSlideVec(CVarSlidePoseRot.GetValueOnGameThread()) * SlidePoseWeight;
		const FVector O = ParseSlideVec(CVarSlidePoseOffset.GetValueOnGameThread()) * SlidePoseWeight;
		if (!R.IsNearlyZero() || !O.IsNearlyZero())
		{
			const FTransform M = FirstPersonArmsMesh->GetRelativeTransform();
			const FVector P = M.TransformPosition(FirstPersonArmsMesh->GetSocketTransform(TEXT("tag_weapon"), RTS_Component).GetLocation());
			const FQuat Q = FRotator(R.X, R.Y, R.Z).Quaternion();
			FTransform N = M;
			N.SetLocation(P + Q.RotateVector(M.GetLocation() - P) + O);
			N.SetRotation(Q * M.GetRotation());
			FirstPersonArmsMesh->SetRelativeTransform(N);
		}
	}
}

// ---------------- Inercia del viewmodel en los cambios de pose del slide ----------------
// Al empezar/terminar el gesto de slide los brazos cambian de pose de golpe (sprint -> quieto -> sprint). Se guarda
// la diferencia con el cuadro anterior y se desvanece en cg_viewmodelInertiaTime segundos (como la inercialización de
// animaciones): sin saltos de la mano ni del arma (medido antes: 32-48 cm en un cuadro).
static TAutoConsoleVariable<float> CVarViewmodelInertiaTime(TEXT("cg_viewmodelInertiaTime"), 0.f,
	TEXT("Segundos en que se desvanece el salto de pose del viewmodel al entrar/salir del slide. 0 = sin suavizar."), ECVF_Default);

void AMW19Character::ApplyViewmodelInertia(float DeltaTime)
{
	if (!FirstPersonArmsMesh)
	{
		return;
	}
	const bool bGestureOn = SlidePoseWeight > 0.f;
	const FTransform Cur = FirstPersonArmsMesh->GetRelativeTransform();
	const float Dur = CVarViewmodelInertiaTime.GetValueOnGameThread();
	if (bHasLastFinalArms && Dur > 0.f && (SlidePhase != InertiaLastPhase || bGestureOn != bInertiaLastGestureOn))
	{
		// Offset tal que Last = Offset * Cur (lo que se saltó este cuadro), sumado a lo que quedaba del anterior.
		InertiaOffset = LastFinalArmsRel * Cur.Inverse();
		InertiaTime = 0.f;
	}
	InertiaLastPhase = SlidePhase;
	bInertiaLastGestureOn = bGestureOn;
	FTransform Final = Cur;
	if (InertiaTime < Dur)
	{
		InertiaTime += DeltaTime;
		const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(InertiaTime / Dur, 0.f, 1.f));
		FTransform Off = InertiaOffset;
		Off.BlendWith(FTransform::Identity, A);
		Final = Off * Cur;
		FirstPersonArmsMesh->SetRelativeTransform(Final);
	}
	LastFinalArmsRel = Final;
	bHasLastFinalArms = true;
}

FVector2D AMW19Character::StepShotKicks(float DeltaTime)
{
	FVector2D Step = FVector2D::ZeroVector;
	for (int32 i = ShotKicks.Num() - 1; i >= 0; --i)
	{
		FShotKick& K = ShotKicks[i];
		K.Elapsed += DeltaTime;
		const float U = FMath::Clamp(K.Elapsed / FMath::Max(K.Duration, 0.001f), 0.f, 1.f);
		// Parejo (velocidad constante: los tramos solapados dan una subida continua) + algo de golpe al inicio.
		const float F = (1.f - K.Punch) * U + K.Punch * (1.f - FMath::Pow(1.f - U, 3.f));
		const FVector2D Target = K.Total * F;
		Step += Target - K.Applied;
		K.Applied = Target;
		if (U >= 1.f) ShotKicks.RemoveAtSwap(i);
	}
	return Step;
}

// Sensación de disparo del arma equipada: al cambiar de arma los resortes no saltan, los parámetros van hacia los del
// arma nueva con una constante de tiempo cg_feelBlendTime (todos los float de FWeaponFeelStats, por reflexión).
static TAutoConsoleVariable<float> CVarFeelBlendTime(TEXT("cg_feelBlendTime"), 0.25f, TEXT("Segundos (constante de tiempo) en que la sensación de disparo pasa a la del arma nueva."), ECVF_Default);

void AMW19Character::UpdateWeaponFeel(float DeltaTime)
{
	const UWeaponReceiverDataAsset* Data = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	if (!bFirstPersonLive && bFeelInitialized && FeelOf.Get() == Data) return; // nadie ve la mezcla: alcanza con una vez por arma
	FeelOf = Data;
	const FWeaponFeelStats Target = FeelPresetOverride.IsSet() ? FeelPresetOverride.GetValue() : (Data ? Data->Feel : FWeaponFeelStats());
	if (ShotMotionSet != Target.ShotMotionSet) { ShotMotionSet = Target.ShotMotionSet; ShotTime = 100.f; ShotClipW = ShotSustainW = 0.f; }
	const float Tau = CVarFeelBlendTime.GetValueOnGameThread();
	const float A = (!bFeelInitialized || Tau <= 0.f || !bFirstPersonLive) ? 1.f : 1.f - FMath::Exp(-FMath::Min(DeltaTime, 0.033f) / Tau);
	bFeelInitialized = true;
	for (TFieldIterator<FFloatProperty> It(FWeaponFeelStats::StaticStruct()); It; ++It)
	{
		float* Cur = It->ContainerPtrToValuePtr<float>(&CurrentFeel);
		const float* Tgt = It->ContainerPtrToValuePtr<float>(&Target);
		*Cur += (*Tgt - *Cur) * A;
	}
	if (FirstPersonCamera)
	{
		FirstPersonCamera->Feel = CurrentFeel;
	}
	const float HipDelay = FMath::Max(FeelOv(CVarHipRecoveryDelay, CurrentFeel.HipRecoveryDelaySec), 0.f);
	const float HipOmega = FMath::Max(FeelOv(CVarHipRecoveryOmega, CurrentFeel.HipRecoveryOmega), 0.5f);
	const float HipZeta = FMath::Clamp(FeelOv(CVarHipRecoveryDamping, CurrentFeel.HipRecoveryDamping), 0.05f, 2.f);
	if (WeaponComponent) WeaponComponent->SetHipRecovery(HipDelay, HipOmega, HipZeta);
	if (UMW19WeaponAnimInstance* AnimInst = GetArmsAnimInstance()) AnimInst->SetHipRecovery(HipDelay, HipOmega, HipZeta);
}

// cg_feelDump: escribe en el log [FEELDUMP] los valores de sensación que se están usando ahora (mezcla incluida).
static FAutoConsoleCommandWithWorldAndArgs GFeelDumpCommand(
	TEXT("cg_feelDump"),
	TEXT("Escribe en el log los valores de FWeaponFeelStats que usa ahora el personaje local (durante un cambio de arma, los mezclados)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) return;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			if (!It->IsLocalHuman()) continue;
			FString Text;
			for (TFieldIterator<FFloatProperty> P(FWeaponFeelStats::StaticStruct()); P; ++P)
			{
				Text += FString::Printf(TEXT("%s=%.4g "), *P->GetName(), *P->ContainerPtrToValuePtr<float>(&It->CurrentFeel));
			}
			UE_LOG(LogKeeper, Display, TEXT("[FEELDUMP] %s"), *Text);
		}
	}));

// cg_feelPreset smg|ar|sniper|off: prueba los presets de referencia sobre el arma equipada (no toca el Data Asset).
static FAutoConsoleCommandWithWorldAndArgs GFeelPresetCommand(
	TEXT("cg_feelPreset"),
	TEXT("Prueba un preset de sensación de disparo sobre el arma actual: smg, ar, sniper u off (vuelve al Data Asset)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() == 0) return;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			if (!It->IsLocalHuman()) continue;
			const FString P = Args[0].ToLower();
			if (P == TEXT("off")) { It->FeelPresetOverride.Reset(); }
			else
			{
				FWeaponFeelStats F; // AR = valores por defecto (M4 calibrada)
				if (P == TEXT("smg"))
				{
					F.ViewmodelPosFreqHz = 9.f; F.ViewmodelRotFreqHz = 11.f; F.KickBackHip = 0.8f; F.KickBackADS = 3.f; F.ViewmodelPosFreqHzADS = 3.f;
					F.KickRotHip = 1.1f; F.KickRotADS = 0.6f; F.KickRollHip = 1.6f; F.CameraKickPitch = 0.25f; F.CameraKickYaw = 0.4f;
					F.SwayFreqHz = 4.5f; F.SwayDamping = 0.6f; F.BreathDeg = 0.2f; F.AimKickPunch = 0.25f;
				}
				else if (P == TEXT("sniper"))
				{
					F.ViewmodelPosFreqHz = 5.f; F.ViewmodelPosDamping = 0.8f; F.ViewmodelRotFreqHz = 6.f; F.ViewmodelRotDamping = 0.8f;
					F.KickBackHip = 3.f; F.KickBackADS = 5.f; F.ViewmodelPosFreqHzADS = 1.8f; F.KickUp = 0.4f; F.KickRotHip = 4.f; F.KickRotADS = 2.5f; F.KickRollHip = 2.f;
					F.CameraKickPitch = 1.2f; F.CameraKickYaw = 0.3f; F.CameraKickFreqHz = 7.f; F.CameraKickDamping = 0.9f;
					F.SwayFreqHz = 2.5f; F.SwayDamping = 0.5f; F.BreathDeg = 0.35f; F.BreathADSScale = 0.5f;
					F.AimKickSpread = 0.5f; F.AimKickPunch = 0.7f; F.ADSStiffnessMultiplier = 1.2f; F.FireAnimADSLock = 0.f;
					// Sin calibrar contra video: kick más lento y parejo, poste que se hunde más y tarda más en volver.
					F.AimKickSpring = 0.5f; F.AimKickSpringJitter = 0.06f; F.AimKickMinTimeSec = 0.1f;
					F.ADSSightSagPerShotDeg = 0.08f; F.ADSSightSagMaxDeg = 0.35f; F.ADSSightSagReturnSec = 0.25f;
				}
				It->FeelPresetOverride = F;
			}
			UE_LOG(LogKeeper, Display, TEXT("[FEEL] preset %s"), *P);
		}
	}));

// Ghost (2026-11-29): en ADS, moviéndose de costado, el poste delantero se iba hasta ~18 px del centro (medido a 1080p
// con cg_autoTest sight); el alza trasera estaba bien. Límite suave: el viewmodel gira alrededor del ALZA lo justo para
// que el poste no pase de cg_adsFrontPostMaxPx (la trasera sigue libre). Va al final, después de resortes e inercia.
// 2026-12-01 (M4-Kastov-ADS-Sway-8dir.mp4, poste y anillo seguidos por separado): en MW19 el poste casi no se mueve
// (±2 px, oscila 1-7) y es el anillo trasero el que se corre (~15 px de costado) y se balancea alrededor de él. Con 10 px
// el poste de keeper se iba ±8 y alza y poste se movían juntos (sin desfase). Con 2 px: poste ±1,8 y anillo-poste -15,4
// de costado (video -14,9); el alza conserva su calibración (sway_calib igual). Scripts/video/sight_gap_*. Por arma
// (Feel.ADSFrontPostMaxPx): M4 2, Kastov 10 (su poste ya se mueve poco y con 2 perdía balanceo calibrado).
static TAutoConsoleVariable<float> CVarAdsFrontPostMaxPx(TEXT("cg_adsFrontPostMaxPx"), -1.f,
	TEXT("ADS: máximo que el poste de la mira (tag_weapon_focus) se aleja del centro, en px a 1080p. 0 = sin límite; -1 = el del arma (Feel.ADSFrontPostMaxPx)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAdsFrontPostMaxPxFire(TEXT("cg_adsFrontPostMaxPxFire"), 10.f,
	TEXT("ADS disparando: límite del poste mientras dura la ráfaga (el hundimiento lo despega ~10 px, como MW19)."), ECVF_Default);

void AMW19Character::ClampADSFrontPost()
{
	// Disparando, el poste se despega del centro con el hundimiento (~10 px, como MW19): el límite vuelve a
	// cg_adsFrontPostMaxPxFire y se cierra de a poco (0,4 s) después del último tiro.
	const float SinceShot = GetWorld() ? (float)(GetWorld()->GetTimeSeconds() - LastSagShotTime) : 100.f;
	const float FireW = FMath::Clamp(1.f - (SinceShot - 0.1f) / 0.4f, 0.f, 1.f);
	const float MaxPx = FMath::Lerp(FeelOv(CVarAdsFrontPostMaxPx, CurrentFeel.ADSFrontPostMaxPx), CVarAdsFrontPostMaxPxFire.GetValueOnGameThread(), FMath::SmoothStep(0.f, 1.f, FireW));
	if (MaxPx <= 0.f || !FirstPersonCamera || !FirstPersonArmsMesh || !CurrentWeapon) return;
	const float ADSAlpha = FirstPersonCamera->GetADSAlpha();
	if (ADSAlpha < 0.5f) return;
	const UWeaponReceiverDataAsset* SD = CurrentWeapon->GetReceiverData();
	const FName RearName = (SD && !SD->ADSRearSightBone.IsNone()) ? SD->ADSRearSightBone : FName(TEXT("tag_reflex"));
	const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"));
	const USkeletalMeshComponent* RC = FindViewmodelBoneComponent(RearName);
	if (!FC || !RC) return;
	const FTransform Cam = FirstPersonCamera->GetComponentTransform();
	const FVector Pf = Cam.InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus")));
	const FVector Pr = Cam.InverseTransformPosition(RC->GetSocketLocation(RearName));
	if (Pf.X < 1.f) return;
	const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
	// En pantalla: px = (y/x) / tan(fov/2) * 960 (ancho 1920 de referencia; a 16:9 es el mismo número en alto).
	const float K = 960.f / FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f));
	const FVector2D T(Pf.Y / Pf.X, Pf.Z / Pf.X);
	const float R = T.Size() * K;
	// Límite suave: hasta el 60% pasa igual; de ahí se comprime hacia el máximo (sin tope seco).
	const float Knee = MaxPx * 0.6f;
	if (R <= Knee) return;
	const float RNew = Knee + (MaxPx - Knee) * FMath::Tanh((R - Knee) / (MaxPx - Knee));
	const float Scale = FMath::Lerp(1.f, RNew / R, FMath::Clamp((ADSAlpha - 0.5f) * 2.f, 0.f, 1.f));
	const FVector Target(Pf.X, Pf.Y * Scale, Pf.Z * Scale);
	// Giro alrededor del alza que lleva el poste a Target. Todo en espacio de cámara (los brazos cuelgan de la cámara).
	const FQuat Q = FQuat::FindBetweenVectors(Pf - Pr, Target - Pr);
	FTransform Rel = FirstPersonArmsMesh->GetRelativeTransform();
	Rel.SetLocation(Pr + Q.RotateVector(Rel.GetLocation() - Pr));
	Rel.SetRotation(Q * Rel.GetRotation());
	FirstPersonArmsMesh->SetRelativeTransform(Rel);
}

// ---------------- Tercera persona: estado replicado ----------------

UWeaponReceiverDataAsset* AMW19Character::GetActiveWeaponData() const
{
	return WeaponSlots.IsValidIndex(ActiveWeaponSlot) ? WeaponSlots[ActiveWeaponSlot].Weapon.Get() : nullptr;
}

float AMW19Character::GetHitZoneMultiplier(EWeaponHitZone Zone) const
{
	return CurrentWeapon ? CurrentWeapon->GetAggregatedStats().Full.HitZoneMultipliers.Get(Zone) : 1.f;
}

void AMW19Character::UpdateTPAnimState(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_UpdateTPAnimState);
	if (!OwnsAmmoState()) // la persona de esta máquina, o un bot en el servidor
	{
		return;
	}
	TPAnimState.bAiming = bCommittedAimState;
	const UMW19MovementComponent* Move = GetMW19Movement();
	TPAnimState.bSprinting = Move && Move->GetMovementState() == EMW19MovementState::Sprinting;
	TPAnimState.Stance = Move && Move->GetMovementState() == EMW19MovementState::Prone ? EMW19TPStance::Prone
		: (Move && (Move->IsCrouching() || Move->GetMovementState() == EMW19MovementState::Sliding)) ? EMW19TPStance::Crouch
		: EMW19TPStance::Stand;
	TPAnimState.bSliding = Move && Move->GetMovementState() == EMW19MovementState::Sliding;
	{
		const FVector A = Move ? GetActorTransform().InverseTransformVectorNoScale(Move->GetCurrentAcceleration()) : FVector::ZeroVector;
		TPAnimState.InputDir = A.Size2D() < 1.f ? 0 : uint8(1 + (FMath::RoundToInt(FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(A.Y, A.X)) + 360.f, 360.f) / 5.625f) % 64));
	}
	if (const UMW19WeaponAnimInstance* A = GetArmsAnimInstance())
	{
		const uint8 Cur = (uint8)A->CurrentAction;
		if (Cur != LastArmsActionForTP)
		{
			LastArmsActionForTP = Cur;
			EMW19TPAction TP = EMW19TPAction::None;
			// Con una granada los brazos usan sus mismas acciones (Raise = sacarla): el cuerpo tiene sus propios clips (SetTPEquip).
			switch (IsUsingEquipment() ? EMW19WeaponAction::None : A->CurrentAction)
			{
			case EMW19WeaponAction::Reload:			TP = EMW19TPAction::Reload; break;
			case EMW19WeaponAction::ReloadEmpty:	TP = EMW19TPAction::ReloadEmpty; break;
			case EMW19WeaponAction::Inspect:		TP = EMW19TPAction::Inspect; break;
			case EMW19WeaponAction::Raise:
			case EMW19WeaponAction::RaiseFirst:
			case EMW19WeaponAction::RaiseQuick:		TP = EMW19TPAction::Raise; break;
			case EMW19WeaponAction::Drop:
			case EMW19WeaponAction::DropQuick:		TP = EMW19TPAction::Lower; break;
			default: break;
			}
			if (TP != EMW19TPAction::None)
			{
				TPAnimState.Action = TP;
				++TPAnimState.ActionSeq;
			}
		}
	}
	// Se manda al cambiar y cada 0,5 s (el RPC no es confiable: si se pierde uno, el siguiente lo corrige).
	TPAnimStateResendTimer += DeltaTime;
	if (TPAnimState != LastSentTPAnimState || TPAnimStateResendTimer > 0.5f)
	{
		LastSentTPAnimState = TPAnimState;
		TPAnimStateResendTimer = 0.f;
		if (!HasAuthority())
		{
			Server_SetTPAnimState(TPAnimState);
		}
	}
}

void AMW19Character::Server_SetTPAnimState_Implementation(FMW19TPAnimState NewState)
{
	TPAnimState = NewState;
}

static TAutoConsoleVariable<int32> CVarFPBody(TEXT("cg_fpBody"), 1,
	TEXT("1 = el jugador local ve sus piernas y cintura en primera persona (malla aparte con el torso de arriba encogido); 0 = sin cuerpo."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarFPBodyLog(TEXT("cg_fpBodyLog"), 0,
	TEXT("1 = [FPBODY] cada 0,5 s con la altura de los pies sobre la base de la cápsula."), ECVF_Default);
static float FPBodyLogTimer = 0.f;
// cg_debugCam (al final del archivo): cámara de depuración; con "follow" se reubica cada cuadro en UpdateFPBody.
static TWeakObjectPtr<ACameraActor> GDebugCam;
static FVector GDebugCamParams = FVector::ZeroVector; // distancia, ángulo, altura
static bool bGDebugCamFollow = false;
static bool GDebugCamHideFP = false;
static float GDebugCamYaw = 0.f;
static void TickDebugFPCam(class AMW19Character* C); // cg_debugFPCam (al final del archivo)
static void PlaceDebugCam(const AActor* Target)
{
	if (!GDebugCam.IsValid() || !Target) return;
	const FRotator Yaw(0.f, GDebugCamYaw + 180.f + GDebugCamParams.Y, 0.f);
	const FVector Focus = Target->GetActorLocation() + FVector(0.f, 0.f, GDebugCamParams.Z - 30.f);
	const FVector Pos = Target->GetActorLocation() + Yaw.Vector() * GDebugCamParams.X + FVector(0.f, 0.f, GDebugCamParams.Z);
	GDebugCam->SetActorLocationAndRotation(Pos, (Focus - Pos).Rotation());
}
static TAutoConsoleVariable<int32> CVarDrawGun(TEXT("cg_drawGun"), 1,
	TEXT("0 = oculta los brazos y el arma de primera persona (para revisar el cuerpo en primera persona)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideFPBodyForward(TEXT("cg_slideFPBodyForward"), 45.f,
	TEXT("Cm que la malla del cuerpo en primera persona se corre hacia adelante durante el slide (para ver la pierna estirada)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideFPBodyYaw(TEXT("cg_slideFPBodyYaw"), -24.f,
	TEXT("Grados que gira la malla del cuerpo en primera persona durante el slide (negativo = a la izquierda): la pierna estirada entra en diagonal por abajo a la izquierda, al costado del arma del gesto de slide."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarFPBodySelfShadow(TEXT("cg_fpBodySelfShadow"), 1,
	TEXT("1 = el cuerpo FP no recibe la sombra del propio cuerpo TP oculto (torso, brazos, arma): va en el canal de luz 1, iluminado por una copia del sol sin sombras, y la sombra del mundo sobre las piernas sale de rayos hacia el sol. La sombra del jugador en el piso no cambia. 0 = antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadShadowSlide(TEXT("cg_headShadowSlide"), 8.f,
	TEXT("cm de margen con que la cabeza del dueño (oculta, con sombra) se corre sobre la línea del sol hasta quedar del otro lado de la cámara: su sombra en el piso no cambia y deja de caer sobre el viewmodel. 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideArchRelease(TEXT("cg_slideArchRelease"), 0.25f, TEXT("Segundos en que se suelta el arco del slide una vez que la cápsula terminó de estirarse (cg_slideArchSync 1)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSlideArchSync(TEXT("cg_slideArchSync"), 1,
	TEXT("1 = al cortar el slide (slide cancel) el arco extra del cuerpo FP sigue la compresión real de la cápsula y el corrimiento hacia adelante no la supera (el pecho no cruza la cámara). 0 = los dos bajan por tiempo (0,3 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideFPArch(TEXT("cg_slideFPArch"), 25.f,
	TEXT("Grados de arco hacia atrás extra en j_spinelower del cuerpo en primera persona durante el slide (el clip echa el torso adelante y con el corrimiento el pecho cruzaba la cámara)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPronePitchMin(TEXT("cg_pronePitchMin"), -20.f,
	TEXT("Cuerpo a tierra: pitch mínimo de la cámara (grados, hacia abajo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPronePitchMax(TEXT("cg_pronePitchMax"), 35.f,
	TEXT("Cuerpo a tierra: pitch máximo de la cámara (grados, hacia arriba)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchMin(TEXT("cg_slidePitchMin"), -22.f,
	TEXT("Slide: pitch mínimo de la cámara (grados, hacia abajo): no se mira el piso ni el torso. 0 o más = sin tope."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlidePitchBlendOut(TEXT("cg_slidePitchBlendOut"), 0.3f,
	TEXT("Segundos en que el tope de pitch del slide se suelta al terminar."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPronePitchBlend(TEXT("cg_pronePitchBlend"), 0.4f,
	TEXT("Segundos en que los topes de pitch pasan de los de pie a los de cuerpo a tierra (y vuelven): la mira se acomoda sola, sin salto."), ECVF_Default);

// Cuerpo a tierra la cámara no puede mirar más de 20° abajo ni 35° arriba (como en MW). Los topes del PlayerCameraManager se
// mueven de a poco: si al tirarse se mira al piso, el tope sube y empuja la mira (UpdateRotation recorta la control rotation
// cada cuadro) en lugar de saltar.
void AMW19Character::UpdateProneViewPitch(float DeltaTime)
{
	if (!IsLocalHuman()) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	APlayerCameraManager* PCM = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!PCM) return;
	if (!bViewPitchDefaultsSaved)
	{
		DefaultViewPitchMin = PCM->ViewPitchMin;
		DefaultViewPitchMax = PCM->ViewPitchMax;
		bViewPitchDefaultsSaved = true;
	}
	const UMW19MovementComponent* Move = GetMW19Movement();
	const bool bProne = Move && Move->IsProne() && !bDead;
	PronePitchAlpha = FMath::FInterpConstantTo(PronePitchAlpha, bProne ? 1.f : 0.f, DeltaTime, 1.f / FMath::Max(CVarPronePitchBlend.GetValueOnGameThread(), 0.01f));
	const float A = FMath::SmoothStep(0.f, 1.f, PronePitchAlpha);
	// Slide: tope hacia abajo como cuerpo a tierra (2026-12-07). El piso arranca en el pitch que se tenía al empezar (sin salto)
	// y funciona como trinquete: solo sube, siguiendo a la mira, hasta cg_slidePitchMin. Si se venía mirando al piso, la sube el
	// centrado del slide (curva suave) y el piso no deja volver a bajarla; un tope que subiera solo por tiempo empujaba la mira
	// y además se sumaba al centrado (la mira se pasaba del objetivo). Arriba del tope el mouse queda libre.
	const float SlideMin = CVarSlidePitchMin.GetValueOnGameThread();
	const bool bSlide = Move && Move->IsSliding() && !bDead && SlideMin < 0.f;
	if (bSlide)
	{
		const float Pitch = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
		if (!bSlidePitchFloorOn)
		{
			bSlidePitchFloorOn = true;
			SlidePitchFloor = FMath::Max(FMath::Min(SlideMin, Pitch), DefaultViewPitchMin);
		}
		SlidePitchFloor = FMath::Max(SlidePitchFloor, FMath::Min(SlideMin, Pitch));
		SlidePitchAlpha = 1.f;
	}
	else
	{
		bSlidePitchFloorOn = false;
		SlidePitchAlpha = FMath::Max(SlidePitchAlpha - DeltaTime / FMath::Max(CVarSlidePitchBlendOut.GetValueOnGameThread(), 0.01f), 0.f);
	}
	const float StandMin = FMath::Lerp(DefaultViewPitchMin, SlidePitchFloor, FMath::SmoothStep(0.f, 1.f, SlidePitchAlpha));
	PCM->ViewPitchMin = FMath::Lerp(StandMin, CVarPronePitchMin.GetValueOnGameThread(), A);
	PCM->ViewPitchMax = FMath::Lerp(DefaultViewPitchMax, CVarPronePitchMax.GetValueOnGameThread(), A);
}

static TAutoConsoleVariable<int32> CVarMantleFPBody(TEXT("cg_mantleFPBody"), 0,
	TEXT("Cuerpo en primera persona durante el mantle: 0 = oculto (el clip sube las rodillas y el torso al borde, delante de la cámara; la sombra la da la malla entera); 1 = visible."), ECVF_Default);

// Sombra propia sobre el cuerpo FP (2026-12-08). El renderer de escritorio no tiene "no recibir sombras" por malla y los canales
// de luz solo filtran quién PROYECTA sombra de cada luz. FPBody pasa al canal 1 (el sol del mapa, canal 0, no lo ilumina) y lo
// ilumina una copia del sol en el canal 1 sin sombras: el torso, los brazos y el arma TP ocultos (que siguen proyectando la sombra
// del jugador en el piso con el sol de verdad) ya no le caen encima. Lo que sí debe darle sombra (paredes, techos, otros jugadores)
// sale de 4 rayos hacia el sol desde la cadera, las rodillas y los pies, ignorando al propio personaje: la copia se apaga en
// proporción. Las luces locales del canal 0 (puntuales, focos) dejan de iluminar las piernas FP.
void AMW19Character::UpdateFPBodySun(bool bVisible)
{
	const bool bWant = bVisible && CVarFPBodySelfShadow.GetValueOnGameThread() != 0 && IsLocalHuman() && FPBodyMesh;
	if (FPBodyMesh)
	{
		const bool bCh1 = FPBodyMesh->LightingChannels.bChannel1 && !FPBodyMesh->LightingChannels.bChannel0;
		if (bWant != bCh1) FPBodyMesh->SetLightingChannels(!bWant, bWant, false);
	}
	if (!bWant)
	{
		if (FPBodySun && FPBodySun->IsVisible()) FPBodySun->SetVisibility(false);
		return;
	}
	if (!CachedSun.IsValid())
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { if (It->GetComponent() && It->GetComponent()->CastShadows) { CachedSun = It->GetComponent(); break; } }
	}
	const UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(CachedSun.Get());
	if (!Sun)
	{
		// Sin sol: FPBody vuelve al canal 0 (si no, quedaría sin luz directa).
		FPBodyMesh->SetLightingChannels(true, false, false);
		if (FPBodySun) FPBodySun->SetVisibility(false);
		return;
	}
	if (!FPBodySun)
	{
		FPBodySun = NewObject<UDirectionalLightComponent>(this, TEXT("FPBodySun"));
		FPBodySun->SetMobility(EComponentMobility::Movable);
		FPBodySun->SetUsingAbsoluteLocation(true);
		FPBodySun->SetUsingAbsoluteRotation(true);
		FPBodySun->SetCastShadows(false);
		FPBodySun->SetLightingChannels(false, true, false);
		FPBodySun->SetAtmosphereSunLight(false);
		FPBodySun->SetVolumetricScatteringIntensity(0.f);
		FPBodySun->SetIndirectLightingIntensity(0.f);
		FPBodySun->SetAffectTranslucentLighting(false);
		FPBodySun->bAffectsWorld = true;
		// Nunca la luz principal: con la misma prioridad que el sol, el motor podía iluminar el humo y la niebla con esta copia, que no tiene sombras.
		FPBodySun->ForwardShadingPriority = -2; // directo: la función la recorta a 0 y ahí empata con el sol del mapa
		FPBodySun->RegisterComponent();
	}
	// Sombra del mundo: rayos hacia el sol (ignorando al personaje y sus armas).
	const FVector ToSun = -Sun->GetForwardVector();
	float Lit = 1.f;
	if (Sun->CastShadows && Sun->IsVisible())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FPBodySun), false, this);
		if (ThirdPersonWeapon) Params.AddIgnoredActor(ThirdPersonWeapon);
		if (CurrentWeapon) Params.AddIgnoredActor(CurrentWeapon);
		static const TCHAR* Bones[4] = { TEXT("j_mainroot"), TEXT("j_knee_le"), TEXT("j_knee_ri"), TEXT("j_ball_le") };
		int32 N = 0, Open = 0;
		for (const TCHAR* B : Bones)
		{
			if (FPBodyMesh->GetBoneIndex(B) == INDEX_NONE) continue;
			const FVector P = FPBodyMesh->GetBoneLocation(B) + ToSun * 5.f;
			++N;
			if (!GetWorld()->LineTraceTestByChannel(P, P + ToSun * 5000.f, ECC_Visibility, Params)) ++Open;
		}
		Lit = N > 0 ? float(Open) / N : 1.f;
	}
	FPBodySunLit = FMath::FInterpTo(FPBodySunLit, Lit, GetWorld()->GetDeltaSeconds(), 15.f);
	// Copia del sol (puede cambiar en juego: hora del día, scripts).
	FPBodySun->SetWorldRotation(Sun->GetComponentRotation());
	FPBodySun->SetIntensity(Sun->Intensity * FPBodySunLit);
	FPBodySun->SetLightColor(Sun->GetLightColor(), false);
	FPBodySun->SetTemperature(Sun->Temperature);
	FPBodySun->SetUseTemperature(Sun->bUseTemperature);
	FPBodySun->SetSpecularScale(Sun->SpecularScale);
	FPBodySun->SetLightSourceAngle(Sun->LightSourceAngle);
	const bool bOn = Sun->IsVisible() && FPBodySunLit > 0.001f;
	if (FPBodySun->IsVisible() != bOn) FPBodySun->SetVisibility(bOn);
}

// Cuerpo a tierra el torso queda horizontal debajo de la cámara: el arco lo metería en cuadro y las piernas quedan detrás (no
// se ven), así que la malla de primera persona se apaga (también mientras la cápsula baja o sube de cuerpo a tierra).
bool AMW19Character::IsFPBodyProne() const
{
	const UMW19MovementComponent* Move = Cast<UMW19MovementComponent>(GetCharacterMovement());
	if (!Move) return false;
	return Move->IsProne() || GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() < Move->GetCrouchedHalfHeight() - 2.f;
}

void AMW19Character::UpdateFPBody()
{
	if (!FPBodyMesh || !GetMesh())
	{
		return;
	}
	UMW19BodyAnimInstance* Source = Cast<UMW19BodyAnimInstance>(GetMesh()->GetAnimInstance());
	const bool bWant = !GDebugCamHideFP && CVarFPBody.GetValueOnGameThread() != 0 && IsLocalHuman() && GetNetMode() != NM_DedicatedServer
		&& Source && GetMesh()->GetSkeletalMeshAsset() && !bDead && !IsFPBodyProne() && !(IsMantling() && CVarMantleFPBody.GetValueOnGameThread() == 0);
	if (bWant && !bFPBodyLinked)
	{
		// Misma malla y materiales que el cuerpo; su anim instance solo copia la pose (se actualiza después del cuerpo).
		if (FPBodyMesh->GetSkeletalMeshAsset() != GetMesh()->GetSkeletalMeshAsset())
		{
			FPBodyMesh->SetSkeletalMeshAsset(GetMesh()->GetSkeletalMeshAsset());
		}
		for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i)
		{
			FPBodyMesh->SetMaterial(i, GetMesh()->GetMaterial(i));
		}
		FPBodyMesh->SetAnimInstanceClass(UMW19BodyAnimInstance::StaticClass());
		FPBodyMesh->PrimaryComponentTick.AddPrerequisite(GetMesh(), GetMesh()->PrimaryComponentTick);
		if (UMW19BodyAnimInstance* Copy = Cast<UMW19BodyAnimInstance>(FPBodyMesh->GetAnimInstance()))
		{
			Copy->SetPoseSource(Source);
		}
		FPBodyMesh->SetRelativeLocation(GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(GetActorTransform().TransformVectorNoScale(FPBodyOffset)));
		// El cuerpo entero queda solo para los demás, la sombra y los reflejos.
		GetMesh()->SetOwnerNoSee(true);
		bFPBodyLinked = true;
		UE_LOG(LogKeeper, Display, TEXT("[FPBODY] %s: cuerpo en primera persona activo (%s, arco hacia atrás, corrimiento %s)"), *GetName(),
			*GetNameSafe(FPBodyMesh->GetSkeletalMeshAsset()), *FPBodyOffset.ToCompactString());
	}
	if (FPBodyMesh->IsVisible() != bWant)
	{
		FPBodyMesh->SetVisibility(bWant);
		FPBodyMesh->SetComponentTickEnabled(bWant);
	}
	// Slide: la malla de primera persona se corre hacia adelante para que la pierna estirada entre por abajo de la pantalla con
	// la cámara al horizonte (con el corrimiento normal la punta del pie queda 8° por debajo del borde).
	if (bFPBodyLinked)
	{
		const UMW19MovementComponent* Move = GetMW19Movement();
		const bool bSlide = Move && Move->GetMovementState() == EMW19MovementState::Sliding;
		FPBodySlideAlpha = FMath::FInterpConstantTo(FPBodySlideAlpha, bSlide ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), bSlide ? 1.f / 0.15f : 1.f / 0.3f);
		// Slide cancel (slide + salto): el slide termina de golpe y la cápsula se estira hacia de pie mientras el cuerpo TP pasa
		// al salto. Con el arco y el corrimiento bajando por tiempo, el pecho llegaba a subir antes que la cápsula y cruzaba la
		// cámara. Con cg_slideArchSync 1 el arco no baja más rápido de lo que se estira la cápsula (compresión 1 = agachado,
		// 0 = de pie) y el corrimiento hacia adelante no queda por encima de esa compresión: el torso sube con la cápsula.
		// Medido (cg_fpBodyLog 3): al saltar, la pose TP pasa de recostada a erguida en 3-4 cuadros, antes que la cápsula; con la
		// cápsula a 65 de 90 j_spine4 quedaba a 16 cm de la cámara (la superficie del pecho la cruzaba). Ahora, al terminar el
		// slide, el arco queda entero mientras la cápsula siga estirándose y recién después baja en cg_slideArchRelease segundos.
		float ForwardAlpha = FPBodySlideAlpha;
		const bool bSync = CVarSlideArchSync.GetValueOnGameThread() != 0 && Move;
		float Comp = 0.f;
		if (bSync)
		{
			const float Stand = Move->GetStandingCapsuleHalfHeight(), Crouched = Move->GetCrouchedHalfHeight();
			Comp = Stand - Crouched > 1.f ? FMath::Clamp((Stand - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()) / (Stand - Crouched), 0.f, 1.f) : 0.f;
		}
		if (bSlide || !bSync)
		{
			FPBodyArchAlpha = FPBodySlideAlpha;
			bSlideArchHold = bSlide && bSync;
		}
		else if (bSlideArchHold && Comp > 0.03f)
		{
			FPBodyArchAlpha = 1.f; // cápsula todavía estirándose: arco entero
			ForwardAlpha = FMath::Min(FPBodySlideAlpha, Comp);
		}
		else
		{
			bSlideArchHold = false;
			const float Rel = FMath::Max(CVarSlideArchRelease.GetValueOnGameThread(), 0.01f);
			FPBodyArchAlpha = FMath::FInterpConstantTo(FPBodyArchAlpha, FPBodySlideAlpha, GetWorld()->GetDeltaSeconds(), 1.f / Rel);
			ForwardAlpha = FMath::Min(FPBodySlideAlpha, Comp);
		}
		const FVector Off = FPBodyOffset + FVector(CVarSlideFPBodyForward.GetValueOnGameThread() * ForwardAlpha
			+ CVarFPCameraForward.GetValueOnGameThread() * CVarFPBodyCamFollow.GetValueOnGameThread(), 0.f, 0.f);
		const FVector Rel = GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(GetActorTransform().TransformVectorNoScale(Off));
		if (!FPBodyMesh->GetRelativeLocation().Equals(Rel, 0.01f)) FPBodyMesh->SetRelativeLocation(Rel);
		const FRotator Rot(0.f, CVarSlideFPBodyYaw.GetValueOnGameThread() * FPBodySlideAlpha, 0.f);
		if (!FPBodyMesh->GetRelativeRotation().Equals(Rot, 0.01f)) FPBodyMesh->SetRelativeRotation(Rot);
	}
	UpdateFPBodySun(bFPBodyLinked && FPBodyMesh->IsVisible());
	if (bGDebugCamFollow && IsLocalHuman()) PlaceDebugCam(this);
	// Sombra de la cabeza sobre el VM (2026-12-07). Con FirstPersonScale 0,1 el renderer dibuja el VM comprimido a pocos cm de la
	// cámara, y la sombra se lee ahí: adentro de la cabeza TP (oculta al dueño pero con sombra). Medido con cg_debugFPCam: los
	// cinco puntos del VM los tapaba j_forehead a 1-6 cm; adelantar la cámara no lo resuelve. La cabeza del dueño se corre a lo
	// largo de la dirección del sol hasta quedar del otro lado de la cámara: con una luz direccional, mover un objeto sobre la
	// línea de la luz no cambia su sombra en el piso, pero la cámara (y el VM) ya no quedan detrás de ella. Solo el dueño en
	// primera persona; los demás ven la cabeza en su lugar. cg_headShadowSlide 0 = apagado.
	if (HeadMesh)
	{
		FVector Want = FVector::ZeroVector;
		const float Margin = CVarHeadShadowSlide.GetValueOnGameThread();
		if (Margin > 0.f && IsLocalHuman() && !bDead && FirstPersonCamera && GetMesh()->GetBoneIndex(TEXT("j_head")) != INDEX_NONE)
		{
			if (!CachedSun.IsValid())
			{
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { if (It->GetComponent() && It->GetComponent()->CastShadows) { CachedSun = It->GetComponent(); break; } }
			}
			if (const UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(CachedSun.Get()))
			{
				const FVector ToSun = -Sun->GetForwardVector();
				// Centro del cráneo: unos 9 cm sobre j_head; radio 13 cm (casco incluido).
				const FVector Head = GetMesh()->GetBoneLocation(TEXT("j_head")) + GetActorUpVector() * 9.f;
				const float T = FVector::DotProduct(Head - FirstPersonCamera->GetComponentLocation(), ToSun);
				const float D = FMath::Max(0.f, T + 13.f + Margin);
				Want = GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(-ToSun * D);
			}
		}
		HeadShadowOffset = FMath::VInterpTo(HeadShadowOffset, Want, GetWorld()->GetDeltaSeconds(), 20.f);
		if (!HeadMesh->GetRelativeLocation().Equals(HeadShadowOffset, 0.05f)) HeadMesh->SetRelativeLocation(HeadShadowOffset);
	}
	if (IsLocalHuman()) TickDebugFPCam(this);
	if (FirstPersonArmsMesh && IsLocalHuman() && !bDead && FirstPersonArmsMesh->IsVisible() != (CVarDrawGun.GetValueOnGameThread() != 0))
	{
		FirstPersonArmsMesh->SetVisibility(CVarDrawGun.GetValueOnGameThread() != 0, true);
	}
	// cg_fpBodyLog 4: cada 0,1 s, diferencia de pies, rodillas y pelvis entre el cuerpo FP y el TP (el que hace la sombra), en ejes
	// del actor (X adelante, Y derecha). Con los dos alineados tiene que dar ~0.
	if (CVarFPBodyLog.GetValueOnGameThread() == 4 && bFPBodyLinked && FPBodyMesh->IsVisible() && (FPBodyLogTimer += GetWorld()->GetDeltaSeconds()) >= 0.1f)
	{
		FPBodyLogTimer = 0.f;
		// Se mide al final del tick del mundo: acá (tick del actor) las mallas pueden estar a mitad de su evaluación (una ya con la
		// pose de este cuadro y la otra no) y daba ±3 cm que no se ven en pantalla.
		TWeakObjectPtr<AMW19Character> WeakThis(this);
		TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda([WeakThis, Handle](UWorld*, ELevelTick, float)
		{
			FWorldDelegates::OnWorldPostActorTick.Remove(*Handle);
			AMW19Character* C = WeakThis.Get();
			if (!C || !C->FPBodyMesh || !C->GetMesh()) return;
			const FTransform AT = C->GetActorTransform();
			auto Dlt = [&](const TCHAR* Bone) { return AT.InverseTransformVectorNoScale(C->FPBodyMesh->GetBoneLocation(Bone) - C->GetMesh()->GetBoneLocation(Bone)); };
			const FVector BL = Dlt(TEXT("j_ball_le")), BR = Dlt(TEXT("j_ball_ri")), KL = Dlt(TEXT("j_knee_le")), P = Dlt(TEXT("j_mainroot"));
			UE_LOG(LogKeeper, Display, TEXT("[FPALIGN] FP - TP (cm, X adelante Y derecha): punta izq (%.1f %.1f %.1f) der (%.1f %.1f %.1f) rodilla izq (%.1f %.1f) pelvis (%.1f %.1f) | rel FP %s vel %.0f pitch %.0f"),
				BL.X, BL.Y, BL.Z, BR.X, BR.Y, BR.Z, KL.X, KL.Y, P.X, P.Y, *C->FPBodyMesh->GetRelativeLocation().ToCompactString(), C->GetVelocity().Size2D(), FRotator::NormalizeAxis(C->GetControlRotation().Pitch));
		});
	}
	// cg_fpBodyLog 3: cada cuadro, dónde queda el torso del cuerpo FP respecto de la cámara (X adelante, Z arriba) con la media
	// altura de la cápsula, el alfa del slide y el arco extra. Si un hueso del torso queda delante de la cámara (X > 0) y cerca
	// del centro, cruza la vista (slide cancel).
	if (CVarFPBodyLog.GetValueOnGameThread() == 3 && bFPBodyLinked && FirstPersonCamera && FPBodyMesh->IsVisible())
	{
		const FTransform Cam = FirstPersonCamera->GetComponentTransform();
		auto L = [&](const TCHAR* Bone) { return FPBodyMesh->GetBoneIndex(Bone) != INDEX_NONE ? Cam.InverseTransformPosition(FPBodyMesh->GetBoneLocation(Bone)) : FVector::ZeroVector; };
		const FVector S4 = L(TEXT("j_spine4")), Nk = L(TEXT("j_neck")), SU = L(TEXT("j_spineupper")), CL = L(TEXT("j_clavicle_le")), CR = L(TEXT("j_clavicle_ri"));
		const UMW19MovementComponent* MoveL = GetMW19Movement();
		float MinD = 1e6f;
		for (const FVector& P : { S4, Nk, SU, CL, CR }) { if (!P.IsZero()) MinD = FMath::Min(MinD, P.Size()); }
		UE_LOG(LogKeeper, Display, TEXT("[FPTORSO] t %.3f hh %.1f slide %.2f arco %.2f estado %d cae %d dmin %.1f | spine4 (%.1f %.1f) neck (%.1f %.1f) spineupper (%.1f %.1f) clav (%.1f %.1f / %.1f %.1f)"),
			GetWorld()->GetTimeSeconds(), GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), FPBodySlideAlpha, FPBodyArchAlpha,
			MoveL ? (int32)MoveL->GetMovementState() : -1, MoveL && MoveL->IsFalling() ? 1 : 0, MinD, S4.X, S4.Z, Nk.X, Nk.Z, SU.X, SU.Z, CL.X, CL.Z, CR.X, CR.Z);
	}
	// cg_fpBodyLog 1: altura de los pies (j_ball / j_ankle) sobre la base de la cápsula, para ver que apoyen en todas las posturas.
	if (CVarFPBodyLog.GetValueOnGameThread() != 0 && (FPBodyLogTimer += GetWorld()->GetDeltaSeconds()) >= (CVarFPBodyLog.GetValueOnGameThread() > 1 ? 0.1f : 0.5f))
	{
		FPBodyLogTimer = 0.f;
		const float Base = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const USkeletalMeshComponent* M = bWant ? FPBodyMesh.Get() : GetMesh();
		UE_LOG(LogKeeper, Display, TEXT("[FPBODY] media altura %.1f, malla rel z %.1f | pie izq %.1f der %.1f, tobillo izq %.1f der %.1f (sobre la base de la cápsula)"),
			GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), GetMesh()->GetRelativeLocation().Z,
			M->GetBoneLocation(TEXT("j_ball_le")).Z - Base, M->GetBoneLocation(TEXT("j_ball_ri")).Z - Base,
			M->GetBoneLocation(TEXT("j_ankle_le")).Z - Base, M->GetBoneLocation(TEXT("j_ankle_ri")).Z - Base);
		// Dónde cae cada parte de las piernas en pantalla: grados por debajo del centro (positivo = abajo) contra el borde inferior.
		if (FirstPersonCamera)
		{
			const FTransform Cam = FirstPersonCamera->GetComponentTransform();
			const float HalfV = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FirstPersonCamera->FieldOfView * 0.5f)) / FMath::Max(FirstPersonCamera->AspectRatio, 0.1f)));
			auto Down = [&](const TCHAR* Bone)
			{
				const FVector L = Cam.InverseTransformPosition(M->GetBoneLocation(Bone));
				return L.X > 1.f ? FMath::RadiansToDegrees(FMath::Atan2(-L.Z, L.X)) : 999.f;
			};
			UE_LOG(LogKeeper, Display, TEXT("[FPBODY] pantalla (grados bajo el centro, borde %.1f): rodilla izq %.1f der %.1f | tobillo izq %.1f der %.1f | punta izq %.1f der %.1f | pitch %.1f cam z %.1f"),
				HalfV, Down(TEXT("j_knee_le")), Down(TEXT("j_knee_ri")), Down(TEXT("j_ankle_le")), Down(TEXT("j_ankle_ri")), Down(TEXT("j_ball_le")), Down(TEXT("j_ball_ri")),
				FRotator::NormalizeAxis(GetControlRotation().Pitch), Cam.GetLocation().Z - Base);
			auto Side = [&](const TCHAR* Bone)
			{
				const FVector L = Cam.InverseTransformPosition(M->GetBoneLocation(Bone));
				return L.X > 1.f ? FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X)) : 999.f;
			};
			// Torso en cuadro: huesos de arriba y el frente del chaleco (15 cm adelante del hueso). Positivo = grados que entra por
			// abajo (o por el costado) en el cuadro; negativo = margen fuera del cuadro.
			{
				const float HalfH = FirstPersonCamera->FieldOfView * 0.5f;
				float Worst = -999.f;
				FString WorstName;
				float Belly = -999.f;
				for (const TCHAR* Bone : { TEXT("j_spinelower") })
				{
					if (M->GetBoneIndex(Bone) == INDEX_NONE) continue;
					const FVector L = Cam.InverseTransformPosition(M->GetBoneLocation(Bone) + GetActorForwardVector() * 15.f);
					if (L.X > 1.f) Belly = FMath::Min(HalfV - FMath::RadiansToDegrees(FMath::Atan2(-L.Z, L.X)), HalfH - FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(L.Y), L.X)));
				}
				for (const TCHAR* Bone : { TEXT("j_spineupper"), TEXT("j_spine4"), TEXT("j_neck"), TEXT("j_clavicle_le"), TEXT("j_clavicle_ri"), TEXT("j_shoulder_le"), TEXT("j_shoulder_ri"), TEXT("j_elbow_le"), TEXT("j_elbow_ri") })
				{
					if (M->GetBoneIndex(Bone) == INDEX_NONE) continue;
					for (int32 K = 0; K < 2; ++K)
					{
						const FVector P = M->GetBoneLocation(Bone) + (K == 1 ? GetActorForwardVector() * 15.f : FVector::ZeroVector);
						const FVector L = Cam.InverseTransformPosition(P);
						if (L.X <= 1.f) continue;
						const float V = FMath::RadiansToDegrees(FMath::Atan2(-L.Z, L.X)), Hh = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(L.Y), L.X));
						const float In = FMath::Min(HalfV - V, HalfH - Hh);
						if (In > Worst) { Worst = In; WorstName = FString(Bone) + (K == 1 ? TEXT("+frente") : TEXT("")); }
					}
				}
				float CI = 0.f, CO = 0.f, TI = 0.f, TO = 0.f;
				if (const UMW19BodyAnimInstance* FA = bWant && FPBodyMesh ? Cast<UMW19BodyAnimInstance>(FPBodyMesh->GetAnimInstance()) : nullptr) FA->GetFPYawStats(CI, CO, TI, TO);
				// Giro real de las piernas: la línea entre las rodillas contra la derecha del actor.
				const FVector KneeLine = (M->GetBoneLocation(TEXT("j_knee_ri")) - M->GetBoneLocation(TEXT("j_knee_le"))).GetSafeNormal2D();
				const float LegYaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(KneeLine, -GetActorForwardVector()), FVector::DotProduct(KneeLine, GetActorRightVector())));
				// Cintura de las dos mallas (TP entera y copia FP) respecto del eje del actor: adelante / derecha en cm.
				auto HipAt = [&](const USkeletalMeshComponent* Mx) { const FVector L = GetActorTransform().InverseTransformPosition(Mx->GetBoneLocation(TEXT("j_spinelower"))); return FVector2D(L.X, L.Y); };
				const FVector2D HipTP = HipAt(GetMesh()), HipFP = HipAt(M);
				const UMW19BodyAnimInstance* TPA = Cast<UMW19BodyAnimInstance>(GetMesh()->GetAnimInstance());
				UE_LOG(LogKeeper, Display, TEXT("[FPBODY] cintura TP (%.1f %.1f) FP (%.1f %.1f) | giro TP %.1f | malla TP rel %s FP rel %s"), HipTP.X, HipTP.Y, HipFP.X, HipFP.Y,
					TPA ? TPA->GetTurnOffset() : 0.f, *GetMesh()->GetRelativeRotation().ToCompactString(), FPBodyMesh ? *FPBodyMesh->GetRelativeTransform().ToHumanReadableString() : TEXT("-"));
				float PelvIn = 0.f, PelvOut = 0.f;
				FVector2D HipSide = FVector2D::ZeroVector;
				if (const UMW19BodyAnimInstance* FA = bWant && FPBodyMesh ? Cast<UMW19BodyAnimInstance>(FPBodyMesh->GetAnimInstance()) : nullptr) { FA->GetFPPelvisYaw(PelvIn, PelvOut); HipSide = FA->FPHipSideInOut; }
				UE_LOG(LogKeeper, Display, TEXT("[FPBODY] torso en cuadro %.1f° (%s) cintura %.1f° | yaw pecho %.1f -> %.1f pelvis %.1f -> %.1f cadera radio %.1f corregida %.1f cm | giro en el sitio %.1f -> %.1f, rodillas giradas %.1f° | pitch %.1f"), Worst, *WorstName, Belly, CI, CO, PelvIn, PelvOut, HipSide.X, HipSide.Y, TI, TO,
					LegYaw, FRotator::NormalizeAxis(GetControlRotation().Pitch));
			}
			UE_LOG(LogKeeper, Display, TEXT("[FPBODY] pantalla horizontal (grados a la derecha del centro): rodilla izq %.1f der %.1f | tobillo izq %.1f der %.1f | punta izq %.1f der %.1f"),
				Side(TEXT("j_knee_le")), Side(TEXT("j_knee_ri")), Side(TEXT("j_ankle_le")), Side(TEXT("j_ankle_ri")), Side(TEXT("j_ball_le")), Side(TEXT("j_ball_ri")));
		}
	}
}

// ---------------- Vida y muerte ----------------
void AMW19Character::Server_ApplyBulletDamage_Implementation(AActor* Victim, float Damage, FVector_NetQuantizeNormal Dir, const FHitResult& Hit)
{
	if (Victim && Victim != this)
	{
		UE_LOG(LogKeeper, Display, TEXT("[NETDMG] Server_ApplyBulletDamage: %s (cliente) -> %s, %.1f de daño, hueso %s"), *GetName(), *GetNameSafe(Victim),
			FMath::Clamp(Damage, 0.f, 300.f), *Hit.BoneName.ToString());
		const float Applied = UGameplayStatics::ApplyPointDamage(Victim, FMath::Clamp(Damage, 0.f, 300.f), Dir, Hit, GetController(), this, nullptr);
		NotifyHitConfirmed(ComputeHitMarker(Victim, Hit.BoneName, Applied), Hit.ImpactPoint);
	}
}

// ---------------- Hitmarkers ----------------
static TAutoConsoleVariable<float> CVarHitMarkerDuck(TEXT("snd_hitMarkerDuck"), 0.3f, TEXT("Hitmarker: cuánto baja el bus del arma (0,3 = -3 dB) justo al confirmar el impacto. 0 = sin duck."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerDuckHoldMs(TEXT("snd_hitMarkerDuckHoldMs"), 30.f, TEXT("Hitmarker: ms que el duck se mantiene entero."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerDuckReleaseMs(TEXT("snd_hitMarkerDuckReleaseMs"), 120.f, TEXT("Hitmarker: ms en que el bus del arma vuelve a su nivel (curva S)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarHitMarkerLog(TEXT("cg_hitmarkerLog"), 1, TEXT("Escribe [HITMARKER] en el log cada vez que se confirma un impacto."), ECVF_Default);

EMW19HitMarker AMW19Character::ComputeHitMarker(const AActor* Victim, FName Bone, float AppliedDamage) const
{
	if (!Victim || AppliedDamage <= 0.f)
	{
		return EMW19HitMarker::None;
	}
	bool bKill = false;
	if (const AMW19Character* C = Cast<AMW19Character>(Victim)) bKill = C->IsDead();
	else if (const AMW19TargetDummy* D = Cast<AMW19TargetDummy>(Victim)) bKill = D->IsDown();
	else return EMW19HitMarker::None; // objetos sueltos: sin hitmarker
	const EWeaponHitZone Zone = ResolveHitZone(Bone);
	const bool bHead = Zone == EWeaponHitZone::Head || Zone == EWeaponHitZone::Neck;
	return bKill ? (bHead ? EMW19HitMarker::KillHeadshot : EMW19HitMarker::Kill) : (bHead ? EMW19HitMarker::Headshot : EMW19HitMarker::Normal);
}

void AMW19Character::NotifyHitConfirmed(EMW19HitMarker Type, const FVector& Where)
{
	if (Type == EMW19HitMarker::None)
	{
		return;
	}
	if (IsLocalHuman())
	{
		ConfirmHitMarker(Type, Where);
	}
	else if (HasAuthority() && Cast<APlayerController>(GetController()))
	{
		Client_OnHitConfirmed(Type, Where);
	}
}

void AMW19Character::Client_OnHitConfirmed_Implementation(EMW19HitMarker Type, FVector_NetQuantize Where)
{
	ConfirmHitMarker(Type, Where);
}

void AMW19Character::ConfirmHitMarker(EMW19HitMarker Type, const FVector& Where)
{
	if (Type == EMW19HitMarker::None || !GetWorld())
	{
		return;
	}
	HitMarkerType = Type;
	HitMarkerTime = GetWorld()->GetTimeSeconds();
	++HitMarkerCount;
	int32 SoundLayers = 0;
	if (AudioComponent)
	{
		SoundLayers = AudioComponent->PlayHitMarker(Type);
		if (Type == EMW19HitMarker::KillHeadshot)
		{
			AudioComponent->PlayKillHeadAccent(Where);
		}
	}
	if (CVarHitMarkerLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[HITMARKER] %s t=%.3f capas de sonido %d (%s)"), *StaticEnum<EMW19HitMarker>()->GetNameStringByValue((int64)Type), HitMarkerTime, SoundLayers,
			HasAuthority() ? TEXT("local") : TEXT("confirmado por el servidor"));
	}
}

void AMW19Character::UpdateHitMarkerDuck()
{
	if (!WeaponFireSubmix || !GetWorld())
	{
		return;
	}
	// El tic del hitmarker cae encima del tiro que lo causó y del siguiente (~75 ms a 800 RPM): el bus del arma (ya
	// comprimido) baja unos dB un instante y vuelve en curva S. El hitmarker no pasa por ese bus.
	const float Age = GetWorld()->GetTimeSeconds() - HitMarkerTime;
	const float Hold = FMath::Max(CVarHitMarkerDuckHoldMs.GetValueOnGameThread(), 0.f) / 1000.f;
	const float Release = FMath::Max(CVarHitMarkerDuckReleaseMs.GetValueOnGameThread(), 1.f) / 1000.f;
	const float Env = Age < 0.f ? 0.f : Age <= Hold ? 1.f : 1.f - FMath::SmoothStep(0.f, 1.f, (Age - Hold) / Release);
	const float Gain = 1.f - FMath::Clamp(CVarHitMarkerDuck.GetValueOnGameThread(), 0.f, 0.9f) * Env;
	if (FMath::Abs(Gain - HitMarkerDuckGain) > 0.002f || (Gain == 1.f && HitMarkerDuckGain != 1.f))
	{
		HitMarkerDuckGain = Gain;
		WeaponFireSubmix->SetSubmixOutputVolume(this, Gain);
	}
}

static TAutoConsoleVariable<int32> CVarHeadLog(TEXT("cg_headLog"), 0,
	TEXT("Pruebas: [HEAD] cada 0,5 s (vivo, muerte y ragdoll) con el padre, el Leader Pose y el desfase de la cabeza contra el cuerpo."), ECVF_Default);

void AMW19Character::CheckHeadAnchor(const TCHAR* When, bool bFix)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!HeadMesh || !Body) return;
	const bool bParentOk = HeadMesh->GetAttachParent() == Body && HeadMesh->GetAttachSocketName().IsNone();
	const bool bRelOk = HeadMesh->GetRelativeTransform().Equals(FTransform::Identity, 0.01f);
	const bool bLeaderOk = HeadMesh->LeaderPoseComponent.Get() == Body;
	if (bFix && (!bParentOk || !bRelOk || !bLeaderOk))
	{
		UE_LOG(LogKeeper, Warning, TEXT("[HEAD] %s: cabeza mal anclada (padre %s socket %s, rel %s, leader %s): se corrige"), *GetName(), *GetNameSafe(HeadMesh->GetAttachParent()),
			*HeadMesh->GetAttachSocketName().ToString(), *HeadMesh->GetRelativeTransform().ToString(), *GetNameSafe(HeadMesh->LeaderPoseComponent.Get()));
		if (!bParentOk) HeadMesh->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		HeadMesh->SetRelativeTransform(FTransform::Identity);
		if (HeadMesh->LeaderPoseComponent.Get() != Body) HeadMesh->SetLeaderPoseComponent(Body);
	}
	// Desfase: transformación de los componentes (el leader pose copia espacio de componente) y los huesos compartidos en el mundo.
	const FTransform& HT = HeadMesh->GetComponentTransform();
	const FTransform& BT = Body->GetComponentTransform();
	const float CompErr = FVector::Dist(HT.GetLocation(), BT.GetLocation());
	const float CompRot = FMath::RadiansToDegrees(HT.GetRotation().AngularDistance(BT.GetRotation()));
	float BoneErr = 0.f;
	for (const TCHAR* B : { TEXT("j_head"), TEXT("j_neck"), TEXT("j_spine4") })
	{
		const int32 HI = HeadMesh->GetBoneIndex(B), BI = Body->GetBoneIndex(B);
		if (HI == INDEX_NONE || BI == INDEX_NONE) continue;
		// La pose de la cabeza como se dibuja: su espacio de componente (copiado del líder) por la transformación de SU componente.
		const TArray<FTransform>& HCS = HeadMesh->GetComponentSpaceTransforms();
		const TArray<int32>& Map = HeadMesh->GetLeaderBoneMap();
		FVector HW = HeadMesh->GetBoneLocation(B);
		if (HeadMesh->LeaderPoseComponent.IsValid() && Map.IsValidIndex(HI) && Map[HI] != INDEX_NONE)
		{
			const TArray<FTransform>& LCS = HeadMesh->LeaderPoseComponent->GetComponentSpaceTransforms();
			if (LCS.IsValidIndex(Map[HI])) HW = HT.TransformPosition(LCS[Map[HI]].GetLocation());
		}
		else if (HCS.IsValidIndex(HI))
		{
			HW = HT.TransformPosition(HCS[HI].GetLocation());
		}
		BoneErr = FMath::Max(BoneErr, FVector::Dist(HW, Body->GetBoneLocation(B)));
	}
	UE_LOG(LogKeeper, Display, TEXT("[HEAD] %s %s: padre %s%s, rel %s, leader %s | componente %.2f cm %.2f° | j_head/j_neck/j_spine4 %.2f cm | física %d visible %d"),
		*GetName(), When, *GetNameSafe(HeadMesh->GetAttachParent()), bParentOk ? TEXT(" (directo)") : TEXT(" (MAL)"), bRelOk ? TEXT("identidad") : *HeadMesh->GetRelativeTransform().ToString(),
		*GetNameSafe(HeadMesh->LeaderPoseComponent.Get()), CompErr, CompRot, BoneErr, Body->IsSimulatingPhysics() ? 1 : 0, HeadMesh->IsVisible() ? 1 : 0);
}

static void MaybeLogHeadAlive(AMW19Character* C, float Dt)
{
	if (!C || C->IsDead() || CVarHeadLog.GetValueOnGameThread() == 0) return;
	if ((C->HeadLogTimer += Dt) < 0.5f) return;
	C->HeadLogTimer = 0.f;
	C->CheckHeadAnchor(TEXT("vivo"), false);
}

// cg_damageTable [m1 m2 ...]: daño del arma equipada del jugador local por distancia (tramo base y por zona), para revisar la
// caída de daño sin tener que acertar tiros a 60 m. Usa el mismo cálculo que el impacto (ComputeShotDamage).
static void DamageTableCommand(const TArray<FString>& Args, UWorld* World)
{
	const AMW19Character* C = World ? Cast<AMW19Character>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (!C) return;
	TArray<float> Meters;
	for (const FString& A : Args) Meters.Add(FCString::Atof(*A));
	if (Meters.Num() == 0) Meters = { 5.f, 25.f, 39.9f, 40.f, 41.f, 45.f, 52.9f, 53.f, 58.f, 65.f, 100.f };
	const UWeaponReceiverDataAsset* W = C->GetActiveWeaponData();
	UE_LOG(LogKeeper, Display, TEXT("[DMGTABLE] %s"), *GetNameSafe(W));
	for (const float M : Meters)
	{
		const float D = M * 100.f;
		UE_LOG(LogKeeper, Display, TEXT("[DMGTABLE] %6.1f m: base %.1f | cabeza %.1f | cuello %.1f | torso sup %.1f | torso inf %.1f | brazo %.1f | pierna %.1f"), M,
			C->ComputeShotDamage(D, NAME_None), C->ComputeShotDamage(D, TEXT("j_head")), C->ComputeShotDamage(D, TEXT("j_neck")),
			C->ComputeShotDamage(D, TEXT("j_spine4")), C->ComputeShotDamage(D, TEXT("j_mainroot")), C->ComputeShotDamage(D, TEXT("j_elbow_le")),
			C->ComputeShotDamage(D, TEXT("j_knee_le")));
	}
}
static FAutoConsoleCommandWithWorldAndArgs GDamageTableCommand(TEXT("cg_damageTable"),
	TEXT("Daño del arma equipada por distancia y zona: cg_damageTable [metros...]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DamageTableCommand));

// Centrado del pitch al empezar el slide: en los primeros cg_slidePitchCenterTime segundos se SUMA al pitch la parte que
// corresponde de una curva suave (smoothstep) que va del pitch inicial al horizonte. No se fija el pitch: lo que mueve el
// mouse en ese tiempo se suma encima, así que el control nunca se traba.
void AMW19Character::TickSlidePitchCenter(float DeltaTime, bool bSliding, bool bWasSliding)
{
	AController* C = GetController();
	if (!IsLocalHuman() || !C)
	{
		return;
	}
	const float Dur = CVarSlidePitchCenterTime.GetValueOnGameThread();
	if (bSliding && !bWasSliding)
	{
		const float Pitch = FRotator::NormalizeAxis(C->GetControlRotation().Pitch);
		float Target = CVarSlidePitchCenterTarget.GetValueOnGameThread();
		// Objetivo por altura (2026-12-07): con -8° fijo la mira quedaba en el piso a ~6 m. Se calcula la altura real de los ojos
		// agachado (media altura agachado + la altura de la cámara sobre el centro de la cápsula, la misma de pie) y el pitch que
		// pone la mira a la altura de los ojos de alguien parado a cg_slidePitchCenterDist: la mira queda en la línea de cabezas.
		const UMW19MovementComponent* Move = GetMW19Movement();
		if (CVarSlidePitchCenterMode.GetValueOnGameThread() != 0 && Move && FirstPersonCamera && GetCapsuleComponent())
		{
			const float Scale = GetCapsuleComponent()->GetComponentScale().Z;
			const float CamAboveCenter = FirstPersonCamera->GetComponentLocation().Z - GetActorLocation().Z;
			const float CrouchEye = Move->GetCrouchedHalfHeight() * Scale + CamAboveCenter; // ojos sobre el piso agachado
			const float StandEye = Move->GetStandingCapsuleHalfHeight() * Scale + CamAboveCenter;
			const float RefCfg = CVarSlidePitchCenterRefZ.GetValueOnGameThread();
			const float RefZ = RefCfg >= 0.f ? RefCfg : StandEye;
			const float Dist = FMath::Max(CVarSlidePitchCenterDist.GetValueOnGameThread(), 100.f);
			Target = FMath::RadiansToDegrees(FMath::Atan2(RefZ - CrouchEye, Dist));
			const float SlideMin = CVarSlidePitchMin.GetValueOnGameThread();
			if (SlideMin < 0.f) Target = FMath::Max(Target, SlideMin);
			if (CVarSlidePitchLog.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[SLIDEPITCH] ojos de pie %.1f cm agachado %.1f (cámara %.1f sobre el centro) ref %.1f a %.0f cm -> objetivo %.2f°, pitch inicial %.2f°"),
					StandEye, CrouchEye, CamAboveCenter, RefZ, Dist, Target, Pitch);
			}
		}
		// 2026-12-08: solo mirando muy abajo (cg_slidePitchCenterMinTrigger, -28°); si no, el pitch queda como estaba.
		const bool bTrigger = Pitch < CVarSlidePitchCenterMinTrigger.GetValueOnGameThread();
		SlidePitchCenterTotal = (bTrigger && Dur > 0.f && FMath::Abs(Pitch - Target) >= CVarSlidePitchCenterMin.GetValueOnGameThread()) ? Target - Pitch : 0.f;
		if (CVarSlidePitchLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[SLIDEPITCH] pitch inicial %.2f° umbral %.1f° -> %s"), Pitch, CVarSlidePitchCenterMinTrigger.GetValueOnGameThread(),
				SlidePitchCenterTotal != 0.f ? TEXT("centra") : TEXT("no toca el pitch"));
		}
		SlidePitchCenterT = 0.f;
		SlidePitchCenterDone = 0.f;
	}
	if (!bSliding || SlidePitchCenterTotal == 0.f || SlidePitchCenterT >= Dur)
	{
		if (!bSliding) SlidePitchCenterTotal = 0.f;
		return;
	}
	SlidePitchCenterT = FMath::Min(SlidePitchCenterT + DeltaTime, Dur);
	const float A = SlidePitchCenterT / Dur;
	const float Curve = A * A * (3.f - 2.f * A);
	FRotator R = C->GetControlRotation();
	R.Pitch = FRotator::NormalizeAxis(R.Pitch) + SlidePitchCenterTotal * (Curve - SlidePitchCenterDone);
	SlidePitchCenterDone = Curve;
	C->SetControlRotation(R);
}

// cg_debugCam [distancia=220] [ángulo=150] [altura=40]: cámara fija en el mundo mirando al jugador local (para ver el cuerpo de
// tercera persona propio: giro en el sitio, slide, salto). El ángulo se mide desde donde mira el jugador (0 = detrás, 180 =
// de frente, 90 = a su derecha). El input sigue moviendo al personaje. cg_debugCam 0 vuelve a la primera persona.
static FAutoConsoleCommandWithWorldAndArgs GDebugCamCommand(TEXT("cg_debugCam"),
	TEXT("cg_debugCam [dist=220] [angulo=150] [altura=40] [follow]: cámara mirando al jugador local, fija o siguiéndolo (0 = volver a primera persona)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		if (!C) return;
		const float Dist = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 220.f;
		// El arma TP está oculta para el dueño: con la cámara de depuración se muestra (para revisar manos y arma del cuerpo).
		// Con la cámara de depuración se ve el cuerpo TP entero (cuerpo, cabeza y arma, ocultos al dueño) en vez de la copia de
		// primera persona (arqueada).
		const bool bOff = Dist <= 0.f;
		if (AMW19WeaponActor* W = C->GetThirdPersonWeapon()) W->SetOwnerVisibility(false, bOff);
		C->GetMesh()->SetOwnerNoSee(bOff);
		if (C->HeadMesh) C->HeadMesh->SetOwnerNoSee(bOff);
		GDebugCamHideFP = !bOff;
		if (Dist <= 0.f)
		{
			if (GDebugCam.IsValid()) GDebugCam->Destroy();
			bGDebugCamFollow = false;
			PC->SetViewTarget(C);
			return;
		}
		GDebugCamParams = FVector(Dist, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 150.f, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 40.f);
		bGDebugCamFollow = Args.Num() > 3 && Args[3] == TEXT("follow");
		GDebugCamYaw = C->GetActorRotation().Yaw;
		if (!GDebugCam.IsValid())
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GDebugCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), C->GetActorLocation(), FRotator::ZeroRotator, SP);
			if (GDebugCam.IsValid())
			{
				GDebugCam->GetCameraComponent()->SetFieldOfView(70.f);
				GDebugCam->GetCameraComponent()->bConstrainAspectRatio = false;
			}
		}
		if (!GDebugCam.IsValid()) return;
		PlaceDebugCam(C);
		PC->SetViewTarget(GDebugCam.Get());
	}));

// ---------------- cg_debugFPCam: cámara de inspección de la primera persona ----------------
// cg_debugFPCam [dist=110] [ángulo=100] [altura=15]: cámara de depuración alrededor de la cámara FP (no del actor), que la
// sigue cada cuadro. El ángulo se mide desde donde mira el jugador (0 = detrás, 90 = a su derecha, 180 = de frente). A la vez
// se ven los brazos y el arma FP, el cuerpo FP (arqueado), el cuerpo TP, la cabeza y el arma TP (se les saca
// OnlyOwnerSee / OwnerNoSee mientras dura). Se dibujan la cámara FP (cian) y, desde cada punto del VM, el rayo hacia el sol:
// verde = libre, rojo = lo tapa algo propio (el log [VMSHADOW] dice qué hueso). Cada punto se prueba en su posición real y en
// la aparente (la que se ve en pantalla con el FOV y la escala de primera persona: ahí es donde se lee la sombra).
// cg_debugFPCam 0 vuelve a la primera persona.
struct FDebugFPCamState
{
	bool bOn = false;
	FVector Params = FVector(110.f, 100.f, 15.f);
	float LogTimer = 0.f;
	bool bArmsOnlyOwner = true, bFPBodyOnlyOwner = true, bMeshOwnerNoSee = true, bHeadOwnerNoSee = true;
	TArray<TPair<TWeakObjectPtr<UPrimitiveComponent>, uint8>> WeaponFlags; // bit 0 OnlyOwnerSee, bit 1 OwnerNoSee
};
static FDebugFPCamState GDebugFP;

static void SetDebugFPVisibility(AMW19Character* C, bool bOn)
{
	auto SaveWeapon = [](AMW19WeaponActor* W)
	{
		if (!W) return;
		for (USkeletalMeshComponent* M : W->GetAllMeshComponents())
		{
			GDebugFP.WeaponFlags.Add({ M, uint8((M->bOnlyOwnerSee ? 1 : 0) | (M->bOwnerNoSee ? 2 : 0)) });
			M->SetOnlyOwnerSee(false);
			M->SetOwnerNoSee(false);
		}
	};
	if (bOn)
	{
		GDebugFP.WeaponFlags.Reset();
		GDebugFP.bArmsOnlyOwner = C->FirstPersonArmsMesh->bOnlyOwnerSee;
		GDebugFP.bFPBodyOnlyOwner = C->FPBodyMesh->bOnlyOwnerSee;
		GDebugFP.bMeshOwnerNoSee = C->GetMesh()->bOwnerNoSee;
		GDebugFP.bHeadOwnerNoSee = C->HeadMesh ? C->HeadMesh->bOwnerNoSee : true;
		// La cámara de depuración es otro actor: para el renderer el "dueño" deja de ser el jugador, así que lo que es solo del
		// dueño desaparecería y lo oculto al dueño aparecería. Se apagan las dos marcas.
		C->FirstPersonArmsMesh->SetOnlyOwnerSee(false);
		C->FPBodyMesh->SetOnlyOwnerSee(false);
		C->GetMesh()->SetOwnerNoSee(false);
		if (C->HeadMesh) C->HeadMesh->SetOwnerNoSee(false);
		SaveWeapon(C->CurrentWeapon);
		SaveWeapon(C->GetThirdPersonWeapon());
	}
	else
	{
		C->FirstPersonArmsMesh->SetOnlyOwnerSee(GDebugFP.bArmsOnlyOwner);
		C->FPBodyMesh->SetOnlyOwnerSee(GDebugFP.bFPBodyOnlyOwner);
		C->GetMesh()->SetOwnerNoSee(GDebugFP.bMeshOwnerNoSee);
		if (C->HeadMesh) C->HeadMesh->SetOwnerNoSee(GDebugFP.bHeadOwnerNoSee);
		for (const auto& P : GDebugFP.WeaponFlags)
		{
			if (UPrimitiveComponent* M = P.Key.Get())
			{
				M->SetOnlyOwnerSee((P.Value & 1) != 0);
				M->SetOwnerNoSee((P.Value & 2) != 0);
			}
		}
		GDebugFP.WeaponFlags.Reset();
	}
}

// Qué parte propia (cuerpo TP, cabeza, arma TP) corta el rayo P -> sol. Cuerpo y cabeza: cada hueso como una cápsula entre él y
// su padre (radio según la zona); arma TP: su caja. Devuelve la distancia al corte (o -1) y el nombre.
static float ProbeSelfShadow(const AMW19Character* C, const FVector& P, const FVector& ToSun, FString& OutWhat)
{
	const float Len = 250.f;
	const FVector End = P + ToSun * Len;
	float Best = -1.f;
	auto Consider = [&](float D, const FString& What) { if (D >= 0.f && (Best < 0.f || D < Best)) { Best = D; OutWhat = What; } };
	auto TestSkel = [&](const USkeletalMeshComponent* M, const TCHAR* Tag)
	{
		if (!M || !M->GetSkeletalMeshAsset() || !M->IsVisible()) return;
		const FReferenceSkeleton& Ref = M->GetSkeletalMeshAsset()->GetRefSkeleton();
		for (int32 i = 1; i < Ref.GetNum(); ++i)
		{
			const FString N = Ref.GetBoneName(i).ToString();
			if (N.StartsWith(TEXT("tag_")) || N.Contains(TEXT("finger")) || N.Contains(TEXT("index")) || N.Contains(TEXT("mid_")) || N.Contains(TEXT("ring")) || N.Contains(TEXT("pinky")) || N.Contains(TEXT("thumb"))) continue;
			const FVector A = M->GetBoneLocation(Ref.GetBoneName(i));
			const FVector B = M->GetBoneLocation(Ref.GetBoneName(Ref.GetParentIndex(i)));
			if (FVector::DistSquared(A, B) < 1.f && !N.Contains(TEXT("head"))) continue;
			float R = 6.f;
			if (N.Contains(TEXT("head"))) R = 11.f;
			else if (N.Contains(TEXT("neck"))) R = 7.f;
			else if (N.Contains(TEXT("spine")) || N.Contains(TEXT("clavicle")) || N.Contains(TEXT("chest"))) R = 12.f;
			else if (N.Contains(TEXT("elbow")) || N.Contains(TEXT("wrist"))) R = 5.f;
			FVector OnRay, OnSeg;
			FMath::SegmentDistToSegmentSafe(P, End, A, B, OnRay, OnSeg);
			if (FVector::Dist(OnRay, OnSeg) < R) Consider(FVector::Dist(P, OnRay), FString::Printf(TEXT("%s:%s"), Tag, *N));
		}
	};
	TestSkel(C->GetMesh(), TEXT("cuerpo TP"));
	TestSkel(C->HeadMesh, TEXT("cabeza"));
	if (const AMW19WeaponActor* W = C->GetThirdPersonWeapon())
	{
		for (const USkeletalMeshComponent* M : W->GetAllMeshComponents())
		{
			if (!M || !M->IsVisible() || !M->CastShadow) continue;
			const FBox Box = M->Bounds.GetBox();
			FVector Hit, Normal; float Time;
			if (FMath::LineExtentBoxIntersection(Box, P, End, FVector::ZeroVector, Hit, Normal, Time)) Consider(Time * Len, FString::Printf(TEXT("arma TP:%s"), *M->GetName()));
		}
	}
	return Best;
}

static void TickDebugFPCam(AMW19Character* C)
{
	if (!GDebugFP.bOn || !GDebugCam.IsValid() || !C || !C->FirstPersonCamera) return;
	UWorld* World = C->GetWorld();
	const FTransform Cam = C->FirstPersonCamera->GetComponentTransform();
	const FRotator Yaw(0.f, C->GetControlRotation().Yaw + 180.f + GDebugFP.Params.Y, 0.f);
	const FVector Pos = Cam.GetLocation() + Yaw.Vector() * GDebugFP.Params.X + FVector(0.f, 0.f, GDebugFP.Params.Z);
	const FVector Focus = Cam.GetLocation() + C->GetControlRotation().Vector() * 25.f - FVector(0.f, 0.f, 10.f);
	GDebugCam->SetActorLocationAndRotation(Pos, (Focus - Pos).Rotation());
	DrawDebugCamera(World, Cam.GetLocation(), Cam.Rotator(), C->FirstPersonCamera->FieldOfView, 0.35f, FColor::Cyan, false, -1.f, SDPG_Foreground);
	DrawDebugLine(World, Cam.GetLocation(), Cam.GetLocation() + Cam.GetRotation().GetForwardVector() * 60.f, FColor::Cyan, false, -1.f, SDPG_Foreground, 0.3f);

	// Sol del mapa (la primera luz direccional).
	FVector ToSun = FVector::ZeroVector;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (It->GetComponent()) { ToSun = -It->GetComponent()->GetForwardVector(); break; }
	}
	if (ToSun.IsNearlyZero()) return;

	// Posición aparente de un punto del VM: lo que se ve con el FOV de primera persona y FirstPersonScale, llevado a la
	// profundidad del mundo (ahí reconstruye la posición el renderer, y ahí lee la sombra).
	const UMW19CameraComponent* FC = C->FirstPersonCamera;
	const float WorldHalf = FMath::Tan(FMath::DegreesToRadians(FC->FieldOfView * 0.5f));
	const float FPHalf = (FC->bEnableFirstPersonFieldOfView && FC->FirstPersonFieldOfView > 0.f) ? FMath::Tan(FMath::DegreesToRadians(FC->FirstPersonFieldOfView * 0.5f)) : WorldHalf;
	const float S = FC->bEnableFirstPersonScale ? FC->FirstPersonScale : 1.f;
	auto Apparent = [&](const FVector& W)
	{
		const FVector L = Cam.InverseTransformPosition(W);
		return Cam.TransformPosition(FVector(L.X * S, L.Y * S * WorldHalf / FPHalf, L.Z * S * WorldHalf / FPHalf));
	};
	const bool bLog = (GDebugFP.LogTimer += World->GetDeltaSeconds()) >= 0.5f;
	if (bLog) GDebugFP.LogTimer = 0.f;
	FString Line;
	static const TCHAR* Points[] = { TEXT("j_wrist_le"), TEXT("j_elbow_le"), TEXT("j_wrist_ri"), TEXT("j_elbow_ri"), TEXT("j_gun") };
	for (const TCHAR* Bone : Points)
	{
		if (C->FirstPersonArmsMesh->GetBoneIndex(Bone) == INDEX_NONE) continue;
		const FVector Real = C->FirstPersonArmsMesh->GetBoneLocation(Bone);
		const FVector App = Apparent(Real);
		FString WhatR, WhatA;
		const float DR = ProbeSelfShadow(C, Real, ToSun, WhatR);
		const float DA = ProbeSelfShadow(C, App, ToSun, WhatA);
		DrawDebugLine(World, App, App + ToSun * (DA >= 0.f ? DA : 80.f), DA >= 0.f ? FColor::Red : FColor::Green, false, -1.f, SDPG_Foreground, 0.25f);
		DrawDebugPoint(World, App, 6.f, FColor::Yellow, false, -1.f, SDPG_Foreground);
		DrawDebugPoint(World, Real, 4.f, FColor::Orange, false, -1.f, SDPG_Foreground);
		if (bLog)
		{
			Line += FString::Printf(TEXT(" | %s real %s aparente %s"), Bone,
				DR >= 0.f ? *FString::Printf(TEXT("tapa %s a %.0f cm"), *WhatR, DR) : TEXT("libre"),
				DA >= 0.f ? *FString::Printf(TEXT("tapa %s a %.0f cm"), *WhatA, DA) : TEXT("libre"));
		}
	}
	if (bLog)
	{
		UE_LOG(LogKeeper, Display, TEXT("[VMSHADOW] sol %s (elev %.0f°), cam adelante %.1f cm, pitch %.0f%s"), *ToSun.ToCompactString(),
			FMath::RadiansToDegrees(FMath::Asin(ToSun.Z)), C->CameraBoom ? C->CameraBoom->GetRelativeLocation().X : 0.f, FRotator::NormalizeAxis(C->GetControlRotation().Pitch), *Line);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GDebugFPCamCommand(TEXT("cg_debugFPCam"),
	TEXT("cg_debugFPCam [dist=110] [angulo=100] [altura=15]: cámara de inspección alrededor de la cámara FP con VM, cuerpo FP, cuerpo TP, cabeza y arma TP visibles a la vez, y rayos al sol desde el VM (0 = volver)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		if (!C || !C->FirstPersonArmsMesh || !C->FPBodyMesh) return;
		const float Dist = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 110.f;
		if (Dist <= 0.f)
		{
			if (GDebugFP.bOn) SetDebugFPVisibility(C, false);
			GDebugFP.bOn = false;
			if (GDebugCam.IsValid()) GDebugCam->Destroy();
			PC->SetViewTarget(C);
			UE_LOG(LogKeeper, Display, TEXT("[VMSHADOW] cámara de inspección FP apagada"));
			return;
		}
		GDebugFP.Params = FVector(Dist, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 100.f, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 15.f);
		if (!GDebugFP.bOn) SetDebugFPVisibility(C, true);
		GDebugFP.bOn = true;
		bGDebugCamFollow = false;
		GDebugCamHideFP = false;
		if (!GDebugCam.IsValid())
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GDebugCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), C->GetActorLocation(), FRotator::ZeroRotator, SP);
			if (GDebugCam.IsValid())
			{
				GDebugCam->GetCameraComponent()->SetFieldOfView(70.f);
				GDebugCam->GetCameraComponent()->bConstrainAspectRatio = false;
			}
		}
		if (!GDebugCam.IsValid()) return;
		TickDebugFPCam(C);
		PC->SetViewTarget(GDebugCam.Get());
		UE_LOG(LogKeeper, Display, TEXT("[VMSHADOW] cámara de inspección FP: %.0f cm, %.0f°, altura %.0f"), GDebugFP.Params.X, GDebugFP.Params.Y, GDebugFP.Params.Z);
	}));

// cg_fpHideBone <hueso>|none: oculta un hueso (y sus hijos) de la malla del cuerpo en primera persona, para ver qué parte entra
// en cuadro.
static FAutoConsoleCommandWithWorldAndArgs GFPHideBoneCommand(TEXT("cg_fpHideBone"), TEXT("cg_fpHideBone <hueso>|none: oculta ese hueso en el cuerpo FP (pruebas)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		USkeletalMeshComponent* M = C ? C->FPBodyMesh.Get() : nullptr;
		if (!M || Args.Num() == 0 || !M->GetSkeletalMeshAsset()) return;
		const FReferenceSkeleton& R = M->GetSkeletalMeshAsset()->GetRefSkeleton();
		for (int32 i = 0; i < R.GetNum(); ++i) { if (M->IsBoneHidden(i)) M->UnHideBone(i); }
		if (Args[0] != TEXT("none")) M->HideBoneByName(FName(*Args[0]), PBO_None);
		UE_LOG(LogKeeper, Display, TEXT("[FPBODY] hueso oculto: %s"), *Args[0]);
	}));

// cg_dumpArms: huesos del viewmodel (brazos) del jugador local con su padre y su posición en espacio de cámara (pose actual),
// y la transformación de la malla de brazos respecto de la cámara.
static FAutoConsoleCommandWithWorldAndArgs GDumpArmsCommand(TEXT("cg_dumpArms"), TEXT("Lista los huesos del viewmodel en espacio de cámara."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		USkeletalMeshComponent* A = C ? C->FirstPersonArmsMesh.Get() : nullptr;
		if (!A || !A->GetSkeletalMeshAsset() || !C->FirstPersonCamera) return;
		const FTransform Cam = C->FirstPersonCamera->GetComponentTransform();
		UE_LOG(LogKeeper, Display, TEXT("[ARMS] malla %s, relativa a la cámara %s"), *GetNameSafe(A->GetSkeletalMeshAsset()),
			*A->GetComponentTransform().GetRelativeTransform(Cam).ToString());
		const FReferenceSkeleton& R = A->GetSkeletalMeshAsset()->GetRefSkeleton();
		const bool bAll = Args.Num() > 0;
		for (int32 i = 0; i < R.GetNum(); ++i)
		{
			const FString N = R.GetBoneName(i).ToString();
			if (!bAll && !(N.StartsWith(TEXT("tag_")) || N.Contains(TEXT("wrist")) || N.Contains(TEXT("elbow")) || N.Contains(TEXT("shoulder")) || N.Contains(TEXT("clavicle"))
				|| N.Contains(TEXT("gun")) || N.Contains(TEXT("spine")) || i < 4)) continue;
			const int32 P = R.GetParentIndex(i);
			const FTransform T = A->GetBoneTransform(i).GetRelativeTransform(Cam);
			UE_LOG(LogKeeper, Display, TEXT("[ARMS] %3d %-28s padre=%-24s cam=(%.1f %.1f %.1f) rot=%s"), i, *N, P >= 0 ? *R.GetBoneName(P).ToString() : TEXT("-"),
				T.GetLocation().X, T.GetLocation().Y, T.GetLocation().Z, *T.Rotator().ToCompactString());
		}
	}));
