// MW19WeaponAnimInstance.h
// AnimInstance del mesh de BRAZOS. Expone el estado de locomoción/ADS y un sistema de
// "acción actual" (Fire, Reload, Inspect, etc.) pensado para combinarse con tu nodo MDA:
// cada acción es un FMW19AnimTriplet (Base + Pose L + Pose R), y esta clase te da:
//   - GetCurrentActionTriplet(): qué trío mostrar ahora mismo
//   - ActionTimeElapsed: tiempo transcurrido desde que arrancó la acción (para Sequence
//     Evaluator con Explicit Time, en vez de Sequence Player con loop)
//   - IsActionPlaying(): si todavía hay una acción en curso (para blendear de vuelta a
//     locomoción/ADS cuando termina)
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "WeaponAnimSet.h"
#include "MW19Melee.h"
#include "MW19WeaponAnimInstance.generated.h"

UENUM(BlueprintType)
enum class EMW19LocomotionAnimState : uint8
{
	Idle,
	Walk,
	Jog,
	Sprint,
	SuperSprint
};

UENUM(BlueprintType)
enum class EMW19WeaponAction : uint8
{
	None,
	Fire,
	ADSFire,
	ADSFireLast,
	Recoil,
	Reload,
	Inspect,
	MeleeHit,
	Raise,
	RaiseFirst,
	RaiseQuick,
	Drop,
	DropQuick,
	ADSUp,
	ADSDown,
	// Transici�n de locomoci�n (jog->sprint, sprint->super sprint, sprint->jog...) reproducida como
	// acci�n con los clips *_to_* del AnimSet. Agregado al final para no cambiar los valores de arriba.
	LocomotionTransition,
	// Recarga en vacío (agregada al final para no cambiar los valores de arriba).
	ReloadEmpty,
	// Clips extra de la biblioteca de xanims, resueltos por nombre (<prefijo del arma>_<sufijo>) con las
	// capas pose_l/pose_r de Reload. Agregados al final para no cambiar los valores de arriba.
	FireSettle,
	RetractedIn,
	RetractedIdle,
	RetractedOut,
	SelectSemiOn,
	SelectSemiOff,
	SelectSemiOnADS,
	SelectSemiOffADS,
	// Slide: gestos genericos de IW (vm_gesture_default_slide_* + _rhand), iguales para todas las armas.
	SlideIn,
	SlideLoop,
	SlideOut,
	// Cuerpo a cuerpo: al aire y el que mata (MeleeHit, arriba, es el que pega).
	MeleeMiss,
	MeleeFatal
};

UCLASS()
class UMW19WeaponAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// El set de animaciones del arma actualmente equipada. Lo setea AMW19Character::EquipWeapon.
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void SetAnimSet(UWeaponAnimSet* NewAnimSet) { CurrentAnimSet = NewAnimSet; }

	// Gesto del brazo izquierdo (slide, etc.): lo lee la capa por hueso (j_clavicle_le) al final de ABP_Arms, después del
	// RefPoseConvert (cg_addGestureLayer). El Character lo actualiza cada cuadro.
	void SetGesture(UAnimSequence* Clip, float Time, float Weight) { if (Clip) GestureLeftClip = Clip; GestureTime = Time; GestureWeight = Weight; }
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Gesture", meta = (BlueprintThreadSafe))
	UAnimSequence* GetGestureLeftClip() const { return GestureLeftClip; }
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Gesture", meta = (BlueprintThreadSafe))
	float GetGestureTime() const { return GestureTime; }
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Gesture", meta = (BlueprintThreadSafe))
	float GetGestureWeight() const { return GestureWeight; }
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> GestureLeftClip;
	float GestureTime = 0.f;
	float GestureWeight = 0.f;
	// El personaje está deslizando (desde el primer cuadro, antes de que el gesto tenga peso): sin transiciones de locomoción.
	bool bSlideActive = false;
	/** Cuánto corre y gira el arma con su brazo mientras la izquierda hace un gesto (tag_weapon de los clips _r, en los ejes de tag_torso). */
	FTransform GunGesture = FTransform::Identity;
	/** El próximo cuadro parte de la pose actual y llega a la nueva en Seconds (cambio de clip que no pasa por una acción). */
	void RequestPoseInertia(float Seconds) { bPendingActionInertia = true; PendingInertiaDuration = Seconds; }

	UFUNCTION(BlueprintPure, Category = "MW19|Anim", meta = (BlueprintThreadSafe))
	UWeaponAnimSet* GetAnimSet() const { return CurrentAnimSet; }
	float GetActionWeightValue() const { return ActionWeight; }
	// 0-1: cuánto está la inspección a la vista (curva S, cg_inspectPitchBlend s de entrada y salida). Las correcciones de
	// brazos/muñecas por el pitch de la cámara se multiplican por (1 - esto): la inspección se ve igual mires donde mires.
	float GetInspectPitchOff() const { return FMath::SmoothStep(0.f, 1.f, InspectPitchOffLinear); }

	// ---------------- ACCESORES SEGUROS PARA LOCOMOCIÓN (evitan "Accessed None") ----------------
	// Usá ESTAS funciones en el grafo (no "Get CurrentAnimSet -> Target: Idle" a mano) — ya
	// manejan el caso CurrentAnimSet == None devolviendo un triplete vacío en vez de tirar error.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetIdleTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetWalkTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetJogTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSuperSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetWalkToJogTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetWalkToSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetWalkToSuperSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetJogToWalkTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetJogToSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetJogToSuperSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSprintToWalkTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSprintToJogTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSprintToSuperSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSuperSprintToWalkTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSuperSprintToJogTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetSuperSprintToSprintTriplet() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Locomotion", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetADSIdleTriplet() const;

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void SetADSAlphaValue(float NewAlpha) { ADSAlpha = NewAlpha; }

	// Duración (s) que debe tener la transición ADSUp/ADSDown (tiempo de ADS del arma). 0 = la del clip.
	void SetADSTargetDuration(float Seconds) { ADSTargetDuration = Seconds; }

	// ---------------- WEAPON SWAY (para contra-rotar la muñeca en el AnimGraph) ----------------
	// La rotación de sway actual (yaw/pitch/roll combinados), actualizada cada frame desde el
	// Character — usala en un Transform (Modify) Bone sobre el hueso de la muñeca, Rotation
	// Mode "Add to Existing", con GetWristCounterRotation() como valor.
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim|Sway")
	void SetSwayRotation(FRotator NewSwayRotation) { CurrentSwayRotation = NewSwayRotation; }

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Sway", meta = (BlueprintThreadSafe))
	FRotator GetSwayRotation() const { return CurrentSwayRotation; }

	// Cuánto "cancela" la muñeca del sway general (0 = muñeca sigue el sway igual que el
	// resto del brazo; 1 = muñeca queda completamente rígida/fija, ignora el sway del todo).
	// Editable en los Class Defaults del Anim Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Sway")
	float WristRigidity = 0.5f;

	// Devuelve la rotación que hay que SUMARLE al hueso de la muñeca (Add to Existing) para
	// cancelar parte del sway que ya se aplicó a nivel de todo el mesh de brazos — es
	// simplemente el sway actual invertido, escalado por WristRigidity.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Sway", meta = (BlueprintThreadSafe))
	FRotator GetWristCounterRotation() const { return CurrentSwayRotation * (-WristRigidity); }

	// ---------------- IK DE MANOS ----------------
	// Nombres de los huesos de brazos involucrados — editables acá por si el rig cambia
	// (nunca hace falta tocar C++ para eso). j_wrist_le/ri son las MANOS en sí (el "IK Bone"
	// que tenés que poner en el nodo Two Bone IK); tag_weapon_left/right son los huesos CHICOS,
	// hijos de la mano, que definen el punto exacto de agarre — no son lo mismo, y por eso hay
	// que corregir el offset entre ambos (lo hacen las dos funciones de abajo, automáticamente).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|IK")
	FName LeftWristBoneName = TEXT("j_wrist_le");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|IK")
	FName LeftWristTagBoneName = TEXT("tag_weapon_left");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|IK")
	FName RightWristBoneName = TEXT("j_wrist_ri");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|IK")
	FName RightWristTagBoneName = TEXT("tag_weapon_right");

	// Transform (world space) YA CORREGIDO por el offset muñeca↔tag — conectá esto DIRECTO al
	// pin "Effector Target" de un nodo Two Bone IK (Effector Space = World Space), con "IK Bone"
	// = LeftWristBoneName. No hace falta ningún nodo de matemática extra en el grafo.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|IK", meta = (BlueprintThreadSafe))
	FTransform GetLeftHandIKEffectorTransform() const;

	// Agarre guardado de la mano izquierda (muñeca en espacio de j_gun). Para las pruebas.
	bool GetLeftHandGrip(FVector& Out) const { Out = LeftWristInGun; return bLeftWristInGunValid; }

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|IK", meta = (BlueprintThreadSafe))
	FTransform GetRightHandIKEffectorTransform() const;

	// ---------------- ESTADO (leído por la State Machine / nodos MDA del Anim Blueprint) ----------------
	// El set de animaciones de la arma actual. En juego real lo setea AMW19Character::EquipWeapon
	// (SetAnimSet). Es EditAnywhere ADEMÁS de BlueprintReadOnly para que puedas asignarle un valor
	// acá mismo en Class Defaults y así el preview del Anim Blueprint funcione sin estar en Play.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Anim")
	TObjectPtr<UWeaponAnimSet> CurrentAnimSet;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim")
	EMW19LocomotionAnimState LocomotionState = EMW19LocomotionAnimState::Idle;

	// Compara LocomotionState contra un valor — usá ESTA función en las reglas de transición
	// de la State Machine (Can Enter Transition). Al ser un parámetro de función, Blueprint te
	// da un dropdown limpio con los nombres del enum, en vez de depender de encontrar el nodo
	// "Equal (Enum)" correcto en el buscador (que a veces te ofrece la versión genérica de byte).
	UFUNCTION(BlueprintPure, Category = "MW19|Anim", meta = (BlueprintThreadSafe))
	bool IsLocomotionState(EMW19LocomotionAnimState State) const { return LocomotionState == State; }

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim")
	bool bIsAiming = false;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim")
	float ADSAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Sway")
	FRotator CurrentSwayRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim")
	float GroundSpeed = 0.f;

	// Multiplicador de velocidad de la pieza de arma equipada (culatas/cañones pesados = <1.0).
	// Lo actualiza AMW19Character cada frame. Usalo para escalar el "Play Rate" de los Sequence
	// Player de locomoción (así el ciclo de piernas/brazos no se "patina" cuando el arma te
	// hace caminar más lento/rápido de lo normal) y, más adelante, para variar el pitch/volumen
	// de los sonidos de pasos según qué tan pesada sea el arma equipada.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim")
	float WeaponSpeedMultiplier = 1.f;

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void SetWeaponSpeedMultiplierValue(float NewMultiplier) { WeaponSpeedMultiplier = NewMultiplier; }

	// Umbrales de Sprint/SuperSprint calculados en vivo desde las velocidades REALES del
	// MovementComponent (que cambian por arma). Los pasa AMW19Character cada frame. <= 0 = usar
	// SprintSpeedThreshold / SuperSprintSpeedThreshold fijos de abajo.
	void SetLiveLocomotionThresholds(float InSprint, float InSuperSprint) { LiveSprintThreshold = InSprint; LiveSuperSprintThreshold = InSuperSprint; }
	float LiveSprintThreshold = 0.f;
	float LiveSuperSprintThreshold = 0.f;

	// ---------------- SISTEMA DE ACCIÓN ACTUAL (para el trío Base/L/R + MDA) ----------------
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	EMW19WeaponAction CurrentAction = EMW19WeaponAction::None;

	// Segundos desde que arrancó CurrentAction. Usalo como "Explicit Time" en 3 Sequence
	// Evaluators (Base/PoseL/PoseR) — mucho más confiable que un Sequence Player con loop
	// para animaciones de un solo disparo (one-shot).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	float ActionTimeElapsed = 0.f;

	// Velocidad del reloj de la acción actual (1 = normal). Se resetea en cada TriggerAction.
	float ActionPlayRate = 1.f;
	float ADSTargetDuration = 0.f;
	void ApplyADSPlayRate();

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	int32 MeleeVariantIndex = 0;
	int32 PreviousMeleeVariantIndex = 0;

	// ---------------- CROSSFADE ENTRE ACCIONES (para no saltar en seco al cambiar) ----------------
	// Snapshot de la acción anterior — qué era CurrentAction y en qué punto de su reloj estaba
	// justo antes del último TriggerAction. Sirve para blendear con ella en vez de cortarla en
	// seco (por ejemplo, al pasar de ADSUp a ADSDown en medio del disparo).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	EMW19WeaponAction PreviousAction = EMW19WeaponAction::None;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	float PreviousActionTimeElapsed = 0.f;

	// Sube de 0 a 1 en ActionTransitionBlendTime segundos cada vez que cambia CurrentAction —
	// usalo como Alpha en un "Blend Poses (by float)" entre GetPreviousActionTriplet() (Alpha=0)
	// y GetCurrentActionTriplet() (Alpha=1) en el AnimGraph, para que el cambio de acción se
	// sienta suave en vez de un corte instantáneo.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Action")
	float ActionBlendAlpha = 1.f;

	// Cuánto dura el crossfade entre acciones — subilo si sentís que los cambios de acción
	// (ADSUp->ADSDown al spamear, Idle->ADSUp, etc.) siguen sintiéndose bruscos.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float ActionTransitionBlendTime = 0.15f;

	// El trío (Base/PoseL/PoseR) correspondiente a PreviousAction — conectalo al lado "Alpha=0"
	// del Blend Poses (by float) que arma el crossfade en el AnimGraph.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetPreviousActionTriplet() const;

	// ---------------- RECOIL (aditivo, EN PARALELO al sistema de arriba) ----------------
	// Recoil es una pose ADITIVA que tiene que sumarse ENCIMA de lo que esté pasando (Fire,
	// Idle, lo que sea) — por eso NO usa CurrentAction/ActionTimeElapsed (eso reemplazaría la
	// pose base en vez de sumarse). Tiene su propio tiempo transcurrido, independiente.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|Recoil")
	float RecoilTimeElapsed = 999.f;

	// Llamar cada vez que se dispara un tiro, ADEMÁS de PlayFire() (no en su lugar) — dispara
	// la pose aditiva de recoil sin tocar para nada el estado de CurrentAction.
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim|Recoil")
	void PlayRecoil();

	// El triplete de Recoil — conectalo a su propio MDA, en una cadena de blend ADITIVA
	// separada (un nodo "Apply Additive"), no al mismo Blend Poses que usa CurrentAction.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Recoil", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetRecoilTriplet() const;

	// True mientras la pose de recoil todavía no terminó de reproducirse — usalo como el
	// Alpha del nodo "Apply Additive" (podés castearlo a float, o usar 1.0/0.0 directo).
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Recoil", meta = (BlueprintThreadSafe))
	bool IsRecoilPlaying() const;

	// Devuelve el trío (Base/PoseL/PoseR) correspondiente a CurrentAction — conectá esto
	// directo a los 3 Sequence Evaluators del grafo, no hace falta que repliques el switch vos.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	FMW19AnimTriplet GetCurrentActionTriplet() const;

	// True si la acción actual es un disparo en ADS (ADSFire / ADSFireLast). Usalo en el ABP para
	// poner la pose de ADS (cached) como Base del MDA de acciones y sumar el ads_fire encima.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	bool IsADSAction() const { return CurrentAction == EMW19WeaponAction::ADSFire || CurrentAction == EMW19WeaponAction::ADSFireLast; }

	// True mientras se ve una animación de disparo (Fire / ADSFire / ADSFireLast en curso, o la
	// anterior todavía en su crossfade de salida). Lo usa el Character para dejar fijo el foco
	// del arma en ADS mientras dura (bLockADSFocusDuringFire).
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	bool IsFireAnimationActive() const;

	// True mientras la acción actual todavía no terminó de reproducirse (según la duración
	// de su animación Base). Usalo como alpha/condición para blendear entre la pose de acción
	// y la pose de locomoción+ADS de fondo.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	bool IsActionPlaying() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	float GetActionDuration() const;

	// Peso de la capa Pose L (Poses 0) del MDA de acciones. En Fire/ADSFire esa capa lleva el clip
	// de recoil (se baja a FireRecoilLayerWeight); en el resto (recarga, inspect, ADS up...) es la
	// pose de la mano izquierda y tiene que ir a 1. Conectalo al pin "Blend Weights 0" de ese MDA.
	// Peso del clip de recoil en Fire/ADSFire: depende del kick por tiro (stats del arma). SetFireKickDeg lo llama el Character en cada tiro.
	float GetFireClipWeight() const;
	void SetFireKickDeg(float Deg);
	// Vuelta lenta del empuje del clip de disparo en cadera (FWeaponFeelStats::HipRecovery*; lo pone el Character cada cuadro).
	void SetHipRecovery(float DelaySec, float Omega, float Zeta) { HipPushDelay = DelaySec; HipPushOmega = Omega; HipPushZeta = Zeta; }
	// true mientras la acción actual es de la familia del disparo (no tiene que frenar la recarga en vacío).
	bool IsFireFamilyAction() const;
	// Movimiento por tiro como MW19 (AMW19Character::ApplyShotMotion): la capa recoil_additive queda en 0 y el clip de cadera
	// se reinicia en cada tiro, como en ADS.
	void SetShotMotion(bool bOn) { bShotMotion = bOn; }
	// Solo el clip de disparo de cadera: sigue en curso y trae su propia vuelta (no cortarlo con fire_settle).
	bool IsHipFireReturning() const { return CurrentAction == EMW19WeaponAction::Fire && IsActionRunning(); }

	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	float GetActionPoseLWeight() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float FireRecoilLayerWeight = 0.3f;

	// Peso de cada capa (0 = Pose L, 1 = Pose R, 2 = Recoil) del MDA de acciones. Devuelve 0 si la
	// acción actual no tiene clip en esa capa: un Sequence Evaluator vacío da la pose de referencia y
	// el MDA en modo Add la suma entera, lo que deforma los brazos (recarga, inspect, ADS up/down).
	// Capa 0 en Fire/ADSFire = FireRecoilLayerWeight. Conectalo a Blend Weights 0/1/2.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	float GetActionLayerWeight(int32 Layer) const;

	// Alpha del IK de manos (0..1). Baja a 0 durante recarga, inspect, melee, raise y drop: en esas
	// animaciones las manos se separan del arma y el IK las volvía a pegar (se veía el idle).
	// Conectalo al Alpha de los dos Two Bone IK.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|IK", meta = (BlueprintThreadSafe))
	float GetHandIKAlpha() const { return HandIKAlpha; }

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Anim|IK")
	float HandIKAlpha = 1.f;

	// Segundos que tarda el IK de manos en apagarse/prenderse al entrar/salir de esas acciones.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|IK")
	float HandIKBlendTime = 0.15f;

	// ---------------- UMBRALES DE VELOCIDAD ----------------
	// Recalibrados para las velocidades reales (Walk/Jog=600, Sprint=800, SuperSprint=920 uu/s):
	// cada umbral tiene que quedar CLARAMENTE por encima del tier anterior y por debajo del
	// siguiente, así nunca se confunde "llegar al tope caminando" con "estar corriendo".
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float WalkSpeedThreshold = 10.f;

	// Sin uso actualmente (Jog es el default al moverse) — queda por si reintroducís un tier intermedio.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float JogSpeedThreshold = 320.f;

	// Tiene que ser MAYOR que WalkSpeed (600) para no disparar Sprint al llegar al tope caminando.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float SprintSpeedThreshold = 700.f;

	// Tiene que estar entre SprintSpeed (800) y SuperSprintSpeed (920).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float SuperSprintSpeedThreshold = 860.f;

	// ---------------- ESTABILIDAD DE LOCOMOCIÓN (evita cortes por cambios de estado de ida y vuelta) ----------------
	// Para BAJAR de estado la velocidad tiene que caer este margen (uu/s) por debajo del umbral. Sin
	// esto, una velocidad justo en el umbral (acelerando, frenando, pendientes) hace saltar el state
	// machine entre Jog/Sprint varias veces por segundo, y cada salto es un blend nuevo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float LocomotionHysteresis = 40.f;

	// Tiempo mínimo en un estado antes de poder cambiar a otro (salvo frenar del todo a Idle).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float MinLocomotionStateTime = 0.12f;

	// En el aire se pasa a Idle (regla original), pero recién después de este tiempo: saltitos y
	// escalones ya no cortan la animación de caminar/correr a Idle y de vuelta.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Thresholds")
	float AirIdleDelay = 0.2f;

	// Al repetir la MISMA acción (cada tiro en automático) el reloj rebobina al inicio en este tiempo en
	// vez de saltar al frame 0: la pose queda continua. Con 600 rpm hay 100 ms entre tiros.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float ActionRestartBlendTime = 0.035f;

	// Peso suave de la acción (0..1): sube al empezar y baja en ActionBlendOutTime antes de que termine,
	// con curva suave. Pensado para reemplazar a IsActionPlaying (bool) como Alpha del blend entre la
	// pose de acción y la de locomoción en el ABP, así el final de recarga/disparo no corta en seco.
	UFUNCTION(BlueprintPure, Category = "MW19|Anim|Action", meta = (BlueprintThreadSafe))
	float GetActionWeight() const { return ActionWeight; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float ActionBlendInTime = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float ActionBlendOutTime = 0.2f;

	// Al empezar ADSUp/ADSDown, IsActionPlaying devuelve false este tiempo para que la rama de
	// locomoción/ADS del ABP haga su blend hip<->ADS por detrás (ver IsActionPlaying).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Action")
	float ADSBranchPrimeTime = 0.1f;

	// ---------------- TRANSICIONES DE SPRINT (clips *_to_* del AnimSet) ----------------
	// Al cambiar entre jog / sprint / super sprint se reproduce el clip de transici�n (como en MW:
	// el arma baja o sube con su animaci�n propia) en vez de un crossfade entre dos poses.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Locomotion")
	bool bPlayLocomotionTransitions = true;

	// Velocidad de esos clips (duran 0.8 s; en MW la entrada al sprint se ve en ~0.6 s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Locomotion")
	float LocomotionTransitionPlayRate = 1.6f;

	// Velocidad al SALIR de sprint/super sprint y entre sprint y super sprint. En el video de MW la
	// salida del super sprint y el paso sprint->super tardan ~0.4 s (clips de 0.8 s a 2x).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Locomotion")
	float LocomotionTransitionOutPlayRate = 2.0f;

	// Segundos antes del final del clip de transición en que el ABP empieza a volver al state machine.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim|Locomotion")
	float LocomotionTransitionBlendOutLead = 0.15f;

	// ---------------- TRIGGERS (llamar desde AMW19Character en cada input/evento) ----------------
	// En ADS: si es false, disparar NO cambia la acción de los brazos (se quedan en la pose de
	// ADS y el kick lo dan la cámara/mira). El triplete ADSFire del AnimSet de la Kastov no incluye
	// la pose de ADS (ads_up), así que al reproducirlo los brazos volvían a la pose de cadera.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Anim")
	// Ahora true: el ABP compone el ads_fire sobre la pose de ADS (IsADSAction), así que ya no vuelve a cadera.
	bool bPlayADSFireAction = true;

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	/** El gatillo cortó el sprint: los brazos salen ya de la pose de correr (aunque la velocidad tarde en bajar) y llegan a la cadera en Seconds. */
	void CutSprint(float Seconds);
	void PlayFire(bool bLastRoundInMag = false);

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	// TargetDuration > 0 ajusta la velocidad del clip para que dure eso (tiempo de recarga del arma).
	// bADS: recarga en ADS (clip <recarga>_ads, se queda apuntando). Cambiar de ADS a mitad de la recarga pasa a la otra
	// variante en el mismo punto (SetIsAiming), sin cortar la recarga.
	void PlayReload(float TargetDuration = 0.f, bool bEmpty = false, bool bADS = false);
	bool IsReloadADS() const { return bReloadADS; }

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void PlayInspect();

	// VariantIndex < 0 = elige una variante al azar entre las disponibles
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void PlayMeleeHit(int32 VariantIndex = -1);

	// Golpe cuerpo a cuerpo. Encadenado (puños): arranca el clip nuevo desde el principio y mezcla con la pose en la que quedó.
	// Devuelve la variante que se reproduce, o -1 si el arma no tiene clips de golpe.
	int32 PlayMelee(EMW19MeleeOutcome Outcome, int32 VariantIndex = -1);
	int32 GetMeleeVariantCount(EMW19MeleeOutcome Outcome) const;
	const TArray<FMW19AnimTriplet>* GetMeleeVariants(EMW19MeleeOutcome Outcome) const;
	static bool IsMeleeAction(EMW19WeaponAction Action) { return Action == EMW19WeaponAction::MeleeHit || Action == EMW19WeaponAction::MeleeMiss || Action == EMW19WeaponAction::MeleeFatal; }

	// Cuchillo o puños en la mano: no hay arma que agarrar con la izquierda, las manos van donde las pone el clip.
	void SetMeleeWeapon(bool bNew) { bMeleeWeapon = bNew; }

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void PlayRaise(bool bFirstEquip = false, bool bQuick = false);

	// Salta directo al estado "arma lista" (sin reproducir ninguna animación de raise) — usado
	// cuando el personaje equipa el arma en el aire (cayendo/saltando): el arma queda
	// disponible para apuntar/disparar de entrada, sin esperar a que termine ninguna
	// animación de levantar el arma.
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void ForceReadyState();

	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void PlayDrop(bool bQuick = false);

	// Llamar cuando cambia bIsAiming (además de setear la propiedad) para disparar ADSUp/ADSDown.
	UFUNCTION(BlueprintCallable, Category = "MW19|Anim")
	void SetIsAiming(bool bNewIsAiming);

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	bool bWasAimingLastFrame = false;
	bool bMeleeWeapon = false; // cuchillo o puños (ver SetMeleeWeapon)
	FMW19AnimTriplet GetMeleeTriplet(EMW19WeaponAction Action, int32 Variant) const;
	bool bAdsBranchWarmed = false; // false hasta el primer ADS (ver IsActionPlaying)

	// Estado interno de los blends suaves (los valores públicos son estos pasados por una curva suave).
	float ActionBlendLinear = 1.f;
	// La acción nueva entró mientras la anterior estaba a peso completo: no rampa desde 0 (el crossfade
	// prev->actual ya la suaviza). Antes el peso bajaba a 0.58 en un cuadro (salto de 11 cm al salir de la pared).
	bool bInheritActionWeight = false;
	// Mezcla inercial (nodo Dead Blending al final de ABP_Arms, cg_addActionInertia) pedida en cada cambio de acción.
	bool bPendingActionInertia = false;
	float LastInertiaScale = 1.f; // BlendTimeMultiplier puesto en el Dead Blending final (mano pegada al arma)
	struct FAnimNode_DeadBlending* FindActionInertiaNode();
	// Acciones encadenadas (retracted_in -> idle, drop -> raise): se sostienen a peso 1 al terminar hasta que entra la siguiente.
	float ActionHoldTimer = 0.f;
	bool bActionHolding = false;
	float ActionRewindSpeed = 0.f; // >0 mientras el reloj de la acción rebobina (repetición del disparo)
	// Cadera, fuego sostenido (video 2026-12-02 03-11-31): el clip de disparo (recoil de IW, 0,5 s) lleva el arma hacia el hombro
	// y ahí queda mientras se sigue disparando; los tiros siguientes solo suman los giros de los resortes. Antes cada tiro
	// rebobinaba el clip y el arma nunca llegaba al tope. Hold = tiempo de clip donde se queda (cg_fireHoldTime).
// Kick de camara por tiro (grados, de FireShot) que fija el peso del clip de empuje (GetFireClipWeight).
	float FireKickDegTarget = 0.f;
	float FireKickDegSmoothed = 0.f;
	float HipPushDelay = 0.135f, HipPushOmega = 6.5f, HipPushZeta = 0.82f;
	bool bShotMotion = false;
	float HipPushAlpha = 1.f, HipPushVel = 0.f; // 1 = empuje entero del clip, 0 = ya volvió
	bool UpdateHipPush(float DeltaSeconds); // true = el clip sigue retenido
	double FireLastTriggerTime = -100.0;
	float ActionRewindTarget = 0.f;
	float ActionRealTimeElapsed = 0.f; // segundos reales desde el último TriggerAction
	bool IsActionRunning() const; // como IsActionPlaying pero sin la ventana de ADSBranchPrimeTime (uso interno)
	FMW19AnimTriplet LocomotionTransitionTriplet;

public:
	// Triplete de recarga en vacío: el del AnimSet si está asignado; si no, el de Reload con la Base
	// cambiada por "<clip de reload>_empty" de la misma carpeta (si existe). Inválido si no hay ninguno.
	FMW19AnimTriplet GetReloadEmptyTriplet() const;
	// Reproduce cualquier acción (con su triplete propio o derivado por nombre). PlayRate 1 = velocidad del clip.
	void PlayAction(EMW19WeaponAction Action, float PlayRate = 1.f);
	// true si la acción tiene clip (en el AnimSet o encontrado por nombre).
	bool HasActionClip(EMW19WeaponAction Action) const { return GetTripletForAction(Action).IsValid(); }
	EMW19WeaponAction GetCurrentAction() const { return CurrentAction; }
	bool IsActionRunningPublic() const { return IsActionRunning(); }
	// Resuelve (en el game thread) los clips extra por nombre: <prefijo>_fire_settle, _retracted_in...
	void EnsureDerivedTriplets() const;
	// Codo izquierdo con retraso (como en MW reciente): la mano queda en el arma por el Two Bone IK y el
	// objetivo del codo (JointTargetLocation del nodo IK de j_wrist_le) se mueve con un resorte que
	// reacciona al giro de cámara, al paso y al disparo. Se escribe directo en el nodo, sin tocar el ABP.
	void UpdateLeftElbowLag(float DeltaSeconds);
	void AddLeftElbowImpulse(const FVector& Impulse) { LeftElbowVel += Impulse; }
	// Corrimiento del objetivo del codo por la compresión del retroceso (cm x FWeaponFeelStats.ElbowCompression; lo pone el Character).
	void SetRecoilCompression(float Cm) { RecoilCompressionCm = FMath::Max(Cm, 0.f); }
	float RecoilCompressionCm = 0.f;
	const class UWeaponAnimSet* LeftWristAnimSet = nullptr; // arma con la que se guardó el agarre de la mano izquierda
	FVector LeftElbowOffset = FVector::ZeroVector;
	FVector LeftElbowVel = FVector::ZeroVector;
	FRotator LastControlRot = FRotator::ZeroRotator;
	bool bLastControlRotValid = false;
	struct FAnimNode_TwoBoneIK* LeftIKNode = nullptr;
	struct FAnimNode_ModifyBone* LeftShoulderNode = nullptr;
	struct FAnimNode_TwoBoneIK* LeftFinalIK = nullptr;
	struct FAnimNode_ModifyBone* LeftWristFix = nullptr;
	FQuat LeftWristRotInGun = FQuat::Identity;
	FVector LeftWristInGun = FVector::ZeroVector;
	bool bLeftWristInGunValid = false;
	float LeftHandPinWeight = 0.f; // peso del IK final que clava la mano izquierda al agarre (cg_leftHandPin)
	// Mantle: la malla de brazos apoya la palma izquierda sobre el borde (UMW19ArmsMeshComponent::PlantLeftHandOnLedge).
	// Lo carga el Character cada cuadro; peso 0 = apagado.
	float LedgePlantWeight = 0.f;
	// Mantle alto (clips gunless, tiers 4-5): peso con que el brazo derecho baja el arma fuera de cuadro (cg_mantleGunStow).
	float GunStowWeight = 0.f;
	FVector LedgeWallPointWS = FVector::ZeroVector; // punto de la cara del muro (mundo)
	FVector LedgeIntoWS = FVector::ForwardVector;    // hacia adentro del muro (horizontal)
	float LedgeTopZ = 0.f;                           // Z de la cara de arriba del obstáculo
	FVector LedgeHandOffset = FVector(0.f, 0.f, 0.1f); // calibración del tier: adentro del muro / al costado / piel sobre el borde (cm)
	// Resultado del último cuadro (para el log): distancia de la palma al objetivo antes y después del IK (cm) y altura de la palma
	// sobre el borde después del IK.
	float LedgePalmDistPre = 0.f, LedgePalmDistPost = 0.f, LedgePalmGapZ = 0.f;
	// Cámara y relación de FOV (tan(FOV viewmodel/2) / tan(FOV mundo/2)): los brazos se dibujan con el FOV del viewmodel, así que
	// para que la palma se VEA sobre el borde, su objetivo se acerca al eje de la cámara en esa proporción (misma profundidad).
	FVector LedgeCamLoc = FVector::ZeroVector;
	FQuat LedgeCamRot = FQuat::Identity;
	float LedgeFovK = 1.f;
	FVector LedgeTargetWS = FVector::ZeroVector; // objetivo del borde sin compensar (para medir en pantalla)
	FVector LedgePalmWS = FVector::ZeroVector; // piel de la palma después del IK (o la del clip si el IK está apagado)
	FVector LeftWristCandidate = FVector::ZeroVector; // agarre del cuadro anterior (para exigir que esté quieto)
	int32 LeftWristStableFrames = 0;
	FVector LeftIKBaseJointTarget = FVector::ZeroVector;
	bool bLeftIKSearched = false;
private:
	UPROPERTY(Transient)
	mutable FMW19AnimTriplet DerivedReloadEmpty;
	UPROPERTY(Transient)
	mutable TObjectPtr<const UWeaponAnimSet> DerivedReloadEmptySet;
	mutable TMap<EMW19WeaponAction, FMW19AnimTriplet> DerivedTriplets;
	// Variante de ADS de un clip de recarga (mismo nombre + "_ads" en la misma carpeta); nullptr = no hay.
	UPROPERTY(Transient)
	mutable TMap<TObjectPtr<UAnimSequence>, TObjectPtr<UAnimSequence>> ADSVariantCache;
	FMW19AnimTriplet GetADSVariant(const FMW19AnimTriplet& Hip) const;
	// Deja resueltos en el hilo del juego los clips de recarga (vacío y _ads) del arma actual, antes de que los pida el ABP.
	void ResolveReloadClips();
	UPROPERTY(Transient)
	TObjectPtr<UWeaponAnimSet> ResolvedReloadSet;
	bool bReloadADS = false;
	// Fin de la recarga apuntando: la mezcla inercial larga se pide un frame después (ver NativeUpdateAnimation).
	int32 ReloadEndInertiaDelay = 0;
	float ReloadTargetDuration = 0.f;
	UPROPERTY(Transient)
	mutable TArray<TObjectPtr<UAnimSequence>> DerivedClipsHold;
	UPROPERTY(Transient)
	mutable TObjectPtr<const UWeaponAnimSet> DerivedTripletsSet;
	EMW19LocomotionAnimState LastTransitionTarget = EMW19LocomotionAnimState::Idle;
	EMW19LocomotionAnimState LogicLocoState = EMW19LocomotionAnimState::Idle; // estado real (lo que decide la lógica)
	bool bRealSuperSprint = true; // el movimiento está en super sprint de verdad (no solo por velocidad: slide, salto)
	bool IsInspectBlockedByMovement() const;
	EMW19LocomotionAnimState TransitionDisplayState = EMW19LocomotionAnimState::Idle; // el que ve el ABP durante un clip
	void TryPlayLocomotionTransition(EMW19LocomotionAnimState From, EMW19LocomotionAnimState To);
	float ActionBlendDuration = 0.15f;
	float HandIKLinear = 1.f;
	float InspectPitchOffLinear = 0.f;
	float ActionWeight = 0.f;
	float LocomotionStateTime = 0.f;
	float AirTime = 0.f;
	// Segundos desde que se tocó el piso (para sostener la pose de sprint al aterrizar esprintando).
	float TimeSinceLanded = 100.f;
	// Sprint cortado en el aire (cg_airSprintCut): qué sprint había para retomarlo al aterrizar.
	bool bAirSprintCut = false;
	bool bSprintCutByFire = false;
	EMW19LocomotionAnimState AirCutSprintState = EMW19LocomotionAnimState::Sprint;
	bool bSkipLocoTransition = false; // este cuadro el cambio de locomoción va sin clip de transición
	float PendingInertiaDuration = -1.f; // > 0: duración de la próxima mezcla inercial (si no, cg_actionInertia)

	void TriggerAction(EMW19WeaponAction NewAction);
	EMW19LocomotionAnimState ComputeLocomotionState(float Speed) const;

	// Helper compartido por GetCurrentActionTriplet() y GetPreviousActionTriplet() — el
	// switch real (Fire->CurrentAnimSet->Fire, ADSUp->CurrentAnimSet->ADSUp, etc.) vive acá
	// una sola vez, para no duplicarlo entre las dos.
	FMW19AnimTriplet GetTripletForAction(EMW19WeaponAction Action) const;
};
