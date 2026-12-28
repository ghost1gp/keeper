// MW19Loadout.h
// Con qué aparece un jugador: dos armas con sus piezas, cuchillo, letal y táctica. Lo elige el menú y viaja con el jugador en la partida.
#pragma once

#include "CoreMinimal.h"
#include "MW19Loadout.generated.h"

class UWeaponReceiverDataAsset;
class UWeaponPartDataAsset;
class UMW19EquipmentDataAsset;

USTRUCT()
struct KEEPER_API FMW19Loadout
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UWeaponReceiverDataAsset> Primary;
	UPROPERTY() TObjectPtr<UWeaponReceiverDataAsset> Secondary;
	UPROPERTY() TObjectPtr<UWeaponReceiverDataAsset> Melee;
	UPROPERTY() TArray<TObjectPtr<UWeaponPartDataAsset>> PrimaryParts;
	UPROPERTY() TArray<TObjectPtr<UWeaponPartDataAsset>> SecondaryParts;
	UPROPERTY() TObjectPtr<UMW19EquipmentDataAsset> Lethal;
	UPROPERTY() TObjectPtr<UMW19EquipmentDataAsset> Tactical;

	bool IsSet() const { return Primary != nullptr; }

	/** Lo guardado en el menú (GameUserSettings.ini, [MW19.Loadout]). Sin nada guardado queda vacío: vale el equipo de fábrica del personaje. */
	static FMW19Loadout FromSettings();
	/** Al azar entre las armas de fuego del juego, casi siempre con las piezas de fábrica. */
	static FMW19Loadout ForBot(FRandomStream& Rand);
	/** Servidor: saca lo que no es un arma de fuego y las piezas que esa arma no ofrece. */
	void Sanitize();
	/** Todas las armas de fuego (DA_Weapon_* de /Game/_main que no son cuerpo a cuerpo). */
	static const TArray<UWeaponReceiverDataAsset*>& AllGuns();
};
