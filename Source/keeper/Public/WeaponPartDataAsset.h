// WeaponPartDataAsset.h
// Un Data Asset por cada variante de pieza (ej: "Barrel_10in", "Muzzle_Suppressor").
// La pieza es un Skeletal Mesh (no Static) porque comparte huesos con el Receiver y las demás piezas.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponPartTypes.h"
#include "WeaponPartDataAsset.generated.h"

class USkeletalMesh;
class UTexture2D;

UCLASS(BlueprintType)
class UWeaponPartDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	EWeaponPartSlot Slot = EWeaponPartSlot::Barrel;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	FText DisplayName;

	// Silueta de la pieza en la armería (iconos oficiales de IW).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	TObjectPtr<UTexture2D> Icon;

	// El mesh de la pieza. Tiene que compartir Skeleton con el Receiver (o uno compatible)
	// para que el ensamble bone-a-bone funcione con Leader Pose.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	TObjectPtr<USkeletalMesh> PartMesh;

	// A qué SLOT se attachea esta pieza (normalmente Receiver, pero el Muzzle, por ejemplo,
	// se attachea al Barrel, no al Receiver directamente, porque su posición depende del cañón elegido).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	EWeaponPartSlot AttachToSlot = EWeaponPartSlot::Receiver;

	// Nombre del hueso/socket de conexión (ej: "tag_barrel_attach"). Tiene que existir en el mesh
	// "padre" (definido por AttachToSlot). Si ADEMÁS existe un hueso con este MISMO nombre en el
	// propio mesh de esta pieza, el sistema usa ese hueso como punto de referencia real para
	// alinearla (en vez del pivote/origen del mesh) — mucho más robusto que depender de que el
	// pivote esté perfecto en Blender. Si la pieza no tiene ese hueso, cae al comportamiento
	// simple de pegar el pivote del mesh directo al socket del padre.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	FName AttachSocketName;

	// Ajuste fino opcional que se aplica DESPUÉS de la corrección por hueso (o del snap simple si
	// no hay hueso que matchear). Dejalo en Identity salvo que necesites nudgear un poco la pieza.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Part")
	FTransform RelativeOffset = FTransform::Identity;

	// Agarre propio de la mano izquierda con esta pieza (grip vertical, handstop, guardamanos corto...): reemplaza al del
	// arma. Muñeca j_wrist_le en el espacio de j_gun del brazo. Ver UWeaponReceiverDataAsset::LeftHandGripLocation.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos")
	bool bOverridesLeftHandGrip = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos", meta = (EditCondition = "bOverridesLeftHandGrip"))
	FVector LeftHandGripLocation = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Manos", meta = (EditCondition = "bOverridesLeftHandGrip"))
	FRotator LeftHandGripRotation = FRotator::ZeroRotator;

	// ---------------- MODIFICADORES DE STATS ----------------
	// Todos son multiplicadores relativos a 1.0 (sin cambio), excepto los que dicen "Bonus" (suman/restan directo).

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float RecoilMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float SpreadMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float ADSSpeedMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float MovementSpeedMultiplier = 1.f;

	// Alcance efectivo: suma directa en cm (ej: un cañón largo podría dar +300)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float RangeBonus = 0.f;

	// Capacidad de cargador: solo relevante en piezas de slot Magazine (suma directa, ej: +10, -5)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	int32 MagazineCapacityBonus = 0;

	// Escala las distancias de los tramos de daño (1.1 = tramos un 10% más lejos). También se
	// suma RangeBonus (cm) a cada tramo que no empieza en 0.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float DamageRangeMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float BulletVelocityMultiplier = 1.f;

	// >1 = recarga más lenta
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float ReloadTimeMultiplier = 1.f;

	// >1 = más lento: afecta sprint-to-fire, slide-to-fire y dive-to-fire
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float ActionToFireMultiplier = 1.f;

	// Escala la velocidad de recuperación del recoil (recoil control). >1 = recupera más rápido.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float RecoilControlMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float IdleSwayMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float ADSMoveSpeedMultiplier = 1.f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId("WeaponPart", GetFName());
	}
};
