// MW19FrontendShared.h
// Datos que comparten la lógica (MW19Frontend.cpp) y el dibujo (MW19FrontendDraw.cpp) del menú.
#pragma once

#include "CoreMinimal.h"
#include "MW19MenuInput.h"
#include "MW19OptionsPage.h"
#include "WeaponPartTypes.h"
#include "WeaponStats.h"

namespace MW19Menu
{
	enum EView { ViewInicio, ViewFacciones, ViewAspecto, ViewClase, ViewArma, ViewArmero, ViewCampo, ViewNum };

	/** Fichas del armero en el orden y lugar de MW19 (px a 1080p, medidos en la captura "M4A1 GUNSMITH"). Slot Receiver = sin piezas en keeper. */
	struct FSlotCard { const TCHAR* Name; EWeaponPartSlot Slot; float X, Y; };
	inline constexpr int32 NumCards = 9, TopCards = 5, MaxParts = 5, NumClasses = 6;
	inline const FSlotCard Cards[NumCards] = {
		{ TEXT("Bocacha"), EWeaponPartSlot::Muzzle, 95.f, 250.f }, { TEXT("Cañón"), EWeaponPartSlot::Barrel, 451.f, 227.f }, { TEXT("Láser"), EWeaponPartSlot::Receiver, 830.f, 199.f },
		{ TEXT("Mira"), EWeaponPartSlot::Optic, 1169.f, 227.f }, { TEXT("Culata"), EWeaponPartSlot::Stock, 1528.f, 251.f },
		{ TEXT("Acople"), EWeaponPartSlot::Receiver, 582.f, 817.f }, { TEXT("Munición"), EWeaponPartSlot::Magazine, 906.f, 847.f }, { TEXT("Empuñadura"), EWeaponPartSlot::Grip, 1218.f, 847.f },
		{ TEXT("Ventaja"), EWeaponPartSlot::Receiver, 1548.f, 817.f } };

	inline const TCHAR* const ClassTab[NumClasses] = { TEXT("FUSILES DE ASALTO"), TEXT("SUBFUSILES"), TEXT("ESCOPETAS"), TEXT("AMETRALLADORAS"), TEXT("TIRADOR"), TEXT("FRANCOTIRADOR") };
	inline const TCHAR* const ClassName[NumClasses] = { TEXT("Fusil de asalto"), TEXT("Subfusil"), TEXT("Escopeta"), TEXT("Ametralladora ligera"), TEXT("Fusil de tirador"), TEXT("Fusil de francotirador") };
	/** Página de armamentos: el foco es una ficha, un botón del costado del arma o un armamento de la lista (KitClass + n). */
	enum EKitItem { KitPrimary, KitSecondary, KitMelee, KitTactical, KitLethal, KitSmith, KitSheet, KitClass };
	/** Página de operadores: columnas de la grilla de retratos. */
	inline constexpr int32 FactionCols = 6;
	/** Nombre, explicación e ícono de lo que se elige en la página Objeto (arma cuerpo a cuerpo o granada). */
	struct FKitInfo { FString Name, About; class UTexture2D* Icon = nullptr; class USkeletalMesh* Mesh = nullptr; };
	FKitInfo Describe(const UObject* Item);
	/** Lista de la primera página. */
	inline constexpr int32 HomeTeams = 0, HomeFree = 1, HomeRange = 2, HomeOptions = 3, HomeQuit = 4, HomeNum = 5;
	inline const TCHAR* const ZoneTab[4] = { TEXT("JUGAR"), TEXT("OPERADORES"), TEXT("ARMERÍA"), TEXT("CAMPO DE TIRO") };
}

/** Lo que el menú lee y dibuja en cada cuadro. */
struct FMW19FrontendMenu
{
	FMW19MenuInput In;
	FMW19OptionsPage Page;
	TArray<FMW19MenuHit> Hits;
	/** Ficha de números: el arma como está armada y como viene de fábrica. */
	FWeaponAggregatedStats Sheet, SheetFactory;
};
