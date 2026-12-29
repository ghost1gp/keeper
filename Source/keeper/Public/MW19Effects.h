// MW19Effects.h
// Efectos del arma con los assets de IW (D:/Unreal Assets/VFX y greyhound/modern_warfare_4): fogonazo, humo de boca,
// impactos por superficie y sonidos. Sin Niagara: sprites con hojas de cuadros (AMW19SpriteFX).
#pragma once

#include "CoreMinimal.h"

class USoundBase;
class UWorld;
struct FHitResult;

enum class EMW19Surface : uint8
{
	Concrete, Plaster, Brick, Dirt, Sand, Gravel, Grass, Wood, Metal, MetalThin, Glass, Cloth, Flesh
};

namespace MW19Effects
{
	// Superficie por el nombre del material de lo que se golpeó (el mapa importado no tiene materiales físicos).
	EMW19Surface GetSurface(const FHitResult& Hit);

	// Una variación al azar de <Folder><Group>_01..NN (sin repetir la última del grupo).
	USoundBase* RandomSound(const TCHAR* Folder, const TCHAR* Group, int32 MaxVariations);

	// Fogonazo frontal + lateral y un poco de humo, donde SE VE la boca del cañón. bADS: más chico y el humo se aparta
	// de la línea de mira (en MWII/MWIII el humo tapaba la vista y fue muy criticado).
	void SpawnMuzzleFX(UWorld* World, const FVector& VisualMuzzle, const FVector& Forward, bool bADS, int32 ShotIndexInBurst, float Scale = 1.f);

	// Polvo / chispas según la superficie + sonido de impacto.
	void SpawnImpactFX(UWorld* World, const FHitResult& Hit, const FVector& BulletDir, bool bPlaySound = true);

	// Marcas que quedan (cg_marks): el agujero de una bala según la superficie y la quemadura de una explosión.
	void SpawnBulletHole(UWorld* World, const FHitResult& Hit, EMW19Surface Surface);
	/** Una marca de cada clase delante de la cámara, en el aire (no toca nada: no se ve), y un polvo y una chispa transparentes. El motor recién arma
	    un material cuando lo dibuja por primera vez: la primera marca salía un cuadro como un cuadrado negro. */
	void WarmMarks(UWorld* World, const FVector& At);
	void SpawnScorch(UWorld* World, const FVector& At, const FVector& Normal, EMW19Surface Surface);

	// Golpe de culata, puño o cuchillo contra algo que no es un cuerpo: un poco de polvo (chispas si es metal y el arma también).
	void SpawnMeleeFX(UWorld* World, const FVector& Point, const FVector& Normal, bool bSparks, bool bDust, const FLinearColor& Dust);
}
