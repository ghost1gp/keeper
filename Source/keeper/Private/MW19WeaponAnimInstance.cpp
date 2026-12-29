// MW19WeaponAnimInstance.cpp
#include "MW19WeaponAnimInstance.h"
#include "MW19WeaponMotion.h"
#include "keeper.h"
#include "HAL/IConsoleManager.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "MW19Character.h"
#include "MW19WeaponActor.h"
#include "MW19MovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "BoneControllers/AnimNode_TwoBoneIK.h"
#include "BoneControllers/AnimNode_ModifyBone.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimNode_DeadBlending.h"

static TAutoConsoleVariable<float> CVarFireHoldTime(TEXT("cg_fireHoldTime"), 0.45f,
	TEXT("Cadera, fuego sostenido: segundo del clip de disparo (0,5 s) donde el arma se queda, en el tope hacia el hombro, mientras siguen los tiros. 0 = como antes (rebobina el clip en cada tiro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFireClipWeightPerDegHip(TEXT("cg_fireClipWeightPerDegHip"), 1.0f,
	TEXT("Cadera: peso del clip de recoil de IW (empuje del arma hacia el hombro) por cada grado de kick de camara del tiro. Kastov cadera ~0,99 deg/tiro -> ~1. Sale de las stats del panel (gun kick, rampa, postura)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFireClipWeightPerDegADS(TEXT("cg_fireClipWeightPerDegADS"), 0.86f,
	TEXT("ADS: igual que cg_fireClipWeightPerDegHip. Kastov ADS ~0,35 deg/tiro -> ~0,3 (el valor fijo de antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarReloadADSLayers(TEXT("cg_reloadADSLayers"), 0,
	TEXT("Recarga en ADS: 1 = usa también las capas PoseL/PoseR de la recarga de cadera; 0 = solo el clip _ads (que ya viene armado en ADS)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarReloadADS(TEXT("cg_reloadADS"), 1,
	TEXT("1 = se puede recargar apuntando (clip <recarga>_ads de IW, la vista sigue en ADS; apuntar a mitad de la recarga cambia de variante). 0 = la recarga saca el ADS (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarLeftGripFromAsset(TEXT("cg_leftGripFromAsset"), 1,
	TEXT("1 = la mano izquierda usa el agarre del Data Asset del arma si lo tiene. 0 = siempre el aprendido en el juego (para medirlo con learn_grip.ps1)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLocoInertiaScale(TEXT("cg_locoInertiaScale"), 1.f,
	TEXT("Duración de las mezclas inerciales de la máquina de estados de locomoción (fracción). Con 0 la mano no se despega pero el arma salta 40-55 cm en las transiciones de sprint; la mano la pega el ajuste final del brazo (cg_leftHandGlue)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarActionInertia(TEXT("cg_actionInertia"), 0.2f,
	TEXT("Segundos de mezcla inercial (Dead Blending) en cada cambio de acción del arma (0 = corte seco como antes)."), ECVF_Default);

static float CVarLeftElbowFireKickValue();
static TAutoConsoleVariable<float> CVarInertiaHalfLife(TEXT("cg_inertiaHalfLife"), 0.08f, TEXT("Mezcla inercial: vida media (s) de la velocidad que se prolonga de la pose anterior (motor: 1)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarInertiaMaxVel(TEXT("cg_inertiaMaxVel"), 150.f, TEXT("Mezcla inercial: velocidad máxima prolongada (cm/s, motor: 500)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarInertiaMaxRot(TEXT("cg_inertiaMaxRot"), 180.f, TEXT("Mezcla inercial: giro máximo prolongado (grados/s, motor: 360)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarLandSprintHold(TEXT("cg_landSprintHold"), 0.6f, TEXT("Segundos que se sostiene la pose de sprint al aterrizar esprintando mientras la velocidad se recupera (evita sprint -> jog -> sprint). 0 = apagado."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarAirSprintCut(TEXT("cg_airSprintCut"), 1,
	TEXT("1 = en el aire el loop de sprint de los brazos se corta a la pose quieta (mezcla inercial de cg_airSprintBlend) y vuelve al aterrizar si se sigue esprintando. 0 = la pose de sprint se sostiene en el aire (antes)"), ECVF_Default);
// Recarga apuntando: la salida del clip al ADS quieto tardaba 0,2 s (smoothstep) y el arma volvía 3 cm hacia el ojo y
// enderezaba 2,3° en ~0,1 s (medido con [RELADS]). Con más tiempo la vuelta es pareja.
static TAutoConsoleVariable<float> CVarReloadADSBlendOut(TEXT("cg_reloadADSBlendOut"), 0.4f, TEXT("Segundos de la mezcla inercial al terminar la recarga apuntando (0 = la de siempre)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAirSprintBlend(TEXT("cg_airSprintBlend"), 0.12f, TEXT("Segundos de la mezcla al cortar el sprint en el aire y al retomarlo al aterrizar."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarVMNoInputStart(TEXT("cg_vmNoInputStart"), 1,
	TEXT("1 = sin input de movimiento la locomoción de los brazos no arranca desde quieto (Idle -> jog/sprint) aunque la velocidad que queda lo pida: al aterrizar quieto después de un salto esprintando (o al terminar un slide sin input) iba directo a idle sin clips de arranque. 0 = por velocidad (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAirSprintDelay(TEXT("cg_airSprintDelay"), 0.04f, TEXT("Segundos en el aire antes de cortar el sprint (los escalones y bordes chicos no lo cortan)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarVMHoldLocoOnReverse(TEXT("cg_vmHoldLocoOnReverse"), 1,
	TEXT("1 = al invertir la marcha con la tecla apretada (W<->S, A<->D) el viewmodel sigue en trote/caminar en vez de pasar por Idle. 0 = por velocidad (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarVMDirLog(TEXT("cg_vmDirLog"), 0,
	TEXT("Pruebas: [VMDIR] cada cuadro con velocidad, input y estado de locomoción del viewmodel."), ECVF_Default);

void UMW19WeaponAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	EnsureDerivedTriplets();
	ResolveReloadClips();
	UpdateLeftElbowLag(DeltaSeconds);

	if (const ACharacter* OwnerCharacter = Cast<ACharacter>(TryGetPawnOwner()))
	{
		if (const UCharacterMovementComponent* Move = OwnerCharacter->GetCharacterMovement())
		{
			GroundSpeed = Move->Velocity.Size2D();
			// La pose de super sprint solo con super sprint de verdad: por velocidad sola, el slide (900) y el salto que lo cancela
			// (~700) metían la transición a super sprint y el arma se iba 45 cm fuera de la pantalla.
			if (const UMW19MovementComponent* MWMove = Cast<UMW19MovementComponent>(Move)) { bRealSuperSprint = MWMove->IsSuperSprinting(); }
			// Con un gesto de slide activo los brazos van sobre la pose quieta (el _rhand de IW está hecho sobre el idle del arma).
			// (sin transiciones de locomoción: el gesto tapa el cambio de pose)
			if (GestureWeight > 0.f || bSlideActive)
			{
				GroundSpeed = 0.f;
				// Cortar la transición sin mezcla saltaba 19-24 cm en un cuadro (slide durante jog->sprint): con inercia.
				if (CurrentAction == EMW19WeaponAction::LocomotionTransition) { if (IsActionRunning()) bPendingActionInertia = true; CurrentAction = EMW19WeaponAction::None; }
			}
			LocomotionStateTime += DeltaSeconds;
			bSkipLocoTransition = false;
			TimeSinceLanded = (Move->MovementMode == MOVE_Falling) ? 0.f : TimeSinceLanded + DeltaSeconds;
			AirTime = (Move->MovementMode == MOVE_Falling) ? AirTime + DeltaSeconds : 0.f;

			// En el aire (saltando o cayendo) no hay animación de correr/caminar/super sprint:
			// Idle, pero recién después de AirIdleDelay (los saltitos no cortan la locomoción).
			EMW19LocomotionAnimState NewState = LogicLocoState;
			if (AirTime > 0.f)
			{
				// Esprintando se mantiene la pose de sprint en el aire (como en MW, y sin ir y volver a idle en un salto desde el
				// slide: medido 97° de giro del arma en 0.17 s). Caminando sigue yendo a idle.
				const bool bSprintPose = LogicLocoState == EMW19LocomotionAnimState::Sprint || LogicLocoState == EMW19LocomotionAnimState::SuperSprint;
				// Salto esprintando (2026-12-07): el loop de correr no sigue en el aire. Se pasa a la pose quieta con una mezcla
				// inercial corta (cg_airSprintBlend) y se recuerda el sprint para retomarlo al aterrizar. Con un gesto de slide
				// activo (salto que cancela el slide) los brazos ya están sobre la pose quieta: no se toca.
				if (bSprintPose && CVarAirSprintCut.GetValueOnGameThread() != 0 && AirTime >= CVarAirSprintDelay.GetValueOnGameThread()
					&& GestureWeight <= 0.f && !bSlideActive)
				{
					AirCutSprintState = LogicLocoState;
					bAirSprintCut = true;
					NewState = EMW19LocomotionAnimState::Idle;
					PendingInertiaDuration = CVarAirSprintBlend.GetValueOnGameThread();
					if (CurrentAction == EMW19WeaponAction::LocomotionTransition) { CurrentAction = EMW19WeaponAction::None; }
				}
				else if (AirTime >= AirIdleDelay && !bSprintPose)
				{
					NewState = EMW19LocomotionAnimState::Idle;
				}
			}
			else
			{
				NewState = ComputeLocomotionState(GroundSpeed);
				// El gatillo cortó el sprint: la velocidad tarda en bajar, pero el arma ya está en la cadera.
				if (bSprintCutByFire)
				{
					const UMW19MovementComponent* Cut = Cast<UMW19MovementComponent>(Move);
					const bool bFast = NewState == EMW19LocomotionAnimState::Sprint || NewState == EMW19LocomotionAnimState::SuperSprint;
					if (!bFast || (Cut && Cut->GetMovementState() == EMW19MovementState::Sprinting)) bSprintCutByFire = false;
					else NewState = EMW19LocomotionAnimState::Jog;
				}
				// Cambio de sentido con la tecla apretada (W -> S, A -> D): la velocidad pasa por ~0 y caía a Idle, lo que disparaba
				// moverse -> parar -> arrancar (clips de transición) y el arma tardaba ~1 s en volver a trotar. Con input, mientras la
				// velocidad todavía va contra la dirección pedida, se sostiene el estado de movimiento.
				const FVector Accel = Move->GetCurrentAcceleration();
				if (CVarVMHoldLocoOnReverse.GetValueOnGameThread() != 0 && NewState == EMW19LocomotionAnimState::Idle && !Accel.IsNearlyZero()
					&& (LogicLocoState == EMW19LocomotionAnimState::Jog || LogicLocoState == EMW19LocomotionAnimState::Walk)
					&& FVector::DotProduct(Move->Velocity.GetSafeNormal2D(), Accel.GetSafeNormal2D()) < 0.7f && GestureWeight <= 0.f && !bSlideActive)
				{
					NewState = LogicLocoState;
				}
				// Aterrizaje esprintando (2026-12-04): en el salto la velocidad horizontal baja de ~610 a ~400 y al tocar el piso
				// vuelve a subir en ~0,4 s con el movimiento todavía en Sprinting. Por velocidad salían dos clips seguidos: sprint -> jog
				// al tocar el piso y jog -> sprint al recuperar la velocidad (el "doble aterrizaje"). Mientras se siga esprintando
				// (estado Sprinting y con input), la pose de sprint se sostiene cg_landSprintHold segundos después de aterrizar.
				const bool bSprintPose = LogicLocoState == EMW19LocomotionAnimState::Sprint || LogicLocoState == EMW19LocomotionAnimState::SuperSprint;
				const UMW19MovementComponent* MWMove = Cast<UMW19MovementComponent>(Move);
				if (bSprintPose && NewState != LogicLocoState && MWMove && MWMove->GetMovementState() == EMW19MovementState::Sprinting
					&& !Move->GetCurrentAcceleration().IsNearlyZero() && TimeSinceLanded < CVarLandSprintHold.GetValueOnGameThread())
				{
					NewState = LogicLocoState;
				}
				// Aterrizaje después de un sprint cortado en el aire: si se sigue esprintando (estado Sprinting y con input) se vuelve
				// directo al sprint con la misma mezcla corta, sin clips de transición; si no, sigue lo que diga la velocidad.
				if (bAirSprintCut)
				{
					bAirSprintCut = false;
					if (MWMove && (MWMove->GetMovementState() == EMW19MovementState::Sprinting || MWMove->IsSuperSprinting())
						&& !Move->GetCurrentAcceleration().IsNearlyZero() && GestureWeight <= 0.f && !bSlideActive)
					{
						NewState = (AirCutSprintState == EMW19LocomotionAnimState::SuperSprint && bRealSuperSprint) ? EMW19LocomotionAnimState::SuperSprint : EMW19LocomotionAnimState::Sprint;
						bSkipLocoTransition = true;
						PendingInertiaDuration = CVarAirSprintBlend.GetValueOnGameThread();
					}
				}
				// Sprint + salto + soltar las teclas (2026-12-07): en el aire el sprint se corta a Idle y al aterrizar quedan ~400-600
				// cm/s de inercia que frenan solos. Por velocidad salía Idle -> sprint (clip de arranque) y enseguida otra entrada al
				// sprint encadenada antes del frenado: el doble arranque. Sin input no se arranca a moverse desde quieto.
				if (CVarVMNoInputStart.GetValueOnGameThread() != 0 && LogicLocoState == EMW19LocomotionAnimState::Idle
					&& NewState != EMW19LocomotionAnimState::Idle && Move->GetCurrentAcceleration().IsNearlyZero())
				{
					NewState = EMW19LocomotionAnimState::Idle;
				}
			}

			// Frenar del todo a Idle es inmediato; el resto de cambios respeta un tiempo mínimo.
			const bool bStopping = NewState == EMW19LocomotionAnimState::Idle && GroundSpeed < WalkSpeedThreshold;
			if (NewState != LogicLocoState && (bStopping || AirTime > 0.f || bSkipLocoTransition || LocomotionStateTime >= MinLocomotionStateTime))
			{
				const EMW19LocomotionAnimState OldState = LogicLocoState;
				LogicLocoState = NewState;
				LocomotionStateTime = 0.f;
				if (AirTime <= 0.f && !bIsAiming && GestureWeight <= 0.f && !bSlideActive && !bSkipLocoTransition)
				{
					TryPlayLocomotionTransition(OldState, NewState);
				}
				if (PendingInertiaDuration > 0.f)
				{
					bPendingActionInertia = true; // la mezcla la pide el bloque de inercia de abajo con PendingInertiaDuration
				}
			}
			if (CVarVMDirLog.GetValueOnGameThread() != 0)
			{
				const FVector LV = OwnerCharacter->GetActorTransform().InverseTransformVectorNoScale(Move->Velocity);
				const FVector LA = OwnerCharacter->GetActorTransform().InverseTransformVectorNoScale(Move->GetCurrentAcceleration()).GetSafeNormal2D();
				UE_LOG(LogTemp, Display, TEXT("[VMDIR] vel (%.0f %.0f) input (%.1f %.1f) estado %d accion %d"), LV.X, LV.Y, LA.X, LA.Y, (int32)LogicLocoState, (int32)CurrentAction);
			}
			// El inspect se corta al esprintar, deslizarse o saltar (como en MW), con mezcla inercial. Antes seguía de fondo
			// durante el sprint y el slide (la mano izquierda saltaba 17 cm en un cuadro al empezar el slide).
			if (CurrentAction == EMW19WeaponAction::Inspect && IsActionRunning() && IsInspectBlockedByMovement())
			{
				ActionTimeElapsed = GetActionDuration();
				bPendingActionInertia = true;
			}
		}
	}

	// Avanzamos el reloj de la acción actual. Se resetea a 0 cada vez que se dispara una
	// acción nueva (ver TriggerAction) y se clampea a la duración para no seguir sumando de más.
	ActionRealTimeElapsed += DeltaSeconds;
	const bool bAimReloadWasRunning = bReloadADS && (CurrentAction == EMW19WeaponAction::Reload || CurrentAction == EMW19WeaponAction::ReloadEmpty) && IsActionRunning();
	if (CurrentAction != EMW19WeaponAction::None)
	{
		if (ActionRewindSpeed > 0.f)
		{
			// Repetición del mismo disparo: el reloj vuelve rápido hacia el inicio del clip en vez de
			// saltar al frame 0, así la pose es continua y el kick se vuelve a reproducir sin corte.
			ActionTimeElapsed -= ActionRewindSpeed * DeltaSeconds;
			if (ActionTimeElapsed <= ActionRewindTarget)
			{
				ActionTimeElapsed = ActionRewindTarget;
				ActionRewindSpeed = 0.f;
			}
		}
		else
		{
			ActionTimeElapsed = FMath::Min(ActionTimeElapsed + DeltaSeconds * ActionPlayRate, GetActionDuration() + 0.1f);
			FireKickDegSmoothed = FMath::FInterpTo(FireKickDegSmoothed, FireKickDegTarget, DeltaSeconds, 12.f);
			// Fuego sostenido en cadera: el clip se detiene en el tope hacia el hombro mientras sigan los tiros; al soltar
			// (sin tiros en 0,18 s) sigue hasta el final y el arma vuelve con el peso de salida.
			// Antes el clip seguía de largo 0,18 s después del último tiro y se fundía en 0,2 s (o fire_settle lo cortaba: la
			// muñeca saltaba 2 cm en un cuadro). Ahora queda retenido mientras el peso del empuje vuelve con HipRecovery*.
			if (UpdateHipPush(DeltaSeconds))
			{
				ActionTimeElapsed = FMath::Min(ActionTimeElapsed, FMath::Min(CVarFireHoldTime.GetValueOnGameThread(), FMath::Max(GetActionDuration() - ActionBlendOutTime - 0.01f, 0.05f))); // sin entrar al fundido de salida
			}
			// Arma recogida contra la pared: el clip es un loop; antes terminaba y se volvía a disparar desde 0 (salto de 19 cm).
			if (CurrentAction == EMW19WeaponAction::RetractedIdle && GetActionDuration() > 0.1f && ActionTimeElapsed >= GetActionDuration())
			{
				ActionTimeElapsed = FMath::Fmod(ActionTimeElapsed, GetActionDuration());
			}
		}
	}

	// Fin de la recarga apuntando: el ABP vuelve a la rama del ADS (IsActionPlaying pasa a false) con la mezcla corta de su
	// nodo, y el arma se acercaba 3 cm al ojo y enderezaba en ~0,12 s. Se pide una mezcla inercial más larga en el Dead
	// Blending del final del ABP, un frame DESPUÉS: en el mismo frame gana la más corta (la del ABP).
	if (ReloadEndInertiaDelay > 0 && --ReloadEndInertiaDelay == 0 && CurrentAction != EMW19WeaponAction::None && !IsActionRunning())
	{
		bPendingActionInertia = true;
		PendingInertiaDuration = FMath::Max(PendingInertiaDuration, CVarReloadADSBlendOut.GetValueOnGameThread());
	}
	if (bAimReloadWasRunning && !IsActionRunning() && CVarReloadADSBlendOut.GetValueOnGameThread() > 0.f)
	{
		ReloadEndInertiaDelay = 1;
	}

	auto LocoClass = [](EMW19LocomotionAnimState S) { return S == EMW19LocomotionAnimState::Sprint ? 1 : (S == EMW19LocomotionAnimState::SuperSprint ? 2 : 0); };
	// Transiciones encadenadas: si mientras sonaba un clip de transición la locomoción cambió de
	// nuevo (p. ej. sprint -> super sprint con doble toque, o frenar a mitad de la entrada al sprint),
	// al terminar el clip se reproduce el siguiente desde donde quedó el arma, sin saltos.
	if (CurrentAction == EMW19WeaponAction::LocomotionTransition && !IsActionRunning() && GestureWeight <= 0.f && !bSlideActive
		&& LocoClass(LastTransitionTarget) != LocoClass(LogicLocoState) && AirTime <= 0.f && !bIsAiming)
	{
		const EMW19LocomotionAnimState From = LastTransitionTarget;
		LastTransitionTarget = LogicLocoState; // aunque no haya clip para este par, no reintentamos
		TryPlayLocomotionTransition(From, LogicLocoState);
	}

	// Estado que ve el ABP: mientras el clip de transición tapa la pose, el state machine se queda en el
	// estado de ORIGEN y recién cambia cuando el ABP empieza a volver a él (últimos
	// LocomotionTransitionBlendOutLead segundos). Si cambiara antes, durante la entrada del clip se
	// mezclaba un instante la pose del estado nuevo (medido: ~19 cm de salto al entrar al sprint).
	LocomotionState = (CurrentAction == EMW19WeaponAction::LocomotionTransition && IsActionPlaying())
		? TransitionDisplayState
		: LogicLocoState;

	// Crossfade manual entre PreviousAction y CurrentAction: el reloj de la acción ANTERIOR
	// sigue avanzando un poquito más (para que su MDA no se congele en seco) mientras dura el
	// blend, y ActionBlendAlpha sube de 0 a 1 en ActionTransitionBlendTime segundos — usalo
	// como Alpha en un Blend Poses (by float) entre GetPreviousActionTriplet() y
	// GetCurrentActionTriplet() en el AnimGraph.
	if (PreviousAction != EMW19WeaponAction::None && ActionBlendAlpha < 1.f)
	{
		PreviousActionTimeElapsed += DeltaSeconds;
	}
	// Rampa lineal por dentro y curva suave (smoothstep) hacia afuera: arranca y termina sin escalón.
	ActionBlendLinear = (ActionBlendDuration > KINDA_SMALL_NUMBER)
		? FMath::Min(ActionBlendLinear + DeltaSeconds / ActionBlendDuration, 1.f)
		: 1.f;
	ActionBlendAlpha = FMath::SmoothStep(0.f, 1.f, ActionBlendLinear);

	// Peso suave de la acción: entra en ActionBlendInTime y sale en los últimos ActionBlendOutTime.
	{
		float Target = 0.f;
		if (IsActionRunning())
		{
			const float Remaining = (GetActionDuration() - ActionTimeElapsed) / FMath::Max(ActionPlayRate, KINDA_SMALL_NUMBER);
			const float In = bInheritActionWeight ? 1.f : (ActionBlendInTime > KINDA_SMALL_NUMBER ? FMath::Clamp(ActionTimeElapsed / ActionBlendInTime, 0.f, 1.f) : 1.f);
			const bool bChained = CurrentAction == EMW19WeaponAction::RetractedIn || CurrentAction == EMW19WeaponAction::Drop || CurrentAction == EMW19WeaponAction::DropQuick;
			const float Out = bChained ? 1.f : (ActionBlendOutTime > KINDA_SMALL_NUMBER ? FMath::Clamp(Remaining / ActionBlendOutTime, 0.f, 1.f) : 1.f);
			Target = FMath::SmoothStep(0.f, 1.f, FMath::Min(In, Out));
			if (CurrentAction == EMW19WeaponAction::RetractedIdle) { Target = 1.f; } // loop: sin bajar peso en cada vuelta
		}
		const bool bChainedAction = CurrentAction == EMW19WeaponAction::RetractedIn || CurrentAction == EMW19WeaponAction::Drop || CurrentAction == EMW19WeaponAction::DropQuick;
		ActionHoldTimer = IsActionRunning() ? 0.f : ActionHoldTimer + DeltaSeconds;
		bActionHolding = bChainedAction && !IsActionRunning() && ActionHoldTimer < 0.3f;
		if (bActionHolding) { Target = 1.f; }
		// Si una acción nueva entra mientras la anterior salía, no bajamos a 0 de golpe.
		ActionWeight = Target >= ActionWeight ? Target : FMath::FInterpTo(ActionWeight, Target, DeltaSeconds, 20.f);
	}

	// Reloj independiente para Recoil (aditivo, en paralelo — ver PlayRecoil/IsRecoilPlaying).
	const FMW19AnimTriplet RecoilTriplet = GetRecoilTriplet();
	const float RecoilDuration = RecoilTriplet.PoseL ? RecoilTriplet.PoseL->GetPlayLength()
		: (RecoilTriplet.PoseR ? RecoilTriplet.PoseR->GetPlayLength()
		: (RecoilTriplet.Base ? RecoilTriplet.Base->GetPlayLength() : 0.f));
	RecoilTimeElapsed = FMath::Min(RecoilTimeElapsed + DeltaSeconds, RecoilDuration + 0.1f);

	// IK de manos: apagado mientras dura una acción en la que las manos sueltan el arma.
	bool bHandsOffAction = false;
	switch (CurrentAction)
	{
	case EMW19WeaponAction::Reload:
	case EMW19WeaponAction::ReloadEmpty:
	case EMW19WeaponAction::RetractedIn:
	case EMW19WeaponAction::RetractedIdle:
	case EMW19WeaponAction::RetractedOut:
	case EMW19WeaponAction::Inspect:
	case EMW19WeaponAction::MeleeHit:
	case EMW19WeaponAction::MeleeMiss:
	case EMW19WeaponAction::MeleeFatal:
	case EMW19WeaponAction::Raise:
	case EMW19WeaponAction::RaiseFirst:
	case EMW19WeaponAction::RaiseQuick:
	case EMW19WeaponAction::Drop:
	case EMW19WeaponAction::DropQuick:
		bHandsOffAction = IsActionRunning();
		break;
	default:
		break;
	}
	static IConsoleVariable* CVarHandIK = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_handIK"), 1, TEXT("1 = IK de manos activo, 0 = apagado (prueba)."), ECVF_Default);
	const float TargetIKAlpha = (bHandsOffAction || bMeleeWeapon || CVarHandIK->GetInt() == 0) ? 0.f : 1.f;
	HandIKLinear = (HandIKBlendTime > KINDA_SMALL_NUMBER)
		? FMath::FInterpConstantTo(HandIKLinear, TargetIKAlpha, DeltaSeconds, 1.f / HandIKBlendTime)
		: TargetIKAlpha;
	HandIKAlpha = FMath::SmoothStep(0.f, 1.f, HandIKLinear);
	{
		// Inspección: las correcciones por pitch (hombro/codo/muñeca izquierda, giro del arma hacia la mira, pose del viewmodel
		// por pitch) se apagan con entrada y salida suaves.
		static IConsoleVariable* CVarInspectPitchBlend = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_inspectPitchBlend"), 0.15f,
			TEXT("Segundos de entrada/salida con que se apagan durante la inspección las correcciones de brazos y muñecas por el pitch de la cámara. 0 = al instante; cg_inspectPitchOff 0 = no se apagan (antes)."), ECVF_Default);
		static IConsoleVariable* CVarInspectPitchOffOn = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_inspectPitchOff"), 1,
			TEXT("1 = durante Inspect no se aplican las correcciones de brazos/muñecas por el pitch de la cámara."), ECVF_Default);
		const bool bInspect = CVarInspectPitchOffOn->GetInt() != 0 && CurrentAction == EMW19WeaponAction::Inspect && IsActionRunning();
		const float Bt = CVarInspectPitchBlend->GetFloat();
		InspectPitchOffLinear = Bt > KINDA_SMALL_NUMBER ? FMath::FInterpConstantTo(InspectPitchOffLinear, bInspect ? 1.f : 0.f, DeltaSeconds, 1.f / Bt) : (bInspect ? 1.f : 0.f);
	}

	// Mano pegada al arma: el Dead Blending del final del ABP inercializa hueso por hueso, así en las transiciones de la
	// máquina de estados de locomoción (sprint -> sprint rápido, entrar al slide) la cadena del brazo y j_gun se interpolaban
	// por separado y la mano izquierda se despegaba hasta 6,5 cm del arma ~0,15 s (va después del IK que la pega). Esas
	// mezclas se acortan (cg_locoInertiaScale); las de cambio de acción (pedidas acá abajo) siguen enteras.
	// Scripts/anim/hand_glue_check.ps1.
	{
		const float Scale = bPendingActionInertia ? 1.f : FMath::Max(CVarLocoInertiaScale.GetValueOnGameThread(), 0.001f);
		if (!FMath::IsNearlyEqual(Scale, LastInertiaScale))
		{
			if (FAnimNode_DeadBlending* DBn = FindActionInertiaNode())
			{
				if (FFloatProperty* P = CastField<FFloatProperty>(FAnimNode_DeadBlending::StaticStruct()->FindPropertyByName(TEXT("BlendTimeMultiplier")))) P->SetPropertyValue_InContainer(DBn, Scale);
				LastInertiaScale = Scale;
			}
		}
	}

	// Cambio de acción: mezcla inercial en el Dead Blending del final del ABP (el clip nuevo arranca en otra
	// pose; antes se veía el corte: hasta 67 cm de la muñeca en un cuadro entre retracted y drop/raise).
	if (bPendingActionInertia)
	{
		bPendingActionInertia = false;
		const float Dur = PendingInertiaDuration > 0.f ? PendingInertiaDuration : CVarActionInertia.GetValueOnGameThread();
		PendingInertiaDuration = -1.f;
		if (Dur > 0.f)
		{
			if (FAnimNode_DeadBlending* DB = FindActionInertiaNode())
			{
				FInertializationRequest Req;
				Req.Duration = Dur;
				Req.bUseBlendMode = true;
				Req.BlendMode = EAlphaBlendOption::HermiteCubic;
				DB->RequestInertialization(Req);
			}
		}
	}
}

FAnimNode_DeadBlending* UMW19WeaponAnimInstance::FindActionInertiaNode()
{
	if (const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(GetClass()))
	{
		for (const FStructProperty* Prop : AnimClass->GetAnimNodeProperties())
		{
			if (Prop && Prop->Struct && Prop->Struct->IsChildOf(FAnimNode_DeadBlending::StaticStruct()))
			{
				FAnimNode_DeadBlending* DB = Prop->ContainerPtrToValuePtr<FAnimNode_DeadBlending>(this);
				// La mezcla inercial prolonga la velocidad de cada hueso: con los valores de fábrica (vida media 1 s, escala
				// extrapolada) un corte rápido (drop -> raise, recarga cancelada) podía tirar el brazo fuera de la pantalla o
				// llevar la escala del hueso a 0 (brazo que desaparece). Se frena rápido, con topes, y la escala no se extrapola.
				// (los campos son privados en el motor: se escriben por reflexión)
				UScriptStruct* S = FAnimNode_DeadBlending::StaticStruct();
				auto SetF = [S, DB](const TCHAR* Name, float V) { if (FFloatProperty* P = CastField<FFloatProperty>(S->FindPropertyByName(Name))) P->SetPropertyValue_InContainer(DB, V); };
				const float HL = CVarInertiaHalfLife.GetValueOnGameThread();
				SetF(TEXT("ExtrapolationHalfLife"), HL);
				SetF(TEXT("ExtrapolationHalfLifeMax"), FMath::Max(HL, 0.05f));
				SetF(TEXT("MaximumTranslationVelocity"), CVarInertiaMaxVel.GetValueOnGameThread());
				SetF(TEXT("MaximumRotationVelocity"), CVarInertiaMaxRot.GetValueOnGameThread());
				if (FBoolProperty* P = CastField<FBoolProperty>(S->FindPropertyByName(TEXT("bLinearlyInterpolateScales")))) P->SetPropertyValue_InContainer(DB, true);
				return DB;
			}
		}
	}
	return nullptr;
}

float UMW19WeaponAnimInstance::GetActionLayerWeight(int32 Layer) const
{
	const FMW19AnimTriplet Triplet = GetCurrentActionTriplet();
	if (CurrentAction == EMW19WeaponAction::LocomotionTransition)
	{
		// En las transiciones de locomoción la capa 0 (PoseL) lleva el offset del estado de ORIGEN, la 1 (PoseR) el del
		// estado de DESTINO y la 2 (Recoil) el clip, que va sobre los dos (el orden de IW, ver cg_abpLoopOnOffset). Los offsets se cruzan a lo
		// largo del clip, así no saltan al terminar (antes: jog_to_sprint terminaba con el offset del jog).
		const float Duration = GetActionDuration();
		const float A = Duration > KINDA_SMALL_NUMBER ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(ActionTimeElapsed / Duration, 0.f, 1.f)) : 1.f;
		switch (Layer)
		{
		case 0:  return Triplet.PoseL ? (Triplet.PoseR ? 1.f - A : 1.f) : 0.f;
		case 1:  return Triplet.PoseR ? A : 0.f;
		case 2:  return Triplet.Recoil ? 1.f : 0.f;
		default: return 0.f;
		}
	}
	switch (Layer)
	{
	case 0:  return Triplet.PoseL ? GetActionPoseLWeight() : 0.f;
	case 1:  return Triplet.PoseR ? 1.f : 0.f;
	case 2:  return Triplet.Recoil ? 1.f : 0.f;
	default: return 0.f;
	}
}

bool UMW19WeaponAnimInstance::UpdateHipPush(float DeltaSeconds)
{
	if (bShotMotion || CurrentAction != EMW19WeaponAction::Fire || !GetWorld() || CVarFireHoldTime.GetValueOnGameThread() <= 0.f)
	{
		HipPushAlpha = 1.f;
		HipPushVel = 0.f;
		return false;
	}
	const float Since = (float)(GetWorld()->GetTimeSeconds() - FireLastTriggerTime);
	if (Since < HipPushDelay)
	{
		// Tiro nuevo a mitad de la vuelta: el empuje sube rápido pero sin salto.
		HipPushAlpha = FMath::FInterpTo(HipPushAlpha, 1.f, DeltaSeconds, 25.f);
		HipPushVel = 0.f;
		return true;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.033f);
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.004f), 1, 16);
	for (int32 i = 0; i < N; ++i)
	{
		HipPushVel += (-HipPushAlpha * HipPushOmega * HipPushOmega - HipPushVel * 2.f * HipPushZeta * HipPushOmega) * (Dt / N);
		HipPushAlpha += HipPushVel * (Dt / N);
	}
	HipPushAlpha = FMath::Max(HipPushAlpha, 0.f);
	// Al esprintar, saltar o deslizarse no se retiene: el clip termina y deja pasar la locomoción.
	const bool bSprint = LogicLocoState == EMW19LocomotionAnimState::Sprint || LogicLocoState == EMW19LocomotionAnimState::SuperSprint;
	return HipPushAlpha > 0.03f && !bSprint && !bSlideActive && AirTime <= 0.f;
}

bool UMW19WeaponAnimInstance::IsFireFamilyAction() const
{
	return CurrentAction == EMW19WeaponAction::Fire || CurrentAction == EMW19WeaponAction::ADSFire || CurrentAction == EMW19WeaponAction::ADSFireLast
		|| CurrentAction == EMW19WeaponAction::FireSettle || CurrentAction == EMW19WeaponAction::Recoil;
}

float UMW19WeaponAnimInstance::GetFireClipWeight() const
{
	// Sin tiros todavía: el peso fijo de antes. Con tiros: proporcional al kick por tiro (stats del panel) y a la postura.
	if (FireKickDegSmoothed <= 0.f) return FireRecoilLayerWeight;
	const float PerDeg = (CurrentAction == EMW19WeaponAction::ADSFire) ? CVarFireClipWeightPerDegADS.GetValueOnAnyThread() : CVarFireClipWeightPerDegHip.GetValueOnAnyThread();
	return FMath::Clamp(FireKickDegSmoothed * PerDeg, 0.f, 2.f);
}

void UMW19WeaponAnimInstance::SetFireKickDeg(float Deg)
{
	FireKickDegTarget = FMath::Max(Deg, 0.f);
	if (FireKickDegSmoothed <= 0.f) FireKickDegSmoothed = FireKickDegTarget;
}

float UMW19WeaponAnimInstance::GetActionPoseLWeight() const
{
	// En el AnimSet, Fire y ADSFire llevan el clip de recoil en Pose L; el resto lleva pose_l.
	if (bShotMotion && (CurrentAction == EMW19WeaponAction::Fire || CurrentAction == EMW19WeaponAction::ADSFire)) return 0.f;
	return (CurrentAction == EMW19WeaponAction::Fire || CurrentAction == EMW19WeaponAction::ADSFire)
		? GetFireClipWeight() * (CurrentAction == EMW19WeaponAction::Fire ? HipPushAlpha : 1.f) * MW19WeaponMotion::GetGunKickScale(/*bAnyThread*/ true) // bg_recoil_gunkick_scale
		: 1.f;
}

EMW19LocomotionAnimState UMW19WeaponAnimInstance::ComputeLocomotionState(float Speed) const
{
	if (bIsAiming)
	{
		// Mientras apuntás no se puede correr (bloqueado en el movement component), así que
		// el único estado de movimiento posible con ADS activo es Walk.
		return (Speed >= WalkSpeedThreshold) ? EMW19LocomotionAnimState::Walk : EMW19LocomotionAnimState::Idle;
	}

	// Agachado desde la cadera: el loop de caminar (más corto) en vez del de trote. Con el trote el arma oscilaba ~95 px a
	// 1080p caminando agachado; en MW19 (jump-crouch-prone-to-implement.mp4, 47-61 s) son 14-27 px. Parado no cambia.
	static IConsoleVariable* CVarCrouchWalkAnim = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_crouchWalkAnim"), 1,
		TEXT("Agachado desde la cadera: 1 = loop de caminar (como MW19), 0 = loop de trote como de pie."), ECVF_Default);
	if (CVarCrouchWalkAnim->GetInt() != 0)
	{
		if (const ACharacter* Char = Cast<ACharacter>(TryGetPawnOwner()))
		{
			const UMW19MovementComponent* CrouchMove = Cast<UMW19MovementComponent>(Char->GetCharacterMovement());
			if (Char->bIsCrouched && !(CrouchMove && (CrouchMove->IsProne() || CrouchMove->GetMovementState() == EMW19MovementState::Sliding)))
			{
				return (Speed >= WalkSpeedThreshold) ? EMW19LocomotionAnimState::Walk : EMW19LocomotionAnimState::Idle;
			}
		}
	}

	// Sin apuntar, Walk no existe como estado propio: cualquier movimiento ya es Jog
	// (WalkSpeedThreshold acá funciona como "¿se está moviendo?", no como un tier propio).
	// Histéresis: si ya estamos en un estado igual o más rápido, su umbral baja LocomotionHysteresis
	// (hay que frenar un poco más para salir de él que lo que hizo falta para entrar).
	const float SprintT = LiveSprintThreshold > 0.f ? LiveSprintThreshold : SprintSpeedThreshold;
	const float SuperT = LiveSuperSprintThreshold > 0.f ? LiveSuperSprintThreshold : SuperSprintSpeedThreshold;
	const uint8 Cur = static_cast<uint8>(LogicLocoState);
	auto Threshold = [&](float Base, EMW19LocomotionAnimState Tier)
	{
		return Cur >= static_cast<uint8>(Tier) ? Base - LocomotionHysteresis : Base;
	};
	if (bRealSuperSprint && Speed >= Threshold(SuperT, EMW19LocomotionAnimState::SuperSprint)) return EMW19LocomotionAnimState::SuperSprint;
	if (Speed >= Threshold(SprintT, EMW19LocomotionAnimState::Sprint)) return EMW19LocomotionAnimState::Sprint;
	if (Speed >= WalkSpeedThreshold) return EMW19LocomotionAnimState::Jog;
	return EMW19LocomotionAnimState::Idle;
}

void UMW19WeaponAnimInstance::TriggerAction(EMW19WeaponAction NewAction)
{
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-DEBUG] TriggerAction: %s -> %s (t=%.3f)"),
		*UEnum::GetValueAsString(CurrentAction), *UEnum::GetValueAsString(NewAction),
		GetWorld() ? GetWorld()->GetTimeSeconds() : -1.f);

	// Guardamos un "snapshot" de la acción anterior (con dónde había quedado su reloj) para
	// poder crossfadear con ella en vez de saltar directo — ver GetPreviousActionTriplet() y
	// ActionBlendAlpha. Esto reemplaza a un intento anterior de usar Inertialization nativo de
	// Unreal, que no tiene una API pública simple para este caso — este crossfade manual usa
	// solo herramientas que ya veníamos probando (Blend Poses), sin arriesgar otro error de
	// compilación por una función que no puedo confirmar 100% que exista con ese nombre.
	if (NewAction != CurrentAction)
	{
		bInheritActionWeight = IsActionRunning() && ActionWeight > 0.95f;
		auto IsFireFamily = [](EMW19WeaponAction A) { return A == EMW19WeaponAction::Fire || A == EMW19WeaponAction::ADSFire || A == EMW19WeaponAction::ADSFireLast || A == EMW19WeaponAction::FireSettle || A == EMW19WeaponAction::Recoil; };
		// Entre tiros no: el disparo ya tiene su propio crossfade y su calibración.
		// Tampoco en las transiciones de locomoción: sus clips ya arrancan en la pose actual (con inercia el sprint empeoraba 8.5 -> 11 cm).
		// Solo al ENTRAR a una transición (sus clips arrancan en la pose actual); cortarla con ADS, disparo o recarga sí mezcla
		// (sin mezcla: 35 cm en un cuadro apuntando en el aire después del salto del slide).
		const bool bLocoTransition = NewAction == EMW19WeaponAction::LocomotionTransition;
		// Ni entre las fases de la pared (in -> idle -> out): los clips empalman, y el Dead Blending va después del IK final,
		// así que durante sus 0,2 s la mano izquierda se despegaba del arma hasta 6,5 cm al salir de la pared.
		auto IsRetract = [](EMW19WeaponAction A) { return A == EMW19WeaponAction::RetractedIn || A == EMW19WeaponAction::RetractedIdle || A == EMW19WeaponAction::RetractedOut; };
		if (!bLocoTransition && !(IsFireFamily(CurrentAction) && IsFireFamily(NewAction)) && !(IsRetract(CurrentAction) && IsRetract(NewAction))) { bPendingActionInertia = true; }
		PreviousAction = CurrentAction;
		PreviousActionTimeElapsed = ActionTimeElapsed;
		ActionBlendLinear = 0.f;
		ActionBlendAlpha = 0.f;
		ActionBlendDuration = ActionTransitionBlendTime;
	}
	else if (IsActionRunning())
	{
		// La misma acción se reinicia (cada tiro en automático): la "anterior" es esta misma en el
		// punto donde iba, así el crossfade del ABP no salta al frame 0 de golpe.
		// Cadera, fuego sostenido: el clip sigue de largo (no se rebobina) y se queda en el tope hacia el hombro mientras haya
		// tiros (ver NativeUpdateAnimation, cg_fireHoldTime). Antes cada tiro rebobinaba el reloj a 0: el clip no pasaba de
		// ~0,05 s, el peso de la acción oscilaba 0,2-0,68 (medido con cg_autoTest fire+trace) y la animación casi no se veía.
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const bool bSameBurst = Now - FireLastTriggerTime < 0.5; // pasado eso es un tiro suelto: se reproduce el clip de nuevo
		if (NewAction == EMW19WeaponAction::Fire) FireLastTriggerTime = Now;
		if (!bShotMotion && NewAction == EMW19WeaponAction::Fire && bSameBurst && CVarFireHoldTime.GetValueOnGameThread() > 0.f)
		{
			return;
		}
		PreviousAction = CurrentAction;
		PreviousActionTimeElapsed = ActionTimeElapsed;
		ActionBlendLinear = 0.f;
		ActionBlendAlpha = 0.f;
		ActionBlendDuration = ActionRestartBlendTime;

		// En vez de saltar al frame 0, rebobinamos en ActionRestartBlendTime (ver NativeUpdateAnimation).
		if (ActionRestartBlendTime > KINDA_SMALL_NUMBER && ActionTimeElapsed > KINDA_SMALL_NUMBER)
		{
			ActionRewindTarget = 0.f;
			ActionRewindSpeed = ActionTimeElapsed / ActionRestartBlendTime;
			ActionPlayRate = 1.f;
			return;
		}
	}

	FireLastTriggerTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	ActionRewindSpeed = 0.f;
	ActionRealTimeElapsed = 0.f;
	CurrentAction = NewAction;
	ActionTimeElapsed = 0.f;
	ActionPlayRate = 1.f;
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetTripletForAction(EMW19WeaponAction Action) const
{
	if (!CurrentAnimSet)
	{
		return FMW19AnimTriplet();
	}

	switch (Action)
	{
	case EMW19WeaponAction::Fire:          return CurrentAnimSet->Fire;
	case EMW19WeaponAction::ADSFire:       return CurrentAnimSet->ADSFire;
	case EMW19WeaponAction::ADSFireLast:   return CurrentAnimSet->ADSFireLast;
	case EMW19WeaponAction::Recoil:        return CurrentAnimSet->Recoil;
	case EMW19WeaponAction::Reload:        return bReloadADS ? GetADSVariant(CurrentAnimSet->Reload) : CurrentAnimSet->Reload;
	case EMW19WeaponAction::ReloadEmpty:   { const FMW19AnimTriplet E = GetReloadEmptyTriplet(); const FMW19AnimTriplet& H = E.IsValid() ? E : CurrentAnimSet->Reload; return bReloadADS ? GetADSVariant(H) : H; }
	case EMW19WeaponAction::Inspect:       return CurrentAnimSet->Inspect;
	case EMW19WeaponAction::MeleeHit:
	case EMW19WeaponAction::MeleeMiss:
	case EMW19WeaponAction::MeleeFatal:    return GetMeleeTriplet(Action, MeleeVariantIndex);
	case EMW19WeaponAction::Raise:         return CurrentAnimSet->Raise;
	case EMW19WeaponAction::RaiseFirst:    return CurrentAnimSet->RaiseFirst;
	case EMW19WeaponAction::RaiseQuick:    return CurrentAnimSet->RaiseQuick;
	case EMW19WeaponAction::Drop:          return CurrentAnimSet->Drop;
	case EMW19WeaponAction::DropQuick:     return CurrentAnimSet->DropQuick;
	case EMW19WeaponAction::ADSUp:         return CurrentAnimSet->ADSUp;
	case EMW19WeaponAction::ADSDown:       return CurrentAnimSet->ADSDown;
	case EMW19WeaponAction::LocomotionTransition: return LocomotionTransitionTriplet;
	default:
		if (const FMW19AnimTriplet* D = DerivedTriplets.Find(Action)) return *D;
		return FMW19AnimTriplet();
	}
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetCurrentActionTriplet() const
{
	return GetTripletForAction(CurrentAction);
}

// El triplete de la acción ANTERIOR — conectalo a su propio MDA en el AnimGraph, y usá
// GetActionBlendAlpha() como Alpha en un Blend Poses (by float) entre este triplete y el de
// GetCurrentActionTriplet(). Mientras ActionBlendAlpha < 1, todavía estás en pleno crossfade.
FMW19AnimTriplet UMW19WeaponAnimInstance::GetPreviousActionTriplet() const
{
	if (IsMeleeAction(PreviousAction)) return GetMeleeTriplet(PreviousAction, PreviousMeleeVariantIndex);
	return GetTripletForAction(PreviousAction);
}

float UMW19WeaponAnimInstance::GetActionDuration() const
{
	const FMW19AnimTriplet Triplet = GetCurrentActionTriplet();
	const float BaseLength = Triplet.Base ? Triplet.Base->GetPlayLength() : 0.f;
	// En ADSUp/ADSDown la Base es la pose fija de idle (2 frames) y el movimiento real está en las
	// capas (ads_up 0.367 s). Antes la duración salía de la Base: la acción "terminaba" a los 0.067 s
	// de clip, el ads_up casi no se veía y el arma saltaba a la pose de ADS DESPUÉS del zoom.
	// Regla: si la Base es una pose estática (< 0.1 s), la duración es la de la capa más larga.
	if (BaseLength < 0.1f)
	{
		const float L = Triplet.PoseL ? Triplet.PoseL->GetPlayLength() : 0.f;
		const float R = Triplet.PoseR ? Triplet.PoseR->GetPlayLength() : 0.f;
		const float M = CurrentAction == EMW19WeaponAction::LocomotionTransition && Triplet.Recoil ? Triplet.Recoil->GetPlayLength() : 0.f;
		return FMath::Max3(FMath::Max(BaseLength, M), L, R);
	}
	return BaseLength;
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetIdleTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->Idle : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetWalkTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->WalkLoop : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetJogTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->JogLoop : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SprintLoop : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSuperSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SuperSprintLoop : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetWalkToJogTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->WalkToJog : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetWalkToSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->WalkToSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetWalkToSuperSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->WalkToSuperSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetJogToWalkTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->JogToWalk : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetJogToSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->JogToSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetJogToSuperSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->JogToSuperSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSprintToWalkTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SprintToWalk : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSprintToJogTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SprintToJog : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSprintToSuperSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SprintToSuperSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSuperSprintToWalkTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SuperSprintToWalk : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSuperSprintToJogTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SuperSprintToJog : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetSuperSprintToSprintTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->SuperSprintToSprint : FMW19AnimTriplet();
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetADSIdleTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->ADSIdle : FMW19AnimTriplet();
}

bool UMW19WeaponAnimInstance::IsFireAnimationActive() const
{
	auto IsFireAction = [](EMW19WeaponAction Action)
	{
		return Action == EMW19WeaponAction::Fire || Action == EMW19WeaponAction::ADSFire || Action == EMW19WeaponAction::ADSFireLast;
	};
	if (IsFireAction(CurrentAction) && IsActionRunning())
	{
		return true;
	}
	return IsFireAction(PreviousAction) && ActionBlendAlpha < 1.f;
}

bool UMW19WeaponAnimInstance::IsActionRunning() const
{
	return CurrentAction != EMW19WeaponAction::None && ActionTimeElapsed < GetActionDuration();
}

bool UMW19WeaponAnimInstance::IsActionPlaying() const
{
	// Esta es la que lee el ABP para elegir entre la pose de acción y la de locomoción/ADS.
	// Al empezar ADSUp/ADSDown devolvemos false unos milisegundos: así la rama de locomoción/ADS
	// (que no se actualiza mientras la acción tapa todo) alcanza a hacer su blend hip<->ADS por
	// detrás. Si no, ese blend recién arranca cuando termina la acción y el arma hace un "bache"
	// de ~9 cm hacia la pose de cadera y vuelve (medido con cg_autoTest).
	// El PRIMER ADS de la partida necesita más: la rama ADS nunca se actualizó, 0,1 s no le alcanzan y al terminar el clip los
	// brazos volvían 5 cm hacia la cadera, girando ~2,5° (M4 ~5°), y regresaban. Los siguientes usan el tiempo de siempre.
	const float Prime = bAdsBranchWarmed ? ADSBranchPrimeTime : FMath::Max(ADSBranchPrimeTime, 0.2f);
	if ((CurrentAction == EMW19WeaponAction::ADSUp || CurrentAction == EMW19WeaponAction::ADSDown)
		&& ActionRealTimeElapsed < Prime)
	{
		return false;
	}
	// Transiciones de locomoción: devolvemos false un poco ANTES del final, así el ABP empieza a volver
	// al state machine (que ya cruzó al estado nuevo) mientras el clip termina. La pose final del clip
	// coincide con la del estado nuevo, así que el cruce no se nota.
	if (CurrentAction == EMW19WeaponAction::LocomotionTransition && IsActionRunning())
	{
		const float RemainingReal = (GetActionDuration() - ActionTimeElapsed) / FMath::Max(ActionPlayRate, KINDA_SMALL_NUMBER);
		return RemainingReal > LocomotionTransitionBlendOutLead;
	}
	return IsActionRunning() || bActionHolding;
}

void UMW19WeaponAnimInstance::PlayFire(bool bLastRoundInMag)
{
	if (!CurrentAnimSet) return;
	// Cada disparo empuja el codo izquierdo hacia atrás y abajo (el resorte lo devuelve con un rebote).
	AddLeftElbowImpulse(FVector(-1.f, 0.f, -0.5f) * CVarLeftElbowFireKickValue());

	if (bIsAiming)
	{
		if (!bPlayADSFireAction)
		{
			return;
		}
		TriggerAction(bLastRoundInMag && CurrentAnimSet->ADSFireLast.IsValid()
			? EMW19WeaponAction::ADSFireLast
			: EMW19WeaponAction::ADSFire);
	}
	else
	{
		TriggerAction(EMW19WeaponAction::Fire);
	}
}

void UMW19WeaponAnimInstance::PlayRecoil()
{
	// A propósito NO llama a TriggerAction() — eso pisaría CurrentAction (Fire, Reload, lo
	// que sea) con Recoil, perdiendo la pose base. Recoil vive en su propia línea de tiempo,
	// para blendearse ADITIVAMENTE encima de lo que sea que esté pasando.
	RecoilTimeElapsed = 0.f;
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetRecoilTriplet() const
{
	return CurrentAnimSet ? CurrentAnimSet->Recoil : FMW19AnimTriplet();
}

bool UMW19WeaponAnimInstance::IsRecoilPlaying() const
{
	const FMW19AnimTriplet Triplet = GetRecoilTriplet();

	// Priorizamos PoseL/PoseR sobre Base a propósito: en tu configuración, Base = Idle (solo
	// referencia posicional de brazos/arma/cámara, normalmente un loop largo) y PoseL = el
	// clip real de recoil. Si usáramos la duración de Base, el recoil quedaría "activo" por
	// muchísimo más tiempo del que dura el kick real (o al revés, según cómo esté armado el
	// idle) — con esto, la duración siempre sale del clip que realmente tiene el contenido.
	const UAnimSequence* DurationSource = Triplet.PoseL ? Triplet.PoseL : (Triplet.PoseR ? Triplet.PoseR : Triplet.Base);
	const float Duration = DurationSource ? DurationSource->GetPlayLength() : 0.f;
	return RecoilTimeElapsed < Duration;
}

void UMW19WeaponAnimInstance::PlayReload(float TargetDuration, bool bEmpty, bool bADS)
{
	// Recarga en ADS (video 2026-12-02 03-11-31, Kastov 26,8-30 s y M4 57,6-59,6 s): la vista sigue apuntando y los
	// brazos usan el clip <recarga>_ads de IW (el arma baja un poco y se inclina mientras la mano va al cargador).
	bReloadADS = bADS && CVarReloadADS.GetValueOnGameThread() != 0;
	ReloadTargetDuration = TargetDuration;
	TriggerAction(bEmpty && GetReloadEmptyTriplet().IsValid() ? EMW19WeaponAction::ReloadEmpty : EMW19WeaponAction::Reload);

	const float ClipLength = GetActionDuration();
	if (TargetDuration > KINDA_SMALL_NUMBER && ClipLength > KINDA_SMALL_NUMBER)
	{
		ActionPlayRate = ClipLength / TargetDuration;
	}
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetADSVariant(const FMW19AnimTriplet& Hip) const
{
	if (!Hip.Base) return Hip;
	TObjectPtr<UAnimSequence>* Found = ADSVariantCache.Find(Hip.Base);
	if (!Found)
	{
		// El ABP llama a esto desde los hilos de animación: ahí no se carga ni se toca el caché (ResolveReloadClips ya lo llenó).
		if (!IsInGameThread()) return Hip;
		// /Game/.../vm_xxx_reload.vm_xxx_reload -> /Game/.../vm_xxx_reload_ads.vm_xxx_reload_ads
		const FString Name = Hip.Base->GetName() + TEXT("_ads");
		const FString Path = FPaths::GetPath(Hip.Base->GetPathName()) / Name + TEXT(".") + Name;
		UAnimSequence* ADS = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogKeeper, Display, TEXT("[ANIM] Recarga en ADS: %s -> %s"), *Path, ADS ? TEXT("OK") : TEXT("no encontrada (se usa la de cadera)"));
		Found = &ADSVariantCache.Add(Hip.Base, ADS);
	}
	if (!*Found) return Hip;
	FMW19AnimTriplet R = Hip;
	R.Base = *Found;
	// AnyThread: con GetValueOnGameThread saltaba un ensure la primera vez que se recargaba apuntando, y el reporte del error
	// congelaba el juego ~14 s (una sola vez por sesión: el primer cargador vacío en ADS).
	if (CVarReloadADSLayers.GetValueOnAnyThread() == 0) { R.PoseL = nullptr; R.PoseR = nullptr; }
	return R;
}

void UMW19WeaponAnimInstance::PlayInspect()
{
	// Apretar inspect de nuevo mientras se inspecciona no hace nada (antes rebobinaba el clip: salto de 20-30 cm en un cuadro).
	if (CurrentAction == EMW19WeaponAction::Inspect && IsActionRunning()) return;
	// Ni esprintando, deslizándose o en el aire: se cortaría en el cuadro siguiente.
	if (IsInspectBlockedByMovement()) return;
	TriggerAction(EMW19WeaponAction::Inspect);
}

void UMW19WeaponAnimInstance::CutSprint(float Seconds)
{
	const EMW19LocomotionAnimState From = LogicLocoState;
	if (From != EMW19LocomotionAnimState::Sprint && From != EMW19LocomotionAnimState::SuperSprint) return;
	bSprintCutByFire = true;
	LogicLocoState = EMW19LocomotionAnimState::Jog;
	LocomotionStateTime = 0.f;
	if (AirTime > 0.f || bIsAiming || GestureWeight > 0.f || bSlideActive) return;
	// Entrando al sprint (jog -> sprint a medio camino) no hay clip de vuelta desde esa pose: mezcla corta.
	const bool bEntering = CurrentAction == EMW19WeaponAction::LocomotionTransition && IsActionRunning();
	if (bEntering) CurrentAction = EMW19WeaponAction::None;
	else TryPlayLocomotionTransition(From, EMW19LocomotionAnimState::Jog);
	if (!bEntering && CurrentAction == EMW19WeaponAction::LocomotionTransition && GetActionDuration() > 0.f)
	{
		ActionPlayRate = FMath::Max(ActionPlayRate, GetActionDuration() / FMath::Max(Seconds, 0.05f));
	}
	else
	{
		bPendingActionInertia = true;
		PendingInertiaDuration = FMath::Max(Seconds, 0.05f);
	}
}

bool UMW19WeaponAnimInstance::IsInspectBlockedByMovement() const
{
	return LogicLocoState == EMW19LocomotionAnimState::Sprint || LogicLocoState == EMW19LocomotionAnimState::SuperSprint
		|| bSlideActive || AirTime > 0.f;
}

void UMW19WeaponAnimInstance::PlayMeleeHit(int32 VariantIndex)
{
	PlayMelee(EMW19MeleeOutcome::Hit, VariantIndex);
}

const TArray<FMW19AnimTriplet>* UMW19WeaponAnimInstance::GetMeleeVariants(EMW19MeleeOutcome Outcome) const
{
	if (!CurrentAnimSet) return nullptr;
	const TArray<FMW19AnimTriplet>& Miss = CurrentAnimSet->MeleeMissVariants;
	const TArray<FMW19AnimTriplet>& Fatal = CurrentAnimSet->MeleeFatalVariants;
	const TArray<FMW19AnimTriplet>& Hit = CurrentAnimSet->MeleeHitVariants;
	if (Outcome == EMW19MeleeOutcome::Miss && Miss.Num()) return &Miss;
	if (Outcome == EMW19MeleeOutcome::Fatal && Fatal.Num()) return &Fatal;
	return Hit.Num() ? &Hit : (Miss.Num() ? &Miss : nullptr);
}

int32 UMW19WeaponAnimInstance::GetMeleeVariantCount(EMW19MeleeOutcome Outcome) const
{
	const TArray<FMW19AnimTriplet>* V = GetMeleeVariants(Outcome);
	return V ? V->Num() : 0;
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetMeleeTriplet(EMW19WeaponAction Action, int32 Variant) const
{
	const TArray<FMW19AnimTriplet>* V = GetMeleeVariants(Action == EMW19WeaponAction::MeleeFatal ? EMW19MeleeOutcome::Fatal
		: (Action == EMW19WeaponAction::MeleeMiss ? EMW19MeleeOutcome::Miss : EMW19MeleeOutcome::Hit));
	return V && V->IsValidIndex(Variant) ? (*V)[Variant] : FMW19AnimTriplet();
}

int32 UMW19WeaponAnimInstance::PlayMelee(EMW19MeleeOutcome Outcome, int32 VariantIndex)
{
	const int32 Num = GetMeleeVariantCount(Outcome);
	if (Num == 0) return -1;
	const int32 Variant = VariantIndex >= 0 && VariantIndex < Num ? VariantIndex : FMath::RandRange(0, Num - 1);
	const EMW19WeaponAction Which = Outcome == EMW19MeleeOutcome::Fatal ? EMW19WeaponAction::MeleeFatal
		: (Outcome == EMW19MeleeOutcome::Miss ? EMW19WeaponAction::MeleeMiss : EMW19WeaponAction::MeleeHit);
	const bool bChained = IsMeleeAction(CurrentAction);
	PreviousMeleeVariantIndex = MeleeVariantIndex;
	MeleeVariantIndex = Variant;
	if (bChained && CurrentAction == Which)
	{
		// Golpe tras golpe con la misma acción: TriggerAction rebobinaría el clip. Se arranca de cero y la mezcla inercial parte
		// de la pose en la que quedaron las manos.
		const bool bRunning = IsActionRunning() && ActionWeight > 0.95f;
		CurrentAction = EMW19WeaponAction::None;
		TriggerAction(Which);
		bInheritActionWeight = bRunning;
		bPendingActionInertia = true;
		return Variant;
	}
	TriggerAction(Which);
	return Variant;
}

void UMW19WeaponAnimInstance::ForceReadyState()
{
	// Directo a None, sin pasar por TriggerAction — no queremos ningún log/efecto asociado a
	// disparar una acción real, es simplemente "no hay ninguna acción reproduciéndose".
	CurrentAction = EMW19WeaponAction::None;
	ActionTimeElapsed = 0.f;
}

void UMW19WeaponAnimInstance::PlayRaise(bool bFirstEquip, bool bQuick)
{
	if (!CurrentAnimSet) return;

	if (bFirstEquip && CurrentAnimSet->RaiseFirst.IsValid())
	{
		TriggerAction(EMW19WeaponAction::RaiseFirst);
	}
	else if (bQuick && CurrentAnimSet->RaiseQuick.IsValid())
	{
		TriggerAction(EMW19WeaponAction::RaiseQuick);
	}
	else
	{
		TriggerAction(EMW19WeaponAction::Raise);
	}
}

void UMW19WeaponAnimInstance::PlayDrop(bool bQuick)
{
	if (!CurrentAnimSet) return;

	if (bQuick && CurrentAnimSet->DropQuick.IsValid())
	{
		TriggerAction(EMW19WeaponAction::DropQuick);
	}
	else
	{
		TriggerAction(EMW19WeaponAction::Drop);
	}
}

void UMW19WeaponAnimInstance::SetIsAiming(bool bNewIsAiming)
{
	bIsAiming = bNewIsAiming;

	if (bNewIsAiming == bWasAimingLastFrame)
	{
		return;
	}
	bWasAimingLastFrame = bNewIsAiming;

	if (!CurrentAnimSet) return;

	// Apuntar o dejar de apuntar en medio de una recarga: no se dispara ADSUp/ADSDown (cortarían la recarga); se pasa a
	// la otra variante del clip (cadera <-> _ads) en el mismo punto de avance y con el mismo tiempo total.
	if ((CurrentAction == EMW19WeaponAction::Reload || CurrentAction == EMW19WeaponAction::ReloadEmpty) && IsActionRunning()
		&& CVarReloadADS.GetValueOnGameThread() != 0)
	{
		const float OldLen = GetActionDuration();
		const float Frac = OldLen > KINDA_SMALL_NUMBER ? ActionTimeElapsed / OldLen : 0.f;
		bReloadADS = bNewIsAiming;
		const float NewLen = GetActionDuration();
		ActionTimeElapsed = Frac * NewLen;
		if (ReloadTargetDuration > KINDA_SMALL_NUMBER && NewLen > KINDA_SMALL_NUMBER) ActionPlayRate = NewLen / ReloadTargetDuration;
		bPendingActionInertia = true; // mezcla inercial entre las dos variantes (sin el salto de pose)
		return;
	}

	if (bNewIsAiming)
	{
		// Blindaje EXTRA (además del chequeo de arriba): pase lo que pase con cuántas veces se
		// llegue a llamar esta función, ADSUp no se re-dispara si YA es la acción actual. Esto
		// hace imposible que la animación se reinicie en bucle mientras se mantiene apretado
		// el botón de apuntar, sin importar la causa de las llamadas repetidas.
		if (CurrentAction != EMW19WeaponAction::ADSUp)
		{
			TriggerAction(EMW19WeaponAction::ADSUp);
			ApplyADSPlayRate();
		}
	}
	else
	{
		bAdsBranchWarmed = true; // ya hubo un ADS: la rama del ABP está inicializada (ver IsActionPlaying)
		if (CurrentAction != EMW19WeaponAction::ADSDown)
		{
			TriggerAction(EMW19WeaponAction::ADSDown);
			ApplyADSPlayRate();
		}
	}
}

// ---------------- IK DE MANOS ----------------

// Calcula el transform (world space) al que hay que mandar el hueso de la MUÑECA (no el tag)
// para que el hueso CHICO hijo (el tag) termine exactamente en DesiredTagWorld — corrige el
// offset fijo entre ambos, leído en vivo de la pose actual (antes de aplicar el IK).
static FTransform ComputeWristEffectorFromTagTarget(
	USkeletalMeshComponent* ArmsMesh, FName WristBoneName, FName TagBoneName, const FTransform& DesiredTagWorld)
{
	if (!ArmsMesh || !ArmsMesh->DoesSocketExist(WristBoneName) || !ArmsMesh->DoesSocketExist(TagBoneName))
	{
		return DesiredTagWorld; // sin datos para corregir, devolvemos el target crudo
	}

	const FTransform CurrentWristWorld = ArmsMesh->GetSocketTransform(WristBoneName);
	const FTransform CurrentTagWorld = ArmsMesh->GetSocketTransform(TagBoneName);

	// Offset local del tag relativo a la muñeca, en la pose actual: TagWorld = Local * WristWorld
	// (misma convención que usa el motor para componer huesos padre-hijo) => Local = TagWorld * WristWorld^-1
	const FTransform WristToTagLocal = CurrentTagWorld * CurrentWristWorld.Inverse();

	// Despejamos la muñeca deseada de: DesiredTagWorld = WristToTagLocal * DesiredWristWorld
	// => DesiredWristWorld = WristToTagLocal^-1 * DesiredTagWorld
	return WristToTagLocal.Inverse() * DesiredTagWorld;
}

FTransform UMW19WeaponAnimInstance::GetLeftHandIKEffectorTransform() const
{
	const ACharacter* OwnerCharacter = Cast<ACharacter>(TryGetPawnOwner());
	const AMW19Character* Character = Cast<AMW19Character>(OwnerCharacter);
	if (!Character || !Character->CurrentWeapon || !Character->FirstPersonArmsMesh)
	{
		return FTransform::Identity;
	}

	const FTransform DesiredTagWorld = Character->CurrentWeapon->GetLeftHandIKTransform();
	return ComputeWristEffectorFromTagTarget(
		Character->FirstPersonArmsMesh, LeftWristBoneName, LeftWristTagBoneName, DesiredTagWorld);
}

FTransform UMW19WeaponAnimInstance::GetRightHandIKEffectorTransform() const
{
	const ACharacter* OwnerCharacter = Cast<ACharacter>(TryGetPawnOwner());
	const AMW19Character* Character = Cast<AMW19Character>(OwnerCharacter);
	if (!Character || !Character->CurrentWeapon || !Character->FirstPersonArmsMesh)
	{
		return FTransform::Identity;
	}

	const FTransform DesiredTagWorld = Character->CurrentWeapon->GetRightHandIKTransform();
	return ComputeWristEffectorFromTagTarget(
		Character->FirstPersonArmsMesh, RightWristBoneName, RightWristTagBoneName, DesiredTagWorld);
}

// ---------------- TIEMPO DE ADS DEL ARMA ----------------

void UMW19WeaponAnimInstance::ApplyADSPlayRate()
{
	// Ajusta la velocidad del clip ADSUp/ADSDown para que dure lo mismo que el ADS de la cámara
	// (tiempo de ADS del Data Asset del arma). Sin tiempo definido, el clip va a velocidad normal.
	const float ClipLength = GetActionDuration();
	if (ADSTargetDuration > KINDA_SMALL_NUMBER && ClipLength > KINDA_SMALL_NUMBER)
	{
		ActionPlayRate = ClipLength / ADSTargetDuration;
	}
}

void UMW19WeaponAnimInstance::TryPlayLocomotionTransition(EMW19LocomotionAnimState From, EMW19LocomotionAnimState To)
{
	UE_LOG(LogKeeper, Verbose, TEXT("[LOCO] %d -> %d (accion %d, t=%.2f/%.2f)"), (int32)From, (int32)To, (int32)CurrentAction, ActionTimeElapsed, GetActionDuration());
	if (!bPlayLocomotionTransitions || !CurrentAnimSet)
	{
		return;
	}

	// No pisamos acciones "de verdad" (disparo, recarga, ADS...) ni una transición de locomoción en
	// curso: cambiar de clip a mitad de camino salta de pose (medido: hasta 36 cm en un frame), porque
	// el ABP no mezcla una acción con la siguiente. Al terminar, el state machine ya está en el estado nuevo.
	if (IsActionRunning())
	{
		return;
	}

	using S = EMW19LocomotionAnimState;
	const bool bFromSprint = From == S::Sprint;
	const bool bFromSuper = From == S::SuperSprint;
	const bool bFromMove = From == S::Idle || From == S::Walk || From == S::Jog;
	const bool bToMove = To == S::Idle || To == S::Walk || To == S::Jog;

	// ¿Está frenando? (soltó el movimiento: sin aceleración). Al frenar la velocidad baja pasando por
	// super -> sprint -> jog -> idle en pocos frames; si no lo detectamos se elige el clip del primer
	// escalón (p. ej. super->sprint) y el arma termina en la pose equivocada.
	bool bStoppingInput = false;
	if (const ACharacter* Char = Cast<ACharacter>(TryGetPawnOwner()))
	{
		if (const UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			bStoppingInput = Move->GetCurrentAcceleration().IsNearlyZero();
		}
	}

	const UWeaponAnimSet* Set = CurrentAnimSet;
	const FMW19AnimTriplet* Clip = nullptr;
	// Al frenar desde sprint. cg_sprintStopClip elige: 0 = sprint_to_jog, 1 = sprint_to_walk (por defecto), 2 = ninguno.
	static IConsoleVariable* CVarStopClip = IConsoleManager::Get().RegisterConsoleVariable(TEXT("cg_sprintStopClip"), 1, TEXT("Clip al frenar desde sprint: 0 = sprint_to_jog, 1 = sprint_to_walk, 2 = ninguno."), ECVF_Default);
	const int32 StopClip = CVarStopClip->GetInt();
	if (bStoppingInput && bFromSprint)           Clip = StopClip == 2 ? nullptr : (StopClip == 1 ? &Set->SprintToWalk : &Set->SprintToJog);
	else if (bStoppingInput && bFromSuper)       Clip = &Set->SuperSprintToWalk;
	else if (bFromMove && To == S::Sprint)       Clip = &Set->JogToSprint;
	else if (bFromMove && To == S::SuperSprint)  Clip = &Set->JogToSuperSprint;
	else if (bFromSprint && To == S::SuperSprint) Clip = &Set->SprintToSuperSprint;
	else if (bFromSuper && To == S::Sprint)      Clip = &Set->SuperSprintToSprint;
	// Al frenar del todo usamos la variante "a caminar", que termina más cerca de la pose quieta.
	else if (bFromSprint && bToMove)             Clip = (To == S::Jog) ? &Set->SprintToJog : &Set->SprintToWalk;
	else if (bFromSuper && bToMove)              Clip = (To == S::Jog) ? &Set->SuperSprintToJog : &Set->SuperSprintToWalk;

	if (!Clip || !Clip->PoseL)
	{
		return;
	}

	// Estado en el que TERMINA el clip (los *_to_walk terminan en la pose de movimiento/quieto).
	S EndState = To;
	if (Clip == &Set->SprintToWalk || Clip == &Set->SuperSprintToWalk) EndState = S::Idle;
	else if (Clip == &Set->SprintToJog || Clip == &Set->SuperSprintToJog) EndState = S::Jog;
	else if (Clip == &Set->JogToSprint || Clip == &Set->SuperSprintToSprint) EndState = S::Sprint;
	else if (Clip == &Set->JogToSuperSprint || Clip == &Set->SprintToSuperSprint) EndState = S::SuperSprint;

	// Offset del estado de destino en la capa 1 (se cruza con el de origen, ver GetActionLayerWeight).
	const FMW19AnimTriplet* Target = nullptr;
	switch (EndState)
	{
	case S::Sprint:      Target = &Set->SprintLoop; break;
	case S::SuperSprint: Target = &Set->SuperSprintLoop; break;
	case S::Jog:         Target = &Set->JogLoop; break;
	case S::Walk:        Target = &Set->WalkLoop; break;
	// Los clips *_to_walk terminan en la pose de caminar: su offset es el del walk (el PoseR de Idle
	// es pose_r, una pose de mano, no un offset, y mezclarlo deformaba el arma hacia arriba).
	default:             Target = &Set->WalkLoop; break;
	}

	LastTransitionTarget = EndState;
	TransitionDisplayState = (CurrentAction == EMW19WeaponAction::LocomotionTransition && !IsActionPlaying()) ? LocomotionState : From;
	LocomotionTransitionTriplet = *Clip;
	LocomotionTransitionTriplet.Recoil = Clip->PoseL;
	LocomotionTransitionTriplet.PoseL = Clip->PoseR;
	LocomotionTransitionTriplet.PoseR = Target ? Target->PoseR : nullptr;
	// Offset de ORIGEN: el del estado real del que salimos. En el AnimSet de la Kastov los clips
	// sprint_to_* traen el offset del SUPER sprint, y eso subía el arma vertical al frenar
	// de un sprint normal (el usuario lo veía como "se dispara el super sprint").
	{
		const FMW19AnimTriplet* FromLoop = bFromSuper ? &Set->SuperSprintLoop : (bFromSprint ? &Set->SprintLoop : &Set->JogLoop);
		if (FromLoop->PoseR) { LocomotionTransitionTriplet.PoseL = FromLoop->PoseR; }
	}
	// Si la acción anterior (p. ej. un disparo) todavía se está desvaneciendo, la transición la reemplaza de golpe: con
	// inercia (medido sin ella: 13 cm en un cuadro al esprintar justo después de disparar).
	const bool bPrevStillVisible = CurrentAction != EMW19WeaponAction::None && CurrentAction != EMW19WeaponAction::LocomotionTransition && ActionWeight > 0.05f;
	// Forzamos que TriggerAction lo trate como acción nueva (no como "repetición" que rebobina).
	CurrentAction = EMW19WeaponAction::None;
	if (bPrevStillVisible) bPendingActionInertia = true;
	TriggerAction(EMW19WeaponAction::LocomotionTransition);
	const bool bEntering = bFromMove && (To == S::Sprint || To == S::SuperSprint);
	ActionPlayRate = FMath::Max(bEntering ? LocomotionTransitionPlayRate : LocomotionTransitionOutPlayRate, 0.1f);
}

FMW19AnimTriplet UMW19WeaponAnimInstance::GetReloadEmptyTriplet() const
{
	if (!CurrentAnimSet)
	{
		return FMW19AnimTriplet();
	}
	if (CurrentAnimSet->ReloadEmpty.IsValid())
	{
		return CurrentAnimSet->ReloadEmpty;
	}
	if (DerivedReloadEmptySet != CurrentAnimSet)
	{
		if (!IsInGameThread()) return FMW19AnimTriplet(); // ver ResolveReloadClips
		DerivedReloadEmptySet = CurrentAnimSet;
		DerivedReloadEmpty = FMW19AnimTriplet();
		const FMW19AnimTriplet& R = CurrentAnimSet->Reload;
		if (R.Base)
		{
			// /Game/.../vm_xxx_reload.vm_xxx_reload -> /Game/.../vm_xxx_reload_empty.vm_xxx_reload_empty
			const FString Name = R.Base->GetName() + TEXT("_empty");
			const FString Path = FPaths::GetPath(R.Base->GetPathName()) / Name + TEXT(".") + Name;
			if (UAnimSequence* Empty = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				DerivedReloadEmpty = R;
				DerivedReloadEmpty.Base = Empty;
			}
			UE_LOG(LogKeeper, Display, TEXT("[ANIM] Recarga en vacío: %s -> %s"), *Path, DerivedReloadEmpty.IsValid() ? TEXT("OK") : TEXT("no encontrada (se usa Reload)"));
		}
	}
	return DerivedReloadEmpty;
}

void UMW19WeaponAnimInstance::ResolveReloadClips()
{
	if (!CurrentAnimSet || ResolvedReloadSet == CurrentAnimSet)
	{
		return;
	}
	ResolvedReloadSet = CurrentAnimSet;
	GetADSVariant(CurrentAnimSet->Reload);
	GetADSVariant(GetReloadEmptyTriplet());
}

void UMW19WeaponAnimInstance::EnsureDerivedTriplets() const
{
	if (!CurrentAnimSet || DerivedTripletsSet == CurrentAnimSet)
	{
		return;
	}
	DerivedTripletsSet = CurrentAnimSet;
	DerivedTriplets.Reset();
	DerivedClipsHold.Reset();
	const FMW19AnimTriplet& R = CurrentAnimSet->Reload; // el cuchillo y los puños no tienen: solo les tocan los gestos del slide
	// vm_p04_ar_akilo_reload -> prefijo vm_p04_ar_akilo
	FString Prefix = R.Base ? R.Base->GetName() : FString();
	Prefix.RemoveFromEnd(TEXT("_reload"));
	const FString Folder = R.Base ? FPaths::GetPath(R.Base->GetPathName()) : FString();
	const TPair<EMW19WeaponAction, const TCHAR*> Map[] = {
		{ EMW19WeaponAction::FireSettle, TEXT("fire_settle") },
		{ EMW19WeaponAction::RetractedIn, TEXT("retracted_in") },
		{ EMW19WeaponAction::RetractedIdle, TEXT("retracted_idle") },
		{ EMW19WeaponAction::RetractedOut, TEXT("retracted_out") },
		{ EMW19WeaponAction::SelectSemiOn, TEXT("selectsemi_on") },
		{ EMW19WeaponAction::SelectSemiOff, TEXT("selectsemi_off") },
		{ EMW19WeaponAction::SelectSemiOnADS, TEXT("selectsemi_on_ads") },
		{ EMW19WeaponAction::SelectSemiOffADS, TEXT("selectsemi_off_ads") },
	};
	FString Found;
	for (const auto& E : Map)
	{
		if (!R.Base) break;
		const FString Name = Prefix + TEXT("_") + E.Value;
		if (UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *(Folder / Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			FMW19AnimTriplet T = R;
			T.Base = Clip;
			DerivedTriplets.Add(E.Key, T);
			DerivedClipsHold.Add(Clip);
			Found += Name + TEXT(" ");
		}
	}
	// Slide: gesto del brazo izquierdo (capa L) + brazo derecho con el arma (_rhand, capa R) sobre el idle del arma.
	{
		const TPair<EMW19WeaponAction, const TCHAR*> Gestures[] = {
			{ EMW19WeaponAction::SlideIn, TEXT("vm_gesture_default_slide_in") },
			{ EMW19WeaponAction::SlideLoop, TEXT("vm_gesture_default_slide_loop") },
			{ EMW19WeaponAction::SlideOut, TEXT("iw8_vm_gesture_slide_out") },
		};
		for (const auto& G : Gestures)
		{
			const FString Dir = TEXT("/Game/_main/placeholder/anim/gesture/");
			UAnimSequence* Left = LoadObject<UAnimSequence>(nullptr, *(Dir + G.Value + TEXT(".") + G.Value), nullptr, LOAD_NoWarn | LOAD_Quiet);
			const FString RName = FString(G.Value) + TEXT("_rhand");
			UAnimSequence* Right = LoadObject<UAnimSequence>(nullptr, *(Dir + RName + TEXT(".") + RName), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Left && CurrentAnimSet->Idle.Base)
			{
				FMW19AnimTriplet T;
				T.Base = CurrentAnimSet->Idle.Base;
				T.PoseL = Left;
				T.PoseR = Right;
				DerivedTriplets.Add(G.Key, T);
				DerivedClipsHold.Add(Left);
				if (Right) DerivedClipsHold.Add(Right);
				Found += FString(G.Value) + TEXT(" ");
			}
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[ANIM] Clips extra encontrados: %s"), Found.IsEmpty() ? TEXT("ninguno") : *Found);
}

void UMW19WeaponAnimInstance::PlayAction(EMW19WeaponAction Action, float PlayRate)
{
	EnsureDerivedTriplets();
	TriggerAction(Action);
	ActionPlayRate = FMath::Max(PlayRate, 0.05f);
}

// ---------------- Codo izquierdo con retraso ----------------
static TAutoConsoleVariable<float> CVarLeftPinStretch(TEXT("cg_leftPinStretch"), 1.f, TEXT("Estiramiento máximo del brazo izquierdo en el IK que pega la mano al arma (1 = sin estirar). Probado 1,15: no cambiaba nada, el despegue venía de la mezcla inercial (lo corrige MW19ArmsMeshComponent)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLag(TEXT("cg_leftElbowLag"), 1.f,
	TEXT("Intensidad del retraso del codo/antebrazo izquierdo (la mano sigue pegada al arma por IK). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLagTurn(TEXT("cg_leftElbowLagTurn"), 0.09f,
	TEXT("cm de desplazamiento del objetivo del codo por cada grado/s de giro de cámara."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLagMove(TEXT("cg_leftElbowLagMove"), 0.012f,
	TEXT("cm de desplazamiento del objetivo del codo por cada cm/s de velocidad lateral/vertical."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLagFreq(TEXT("cg_leftElbowLagFreq"), 5.f,
	TEXT("Frecuencia (Hz) del resorte del codo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLagDamping(TEXT("cg_leftElbowLagDamping"), 0.45f,
	TEXT("Amortiguación del resorte del codo (1 = sin rebote, menos = con rebote/follow-through)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowLagMax(TEXT("cg_leftElbowLagMax"), 20.f,
	TEXT("Desplazamiento máximo (cm) del objetivo del codo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftElbowFireKick(TEXT("cg_leftElbowFireKick"), 60.f,
	TEXT("Impulso (cm/s) que le da cada disparo al codo izquierdo."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarLeftElbowPitchDown(TEXT("cg_leftElbowPitchDown"), TEXT("0 0 0"),
	TEXT("Corrimiento (cm, espacio del codo) del objetivo del codo izquierdo mirando abajo del todo."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarLeftElbowPitchUp(TEXT("cg_leftElbowPitchUp"), TEXT("0 0 0"),
	TEXT("Corrimiento (cm, espacio del codo) del objetivo del codo izquierdo mirando arriba del todo."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarLeftHandPin(TEXT("cg_leftHandPin"), 1,
	TEXT("1 = el IK final clava la mano izquierda al agarre guardado (sprint, transiciones, pared); 0 = solo al mirar abajo."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarLeftShoulderPitchDown(TEXT("cg_leftShoulderPitchDown"), TEXT("20 0 -25"),
	TEXT("Rotación aditiva (grados pitch yaw roll, espacio del hueso) de j_shoulder_le mirando abajo del todo (la mano sigue en el arma por el IK)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarLeftElbowDebug(TEXT("cg_leftElbowDebug"), 0,
	TEXT("1 = log del offset del codo izquierdo."), ECVF_Default);

void UMW19WeaponAnimInstance::UpdateLeftElbowLag(float DeltaSeconds)
{
	if (!bLeftIKSearched)
	{
		bLeftIKSearched = true;
		if (const IAnimClassInterface* ClassInterface = IAnimClassInterface::GetFromClass(GetClass()))
		{
			for (const FStructProperty* Prop : ClassInterface->GetAnimNodeProperties())
			{
				if (Prop && Prop->Struct && Prop->Struct->IsChildOf(FAnimNode_ModifyBone::StaticStruct()))
				{
					FAnimNode_ModifyBone* MB = Prop->ContainerPtrToValuePtr<FAnimNode_ModifyBone>(this);
					if (MB && MB->BoneToModify.BoneName == FName(TEXT("j_shoulder_le"))) LeftShoulderNode = MB;
					if (MB && MB->BoneToModify.BoneName == FName(TEXT("j_wrist_le")) && MB->Translation.Equals(FVector(0.0, 0.0, 0.123), 1e-4)) LeftWristFix = MB; // solo el nodo nuestro (marca en Translation)
				}
				if (Prop && Prop->Struct && Prop->Struct->IsChildOf(FAnimNode_TwoBoneIK::StaticStruct()))
				{
					FAnimNode_TwoBoneIK* Node = Prop->ContainerPtrToValuePtr<FAnimNode_TwoBoneIK>(this);
					if (Node && Node->IKBone.BoneName == FName(TEXT("j_wrist_le")) && Node->EffectorLocationSpace == BCS_BoneSpace)
					{
						LeftFinalIK = Node;
						// La mano pegada al arma tiene que llegar siempre: con el brazo justo (transiciones de sprint) el IK sin estirar
						// dejaba la muñeca hasta 6,5 cm corta del agarre durante 2-3 cuadros (Scripts/anim/hand_glue_check.ps1).
						if (CVarLeftPinStretch.GetValueOnGameThread() > 1.f) { Node->bAllowStretching = true; Node->StartStretchRatio = 1.f; Node->MaxStretchScale = CVarLeftPinStretch.GetValueOnGameThread(); }
					}
					else if (Node && Node->IKBone.BoneName == FName(TEXT("j_wrist_le")))
					{
						LeftIKNode = Node;
						LeftIKBaseJointTarget = Node->JointTargetLocation;
					}
				}
			}
		}
		UE_LOG(LogKeeper, Display, TEXT("[ELBOW] nodo IK de la mano izquierda %s, hombro %s"), LeftIKNode ? TEXT("encontrado") : TEXT("no encontrado"), LeftShoulderNode ? TEXT("encontrado") : TEXT("no encontrado"));
	}
	if (!LeftIKNode || DeltaSeconds <= 0.f)
	{
		return;
	}

	const APawn* Pawn = TryGetPawnOwner();
	const FRotator Ctrl = Pawn ? Pawn->GetControlRotation() : FRotator::ZeroRotator;
	FVector Target = FVector::ZeroVector;
	const float Strength = FMath::Max(CVarLeftElbowLag.GetValueOnGameThread(), 0.f);
	if (Pawn && Strength > 0.f)
	{
		if (bLastControlRotValid)
		{
			const float YawRate = FRotator::NormalizeAxis(Ctrl.Yaw - LastControlRot.Yaw) / DeltaSeconds;
			const float PitchRate = FRotator::NormalizeAxis(Ctrl.Pitch - LastControlRot.Pitch) / DeltaSeconds;
			const float KT = CVarLeftElbowLagTurn.GetValueOnGameThread();
			// El codo se queda atrás del giro: girando a la derecha, el objetivo se corre a la izquierda.
			Target += FVector(0.f, -YawRate * KT, -PitchRate * KT);
		}
		const FVector LocalVel = Pawn->GetActorTransform().InverseTransformVector(Pawn->GetVelocity());
		const float KM = CVarLeftElbowLagMove.GetValueOnGameThread();
		Target += FVector(-LocalVel.X * KM * 0.5f, -LocalVel.Y * KM, -LocalVel.Z * KM);
		const float Max = CVarLeftElbowLagMax.GetValueOnGameThread();
		Target = Target.GetClampedToMaxSize(Max) * Strength;
		// El arma comprimida contra el cuerpo por el retroceso (resorte del viewmodel, cm hacia atrás): el codo de
		// apoyo se abre y baja para absorberlo, mientras la mano sigue en el guardamanos por el IK.
		Target += FVector(-1.f, 0.f, -0.5f) * RecoilCompressionCm;
	}
	// Pose del codo según el pitch (mirando abajo del todo el brazo izquierdo cruza desde abajo-izquierda, como en MW).
	if (Pawn)
	{
		const float P = FRotator::NormalizeAxis(Ctrl.Pitch);
		const float PitchOn = 1.f - GetInspectPitchOff(); // inspección: sin correcciones por pitch
		const float WDown = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(-P / 90.f, 0.f, 1.f)) * PitchOn;
		const float WUp = FMath::SmoothStep(0.35f, 1.f, FMath::Clamp(P / 90.f, 0.f, 1.f)) * PitchOn;
		FVector Vd = FVector::ZeroVector, Vu = FVector::ZeroVector;
		{
			TArray<FString> S; CVarLeftElbowPitchDown.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(S);
			if (S.Num() == 3) Vd = FVector(FCString::Atof(*S[0]), FCString::Atof(*S[1]), FCString::Atof(*S[2]));
		}
		{
			TArray<FString> S; CVarLeftElbowPitchUp.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(S);
			if (S.Num() == 3) Vu = FVector(FCString::Atof(*S[0]), FCString::Atof(*S[1]), FCString::Atof(*S[2]));
		}
		Target += Vd * WDown + Vu * WUp;
		if (LeftShoulderNode)
		{
			TArray<FString> S; CVarLeftShoulderPitchDown.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(S);
			const FVector R = S.Num() == 3 ? FVector(FCString::Atof(*S[0]), FCString::Atof(*S[1]), FCString::Atof(*S[2])) : FVector::ZeroVector;
			// Fuera de acciones (HandIKAlpha) y mirando abajo: el hombro rota y el IK final devuelve la mano al
			// lugar que tenía en el arma (posición de la muñeca en espacio de j_gun tomada mirando a nivel).
			const float On = HandIKAlpha;
			const float WS = WDown * On;
			LeftShoulderNode->Rotation = FRotator(R.X * WS, R.Y * WS, R.Z * WS);
			if (LeftFinalIK)
			{
				if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
				{
					// Solo se guarda con la mano de verdad en el arma (IK entero y sin acción): antes se guardaba también durante
					// recargas/inspect/cambio de arma, y al mirar abajo justo después el IK llevaba la mano a ese lugar (mano
					// atravesando el arma o brazo hacia afuera). Al cambiar de arma se descarta.
					if (CurrentAnimSet != LeftWristAnimSet) { bLeftWristInGunValid = false; LeftWristAnimSet = CurrentAnimSet; }
					// Agarre definido en el Data Asset del arma (o de una pieza): vale desde el primer cuadro y no se reaprende.
					bool bAssetGrip = false;
					if (CVarLeftGripFromAsset.GetValueOnGameThread() != 0)
					{
						const AMW19Character* GripChar = Cast<AMW19Character>(TryGetPawnOwner());
						FVector GripLoc; FQuat GripRot;
						if (GripChar && GripChar->CurrentWeapon && GripChar->CurrentWeapon->GetLeftHandGrip(GripLoc, GripRot))
						{
							LeftWristInGun = GripLoc; LeftWristRotInGun = GripRot; bLeftWristInGunValid = true; bAssetGrip = true;
						}
					}
					// Tampoco en sprint ni en ADS: en el sprint la animación corre la mano hasta 10 cm del guardamanos (medido con
					// cg_autoTest sprint+lhand) y en ADS el agarre puede ser otro; en reposo o caminando queda fija (±0,1 cm).
					const bool bSprintLoco = LogicLocoState == EMW19LocomotionAnimState::Sprint || LogicLocoState == EMW19LocomotionAnimState::SuperSprint;
					// Y solo con el IK final suelto (Alpha del cuadro anterior): si se guarda con la mano ya clavada, se guarda el
					// resultado del IK (que no llega exacto) y el agarre se va corriendo (medido: 0,8 cm en 5 s).
					if (!bAssetGrip && WS < 0.02f && HandIKAlpha > 0.99f && !IsActionRunning() && !bSprintLoco && ADSAlpha < 0.01f && GestureWeight < 0.01f
						&& LeftFinalIK->Alpha < 0.01f && Mesh->GetBoneIndex(TEXT("j_gun")) != INDEX_NONE)
					{
						// Controles: la mano tiene que estar cerca del objetivo del IK del arma (< 20 cm; al arrancar hubo un cuadro
						// sin pose con la mano a 56 cm que quedó guardado para siempre) y quieta respecto del arma 8 cuadros seguidos.
						const FTransform Gun = Mesh->GetSocketTransform(TEXT("j_gun"), RTS_Component);
						const FTransform Wrist = Mesh->GetSocketTransform(TEXT("j_wrist_le"), RTS_Component);
						const FVector W = Gun.InverseTransformPosition(Wrist.GetLocation());
						const FVector Eff = Gun.InverseTransformPosition(Mesh->GetComponentTransform().InverseTransformPosition(GetLeftHandIKEffectorTransform().GetLocation()));
						const bool bNearGun = FVector::Dist(W, Eff) < 20.f;
						LeftWristStableFrames = (bNearGun && FVector::Dist(W, LeftWristCandidate) < 0.2f) ? LeftWristStableFrames + 1 : 0;
						LeftWristCandidate = W;
						if (LeftWristStableFrames >= 8)
						{
							LeftWristInGun = W;
							LeftWristRotInGun = Gun.GetRotation().Inverse() * Wrist.GetRotation();
							bLeftWristInGunValid = true;
							if (CVarLeftGripFromAsset.GetValueOnGameThread() == 0) { const FRotator GR = LeftWristRotInGun.Rotator(); UE_LOG(LogKeeper, Display, TEXT("[LGRIP] %.4f %.4f %.4f %.4f %.4f %.4f"), LeftWristInGun.X, LeftWristInGun.Y, LeftWristInGun.Z, GR.Pitch, GR.Yaw, GR.Roll); }
						}
					}
					else
					{
						LeftWristStableFrames = 0;
					}
				}
				// Mano izquierda clavada al arma: el IK del principio del grafo no alcanza (sprint, transiciones de locomoción y
				// retracción contra la pared van después y mueven la mano por su cuenta), así que el IK final, que va al final
				// de todo, la devuelve al agarre guardado. Se suelta solo donde la mano deja el arma (recarga, inspección,
				// golpe, sacar/guardar, gestos) y en ADS. cg_leftHandPin 0 = como antes (solo mirando abajo).
				{
					bool bHandsOff = bMeleeWeapon || GestureWeight > 0.01f || CVarLeftHandPin.GetValueOnGameThread() == 0;
					if (IsActionRunning())
					{
						switch (CurrentAction)
						{
						case EMW19WeaponAction::Reload: case EMW19WeaponAction::ReloadEmpty: case EMW19WeaponAction::Inspect:
						case EMW19WeaponAction::MeleeHit: case EMW19WeaponAction::MeleeMiss: case EMW19WeaponAction::MeleeFatal:
						case EMW19WeaponAction::Raise: case EMW19WeaponAction::RaiseFirst:
						case EMW19WeaponAction::RaiseQuick: case EMW19WeaponAction::Drop: case EMW19WeaponAction::DropQuick:
							bHandsOff = true; break;
						default: break;
						}
					}
					const float PinTarget = bHandsOff ? 0.f : 1.f; // también en ADS: el agarre de ADS es el mismo (medido: 0,06 cm), y así no se suelta al entrar a ADS desde inspect o en el aire
					LeftHandPinWeight = HandIKBlendTime > KINDA_SMALL_NUMBER ? FMath::FInterpConstantTo(LeftHandPinWeight, PinTarget, DeltaSeconds, 1.f / HandIKBlendTime) : PinTarget;
				}
				const float Pin = bLeftWristInGunValid ? FMath::SmoothStep(0.f, 1.f, LeftHandPinWeight) : 0.f;
				LeftFinalIK->EffectorLocation = LeftWristInGun;
				// Mirando abajo: entero pero con el peso del IK de manos (antes era 1 hasta que ese peso llegaba a 0 y se apagaba de golpe:
				// la mano saltaba 43 cm al empezar una recarga mirando apenas hacia abajo).
				const float DownAlpha = (WDown > 0.001f) ? HandIKAlpha : 0.f;
				LeftFinalIK->Alpha = bLeftWristInGunValid ? FMath::Max(DownAlpha, Pin) : 0.f;
				// La muñeca vuelve a la rotación que tenía respecto del arma a nivel (si no, los dedos se meten en el guardamanos).
				if (LeftWristFix)
				{
					if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
					{
						const FQuat GunRot = Mesh->GetSocketTransform(TEXT("j_gun"), RTS_Component).GetRotation();
						LeftWristFix->Rotation = (GunRot * LeftWristRotInGun).Rotator();
					}
					LeftWristFix->Alpha = bLeftWristInGunValid ? FMath::Max((WS > 0.001f) ? FMath::Clamp(WS * 4.f, 0.f, 1.f) : 0.f, Pin) : 0.f;
				}
			}
		}
	}
	LastControlRot = Ctrl;
	bLastControlRotValid = Pawn != nullptr;

	// Resorte amortiguado (con algo de rebote = follow-through).
	const float W = 2.f * PI * FMath::Max(CVarLeftElbowLagFreq.GetValueOnGameThread(), 0.1f);
	const float Z = FMath::Clamp(CVarLeftElbowLagDamping.GetValueOnGameThread(), 0.f, 2.f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / 0.005f), 1, 8);
	const float H = DeltaSeconds / Steps;
	for (int32 i = 0; i < Steps; ++i)
	{
		const FVector Acc = (Target - LeftElbowOffset) * (W * W) - LeftElbowVel * (2.f * Z * W);
		LeftElbowVel += Acc * H;
		LeftElbowOffset += LeftElbowVel * H;
	}
	LeftIKNode->JointTargetLocation = LeftIKBaseJointTarget + LeftElbowOffset;

	if (CVarLeftElbowDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[ELBOW] IK alpha %.2f actual %.2f efector %s espacio %d hueso %s"), LeftIKNode->Alpha, LeftIKNode->ActualAlpha, *LeftIKNode->EffectorLocation.ToString(), (int32)LeftIKNode->EffectorLocationSpace, *LeftIKNode->EffectorTarget.BoneReference.BoneName.ToString());
		UE_LOG(LogKeeper, Display, TEXT("[ELBOW] objetivo (%.1f,%.1f,%.1f) offset (%.1f,%.1f,%.1f)"), Target.X, Target.Y, Target.Z, LeftElbowOffset.X, LeftElbowOffset.Y, LeftElbowOffset.Z);
		if (LeftFinalIK) UE_LOG(LogKeeper, Display, TEXT("[PIN] alpha %.2f actual %.2f pin %.2f valido %d gesto %.2f accion %d objetivo %s espacio %d"), LeftFinalIK->Alpha, LeftFinalIK->ActualAlpha, LeftHandPinWeight, (int32)bLeftWristInGunValid, GestureWeight, (int32)CurrentAction, *LeftFinalIK->EffectorTarget.BoneReference.BoneName.ToString(), (int32)LeftFinalIK->EffectorLocationSpace);
	}
}

static float CVarLeftElbowFireKickValue() { return CVarLeftElbowFireKick.GetValueOnGameThread(); }
