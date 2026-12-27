// WeaponPartTypes.h
// Tipos compartidos por el sistema de arma modular.
#pragma once

#include "CoreMinimal.h"
#include "WeaponPartTypes.generated.h"

UENUM(BlueprintType)
enum class EWeaponPartSlot : uint8
{
	Receiver	UMETA(DisplayName = "Receiver"),
	Barrel		UMETA(DisplayName = "Barrel"),
	Muzzle		UMETA(DisplayName = "Muzzle"),
	Magazine	UMETA(DisplayName = "Magazine"),
	Stock		UMETA(DisplayName = "Stock"),
	Grip		UMETA(DisplayName = "Grip"),
	// Mira óptica. Si hay una equipada, las miras de hierro abatibles se pliegan (ver AMW19WeaponActor::UpdateIronSights).
	Optic		UMETA(DisplayName = "Optic")
};

// Clase del arma: las pestañas de la armería, en el orden de MW19.
UENUM(BlueprintType)
enum class EMW19WeaponClass : uint8
{
	AssaultRifle	UMETA(DisplayName = "Fusil de asalto"),
	SMG				UMETA(DisplayName = "Subfusil"),
	Shotgun			UMETA(DisplayName = "Escopeta"),
	LMG				UMETA(DisplayName = "Ametralladora ligera"),
	Marksman		UMETA(DisplayName = "Fusil táctico"),
	Sniper			UMETA(DisplayName = "Fusil de francotirador"),
	Melee			UMETA(DisplayName = "Cuerpo a cuerpo")
};
