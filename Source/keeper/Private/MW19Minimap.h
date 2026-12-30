// MW19Minimap.h
// Minimapa de MW19 (arriba a la izquierda, gira con el jugador). El plano no es una imagen: se saca de la geometría del nivel con trazas
// desde arriba, por bloques y solo alrededor del jugador, así que sirve para cualquier mapa. En los mapas pesados se hornea una vez con
// cg_minimapBake (Content/_main/ui/minimap/<mapa>.mm) y no cuesta nada al jugar. Ver Docs/HUD.md.
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UCanvas;
class UTexture2D;
class APawn;

class FMW19Minimap
{
public:
	void Draw(UCanvas& C, const APawn* Viewer, float Yaw, float UIScale);
	/** Hace todos los bloques en RadiusM metros alrededor del jugador y los guarda. */
	bool Bake(const APawn* Viewer, float RadiusM, float Ceiling = 6000.f);
	/** El plano entero del nivel (norte de la textura = -Y), si está horneado; nulo si se arma al vuelo. */
	UTexture2D* GetBaked(const UWorld& W);
	/** Esquina del plano en el mundo; mide SizeCm de lado. */
	const FVector2D& GetOrigin() const { return Origin; }
	/** Flecha amarilla del jugador, apuntando hacia arriba. */
	static UTexture2D* PlayerArrow();

private:
	static constexpr int32 Size = 1024, Chunk = 32, Chunks = Size / Chunk, Pad = 5, Side = Chunk + Pad * 2;
	static constexpr float CellCm = 20.f;
public:
	static constexpr float SizeCm = Size * CellCm;
private:
	void Reset(const UWorld& W, const FVector& Center);
	void BuildAround(const UWorld& W, const APawn* Viewer);
	struct FCell { float Top = 0.f, Low = 0.f; uint8 Class = 0; bool bHit = false, bCover = false; TWeakObjectPtr<const class UPrimitiveComponent> Comp; int32 Face = -1; };
	struct FPending { int32 CX = -1, CY = -1, Row = 0; TArray<FCell> Cells; };
	/** Traza hasta BudgetMs y devuelve true si el bloque quedó terminado. */
	bool TraceChunk(const UWorld& W, FPending& P, const APawn* Viewer, double BudgetMs) const;
	void PaintChunk(FPending& P);
	void MakeTexture();
	bool Load(const FString& File);
	static FString FileFor(const UWorld& W);

	TWeakObjectPtr<const UWorld> World;
	TStrongObjectPtr<UTexture2D> Map;
	TArray<FColor> Pixels;		// copia en memoria (para hornear)
	TBitArray<> Done;
	TArray<float> Grounds;		// altura del piso de cada bloque
	FPending Now;
	TMap<FName, int32> Names;	// materiales vistos en lo que se dibuja (diagnóstico del horneado)
	FVector2D Origin = FVector2D::ZeroVector;		// esquina de la textura en el mundo
	float RefZ = 0.f;
	/** Desde qué altura (sobre RefZ) se mira hacia abajo: en un galpón, por debajo del techo. */
	float CeilingCm = 6000.f;
	int32 Built = 0;
	bool bBaked = false;

	/** Un enemigo se ve en rojo donde disparó por última vez. */
	struct FBlip { uint8 Fire = 0; FVector At = FVector::ZeroVector; double Time = -100.0; };
	TMap<TWeakObjectPtr<const APawn>, FBlip> Blips;
};
