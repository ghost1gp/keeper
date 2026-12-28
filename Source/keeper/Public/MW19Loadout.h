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

	/** Los armamentos: diez propios (del 0 al 9) y después los de fábrica, que no se cambian. */
	static constexpr int32 NumCustom = 10;
	static constexpr int32 NumPresets = 5;
	/** Con el que se aparece. */
	static int32 GetActive();
	static void SetActive(int32 Index);
	static FString GetTitle(int32 Index);
	/** Dónde se guarda uno propio: [MW19.Loadout] el primero, [MW19.Loadout.2] el segundo... */
	static FString GetSection(int32 Custom);
	/** Uno propio sin tocar trae armas distintas a las de los demás. */
	static FMW19Loadout FromSettings(int32 Index);
	static FMW19Loadout FromSettings() { return FromSettings(GetActive()); }
	/** Al azar entre las armas de fuego del juego, casi siempre con las piezas de fábrica. */
	static FMW19Loadout ForBot(FRandomStream& Rand);
	/** Servidor: saca lo que no es un arma de fuego y las piezas que esa arma no ofrece. */
	void Sanitize();
	/** Todas las armas de fuego (DA_Weapon_* de /Game/_main que no son cuerpo a cuerpo). */
	static const TArray<UWeaponReceiverDataAsset*>& AllGuns();
};
