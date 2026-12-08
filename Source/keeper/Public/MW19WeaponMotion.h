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
