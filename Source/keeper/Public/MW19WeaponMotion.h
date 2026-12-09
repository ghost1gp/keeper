#pragma once

#include "CoreMinimal.h"

// Parámetros globales del movimiento del arma (bob, sway, kick), como variables de consola.
// Los nombres copian los dvars que el usuario leyó en la consola de MW (los valores por defecto son
// esos), para poder compararlos 1:1. La implementación es nuestra (MW19WeaponMotion.cpp).
// Todos se pueden cambiar en vivo desde la consola (~) o con -ExecCmds.
namespace MW19WeaponMotion
{
	// Recoil: bg_recoil_viewkick_scale (mueve la mira) y bg_recoil_gunkick_scale (solo visual:
	// punch de cámara + capa de recoil de la animación de brazos).
	float GetViewKickScale();
	float GetGunKickScale(bool bAnyThread = false);

	// Pulido del recoil: escala de frecuencia de yaw/roll y del golpe al hombro (cg_recoilAxisPhase/Lateral/Shoulder; 1 si
	// el desfase está apagado) y réplica del cerrojo (cg_boltCycleKick/DelayMs/AttackMs).
	float GetRecoilAxisLateralScale();
	float GetRecoilAxisShoulderScale();
	float GetBoltCycleKick();
	float GetBoltCycleDelaySec();
	float GetBoltCycleAttackSec();

	// Movimiento en cadera (global, no toca FWeaponFeelStats): canteo e inercia lateral al hacer strafe y baile del golpe
	// en ráfaga pivoteando desde la culata. cg_strafeRoll* / cg_strafeLag* / cg_hipDance*.
	struct FHipMotionTuning
	{
		float StrafeRollHip = 1.f;   // multiplicador del roll de strafe (PlayMoveRoll) en cadera
		float StrafeVelTau = 0.f;    // s: filtro de la velocidad lateral que empuja el roll y la inercia
		float StrafeLagCm = 0.f;     // cm que el arma se queda atrás a 300 cm/s de costado
		float StrafeLagYawDeg = 0.f; // grados de yaw de la muñeca a 300 cm/s de costado (la boca se queda atrás)
		float StrafeLagHz = 3.5f;
		float StrafeLagDamping = 0.55f;
		// 8 direcciones: adelante el arma se queda atrás y baja la boca; atrás se adelanta y la levanta; moverse la baja.
		float MoveFwdLagCm = 0.f;     // cm hacia la cámara yendo adelante a 300 cm/s
		float MoveBackLagCm = 0.f;    // cm hacia adelante yendo atrás a 300 cm/s
		float MoveFwdPitchDeg = 0.f;  // cabeceo yendo adelante (negativo = boca abajo)
		float MoveBackPitchDeg = 0.f; // cabeceo yendo atrás (positivo = boca arriba)
		float MoveDropCm = 0.f;       // cm que baja el arma moviéndose a 300 cm/s en cualquier dirección
		float MoveSprintScale = 1.f;  // fracción de toda la inercia de movimiento que queda esprintando (la pose de sprint manda)
		// Roll de strafe en cadera en su propio resorte (el del juego del disparo es rápido y no se pasa al frenar).
		bool bStrafeRollSpring = false;
		float StrafeRollDamping = 0.15f;
		// Contra-sway de giro en cadera, desde la culata: grados por cada 100°/s de giro del mouse (fijo a los FPS).
		float TurnStockYawPer100 = 0.f;
		float TurnStockPitchPer100 = 0.f;
		float TurnSwayHz = 2.6f;
		float TurnSwayDamping = 0.5f;
		float TurnSwayMaxDeg = 3.f;
		float DanceYawDeg = 0.f;     // grados de yaw por tiro en cadera, pivote en la culata
		float DanceAlternate = 0.5f; // probabilidad de que el tiro siguiente vaya al lado contrario
		float DanceRollCouple = 0.f; // probabilidad de que el roll del tiro siga al lado del yaw (muñeca que acompaña)
	};
	FHipMotionTuning GetHipMotionTuning();

	// bg_weaponmotion_recoil_anim_time_reset_cooldown (ms): tiempo sin disparar tras el que el
	// patrón de recoil vuelve al primer tiro.
	float GetRecoilResetCooldownSec();

	// bg_weaponmotion_cinematicmotion_viewmodel_spring_ads_weight: peso del sway de giro en ADS.
	float GetSpringADSWeight();
	// cg_swayScale: multiplicador global del resultado del sway (atraso al girar, balanceo al moverse y deriva en ADS).
	// No toca FWeaponFeelStats ni los Data Assets.
	float GetSwayScale();

	// Sway idle (respiración en ADS) atenuado al moverse / girar:
	// bg_weaponmotion_idle_max_move_factor/speed, idle_max_turn_factor/speed y
	// idle_movement_smooth_duration_in/out. Devuelve el factor objetivo (1 = sway idle completo).
	float ComputeIdleMotionTargetFactor(float MoveSpeedInchesPerSec, float TurnDegPerSec);
	float GetIdleSmoothInSec();
	float GetIdleSmoothOutSec();

	// r_scope_relief_sway_freq_x / _y: escala de frecuencia de cada eje del sway idle de ADS.
	FVector2D GetIdleSwayFrequencyScale();
}
