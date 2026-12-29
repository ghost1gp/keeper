// WeaponAnimSet.h
// Todas las animaciones de BRAZOS para un arma puntual. Cada animación es un TRÍO
// (Base + Pose L + Pose R) para combinar con tu nodo MDA: Base Pose = Base,
// Poses 0 = Pose L (aditivo), Poses 1 = Pose R (aditivo).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponAnimSet.generated.h"

class UAnimSequence;

// Un trío Base + L + R, listo para enchufar en el nodo MDA (Base Pose / Poses 0 / Poses 1).
USTRUCT(BlueprintType)
struct FMW19AnimTriplet
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Anim")
	TObjectPtr<UAnimSequence> Base;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Anim")
	TObjectPtr<UAnimSequence> PoseL;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Anim")
	TObjectPtr<UAnimSequence> PoseR;

	// 4to slot opcional — pensado para Recoil (el kick que se sincroniza en el mismo Sync
	// Group que Base/PoseL/PoseR), pero queda disponible para cualquier acción que necesite
	// una 4ta pose. Las acciones que no lo usan simplemente lo dejan en None — Break MW19Anim
	// Triplet en Blueprint te lo va a exponer como un 4to pin más, sin romper nada existente.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Anim")
	TObjectPtr<UAnimSequence> Recoil;

	bool IsValid() const { return Base != nullptr; }
};

UCLASS(BlueprintType)
class UWeaponAnimSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ---------------- MOVIMIENTO (usadas por la State Machine de locomoción) ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	FMW19AnimTriplet Idle;

	// Opcional: si no tenés un loop de caminar dedicado, dejalo vacío y usá Idle también
	// para el estado Walk en la State Machine.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	FMW19AnimTriplet WalkLoop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	FMW19AnimTriplet JogLoop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	FMW19AnimTriplet SprintLoop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	FMW19AnimTriplet SuperSprintLoop;

	// Transiciones (se reproducen UNA VEZ al cambiar de estado). Las 12 combinaciones entre
	// Walk/Jog/Sprint/SuperSprint — no existen transiciones con Idle (Idle blendea directo).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet WalkToJog;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet WalkToSprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet WalkToSuperSprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet JogToWalk;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet JogToSprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet JogToSuperSprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SprintToWalk;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SprintToJog;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SprintToSuperSprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SuperSprintToWalk;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SuperSprintToJog;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Transitions")
	FMW19AnimTriplet SuperSprintToSprint;

	// ---------------- ADS ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS")
	FMW19AnimTriplet ADSIdle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS")
	FMW19AnimTriplet ADSUp;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS")
	FMW19AnimTriplet ADSDown;

	// ---------------- ACCIONES ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet Fire;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet ADSFire;

	// Variante para el último disparo del cargador
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet ADSFireLast;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet Recoil;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet Reload;

	// Recarga con el cargador vacío (vm_*_reload_empty). Si no está asignada se usa Reload.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet ReloadEmpty;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	FMW19AnimTriplet Inspect;

	// Gestos al quedarse quieto (vm_*_fidget_small / _large y los de apuntando): cada clip empieza y termina en la pose de Idle. Se suman a la
	// pose del momento, así que sirven para otra arma de la misma clase. Vacíos = el arma no tiene.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<TObjectPtr<UAnimSequence>> Fidgets;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<TObjectPtr<UAnimSequence>> FidgetsLarge;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<TObjectPtr<UAnimSequence>> FidgetsADS;

	// Variantes de golpe cuerpo a cuerpo (se elige una al azar o por índice)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<FMW19AnimTriplet> MeleeHitVariants;

	// Golpe al aire y golpe que mata (si están vacíos se usan los de arriba).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<FMW19AnimTriplet> MeleeMissVariants;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Actions")
	TArray<FMW19AnimTriplet> MeleeFatalVariants;

	// ---------------- EQUIP / HOLSTER ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equip")
	FMW19AnimTriplet Raise;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equip")
	FMW19AnimTriplet RaiseFirst;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equip")
	FMW19AnimTriplet RaiseQuick;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equip")
	FMW19AnimTriplet Drop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equip")
	FMW19AnimTriplet DropQuick;

	// ---------------- ANIMACIÓN DEL ARMA (cargador, cerrojo, selector...) ----------------
	// Clip del ARMA para cada clip de los brazos (mismo timing: el arma sigue la acción y el tiempo de
	// los brazos, ver AMW19WeaponActor::SyncWeaponAnimation). Los clips del arma tienen que estar
	// importados sobre el esqueleto del receiver (traen j_mag1, j_bolt, tag_clip...).
	// Si un clip de brazos no está en el mapa, se busca uno con el MISMO NOMBRE en WeaponClipsFolder.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Animation")
	TMap<TObjectPtr<UAnimSequence>, TObjectPtr<UAnimSequence>> WeaponClips;

	// Carpeta donde buscar los clips del arma por nombre (ej. /Game/_main/placeholder/anim/wp/kastov762/weapon).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Animation")
	FString WeaponClipsFolder;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId("WeaponAnimSet", GetFName());
	}
};
