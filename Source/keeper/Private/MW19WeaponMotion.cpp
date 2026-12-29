// Movimiento procedural del arma estilo MW: bob del viewmodel por postura, atenuación del sway idle
// al moverse/girar, peso del sway en ADS y escalas de kick. Los valores por defecto son los dvars que
// se leyeron en la consola del juego; la matemática es nuestra (interpretación de lo que hace cada uno).

#include "MW19WeaponMotion.h"
#include "MW19Character.h"
#include "MW19MovementComponent.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"
#include "MW19WeaponAnimInstance.h"
#include "WeaponReceiverDataAsset.h"
#include "MW19WeaponActor.h"
#include "keeper.h"

// ---------------- Recoil ----------------
static TAutoConsoleVariable<float> CVarViewKickScale(
	TEXT("bg_recoil_viewkick_scale"), 1.f,
	TEXT("Escala del kick que mueve la mira (recoil real). MW: 1."), ECVF_Default);

static TAutoConsoleVariable<float> CVarGunKickScale(
	TEXT("bg_recoil_gunkick_scale"), 1.f,
	TEXT("Escala del kick visual del arma (punch de cámara + capa de recoil de la animación). No mueve la mira. MW: 1."), ECVF_Default);

static TAutoConsoleVariable<float> CVarRecoilResetCooldown(
	TEXT("bg_weaponmotion_recoil_anim_time_reset_cooldown"), 300.f,
	TEXT("ms sin disparar tras los que el patrón de recoil vuelve al primer tiro. MW: 300."), ECVF_Default);

// ---------------- Sway ----------------
static TAutoConsoleVariable<float> CVarSwayScale(TEXT("cg_swayScale"), 0.8f,
	TEXT("Multiplicador global del sway (2026-12-07: 0,8). Escala el resultado final del atraso del arma al girar, el balanceo orgánico al moverse y la deriva de la mira en ADS; las stats del arma no cambian. 1 = como antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSpringADSWeight(
	TEXT("bg_weaponmotion_cinematicmotion_viewmodel_spring_ads_weight"), 0.1f,
	TEXT("Peso del sway de giro del viewmodel en ADS (1 = igual que en cadera). MW: 0.1."), ECVF_Default);

static TAutoConsoleVariable<float> CVarIdleMaxMoveFactor(
	TEXT("bg_weaponmotion_idle_max_move_factor"), 0.25f,
	TEXT("Factor del sway idle al moverse a idle_max_move_speed o más (1 = no cambia). MW: 1; 0,25 iguala la oscilación caminando en ADS de los videos (sway 8 direcciones y quieto)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleMaxMoveSpeed(
	TEXT("bg_weaponmotion_idle_max_move_speed"), 40.f,
	TEXT("Velocidad (pulgadas/s) a la que se llega a idle_max_move_factor. MW: 40."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleMaxTurnFactor(
	TEXT("bg_weaponmotion_idle_max_turn_factor"), 0.5f,
	TEXT("Factor del sway idle al girar a idle_max_turn_speed o más. MW: 0.5."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleMaxTurnSpeed(
	TEXT("bg_weaponmotion_idle_max_turn_speed"), 45.f,
	TEXT("Velocidad de giro (grados/s) a la que se llega a idle_max_turn_factor. MW: 45."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSmoothIn(
	TEXT("bg_weaponmotion_idle_movement_smooth_duration_in"), 800.f,
	TEXT("ms para que el sway idle baje al empezar a moverse/girar. MW: 800."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSmoothOut(
	TEXT("bg_weaponmotion_idle_movement_smooth_duration_out"), 800.f,
	TEXT("ms para que el sway idle vuelva al dejar de moverse/girar. MW: 800."), ECVF_Default);

static TAutoConsoleVariable<float> CVarIdleSwayFreqX(
	TEXT("r_scope_relief_sway_freq_x"), 0.85f,
	TEXT("Escala de frecuencia del eje X (yaw) del sway idle en ADS (período 4 s / escala). Video kastov-m4-sway-ads: 0,85 (4,7 s)."), ECVF_Default);
// (antes 1,3 y 1,1, de la cvar de MW del mismo nombre; el video da la vertical casi el doble de rápida)
static TAutoConsoleVariable<float> CVarIdleSwayFreqY(
	TEXT("r_scope_relief_sway_freq_y"), 1.38f,
	TEXT("Escala de frecuencia del eje Y (pitch) del sway idle en ADS. Video kastov-m4-sway-ads: 1,38 (2,9 s)."), ECVF_Default);

// ---------------- Salto / caída ----------------
static TAutoConsoleVariable<float> CVarZVelTimeJump(
	TEXT("bg_weaponmotion_movement_z_vel_time_jump"), 100.f,
	TEXT("ms con los que el arma sigue la velocidad vertical al subir (salto). MW: 100."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZVelTimeFall(
	TEXT("bg_weaponmotion_movement_z_vel_time_fall"), 100.f,
	TEXT("ms con los que el arma sigue la velocidad vertical al bajar (caída). MW: 100."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZVelOffset(
	TEXT("cg_weaponZVelOffset"), 0.4f,
	TEXT("cm que baja (al subir) o sube (al caer) el arma por cada m/s de velocidad vertical (nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZVelOffsetMax(
	TEXT("cg_weaponZVelOffsetMax"), 6.f,
	TEXT("Tope en cm del desplazamiento vertical del arma al saltar/caer (nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZVelOffsetMaxUp(
	TEXT("cg_weaponZVelOffsetMaxUp"), -1.f,
	TEXT("Tope en cm de lo que SUBE el arma al caer (-1 = cg_weaponZVelOffsetMax). MW19 sube mucho menos de lo que baja al despegar."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZVelPitch(
	TEXT("cg_weaponZVelPitch"), 0.6f,
	TEXT("Grados de pitch del arma por cada m/s de velocidad vertical (nuestro), con el mismo tope relativo."), ECVF_Default);

// ---------------- Stride: el arma y la mira se desplazan según la dirección en que caminás ----------------
#define MW19_STRIDE_CVAR(Name, Default) \
	static TAutoConsoleVariable<float> CVarStride_##Name( \
		TEXT("bg_weaponmotion_stride_" #Name), Default, TEXT("Stride (MW: " #Default ")."), ECVF_Default);
MW19_STRIDE_CVAR(gun_offset_hip_forward, -0.05f)
MW19_STRIDE_CVAR(gun_offset_hip_side, -0.05f)
MW19_STRIDE_CVAR(gun_offset_hip_up, 0.f)
MW19_STRIDE_CVAR(gun_offset_ads_forward, 0.006f)
MW19_STRIDE_CVAR(gun_offset_ads_side, 0.003f)
MW19_STRIDE_CVAR(gun_offset_ads_up, 0.f)
MW19_STRIDE_CVAR(view_offset_hip_forward, 0.02f)
MW19_STRIDE_CVAR(view_offset_hip_side, 0.02f)
MW19_STRIDE_CVAR(view_offset_hip_up, 0.f)
MW19_STRIDE_CVAR(view_offset_ads_forward, 0.06f)
MW19_STRIDE_CVAR(view_offset_ads_side, 0.06f)
MW19_STRIDE_CVAR(view_offset_ads_up, 0.f)
MW19_STRIDE_CVAR(max_speed_hip, 80.f)
MW19_STRIDE_CVAR(max_speed_ads, 40.f)
#undef MW19_STRIDE_CVAR

// Por arma: FWeaponFeelStats "Caminar ADS". 999 = usar el stat del arma (cualquier otro valor lo pisa para todas, para probar).
// Caminar agachado desde la cadera (video jump-crouch-prone-to-implement.mp4, 47-61 s). Todas las armas; parado no cambia.
static TAutoConsoleVariable<float> CVarCrouchStrideScale(TEXT("cg_crouchStrideScale"), 0.15f, TEXT("Agachado (cadera): escala del stride respecto de parado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchMovePitch(TEXT("cg_crouchMovePitch"), 0.28f, TEXT("Agachado (cadera): cabeceo del arma al caminar, a velocidad completa (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchMoveYaw(TEXT("cg_crouchMoveYaw"), -0.43f, TEXT("Agachado (cadera): guiñada del arma al caminar, a velocidad completa (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSStrideSide(TEXT("cg_adsStrideSide"), 999.f, TEXT("Escala del corrimiento de costado de la mira caminando en ADS (999 = stat del arma)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSStrideForward(TEXT("cg_adsStrideForward"), 999.f, TEXT("Escala del corrimiento adelante/atrás de la mira caminando en ADS (999 = stat del arma; puede ser negativo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSStrideUp(TEXT("cg_adsStrideUp"), 999.f, TEXT("Grados que sube el arma caminando en ADS a velocidad máxima de ADS (999 = stat del arma)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSBobRate(TEXT("cg_adsBobRate"), 999.f, TEXT("Ritmo del bob caminando en ADS (x la velocidad; 999 = stat del arma)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarADSBobAmp(TEXT("cg_adsBobAmp"), 999.f, TEXT("Amplitud extra del bob caminando en ADS (x; 999 = stat del arma)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarStrideScale(
	TEXT("cg_weaponStrideScale"), 0.2f,
	TEXT("Multiplicador global del stride (nuestro). Offset del arma = velocidad (pulgadas/s, tope max_speed) × gun_offset pulgadas; ")
	TEXT("offset de vista = velocidad × view_offset grados de giro del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarWeaponMotionDebug(
	TEXT("cg_weaponMotionDebug"), 0,
	TEXT("1 = muestra en pantalla el stride y el bob del arma; 2 = además lo escribe en el log."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideSprint(
	TEXT("cg_weaponStrideSprint"), 0.f,
	TEXT("Desfase del stride que queda esprintando (0..1). En MW19 el sprint es el clip solo: con el desfase entero el arma quedaba 27 px a la izquierda y 25 más abajo que en el video (2026-12-26 21-04-33, 44,8 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideIdleFraction(
	TEXT("cg_weaponStrideIdleFraction"), 0.f,
	TEXT("Desfase de stride estando quieto, como fracción del máximo caminando (nuestro). 0 = nada."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideADSScale(
	TEXT("cg_weaponStrideADSScale"), 1.0f, // video de Ghost 00-07-40 (M4 en ADS caminando): alza ±4 px vertical, 5-8 px de costado; con 1.0 da 9 x 7
	TEXT("Multiplicador del stride apuntando (ADS). 1 = como MW, menos = la mira se corre menos al caminar."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideBackwardScale(
	TEXT("cg_weaponStrideBackwardScale"), 0.1f,
	TEXT("Escala del stride caminando hacia atrás (reemplaza a cg_weaponStrideScale en ese caso; nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideRandomness(
	TEXT("cg_weaponStrideRandomness"), 0.25f,
	TEXT("Variación aleatoria suave del stride (0 = nada, 0.25 = ±25% y algo de desvío lateral; nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideRandomRate(
	TEXT("cg_weaponStrideRandomRate"), 0.7f,
	TEXT("Qué tan rápido cambia esa variación (nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideTurnFactor(
	TEXT("cg_weaponStrideTurnFactor"), 0.5f,
	TEXT("Desfase de stride al girar la cámara a bg_weaponmotion_idle_max_turn_speed o más, como fracción del máximo caminando (nuestro; 0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarStrideIdleDir(
	TEXT("cg_weaponStrideIdleDir"), TEXT("1 0"),
	TEXT("Dirección del desfase de stride quieto, como si caminaras (adelante derecha). \"1 0\" = como caminando hacia adelante, \"1 1\" = diagonal (nuestro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrideTrackRate(
	TEXT("cg_weaponStrideTrackRate"), 6.f,
	TEXT("Qué tan rápido el stride sigue los cambios de dirección/velocidad (nuestro, 1/s)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarZSpringFreq(
	TEXT("cg_weaponZSpringFreq"), 1.5f,
	TEXT("Frecuencia (Hz) del resorte vertical del arma al saltar/aterrizar. Ajustado contra MW19 (video 2026-11-27 00-07-40, 46,9-48,2 s; Scripts/anim/jump_log.ps1)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZSpringDamping(
	TEXT("cg_weaponZSpringDamping"), 0.38f,
	TEXT("Amortiguación del resorte vertical (1 = sin rebote, menos = más rebote; nuestro)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarZInertial(
	TEXT("cg_weaponZInertial"), 1,
	TEXT("1 = el arma reacciona a la aceleración del salto (empujón al despegar, flota arriba en el aire, golpe al aterrizar; MW19). 0 = a la velocidad vertical (anterior)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZAirUp(
	TEXT("cg_weaponZAirUp"), 0.7f,
	TEXT("Modo inercial: cm que sube el arma mientras estás en el aire."), ECVF_Default);
static TAutoConsoleVariable<float> CVarJumpImpulse(
	TEXT("cg_weaponJumpImpulse"), 6.5f,
	TEXT("Modo inercial: golpe hacia abajo del arma al despegar, en cm/s por cada m/s de salto."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZPitchPerCm(
	TEXT("cg_weaponZPitchPerCm"), 1.5f,
	TEXT("Modo inercial: grados de pitch del arma por cada cm de desplazamiento vertical."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZAdsScale(
	TEXT("cg_weaponZAdsScale"), 0.35f,
	TEXT("Modo inercial: fracción del movimiento vertical de salto que queda en ADS (sin video de MW19 en ADS; 0,35 deja la mira como antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarZAdsUpScale(
	TEXT("cg_weaponZAdsUpScale"), 0.08f,
	TEXT("Modo inercial: fracción de la SUBIDA del arma (flotar en el aire, rebote) que queda en ADS. El arma sube entera y el alza/cajón ")
	TEXT("de la Kastov está a 10 cm del ojo (el guión a 62): con 0,35 el cajón subía 71 px y tapaba el guión. La bajada sigue con cg_weaponZAdsScale."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLandImpulse(
	TEXT("cg_weaponLandImpulse"), 4.f,
	TEXT("Golpe hacia abajo del arma al aterrizar, en cm/s por cada m/s de caída (nuestro)."), ECVF_Default);

// ---------------- Offsets de pose (calibrados contra keeper_video) ----------------
static TAutoConsoleVariable<FString> CVarViewmodelHipOffset(
	TEXT("cg_viewmodelHipOffset"), TEXT("0 0 0"),
	TEXT("Corrimiento del arma en cadera, cm \"adelante derecha arriba\" (espacio de cámara). Se apaga en ADS."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelHipRot(
	TEXT("cg_viewmodelHipRot"), TEXT("0 0 0"),
	TEXT("Rotación extra del arma en cadera, grados \"pitch yaw roll\". Se apaga en ADS."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelADSRot(
	TEXT("cg_viewmodelADSRot"), TEXT("0 0 0"),
	TEXT("Rotación fina del arma en ADS, grados \"pitch yaw roll\" (alinear alza y guión)."), ECVF_Default);
// Sway idle en cadera: como una persona sosteniendo el arma. Tres capas de ruido continuo (no se repite):
// deriva lenta de las manos, respiración (sobre todo vertical) y micro-temblor. Se apaga al moverse y en ADS.
static TAutoConsoleVariable<float> CVarHipIdleSway(TEXT("cg_hipIdleSway"), 1.f,
	TEXT("Intensidad del sway idle de cadera (1 = calibrado contra el video de MW, 0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipIdleSwayDeg(TEXT("cg_hipIdleSwayDeg"), 0.15f, // 2026-12-27: 0,84 sumado a la deriva de la delantera y la respiración daba 10-17 px/s; en MW19 el arma en cadera casi no se mueve (1-4 px en 1 s)
	TEXT("Amplitud base del sway idle de cadera en grados."), ECVF_Default);
// Pose del arma según hacia dónde mira la cámara (como en MW: mirando arriba el arma se centra y se
// para; mirando abajo se ladea mostrando el costado). Se aplica en cadera, entera a ±90° de pitch.
static TAutoConsoleVariable<float> CVarViewmodelPitchUpStart(TEXT("cg_viewmodelPitchUpStart"), 0.35f,
	TEXT("Fracción de 90° de pitch hacia arriba desde la que empieza la pose de mirar arriba."), ECVF_Default);
static TAutoConsoleVariable<float> CVarViewmodelPitchDownStart(TEXT("cg_viewmodelPitchDownStart"), 0.f,
	TEXT("Fracción de 90° de pitch hacia abajo desde la que empieza la pose de mirar abajo."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelPitchUpOffset(TEXT("cg_viewmodelPitchUpOffset"), TEXT("6 -3 -5"),
	TEXT("Corrimiento del arma mirando arriba del todo, cm \"adelante derecha arriba\" (cadera)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelPitchUpRot(TEXT("cg_viewmodelPitchUpRot"), TEXT("0 0 0"),
	TEXT("Rotación del arma mirando arriba del todo, grados \"pitch yaw roll\" (cadera)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelPitchDownOffset(TEXT("cg_viewmodelPitchDownOffset"), TEXT("1.5 1 -1"),
	TEXT("Corrimiento del arma mirando abajo del todo, cm \"adelante derecha arriba\" (cadera)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelPitchDownRot(TEXT("cg_viewmodelPitchDownRot"), TEXT("0 0 -10"),
	TEXT("Rotación del arma mirando abajo del todo, grados \"pitch yaw roll\" (cadera)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarViewmodelWalkLean(
	TEXT("cg_viewmodelWalkLean"), TEXT("0 0 0"),
	TEXT("Inclinación del arma al moverse a velocidad máxima, grados \"pitch yaw roll\" (cadera)."), ECVF_Default);

// ---------------- Bob del arma ----------------
static TAutoConsoleVariable<int32> CVarWeaponBobEnable(
	TEXT("cg_weaponBob"), 1,
	TEXT("Bob procedural del viewmodel (nuestro). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponBobScale(
	TEXT("cg_weaponBobScale"), 0.25f,
	TEXT("Multiplicador global del bob del viewmodel (nuestro). 0.25 = calibrado contra keeper_video (MW)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponBobCycleLength(
	TEXT("cg_weaponBobCycleLength"), 180.f,
	TEXT("Pulgadas recorridas por ciclo completo de bob (nuestro). 180 = ~1 ciclo/s caminando."), ECVF_Default);
static TAutoConsoleVariable<float> CVarWeaponBobForwardScale(
	TEXT("cg_weaponBobForwardScale"), 0.5f,
	TEXT("Translación adelante/atrás del bob, como fracción de la amplitud vertical (nuestro)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarBobAmplitudeBase(
	TEXT("bg_weaponBobAmplitudeBase"), 0.16f,
	TEXT("Amplitud base del bob del arma. MW: 0.16."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBobAmplitudeStanding(
	TEXT("bg_weaponBobAmplitudeStanding"), TEXT("0.055 0.025"),
	TEXT("Multiplicador de velocidad -> amplitud (horizontal vertical) de pie. MW: 0.055 0.025."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBobAmplitudeDucked(
	TEXT("bg_weaponBobAmplitudeDucked"), TEXT("0.045 0.025"),
	TEXT("Igual, agachado. MW: 0.045 0.025."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBobAmplitudeProne(
	TEXT("bg_weaponBobAmplitudeProne"), TEXT("0.02 0.005"),
	TEXT("Igual, cuerpo a tierra. MW: 0.02 0.005."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBobAmplitudeSprinting(
	TEXT("bg_weaponBobAmplitudeSprinting"), TEXT("0.02 0.014"),
	TEXT("Igual, en sprint (la animación de sprint ya mueve el arma). MW: 0.02 0.014."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBobAmplitudeRoll(
	TEXT("bg_weaponBobAmplitudeRoll"), 1.5f,
	TEXT("Roll (grados) del bob del arma. MW: 1.5."), ECVF_Default);

static TAutoConsoleVariable<float> CVarBobLag(
	TEXT("bg_weaponmotion_bob_lag"), 0.25f,
	TEXT("Segundos que tarda el bob en seguir los cambios de velocidad/postura. MW: 0.25."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBobHorizontalCycleOffset(
	TEXT("bg_weaponmotion_bob_client_horizontal_cycle_offset"), -0.471239f,
	TEXT("Desfase (rad) del ciclo horizontal. MW: -0.471239."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBobVerticalCycleOffset(
	TEXT("bg_weaponmotion_bob_client_vertical_cycle_offset"), -0.471239f,
	TEXT("Desfase (rad) del ciclo vertical. MW: -0.471239."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBobForwardCycleOffset(
	TEXT("bg_weaponmotion_bob_forward_translation_cycle_offset"), 2.38f,
	TEXT("Desfase (rad) de la translación adelante/atrás. MW: 2.38."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBobProneADSRateScale(
	TEXT("bg_weaponmotion_bob_prone_ads_bob_rate_scale"), 0.69f,
	TEXT("Escala del ritmo del bob en prone + ADS. MW: 0.69."), ECVF_Default);

// ---------------- Bob sobre el jog del arma y head bob (2026-12-08) ----------------
static TAutoConsoleVariable<float> CVarVMJogBobScale(TEXT("cg_vmJogBobScale"), 0.4f,
	TEXT("Cadera: parte del bob procedural que queda mientras suena el jog_loop del arma (el clip ya trae su balanceo). 1 = todo (antes)."), ECVF_Default);
// ---------------- Ritmo del jog de cadera (mp5-movement.mp4, 2026-12-10) ----------------
// En el video el vaivén lateral del arma tarda 0,72-0,75 s por ciclo (dos pasos) en todos los tramos, con la vertical al
// doble de frecuencia; el jog_loop de IW a velocidad nativa da 0,60 s (pisadas izquierdas en 3, 21, 39 y 56 a 30 fps).
static TAutoConsoleVariable<float> CVarVMJogLoopRate(TEXT("cg_vmJogLoopRate"), 0.8f,
	TEXT("Cadera: velocidad de reproducción del jog_loop del arma (1 = la del clip, 0,6 s por ciclo; 0,8 = 0,75 s como en MW19). Solo con el bucle a la vista, sin acciones."), ECVF_Default);
// Lo mismo en el sprint_loop: el recorrido del aro de la MP5 en 2026-12-26 21-04-33.mp4 (44,8 a 46,7 s) calza con el del clip a 0,93 de
// su velocidad (error 28 px; a 1,00, 46 px). En los dos casos es la velocidad del jugador sobre ~6,1 m/s.
static TAutoConsoleVariable<float> CVarVMSprintLoopRate(TEXT("cg_vmSprintLoopRate"), 0.93f,
	TEXT("Cadera: velocidad de reproducción del sprint_loop del arma, en armas con bHipJogArc (1 = la del clip; 0,93 = como la MP5 de MW19)."), ECVF_Default);
// Forma del arco en cadera (mp5-movement.mp4): la vertical del arma va al doble de frecuencia que el vaivén lateral y forma una
// "U" (baja al cruzar el centro, sube cerca de los extremos), sin componente vertical de 1×. El jog_loop de IW trae una vertical de
// 1× (un lado sube, el otro baja) y su 2× en otra fase: el bob procedural la corrige. La fase del bob la fija la sincronía con las
// pisadas del clip (cg_vmBobSync), así que la vertical se rota con su propio desfase y no con el cycle_offset.
static TAutoConsoleVariable<float> CVarVMBobVertPhase(TEXT("cg_vmBobVertPhase"), -1.53f,
	TEXT("Cadera: desfase extra (rad) de la vertical del bob (2×) respecto de las pisadas del clip."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVMBobHipScaleX(TEXT("cg_vmBobHipScaleX"), 1.53f,
	TEXT("Cadera: multiplicador de la amplitud horizontal del bob (en ADS no cambia)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVMBobHipScaleY(TEXT("cg_vmBobHipScaleY"), 2.35f,
	TEXT("Cadera: multiplicador de la amplitud vertical (2×) del bob (en ADS no cambia)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVMBobVert1x(TEXT("cg_vmBobVert1x"), 0.52f,
	TEXT("Cadera: vertical de 1× (una subida por ciclo de dos pasos), como fracción de la amplitud horizontal del bob. Cancela la del jog_loop."), ECVF_Default);
static TAutoConsoleVariable<float> CVarVMBobVert1xPhase(TEXT("cg_vmBobVert1xPhase"), -1.21f,
	TEXT("Cadera: fase (rad) de la vertical de 1× del bob."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarVMBobSync(TEXT("cg_vmBobSync"), 1,
	TEXT("1 = la fase del bob procedural sigue los pasos del bucle de locomoción del arma (la bajada cae en la pisada del clip). 0 = por distancia recorrida (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobScale(TEXT("cg_headBobScale"), 1.f,
	TEXT("Head bob de cámara sincronizado con los pasos del jog / sprint del arma. 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobZ(TEXT("cg_headBobZ"), 0.3f, TEXT("Head bob: bajada de la cámara en cada pisada (cm, a velocidad de caminar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobSide(TEXT("cg_headBobSide"), 0.12f, TEXT("Head bob: vaivén lateral (cm, un lado por paso)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobPitch(TEXT("cg_headBobPitch"), 0.1f, TEXT("Head bob: cabeceo hacia abajo en la pisada (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobRoll(TEXT("cg_headBobRoll"), 0.15f, TEXT("Head bob: roll hacia el pie que pisa (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobSprintScale(TEXT("cg_headBobSprintScale"), 1.4f, TEXT("Head bob en sprint respecto del jog."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHeadBobADSScale(TEXT("cg_headBobADSScale"), 0.3f, TEXT("Head bob en ADS respecto de la cadera."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHeadBobLog(TEXT("cg_headBobLog"), 0, TEXT("1 = [HEADBOB] por cuadro: fase del paso, pasos por ciclo del clip, desfase medido y desplazamiento."), ECVF_Default);

#define MW19_BOB_RATE_CVARS(Name, RateDefault, MappedDefault) \
	static TAutoConsoleVariable<float> CVarBobRateMin_##Name( \
		TEXT("bg_weaponmotion_bob_rate_min_" #Name), RateDefault, \
		TEXT("Ritmo mínimo del bob (pulgadas/s equivalentes). MW: " #RateDefault "."), ECVF_Default); \
	static TAutoConsoleVariable<float> CVarBobRateMinMapped_##Name( \
		TEXT("bg_weaponmotion_bob_rate_min_" #Name "_mapped_speed"), MappedDefault, \
		TEXT("Velocidad (pulgadas/s) desde la que se aplica el ritmo mínimo. MW: " #MappedDefault "."), ECVF_Default);

MW19_BOB_RATE_CVARS(stand, 29.f, 20.f)
MW19_BOB_RATE_CVARS(stand_ads, 21.f, 10.f)
MW19_BOB_RATE_CVARS(crouch, 29.f, 10.f)
MW19_BOB_RATE_CVARS(crouch_ads, 22.f, 10.f)
MW19_BOB_RATE_CVARS(prone, 10.f, 2.f)
MW19_BOB_RATE_CVARS(prone_ads, 9.f, 2.f)
#undef MW19_BOB_RATE_CVARS

namespace
{
	// "0.055 0.025" -> (0.055, 0.025). Con un solo número se usa para los dos ejes.
	FVector2D ParseVec2(const FString& S)
	{
		TArray<FString> Parts;
		S.ParseIntoArrayWS(Parts);
		const float X = Parts.Num() > 0 ? FCString::Atof(*Parts[0]) : 0.f;
		const float Y = Parts.Num() > 1 ? FCString::Atof(*Parts[1]) : X;
		return FVector2D(X, Y);
	}

	constexpr float CmPerInch = 2.54f;

	// "1 2 3" -> (1, 2, 3); faltantes = 0.
	FVector ParseVec3(const FString& S)
	{
		TArray<FString> Parts;
		S.Replace(TEXT("_"), TEXT(" ")).Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(Parts);
		return FVector(Parts.Num() > 0 ? FCString::Atof(*Parts[0]) : 0.f, Parts.Num() > 1 ? FCString::Atof(*Parts[1]) : 0.f, Parts.Num() > 2 ? FCString::Atof(*Parts[2]) : 0.f);
	}
}

// ---------------- Pulido del recoil (2026-12-08). Ninguno toca FWeaponFeelStats ni la trepada de la mira. ----------------
// Desfase de recuperación por eje: el pitch queda en su frecuencia; yaw y roll vuelven más lento y el golpe axial al hombro
// asienta más rápido, así los tres ejes no se mueven en bloque.
static TAutoConsoleVariable<int32> CVarRecoilAxisPhase(TEXT("cg_recoilAxisPhase"), 1,
	TEXT("1 = desfase de recuperación entre ejes (yaw/roll más lentos, golpe al hombro más rápido; pitch igual). 0 = todos en bloque (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilAxisLateral(TEXT("cg_recoilAxisLateral"), 0.85f,
	TEXT("Desfase por eje: escala de frecuencia de yaw y roll (0,85 = vuelven ~18 % más lento). Los impulsos se escalan igual: mismo pico."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilAxisShoulder(TEXT("cg_recoilAxisShoulder"), 1.25f,
	TEXT("Desfase por eje: escala de frecuencia del golpe axial al hombro (ShoulderKick); > 1 = asienta antes. Mismo pico."), ECVF_Default);
// Golpe del cerrojo contra el tope trasero: réplica chica del golpe del tiro, un rato después, solo en automático.
static TAutoConsoleVariable<float> CVarBoltCycleKick(TEXT("cg_boltCycleKick"), 0.11f,
	TEXT("Réplica del cerrojo por tiro automático: fracción de la amplitud del golpe del tiro (viewmodel y pitch/roll de cámara). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBoltCycleDelayMs(TEXT("cg_boltCycleDelayMs"), 47.f,
	TEXT("Réplica del cerrojo: ms después del disparo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBoltCycleAttackMs(TEXT("cg_boltCycleAttackMs"), 10.f,
	TEXT("Réplica del cerrojo: ms en que entra el impulso (curva S)."), ECVF_Default);

// ---------------- Movimiento en cadera (2026-12-09): global, sin tocar FWeaponFeelStats ni la recuperación de la mira. ----------------
// Strafe: el roll de PlayMoveRoll se agranda en cadera y lo empuja una velocidad lateral filtrada (sin escalones al
// cambiar A/D); además el arma se queda atrás de costado (cm + yaw de muñeca) en un resorte subamortiguado: al cambiar de
// dirección cruza al otro lado con un vaivén, como la muñeca de MW19/MWII.
static TAutoConsoleVariable<int32> CVarStrafeMotion(TEXT("cg_strafeMotion"), 1,
	TEXT("1 = canteo e inercia lateral de strafe en cadera (pulido 2026-12-09). 0 = como antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeRollHip(TEXT("cg_strafeRollHip"), 2.6f,
	TEXT("Strafe: multiplicador del roll de costado (PlayMoveRoll del arma) en cadera. En ADS vuelve a 1."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeVelTau(TEXT("cg_strafeVelTau"), 0.07f,
	TEXT("Strafe: constante de tiempo (s) del filtro de la velocidad lateral que empuja roll e inercia."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeLagCm(TEXT("cg_strafeLagCm"), 0.5f,
	TEXT("Strafe: cm que el arma se queda atrás yendo de costado a 300 cm/s (cadera)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeLagYaw(TEXT("cg_strafeLagYaw"), 1.0f,
	TEXT("Strafe: grados de yaw de muñeca yendo de costado a 300 cm/s (la boca se queda atrás; cadera)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeLagFreq(TEXT("cg_strafeLagFreq"), 3.2f,
	TEXT("Strafe: frecuencia (Hz) del resorte de la inercia lateral."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeLagDamping(TEXT("cg_strafeLagDamping"), 0.5f,
	TEXT("Strafe: amortiguación de la inercia lateral (< 1 = cruza al otro lado al cambiar de dirección)."), ECVF_Default);
// Video kastov-hip-spread-in-movmnt (2026-12-09, ronda 2): de costado el guion se corre ~15-20 px (960 px) y el arma rolea
// 4-6°; al frenar el roll se pasa al otro lado (~-2°) y vuelve. La animación de caminar de costado de keeper ya corre el
// arma ~40 px por sí sola, así que la inercia vuelve a valores chicos (antes 1,6 cm / 2,5°) y el roll va a su propio resorte.
static TAutoConsoleVariable<int32> CVarStrafeRollSpring(TEXT("cg_strafeRollSpring"), 1,
	TEXT("Strafe en cadera: 1 = el roll de costado va en su propio resorte (frecuencia de cg_strafeLagFreq, amortiguación cg_strafeRollDamping): al frenar se pasa al otro lado como en el video. 0 = en el resorte del juego del disparo (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarStrafeRollDamping(TEXT("cg_strafeRollDamping"), 0.15f,
	TEXT("Strafe en cadera: amortiguación del resorte del roll (0,15 = al frenar se pasa ~1° al otro lado, como el video; 0,35 casi no se pasaba por la rampa de frenado)."), ECVF_Default);
// Contra-sway de giro en cadera (2026-12-09): video keeper_video_25-11-13-33, 13-19 s. Girando a 200-300°/s el arma se
// corre ~20 px (a 960) al lado contrario y el guion ~1,5 veces más que la muñeca (gira desde la culata); vuelve en ~0,2 s.
static TAutoConsoleVariable<float> CVarTurnStockYaw(TEXT("cg_turnSwayYaw"), 0.7f,
	TEXT("Cadera: grados que la boca se queda atrás (pivote en la culata) por cada 100°/s de giro horizontal del mouse. 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnStockPitch(TEXT("cg_turnSwayPitch"), 0.5f,
	TEXT("Cadera: grados que la boca se queda atrás por cada 100°/s de giro vertical del mouse."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnSwayFreq(TEXT("cg_turnSwayFreq"), 2.6f,
	TEXT("Cadera: frecuencia (Hz) del resorte del contra-sway de giro desde la culata."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnSwayDamping(TEXT("cg_turnSwayDamping"), 0.5f,
	TEXT("Cadera: amortiguación del contra-sway de giro (< 1 = se pasa un poco al frenar el mouse)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnSwayMax(TEXT("cg_turnSwayMax"), 3.f,
	TEXT("Cadera: tope (grados) del contra-sway de giro desde la culata."), ECVF_Default);

// 8 direcciones (2026-12-09): adelante / atrás con cabeceo e inercia propios y caída al moverse, en el mismo resorte.
static TAutoConsoleVariable<float> CVarMoveFwdLagCm(TEXT("cg_moveFwdLagCm"), 0.7f,
	TEXT("Caminando adelante a 300 cm/s: cm que el arma se queda atrás (hacia la cámara). Cadera."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveBackLagCm(TEXT("cg_moveBackLagCm"), 0.5f,
	TEXT("Caminando atrás a 300 cm/s: cm que el arma se adelanta. Cadera."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveFwdPitch(TEXT("cg_moveFwdPitch"), -1.4f,
	TEXT("Caminando adelante a 300 cm/s: cabeceo del arma en grados desde la culata (negativo = boca abajo, empuja hacia adelante)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveBackPitch(TEXT("cg_moveBackPitch"), 1.8f,
	TEXT("Caminando atrás a 300 cm/s: cabeceo en grados (positivo = boca arriba, el peso se va atrás)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveDropCm(TEXT("cg_moveDropCm"), 0.4f,
	TEXT("Moviéndose a 300 cm/s en cualquier dirección: cm que baja el arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMoveSprintScale(TEXT("cg_moveSprintScale"), 0.35f,
	TEXT("Fracción de la inercia de movimiento (strafe + adelante/atrás + caída) que queda esprintando."), ECVF_Default);

// Baile en ráfaga desde la cadera: además del cabeceo y roll del arma, un yaw por tiro con pivote en la culata que tiende
// a alternar de lado, y el roll de la muñeca acompaña ese lado. Mismo resorte del juego (PlayFreq * cg_recoilAxisLateral).
static TAutoConsoleVariable<int32> CVarHipDance(TEXT("cg_hipDance"), 1,
	TEXT("1 = baile lateral del arma en ráfaga desde la cadera (yaw desde la culata + roll acoplado). 0 = como antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipDanceYaw(TEXT("cg_hipDanceYaw"), 0.85f,
	TEXT("Baile en cadera: grados de yaw de pico por tiro (pivote en la culata). En ADS se apaga."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipDanceAlternate(TEXT("cg_hipDanceAlternate"), 0.7f,
	TEXT("Baile en cadera: probabilidad de que el tiro siguiente vaya al lado contrario (0,5 = al azar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipDanceRollCouple(TEXT("cg_hipDanceRollCouple"), 0.75f,
	TEXT("Baile en cadera: probabilidad de que el roll del tiro vaya al mismo lado que el yaw (muñeca que acompaña)."), ECVF_Default);

namespace MW19WeaponMotion
{
	float GetViewKickScale() { return FMath::Max(CVarViewKickScale.GetValueOnGameThread(), 0.f); }

	FHipMotionTuning GetHipMotionTuning()
	{
		FHipMotionTuning T;
		if (CVarStrafeMotion.GetValueOnGameThread() != 0)
		{
			T.StrafeRollHip = FMath::Max(CVarStrafeRollHip.GetValueOnGameThread(), 0.f);
			T.StrafeVelTau = FMath::Max(CVarStrafeVelTau.GetValueOnGameThread(), 0.f);
			T.StrafeLagCm = CVarStrafeLagCm.GetValueOnGameThread();
			T.StrafeLagYawDeg = CVarStrafeLagYaw.GetValueOnGameThread();
			T.StrafeLagHz = FMath::Max(CVarStrafeLagFreq.GetValueOnGameThread(), 0.1f);
			T.StrafeLagDamping = FMath::Clamp(CVarStrafeLagDamping.GetValueOnGameThread(), 0.05f, 2.f);
			T.MoveFwdLagCm = CVarMoveFwdLagCm.GetValueOnGameThread();
			T.MoveBackLagCm = CVarMoveBackLagCm.GetValueOnGameThread();
			T.MoveFwdPitchDeg = CVarMoveFwdPitch.GetValueOnGameThread();
			T.MoveBackPitchDeg = CVarMoveBackPitch.GetValueOnGameThread();
			T.MoveDropCm = CVarMoveDropCm.GetValueOnGameThread();
			T.MoveSprintScale = FMath::Clamp(CVarMoveSprintScale.GetValueOnGameThread(), 0.f, 1.f);
			T.bStrafeRollSpring = CVarStrafeRollSpring.GetValueOnGameThread() != 0;
			T.StrafeRollDamping = FMath::Clamp(CVarStrafeRollDamping.GetValueOnGameThread(), 0.05f, 2.f);
		}
		{
			T.TurnStockYawPer100 = CVarTurnStockYaw.GetValueOnGameThread();
			T.TurnStockPitchPer100 = CVarTurnStockPitch.GetValueOnGameThread();
			T.TurnSwayHz = FMath::Max(CVarTurnSwayFreq.GetValueOnGameThread(), 0.1f);
			T.TurnSwayDamping = FMath::Clamp(CVarTurnSwayDamping.GetValueOnGameThread(), 0.05f, 2.f);
			T.TurnSwayMaxDeg = FMath::Max(CVarTurnSwayMax.GetValueOnGameThread(), 0.f);
		}
		if (CVarHipDance.GetValueOnGameThread() != 0)
		{
			T.DanceYawDeg = FMath::Max(CVarHipDanceYaw.GetValueOnGameThread(), 0.f);
			T.DanceAlternate = FMath::Clamp(CVarHipDanceAlternate.GetValueOnGameThread(), 0.f, 1.f);
			T.DanceRollCouple = FMath::Clamp(CVarHipDanceRollCouple.GetValueOnGameThread(), 0.f, 1.f);
		}
		return T;
	}

	float GetRecoilAxisLateralScale()
	{
		return CVarRecoilAxisPhase.GetValueOnGameThread() != 0 ? FMath::Clamp(CVarRecoilAxisLateral.GetValueOnGameThread(), 0.3f, 2.f) : 1.f;
	}
	float GetRecoilAxisShoulderScale()
	{
		return CVarRecoilAxisPhase.GetValueOnGameThread() != 0 ? FMath::Clamp(CVarRecoilAxisShoulder.GetValueOnGameThread(), 0.3f, 3.f) : 1.f;
	}
	float GetBoltCycleKick() { return FMath::Clamp(CVarBoltCycleKick.GetValueOnGameThread(), 0.f, 1.f); }
	float GetBoltCycleDelaySec() { return FMath::Max(CVarBoltCycleDelayMs.GetValueOnGameThread(), 0.f) / 1000.f; }
	float GetBoltCycleAttackSec() { return FMath::Max(CVarBoltCycleAttackMs.GetValueOnGameThread(), 1.f) / 1000.f; }

	float GetGunKickScale(bool bAnyThread)
	{
		return FMath::Max(bAnyThread ? CVarGunKickScale.GetValueOnAnyThread() : CVarGunKickScale.GetValueOnGameThread(), 0.f);
	}

	float GetRecoilResetCooldownSec() { return FMath::Max(CVarRecoilResetCooldown.GetValueOnGameThread(), 0.f) / 1000.f; }

	float GetSpringADSWeight() { return FMath::Max(CVarSpringADSWeight.GetValueOnGameThread(), 0.f); }
	float GetSwayScale() { return FMath::Max(CVarSwayScale.GetValueOnGameThread(), 0.f); }

	float ComputeIdleMotionTargetFactor(float MoveSpeedInchesPerSec, float TurnDegPerSec)
	{
		const float MoveSpeedMax = FMath::Max(CVarIdleMaxMoveSpeed.GetValueOnGameThread(), 0.01f);
		const float TurnSpeedMax = FMath::Max(CVarIdleMaxTurnSpeed.GetValueOnGameThread(), 0.01f);
		const float MoveFactor = FMath::Lerp(1.f, CVarIdleMaxMoveFactor.GetValueOnGameThread(),
			FMath::Clamp(MoveSpeedInchesPerSec / MoveSpeedMax, 0.f, 1.f));
		const float TurnFactor = FMath::Lerp(1.f, CVarIdleMaxTurnFactor.GetValueOnGameThread(),
			FMath::Clamp(FMath::Abs(TurnDegPerSec) / TurnSpeedMax, 0.f, 1.f));
		return FMath::Max(MoveFactor * TurnFactor, 0.f);
	}

	float GetIdleSmoothInSec() { return FMath::Max(CVarIdleSmoothIn.GetValueOnGameThread(), 0.f) / 1000.f; }
	float GetIdleSmoothOutSec() { return FMath::Max(CVarIdleSmoothOut.GetValueOnGameThread(), 0.f) / 1000.f; }

	FVector2D GetIdleSwayFrequencyScale()
	{
		return FVector2D(FMath::Max(CVarIdleSwayFreqX.GetValueOnGameThread(), 0.f), FMath::Max(CVarIdleSwayFreqY.GetValueOnGameThread(), 0.f));
	}
}

void AMW19Character::UpdateWeaponBob(float DeltaTime)
{
	if (!FirstPersonArmsMesh || DeltaTime <= 0.f)
	{
		return;
	}

	const UMW19MovementComponent* Move = GetMW19Movement();
	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;

	// ---- Objetivo de amplitud (pulgadas) y ritmo según velocidad y postura ----
	// Amplitud = velocidad (pulgadas/s) × multiplicador de la postura × base. Así el bob crece con la
	// velocidad sin curvas aparte; en sprint el multiplicador es chico porque la animación ya mueve el arma.
	FVector2D TargetAmplitude = FVector2D::ZeroVector;
	float TargetRate = 0.f;
	float ADSBobRateK = 1.f;

	// Ritmo y arco de cadera de mp5-movement.mp4: solo en armas con bHipJogArc (MP5). M4 y Kastov quedan como antes.
	const UWeaponReceiverDataAsset* ArcData = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	const bool bHipJogArcWeapon = ArcData && ArcData->bHipJogArc;

	// Ritmo del jog_loop en cadera (cg_vmJogLoopRate). GlobalAnimRateScale escala también el DeltaSeconds del AnimInstance,
	// así que solo se aplica sin acción en curso (recarga, disparo, inspección usan ese tiempo) y fuera de ADS.
	if (const UMW19WeaponAnimInstance* LoopAI = GetArmsAnimInstance())
	{
		// (CurrentAction queda en la última acción jugada aunque haya terminado: se mira si corre y su peso.)
		const bool bLoopState = LoopAI->LocomotionState == EMW19LocomotionAnimState::Jog || LoopAI->LocomotionState == EMW19LocomotionAnimState::Sprint;
		const bool bJogLoop = bLoopState && !LoopAI->IsActionRunningPublic() && LoopAI->GetActionWeightValue() < 0.05f
			&& ADSAlpha < 0.05f && Move && Move->IsMovingOnGround() && !Move->IsProne() && !bIsCrouched;
		FirstPersonArmsMesh->GlobalAnimRateScale = (bJogLoop && bHipJogArcWeapon)
			? FMath::Clamp((LoopAI->LocomotionState == EMW19LocomotionAnimState::Sprint ? CVarVMSprintLoopRate : CVarVMJogLoopRate).GetValueOnGameThread(), 0.1f, 2.f) : 1.f;
	}

	// Pasos del bucle de locomoción del arma (jog / sprint): u = 0 en cada pisada del clip.
	float StepU = 0.f, StepClipW = 0.f;
	bool bStepSprint = false;
	const bool bStepClip = GetStepPhase(StepU, bStepSprint, StepClipW);

	if (CVarWeaponBobEnable.GetValueOnGameThread() != 0 && Move && Move->IsMovingOnGround())
	{
		const float SpeedIps = Move->Velocity.Size2D() / CmPerInch;
		const bool bProne = Move->IsProne();
		const bool bCrouch = !bProne && bIsCrouched;
		const bool bSprint = !bProne && !bCrouch && Move->GetMovementState() == EMW19MovementState::Sprinting;
		const bool bADS = ADSAlpha >= 0.5f;

		const FVector2D Mult = ParseVec2(bProne ? CVarBobAmplitudeProne.GetValueOnGameThread()
			: bCrouch ? CVarBobAmplitudeDucked.GetValueOnGameThread()
			: bSprint ? CVarBobAmplitudeSprinting.GetValueOnGameThread()
			: CVarBobAmplitudeStanding.GetValueOnGameThread());

		const float ADSScale = FMath::Lerp(1.f,
			WeaponComponent ? WeaponComponent->GetWeaponSwayStats().GetADSBobScale() : 0.25f, ADSAlpha);

		TargetAmplitude = Mult * SpeedIps * CVarBobAmplitudeBase.GetValueOnGameThread()
			* CVarWeaponBobScale.GetValueOnGameThread() * ADSScale;
		// Por arma ("Caminar ADS"): amplitud y ritmo del bob en ADS, medidos en M4-Kastov-ADS-Sway-8dir.mp4 (2026-12-04): el
		// paso en ADS marca ~0,8 s de lado a lado y ~0,4 s arriba/abajo; con el ritmo de la velocidad de ADS keeper daba el doble.
		auto FeelOrCVarB = [](const TAutoConsoleVariable<float>& C, float Stat) { const float V = C.GetValueOnGameThread(); return V != 999.f ? V : Stat; };
		TargetAmplitude *= FMath::Lerp(1.f, FMath::Max(FeelOrCVarB(CVarADSBobAmp, CurrentFeel.ADSBobAmpScale), 0.f), ADSAlpha);
		// El jog_loop de IW ya balancea el arma en sus huesos: el bob procedural encima lo duplicaba (más liviano y fuera de paso).
		// En cadera queda cg_vmJogBobScale de él, en fase con el clip (abajo).
		const UMW19WeaponAnimInstance* ArmsAI = GetArmsAnimInstance();
		if (ArmsAI && ArmsAI->LocomotionState == EMW19LocomotionAnimState::Jog && !bProne && !bCrouch)
		{
			TargetAmplitude *= FMath::Lerp(1.f, FMath::Max(CVarVMJogBobScale.GetValueOnGameThread(), 0.f), 1.f - ADSAlpha);
		}
		ADSBobRateK = FMath::Lerp(1.f, FMath::Max(FeelOrCVarB(CVarADSBobRate, CurrentFeel.ADSBobRateScale), 0.1f), ADSAlpha);

		// Ritmo: la velocidad real, pero nunca por debajo de rate_min a partir de mapped_speed
		// (caminando muy lento el arma sigue marcando el paso). Por debajo de mapped_speed se apaga.
		float RateMin, Mapped;
		if (bProne)       { RateMin = (bADS ? CVarBobRateMin_prone_ads : CVarBobRateMin_prone).GetValueOnGameThread();
		                    Mapped = (bADS ? CVarBobRateMinMapped_prone_ads : CVarBobRateMinMapped_prone).GetValueOnGameThread(); }
		else if (bCrouch) { RateMin = (bADS ? CVarBobRateMin_crouch_ads : CVarBobRateMin_crouch).GetValueOnGameThread();
		                    Mapped = (bADS ? CVarBobRateMinMapped_crouch_ads : CVarBobRateMinMapped_crouch).GetValueOnGameThread(); }
		else              { RateMin = (bADS ? CVarBobRateMin_stand_ads : CVarBobRateMin_stand).GetValueOnGameThread();
		                    Mapped = (bADS ? CVarBobRateMinMapped_stand_ads : CVarBobRateMinMapped_stand).GetValueOnGameThread(); }

		Mapped = FMath::Max(Mapped, 0.01f);
		TargetRate = SpeedIps >= Mapped ? FMath::Max(SpeedIps, RateMin) : RateMin * (SpeedIps / Mapped);
		if (bProne && bADS)
		{
			TargetRate *= CVarBobProneADSRateScale.GetValueOnGameThread();
		}
		TargetRate *= ADSBobRateK;
	}

	// ---- Lag: amplitud y ritmo siguen al objetivo con una constante de tiempo (bob_lag) ----
	const float Lag = CVarBobLag.GetValueOnGameThread();
	const float LagAlpha = Lag > KINDA_SMALL_NUMBER ? 1.f - FMath::Exp(-DeltaTime / Lag) : 1.f;
	WeaponBobAmplitude = FMath::Lerp(WeaponBobAmplitude, TargetAmplitude, LagAlpha);
	WeaponBobRate = FMath::Lerp(WeaponBobRate, TargetRate, LagAlpha);

	const float CycleLength = FMath::Max(CVarWeaponBobCycleLength.GetValueOnGameThread(), 1.f);
	WeaponBobPhase = FMath::Fmod(WeaponBobPhase + DeltaTime * 2.f * PI * WeaponBobRate / CycleLength, 2.f * PI);
	const float VOff = CVarBobVerticalCycleOffset.GetValueOnGameThread();
	if (bStepClip && CVarVMBobSync.GetValueOnGameThread() != 0)
	{
		// VWave = sin(2 fase + VOff) llega a -1 (arma abajo) en la pisada del clip; se corrige de a poco, sin saltos.
		const float Target = StepU * 0.5f - (0.5f * PI + VOff) * 0.5f;
		const float Err = FMath::FindDeltaAngleRadians(WeaponBobPhase, Target);
		WeaponBobPhase = FMath::Fmod(WeaponBobPhase + Err * FMath::Min(1.f, DeltaTime * 6.f) + 2.f * PI, 2.f * PI);
	}

	// ---- Head bob de cámara: mínimo, en las pisadas del jog / sprint del arma ----
	{
		const float U = bStepClip ? StepU : 2.f * WeaponBobPhase + VOff + 0.5f * PI; // sin bucle: los pasos del bob procedural
		const bool bOnFoot = Move && Move->IsMovingOnGround() && !Move->IsProne() && !Move->IsSliding() && !IsMantling();
		float Target = bOnFoot ? FMath::Clamp(Move->Velocity.Size2D() / 460.f, 0.f, 1.3f) : 0.f;
		if (Move && Move->GetMovementState() == EMW19MovementState::Sprinting) Target *= CVarHeadBobSprintScale.GetValueOnGameThread();
		if (bIsCrouched) Target *= 0.6f;
		Target *= FMath::Lerp(1.f, CVarHeadBobADSScale.GetValueOnGameThread(), ADSAlpha);
		HeadBobAmp = FMath::Lerp(HeadBobAmp, Target, 1.f - FMath::Exp(-DeltaTime / 0.15f));
		const float K = HeadBobAmp * FMath::Max(CVarHeadBobScale.GetValueOnGameThread(), 0.f);
		const float Vert = -FMath::Cos(U);          // -1 en la pisada
		const float Side = FMath::Sin(U * 0.5f);    // un lado por paso
		const FVector Loc(0.f, Side * CVarHeadBobSide.GetValueOnGameThread() * K, Vert * CVarHeadBobZ.GetValueOnGameThread() * K);
		const FRotator Rot(Vert * CVarHeadBobPitch.GetValueOnGameThread() * K, 0.f, Side * CVarHeadBobRoll.GetValueOnGameThread() * K);
		if (FirstPersonCamera)
		{
			FirstPersonCamera->SetHeadBob(Loc, Rot);
		}
		if (CVarHeadBobLog.GetValueOnGameThread() != 0 && IsLocalHuman())
		{
			UE_LOG(LogKeeper, Display, TEXT("[HEADBOB] pasos %d (peso %.2f sprint %d) n %d período %.3f manos %.2f u %.2f amp %.2f z %.2f lado %.2f bob arma %.2f,%.2f fase %.2f"),
				bStepClip ? 1 : 0, StepClipW, bStepSprint ? 1 : 0, StepCount, StepPeriod, StepZFilt, FMath::Fmod(U + 20.f * PI, 4.f * PI), HeadBobAmp, Loc.Z, Loc.Y,
				WeaponBobAmplitude.X, WeaponBobAmplitude.Y, WeaponBobPhase);
		}
	}

	// ---- Salto / caída: el arma reacciona a la velocidad vertical, suavizada con z_vel_time_jump/fall ----
	// Al subir el arma queda abajo (inercia) y al caer queda arriba. Se apaga solo al volver al piso.
	const float RawZVelMs = (Move && Move->IsFalling()) ? Move->Velocity.Z / 100.f : 0.f;
	const float ZTimeSec = FMath::Max((RawZVelMs >= SmoothedWeaponZVel
		? CVarZVelTimeJump.GetValueOnGameThread() : CVarZVelTimeFall.GetValueOnGameThread()) / 1000.f, 0.f);
	SmoothedWeaponZVel = ZTimeSec > KINDA_SMALL_NUMBER
		? FMath::Lerp(SmoothedWeaponZVel, RawZVelMs, 1.f - FMath::Exp(-DeltaTime / ZTimeSec))
		: RawZVelMs;

	FVector OffsetCm = FVector::ZeroVector;
	float RollDeg = 0.f;
	float PitchDeg = 0.f;
	float YawDeg = 0.f;

	const float ZOffsetMax = FMath::Max(CVarZVelOffsetMax.GetValueOnGameThread(), 0.f);
	const float ZPerMs = CVarZVelOffset.GetValueOnGameThread();
	{
		// El desfase objetivo pasa por un resorte amortiguado: al aterrizar el arma no se frena en
		// seco, cae un poco por la inercia y vuelve (rebote natural en vez de corte).
		const bool bFallingNow = Move && Move->IsFalling();
		const float MaxUpCv = CVarZVelOffsetMaxUp.GetValueOnGameThread();
		const float ZOffsetMaxUp = MaxUpCv >= 0.f ? MaxUpCv : ZOffsetMax;
		const bool bInertial = CVarZInertial.GetValueOnGameThread() != 0;
		// Modo inercial (MW19, video 2026-11-27 00-07-40, 46,9-48,2 s): el arma reacciona a la ACELERACIÓN del cuerpo.
		// Al despegar el empujón la deja abajo (pico a los 0,1 s), en el aire flota arriba fijo (sin peso, todo el vuelo)
		// y al aterrizar el golpe la baja y vuelve a cero. El modo de velocidad dejaba el arma abajo casi toda la subida.
		const float ZTarget = bInertial
			? (bFallingNow ? CVarZAirUp.GetValueOnGameThread() : 0.f)
			: (ZPerMs > 0.f ? FMath::Clamp(-SmoothedWeaponZVel * ZPerMs, -ZOffsetMax, ZOffsetMaxUp) : 0.f);
		if (bInertial && bFallingNow && !bWasFallingForMotion && Move->Velocity.Z > 100.f)
		{
			WeaponZSpringVel -= Move->Velocity.Z / 100.f * CVarJumpImpulse.GetValueOnGameThread();
		}
		if (bWasFallingForMotion && !bFallingNow)
		{
			// Impacto al tocar el piso, proporcional a la velocidad de caída (m/s).
			const float ImpactMs = FMath::Max(-LastFallZVelMs, 0.f);
			WeaponZSpringVel -= ImpactMs * CVarLandImpulse.GetValueOnGameThread();
		}
		bWasFallingForMotion = bFallingNow;
		LastFallZVelMs = bFallingNow ? Move->Velocity.Z / 100.f : 0.f;

		const float Freq = FMath::Max(CVarZSpringFreq.GetValueOnGameThread(), 0.1f) * 2.f * PI;
		const float Damp = FMath::Max(CVarZSpringDamping.GetValueOnGameThread(), 0.f);
		// Integración semi-implícita por sub-pasos (estable a cualquier framerate).
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / 0.008f), 1, 8);
		const float H = DeltaTime / Steps;
		for (int32 i = 0; i < Steps; ++i)
		{
			const float Accel = Freq * Freq * (ZTarget - WeaponZSpringPos) - 2.f * Damp * Freq * WeaponZSpringVel;
			WeaponZSpringVel += Accel * H;
			WeaponZSpringPos += WeaponZSpringVel * H;
		}
		WeaponZSpringPos = FMath::Clamp(WeaponZSpringPos, -ZOffsetMax * 1.5f, ZOffsetMax * 1.5f);

		if (!FMath::IsNearlyZero(WeaponZSpringPos, 0.001f) && (ZPerMs > 0.f || bInertial))
		{
			// En ADS la subida (cajón hacia la línea de mira) queda mucho más chica que la bajada (que no tapa nada).
			const float ZAdsK = WeaponZSpringPos > 0.f ? CVarZAdsUpScale.GetValueOnGameThread() : CVarZAdsScale.GetValueOnGameThread();
			const float ZAdsW = bInertial ? FMath::Lerp(1.f, ZAdsK, ADSAlpha) : 1.f;
			OffsetCm.Z += WeaponZSpringPos * ZAdsW;
			PitchDeg += WeaponZSpringPos * ZAdsW * (bInertial ? CVarZPitchPerCm.GetValueOnGameThread() : CVarZVelPitch.GetValueOnGameThread() / ZPerMs);
		}
	}

	// ---- Stride: velocidad local (adelante/costado) con tope max_speed, mezclada hip/ADS ----
	{
		FVector2D LocalVelIps = FVector2D::ZeroVector;
		if (Move && Move->IsMovingOnGround())
		{
			const FRotator YawRot(0.f, GetControlRotation().Yaw, 0.f);
			const FVector Vel = Move->Velocity / CmPerInch;
			LocalVelIps = FVector2D(FVector::DotProduct(Vel, YawRot.Vector()),
				FVector::DotProduct(Vel, FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y)));
		}
		const float MaxSpeed = FMath::Max(FMath::Lerp(CVarStride_max_speed_hip.GetValueOnGameThread(),
			CVarStride_max_speed_ads.GetValueOnGameThread(), ADSAlpha), 0.f);
		FVector2D Clamped(FMath::Clamp(LocalVelIps.X, -MaxSpeed, MaxSpeed), FMath::Clamp(LocalVelIps.Y, -MaxSpeed, MaxSpeed));

		// Quieto: el mismo desfase que da el stride al caminar (en la dirección cg_weaponStrideIdleDir),
		// fijo, al cg_weaponStrideIdleFraction (10%) del máximo. Se desvanece a medida que el movimiento
		// real toma el control, y el track rate de abajo suaviza la entrada/salida.
		const float IdleFraction = FMath::Max(CVarStrideIdleFraction.GetValueOnGameThread(), 0.f);
		if (IdleFraction > 0.f && MaxSpeed > 0.f)
		{
			const float IdleWeight = 1.f - FMath::Clamp(Clamped.Size() / MaxSpeed, 0.f, 1.f);
			const FVector2D IdleDir = ParseVec2(CVarStrideIdleDir.GetValueOnGameThread()).GetSafeNormal();
			Clamped += IdleDir * MaxSpeed * IdleFraction * IdleWeight;
		}

		// Randomness: ruido suave (Perlin) que varía la intensidad de cada eje y agrega un desvío lateral,
		// así el desfase no es idéntico paso a paso. Es continuo, sin saltos.
		const float Randomness = FMath::Max(CVarStrideRandomness.GetValueOnGameThread(), 0.f);
		if (Randomness > 0.f && !Clamped.IsNearlyZero())
		{
			const float T = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f) * FMath::Max(CVarStrideRandomRate.GetValueOnGameThread(), 0.f);
			const float NX = FMath::PerlinNoise1D(T + 11.3f);
			const float NY = FMath::PerlinNoise1D(T * 1.13f + 47.9f);
			const float NW = FMath::PerlinNoise1D(T * 0.87f + 83.1f);
			Clamped = FVector2D(Clamped.X * (1.f + Randomness * NX), Clamped.Y * (1.f + Randomness * NY))
				+ FVector2D(0.f, NW * Randomness * 0.5f * Clamped.Size());
		}

		WeaponStrideVelocity = FMath::Vector2DInterpTo(WeaponStrideVelocity, Clamped, DeltaTime, CVarStrideTrackRate.GetValueOnGameThread());

		WeaponStrideSprintW = FMath::FInterpTo(WeaponStrideSprintW, Move && Move->GetMovementState() == EMW19MovementState::Sprinting ? 1.f : 0.f, DeltaTime, CVarStrideTrackRate.GetValueOnGameThread());

		// Caminando hacia atrás el stride usa su propia escala (cg_weaponStrideBackwardScale), mezclada
		// según cuánto del movimiento es hacia atrás.
		const float StrideSize = WeaponStrideVelocity.Size();
		const float Backwardness = StrideSize > KINDA_SMALL_NUMBER ? FMath::Clamp(-WeaponStrideVelocity.X / StrideSize, 0.f, 1.f) : 0.f;
		const float BaseScale = CVarStrideScale.GetValueOnGameThread();
		// En ADS el stride corre la mira del centro; el usuario lo quiere más quieto: cg_weaponStrideADSScale.
		// Agachado desde la cadera el stride es mucho menor (MW19, jump-crouch-prone-to-implement.mp4 47-61 s: de costado
		// el arma se corre ~7 px a 1080p contra ~45 de keeper). Solo agachado y fuera de ADS; parado no cambia.
		const float CrouchHipW = (bIsCrouched && Move && !Move->IsProne() && Move->GetMovementState() != EMW19MovementState::Sliding) ? (1.f - ADSAlpha) : 0.f;
		const float Scale = FMath::Lerp(BaseScale, CVarStrideBackwardScale.GetValueOnGameThread(), Backwardness)
			* FMath::Lerp(1.f, CVarStrideADSScale.GetValueOnGameThread(), ADSAlpha)
			* FMath::Lerp(1.f, CVarCrouchStrideScale.GetValueOnGameThread(), CrouchHipW)
			* FMath::Lerp(1.f, FMath::Clamp(CVarStrideSprint.GetValueOnGameThread(), 0.f, 1.f), WeaponStrideSprintW);
		auto Mix = [ADSAlpha](const TAutoConsoleVariable<float>& Hip, const TAutoConsoleVariable<float>& ADS, float ADSScale = 1.f)
		{
			return FMath::Lerp(Hip.GetValueOnGameThread(), ADS.GetValueOnGameThread() * ADSScale, ADSAlpha);
		};
		// Por arma (FWeaponFeelStats, "Caminar ADS"): escalas del costado y de adelante/atrás en ADS.
		auto FeelOrCVar = [](const TAutoConsoleVariable<float>& C, float Stat) { const float V = C.GetValueOnGameThread(); return V != 999.f ? V : Stat; };
		const float SideK = FeelOrCVar(CVarADSStrideSide, CurrentFeel.ADSStrideSideScale);
		const float FwdK = FeelOrCVar(CVarADSStrideForward, CurrentFeel.ADSStrideForwardScale);
		const float Speed = WeaponStrideVelocity.Size();
		// Arma: translación (pulgadas) en el espacio de la cámara.
		OffsetCm += FVector(
			WeaponStrideVelocity.X * Mix(CVarStride_gun_offset_hip_forward, CVarStride_gun_offset_ads_forward, FwdK),
			WeaponStrideVelocity.Y * Mix(CVarStride_gun_offset_hip_side, CVarStride_gun_offset_ads_side, SideK),
			Speed * Mix(CVarStride_gun_offset_hip_up, CVarStride_gun_offset_ads_up)) * CmPerInch * Scale;
		// Vista: el arma gira un poco (grados), así la mira se desplaza al caminar (más en ADS, como en MW).
		PitchDeg += WeaponStrideVelocity.X * Mix(CVarStride_view_offset_hip_forward, CVarStride_view_offset_ads_forward, FwdK) * Scale * -1.f
			+ Speed * Mix(CVarStride_view_offset_hip_up, CVarStride_view_offset_ads_up) * Scale;
		YawDeg += WeaponStrideVelocity.Y * Mix(CVarStride_view_offset_hip_side, CVarStride_view_offset_ads_side, SideK) * Scale * -1.f;
		// En ADS la mira sube un poco al caminar en cualquier dirección (MW19: M4 ~2,5 px, Kastov ~1,3 px a 1080p).
		PitchDeg += FMath::Clamp(Speed / FMath::Max(MaxSpeed, 1.f), 0.f, 1.f) * FeelOrCVar(CVarADSStrideUp, CurrentFeel.ADSStrideUpDeg) * ADSAlpha;
		// Caminando agachado desde la cadera el arma sube y se corre a la izquierda en cualquier dirección (MW19: ~-13, -18 px).
		{
			const float MoveFrac = FMath::Clamp(Speed / FMath::Max(MaxSpeed, 1.f), 0.f, 1.f);
			PitchDeg += MoveFrac * CrouchHipW * CVarCrouchMovePitch.GetValueOnGameThread();
			YawDeg += MoveFrac * CrouchHipW * CVarCrouchMoveYaw.GetValueOnGameThread();
		}

		// ---- Stride de giro: al girar la cámara el arma se desfasa como si caminaras hacia ese lado ----
		// Giro horizontal = strafe (mismo offset lateral del stride); giro vertical = mismo coeficiente
		// pero hacia arriba/abajo. La velocidad de giro se normaliza con idle_max_turn_speed (45 °/s) y
		// se lleva a cg_weaponStrideTurnFactor del máximo del stride. Con el track rate tiene lag y vuelve solo.
		{
			const float TurnFactor = FMath::Max(CVarStrideTurnFactor.GetValueOnGameThread(), 0.f);
			const float TurnSpeedMax = FMath::Max(CVarIdleMaxTurnSpeed.GetValueOnGameThread(), 0.01f);
			const FVector2D TurnTarget = FVector2D(
				FMath::Clamp(LastTurnRateDegPerSec.X / TurnSpeedMax, -1.f, 1.f),
				FMath::Clamp(LastTurnRateDegPerSec.Y / TurnSpeedMax, -1.f, 1.f)) * MaxSpeed * TurnFactor;
			WeaponTurnStride = FMath::Vector2DInterpTo(WeaponTurnStride, TurnTarget, DeltaTime, CVarStrideTrackRate.GetValueOnGameThread());

			const float GunSide = Mix(CVarStride_gun_offset_hip_side, CVarStride_gun_offset_ads_side);
			const float ViewSide = Mix(CVarStride_view_offset_hip_side, CVarStride_view_offset_ads_side);
			OffsetCm.Y += WeaponTurnStride.X * GunSide * CmPerInch * BaseScale;
			OffsetCm.Z += WeaponTurnStride.Y * GunSide * CmPerInch * BaseScale;
			YawDeg += WeaponTurnStride.X * ViewSide * BaseScale * -1.f;
			PitchDeg += WeaponTurnStride.Y * ViewSide * BaseScale * -1.f;
		}

		if (CVarWeaponMotionDebug.GetValueOnGameThread() != 0)
		{
			const FString Msg = FString::Printf(TEXT("[MOTION] stride vel %.1f,%.1f ips | offset %.2f,%.2f,%.2f cm | pitch %.2f yaw %.2f | bob amp %.2f,%.2f in"),
				WeaponStrideVelocity.X, WeaponStrideVelocity.Y, OffsetCm.X, OffsetCm.Y, OffsetCm.Z, PitchDeg, YawDeg,
				WeaponBobAmplitude.X, WeaponBobAmplitude.Y);
			if (GEngine) { GEngine->AddOnScreenDebugMessage(9200, 0.f, FColor::Cyan, Msg); }
			if (CVarWeaponMotionDebug.GetValueOnGameThread() > 1) { UE_LOG(LogTemp, Display, TEXT("%s"), *Msg); }
		}
	}

	if (!WeaponBobAmplitude.IsNearlyZero(0.001f))
	{
	// ---- Forma del ciclo: horizontal a 1×, vertical y adelante/atrás a 2× (un "8" por par de pasos) ----
	const float HWave = FMath::Sin(WeaponBobPhase + CVarBobHorizontalCycleOffset.GetValueOnGameThread());
	// La forma del arco (fase extra de la vertical y vertical de 1×) solo en cadera: en ADS queda el bob de siempre.
	const float HipShapeW = bHipJogArcWeapon ? (FirstPersonCamera ? 1.f - FirstPersonCamera->GetADSAlpha() : 1.f) : 0.f;
	const float VWave = FMath::Sin(2.f * WeaponBobPhase + CVarBobVerticalCycleOffset.GetValueOnGameThread() + CVarVMBobVertPhase.GetValueOnGameThread() * HipShapeW);
	const float FWave = FMath::Sin(2.f * WeaponBobPhase + CVarBobForwardCycleOffset.GetValueOnGameThread());
	const float V1Wave = FMath::Sin(WeaponBobPhase + CVarVMBobVert1xPhase.GetValueOnGameThread()) * CVarVMBobVert1x.GetValueOnGameThread() * HipShapeW;
	const float HipKX = FMath::Lerp(1.f, CVarVMBobHipScaleX.GetValueOnGameThread(), HipShapeW);
	const float HipKY = FMath::Lerp(1.f, CVarVMBobHipScaleY.GetValueOnGameThread(), HipShapeW);

	// Espacio del padre de los brazos (la cámara): X adelante, Y derecha, Z arriba.
	OffsetCm += FVector(
		FWave * WeaponBobAmplitude.Y * CVarWeaponBobForwardScale.GetValueOnGameThread(),
		HWave * WeaponBobAmplitude.X * HipKX,
		VWave * WeaponBobAmplitude.Y * HipKY + V1Wave * WeaponBobAmplitude.X) * CmPerInch;

	// Roll de hasta bg_weaponBobAmplitudeRoll grados, que llega al máximo con 1" de amplitud horizontal.
	RollDeg = HWave * CVarBobAmplitudeRoll.GetValueOnGameThread() * FMath::Min(WeaponBobAmplitude.X, 1.f);
	}

	// ---- Offsets de pose (calibrados contra keeper_video) ----
	// Cadera: corrimiento fijo del arma que se apaga en ADS. Caminando: inclinación extra (en MW el
	// arma se recuesta un poco hacia la izquierda al moverse), proporcional a la velocidad del stride.
	{
		const float HipW = 1.f - FMath::SmoothStep(0.f, 1.f, ADSAlpha);
		const FVector HipLoc = ParseVec3(CVarViewmodelHipOffset.GetValueOnGameThread());
		const FVector HipRot = ParseVec3(CVarViewmodelHipRot.GetValueOnGameThread());
		OffsetCm += HipLoc * HipW;
		PitchDeg += HipRot.X * HipW;
		YawDeg += HipRot.Y * HipW;
		RollDeg += HipRot.Z * HipW;

		// ADS: rotación fina para alinear el alza con el guión (la alineación de ADS centra el foco del
		// arma después, así que esto solo corrige el ángulo entre las dos miras).
		const FVector ADSRot = ParseVec3(CVarViewmodelADSRot.GetValueOnGameThread()) * (1.f - HipW);
		PitchDeg += ADSRot.X;
		YawDeg += ADSRot.Y;
		RollDeg += ADSRot.Z;

		// Sway idle de cadera (ruido tipo humano). Se desvanece al caminar.
		{
			const float MoveMaxIdle = FMath::Max(CVarStride_max_speed_hip.GetValueOnGameThread(), 1.f);
			const float Still = 1.f - FMath::Clamp(WeaponStrideVelocity.Size() / (MoveMaxIdle * 0.5f), 0.f, 1.f);
			const float A = FMath::Max(CVarHipIdleSway.GetValueOnGameThread(), 0.f) * CVarHipIdleSwayDeg.GetValueOnGameThread() * HipW * Still;
			if (A > 0.f)
			{
				const float T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
				// Deriva lenta (manos), periodo ~3-6 s, no periódica.
				const float DriftX = FMath::PerlinNoise1D(T * 0.21f + 3.7f) * 0.8f + FMath::PerlinNoise1D(T * 0.47f + 17.2f) * 0.35f;
				const float DriftY = FMath::PerlinNoise1D(T * 0.17f + 41.3f) * 0.6f + FMath::PerlinNoise1D(T * 0.39f + 7.9f) * 0.3f;
				// Respiración: ~4.2 s por ciclo con periodo y fuerza que varían un poco.
				const float BreathRate = 2.f * PI / (4.2f + 0.6f * FMath::PerlinNoise1D(T * 0.05f + 91.f));
				// La fase se integra cuadro a cuadro: con Sin(T * BreathRate) y un ritmo que varía, la frecuencia real crecía
				// con el tiempo de juego (a los 25 min respiraba ~5 veces por segundo: el "sway acelerado").
				HipBreathPhase = FMath::Fmod(HipBreathPhase + DeltaTime * BreathRate, 2.f * PI);
				const float Breath = FMath::Sin(HipBreathPhase) * (0.35f + 0.15f * FMath::PerlinNoise1D(T * 0.11f + 55.f));
				// Micro-temblor de las manos.
				const float TremX = FMath::PerlinNoise1D(T * 3.1f + 23.f) * 0.1f;
				const float TremY = FMath::PerlinNoise1D(T * 2.7f + 61.f) * 0.1f;
				YawDeg += A * (DriftX + TremX);
				PitchDeg += A * (DriftY + Breath + TremY);
				RollDeg += A * 0.5f * FMath::PerlinNoise1D(T * 0.23f + 12.5f);
			}
		}

		// Pose según el pitch de la cámara (0 a nivel, completa a ±90°).
		{
			const float ViewPitch = FRotator::NormalizeAxis(GetControlRotation().Pitch);
			const float StartFrac = ViewPitch > 0.f ? CVarViewmodelPitchUpStart.GetValueOnGameThread() : CVarViewmodelPitchDownStart.GetValueOnGameThread();
			const UMW19WeaponAnimInstance* PitchAI = GetArmsAnimInstance();
			const float W = FMath::SmoothStep(StartFrac, 1.f, FMath::Clamp(FMath::Abs(ViewPitch) / 90.f, 0.f, 1.f)) * HipW
				* (PitchAI ? 1.f - PitchAI->GetInspectPitchOff() : 1.f); // inspección: sin pose por pitch // arriba casi no cambia hasta ~30°; abajo arranca antes (a -30 ya se adelanta)
			const bool bUp = ViewPitch > 0.f;
			const FVector POff = ParseVec3((bUp ? CVarViewmodelPitchUpOffset : CVarViewmodelPitchDownOffset).GetValueOnGameThread());
			const FVector PRot = ParseVec3((bUp ? CVarViewmodelPitchUpRot : CVarViewmodelPitchDownRot).GetValueOnGameThread());
			OffsetCm += POff * W;
			PitchDeg += PRot.X * W;
			YawDeg += PRot.Y * W;
			RollDeg += PRot.Z * W;
		}

		const float MoveMax = FMath::Max(CVarStride_max_speed_hip.GetValueOnGameThread(), 1.f);
		const float MoveW = FMath::Clamp(WeaponStrideVelocity.Size() / MoveMax, 0.f, 1.f) * HipW;
		const FVector Lean = ParseVec3(CVarViewmodelWalkLean.GetValueOnGameThread());
		PitchDeg += Lean.X * MoveW;
		YawDeg += Lean.Y * MoveW;
		RollDeg += Lean.Z * MoveW;
	}

	if (OffsetCm.IsNearlyZero(0.001f) && FMath::IsNearlyZero(RollDeg) && FMath::IsNearlyZero(PitchDeg) && FMath::IsNearlyZero(YawDeg))
	{
		return;
	}

	FirstPersonArmsMesh->SetRelativeLocation(FirstPersonArmsMesh->GetRelativeLocation() + OffsetCm);
	FirstPersonArmsMesh->SetRelativeRotation(FQuat(FRotator(PitchDeg, YawDeg, RollDeg)) * FirstPersonArmsMesh->GetRelativeRotation().Quaternion());
}

bool AMW19Character::GetStepPhase(float& OutU, bool& bOutSprint, float& OutTrackWeight)
{
	OutU = 0.f;
	const UMW19MovementComponent* Move = GetMW19Movement();
	bOutSprint = Move && Move->GetMovementState() == EMW19MovementState::Sprinting;
	const UWorld* World = GetWorld();
	const float Dt = World ? World->GetDeltaSeconds() : 0.f;
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	const float ADSAlpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	static const FName WristL(TEXT("j_wrist_le")), WristR(TEXT("j_wrist_ri"));
	// Solo con el bucle de locomoción del arma a la vista: en el piso, moviéndose, en cadera y sin acciones (recarga, disparo...).
	const bool bGate = Dt > 0.f && AI && FirstPersonArmsMesh && Move && Move->IsMovingOnGround() && !Move->IsProne() && !Move->IsSliding()
		&& !IsMantling() && Move->Velocity.Size2D() > 100.f && ADSAlpha < 0.5f && AI->GetActionWeightValue() < 0.05f
		&& FirstPersonArmsMesh->GetBoneIndex(WristL) != INDEX_NONE && FirstPersonArmsMesh->GetBoneIndex(WristR) != INDEX_NONE;
	if (!bGate)
	{
		StepCount = 0;
		bStepFiltInit = false;
		StepTrackW = FMath::Max(StepTrackW - Dt / 0.2f, 0.f);
		OutTrackWeight = StepTrackW;
		return false;
	}
	const float Z = 0.5f * (FirstPersonArmsMesh->GetSocketTransform(WristL, RTS_Component).GetLocation().Z
		+ FirstPersonArmsMesh->GetSocketTransform(WristR, RTS_Component).GetLocation().Z);
	if (!bStepFiltInit)
	{
		StepZFilt = StepZPrev1 = StepZPrev2 = Z;
		StepMaxSinceMin = Z;
		bStepFiltInit = true;
	}
	StepZFilt = FMath::Lerp(StepZFilt, Z, 1.f - FMath::Exp(-Dt / 0.02f));
	// Mínimo local del cuadro anterior que bajó al menos 0,1 cm desde el último máximo = una pisada.
	if (StepZPrev1 < StepZPrev2 && StepZPrev1 <= StepZFilt && StepMaxSinceMin - StepZPrev1 > 0.1f)
	{
		const float TMin = Now - Dt - 0.02f; // el filtro atrasa ~20 ms
		const float Interval = TMin - StepLastMinTime;
		if (Interval > 0.18f && Interval < 1.f)
		{
			StepPeriod = StepCount >= 2 ? FMath::Lerp(StepPeriod, Interval, 0.4f) : Interval;
		}
		StepLastMinTime = TMin;
		StepMaxSinceMin = StepZPrev1;
		++StepCount;
	}
	StepMaxSinceMin = FMath::Max(StepMaxSinceMin, StepZFilt);
	StepZPrev2 = StepZPrev1;
	StepZPrev1 = StepZFilt;

	const float Frac = (Now - StepLastMinTime) / FMath::Max(StepPeriod, 0.05f);
	const bool bValid = StepCount >= 2 && Frac < 1.5f;
	StepTrackW = FMath::Clamp(StepTrackW + (bValid ? Dt : -Dt) / 0.2f, 0.f, 1.f);
	OutTrackWeight = StepTrackW;
	// Paridad del paso: el vaivén lateral va a un lado en uno y al otro en el siguiente.
	OutU = 2.f * PI * ((StepCount % 2) + FMath::Min(Frac, 1.f));
	return bValid;
}
