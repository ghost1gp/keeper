// WeaponReceiverDataAsset.h
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponPartTypes.h"
#include "WeaponStats.h"
#include "MW19WeaponSounds.h"
#include "MW19Melee.h"
#include "WeaponReceiverDataAsset.generated.h"

class UWeaponPartDataAsset;
class USkeletalMesh;
class UAnimInstance;
class UAnimMontage;
class UWeaponAnimSet;
class UTexture2D;

UCLASS(BlueprintType)
class UWeaponReceiverDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FText WeaponName;

	// Silueta del arma para el HUD (aviso de "mantener [F] para cambiar por..." al mirar un arma en el piso).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UTexture2D> HUDIcon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USkeletalMesh> ReceiverMesh;

	// Anim Blueprint que corre en el Receiver (idle, sway, etc). Las piezas lo siguen solas vía Leader Pose.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	TSubclassOf<UAnimInstance> AnimBlueprintClass;

	// Animación DEL ARMA EN SÍ al disparar (cerrojo, vainas, etc.) — se reproduce en el Receiver.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	TObjectPtr<UAnimMontage> FireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	TObjectPtr<UAnimMontage> ReloadMontage;

	// Set completo de animaciones DE LOS BRAZOS para esta arma (idle, fire, reload, ads, sprint,
	// raise/drop, melee, etc.) — esqueleto distinto al del Receiver, ver WeaponAnimSet.h.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	TObjectPtr<UWeaponAnimSet> ArmsAnimSet;

	// FOV del conjunto arma + brazos en ADS para esta arma (el mundo no cambia por esto). Se
	// interpola desde el FOV de cadera de la cámara con el ADS. 0 = usar el de la cámara.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation", meta = (ClampMin = "0", ClampMax = "170"))
	float ADSViewmodelFOV = 0.f;

	// FOV del conjunto arma + brazos en CADERA para esta arma (16:9). 0 = el de la cámara (cg_viewmodelFov / FirstPersonFOV, 70).
	// Cada arma de MW19 tiene su propio encuadre: la MP5 de mp5-movement.mp4 (cg_fov 90) se ve como keeper con 85.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation", meta = (ClampMin = "0", ClampMax = "170"))
	float HipViewmodelFOV = 0.f;

	// Ritmo y arco del jog de cadera calibrados con mp5-movement.mp4 (cg_vmJogLoopRate 0,8 = ciclo de 0,75 s y arco "U" con
	// cg_vmBobVertPhase / cg_vmBobHipScaleX/Y / cg_vmBobVert1x). Solo en las armas que lo piden (la MP5): M4 y Kastov quedan
	// con el jog_loop a velocidad nativa y el bob de antes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	bool bHipJogArc = false;

	// ADS: distancia extra de la mira al ojo (cm, + = más lejos). Con ADSViewmodelFOV ajusta el tamaño de las miras en pantalla.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	float ADSViewmodelDepthCm = 0.f;

	// ADS: hueso del alza (mira trasera) que se alinea con el guión (tag_weapon_focus). None = tag_reflex.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	FName ADSRearSightBone;

	// ADS: el alza queda exactamente alineada con el guión en pantalla (miras de hierro). Si es false se conserva la
	// relación que trae la animación en reposo (referencia guardada en Game.ini).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation")
	bool bADSAlignRearToFront = false;

	// FOV del MUNDO en ADS para esta arma (el zoom de la mira), valor "Independent" de MW19: el
	// que tendría con cg_fov 80. 0 = usar DefaultADSZoomFOV de la cámara.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Animation", meta = (ClampMin = "0", ClampMax = "170"))
	float ADSZoomFOV = 0.f;

	// Piezas equipadas por defecto (una por slot, excepto Receiver)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TMap<EWeaponPartSlot, TObjectPtr<UWeaponPartDataAsset>> DefaultParts;

	// Piezas que ofrece la armería además de las de fábrica (Scripts/frontend/setup_parts.py). Referencia blanda: solo se cargan
	// en el nivel frontend o cuando alguien las lleva puestas.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Armeria")
	TArray<TSoftObjectPtr<UWeaponPartDataAsset>> AvailableParts;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Armeria")
	EMW19WeaponClass WeaponClass = EMW19WeaponClass::AssaultRifle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Armeria", meta = (MultiLine = "true"))
	FText Description;

	// Sonidos de disparo por capas (hipfire/ADS, primer tiro, últimas balas, último tiro y vacío).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	FMW19WeaponFireSounds FireSounds;

	// Reflexiones del disparo según las paredes alrededor (reemplazan a los ecos simples de FireSounds si hay alguna).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	FMW19WeaponReflections Reflections;

	// Sistema de alias de IW (aislado): si está asignado (y snd_iwFire 1), el disparo y el gatillo en vacío suenan con este
	// banco y NO con FireSounds/Reflections. Vacío = sistema anterior. Ver Docs/IW_WEAPON_AUDIO.md.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	TObjectPtr<class UIWWeaponSoundBank> IWSoundBank;

	// Cómo la oyen los demás: grupo de /Game/_main/audio/npcfire (<grupo>_{cls,mech,med,far,dist}_NN). Vacío = el de su clase.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	FString RemoteFireSounds;

	// Foley sincronizado con las animaciones (recarga, inspect, raise, drop, selector...).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	TArray<FMW19ActionSoundCue> ActionSounds;

	// Foley al entrar y salir de ADS.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	TArray<TObjectPtr<USoundBase>> ADSUpSounds;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Audio")
	TArray<TObjectPtr<USoundBase>> ADSDownSounds;

	// Casquillo que expulsa el arma (malla del calibre correcto, recortada de los assets de IW con
	// Scripts/weapon_import/extract_casing.py). Vacío = /Game/_main/fx/SM_ShellCasing_AR (7,62x39).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Efectos")
	TObjectPtr<class UStaticMesh> CasingMesh;

	// Escala local de la malla del casquillo (para reutilizar una vaina de otro calibre: la 9x19 es la 5,56 acortada en su eje largo).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Efectos")
	FVector CasingScale = FVector::OneVector;

	// Sonidos de rebote de casquillo: prefijo del grupo en /Game/_main/audio/casings (p. ej. blt_case_bounce_556).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Efectos")
	FString CasingSoundPrefix = TEXT("blt_case_bounce_556");

	// Cartucho que se pone en cada hueso j_ammo_NN del cargador (IW no pesa geometría a esos huesos: el cartucho va
	// aparte). Eje +X = hacia la punta, origen en el hueso. Sacado de los modelos de IW con
	// Scripts/weapon_import/extract_round.py. Vacío = el cargador no muestra balas.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Efectos")
	TObjectPtr<class UStaticMesh> MagRoundMesh;

	// Sensación de disparo (resortes del viewmodel, golpe de cámara, kick de la mira repartido, respiración, inercia).
	// Por defecto, los valores calibrados con la M4 contra MW19. Ver Docs/GUN_FEEL.md.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sensacion")
	FWeaponFeelStats Feel;

	// Agarre de la mano izquierda en el arma (muñeca j_wrist_le en el espacio de j_gun: posición en cm y rotación), sacado
	// de la animación de IW del arma (donde IW pone la mano). MW19ArmsMeshComponent pega la mano ahí al final de cada
	// cuadro desde el primer cuadro, sin esperar a aprenderlo. Se mide y se escribe con Scripts/anim/learn_grip.ps1.
	// Sin esto la mano usa el agarre aprendido en el juego (respaldo). Una pieza con su propio agarre (p. ej. un
	// grip vertical) tiene prioridad.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos")
	bool bHasLeftHandGrip = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos", meta = (EditCondition = "bHasLeftHandGrip"))
	FVector LeftHandGripLocation = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos", meta = (EditCondition = "bHasLeftHandGrip"))
	FRotator LeftHandGripRotation = FRotator::ZeroRotator;

	// ---------------- STATS BASE (antes de aplicar modificadores de piezas) ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats")
	float BaseDamage = 25.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats")
	float BaseRoundsPerMinute = 700.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats")
	float BaseEffectiveRange = 2000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats")
	int32 BaseMagazineCapacity = 30;

	// Stats completas de ESTA arma, con la estructura del panel de MW (daño por zona y tramos,
	// velocidad de bala, hipfire por postura, recoil, handling, sway, movilidad). Cada arma tiene
	// las suyas; las piezas equipadas las modifican en AMW19WeaponActor::RecalculateStats.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats")
	FWeaponBaseStats Stats;

	// Golpe cuerpo a cuerpo con esta arma en la mano (culatazo; en el cuchillo y los puños es el ataque).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Melee")
	FMW19MeleeStats Melee;

	// Cuchillo o puños: no dispara, no apunta, no recarga.
	bool IsMelee() const { return WeaponClass == EMW19WeaponClass::Melee; }

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId("WeaponReceiver", GetFName());
	}
};
