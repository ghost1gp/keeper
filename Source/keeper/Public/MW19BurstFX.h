// MW19BurstFX.h
// Explosiones, destellos y humo con las hojas de cuadros de IW (fx/sheet/MI_*). Todos los sprites de un efecto van en un solo componente
// (UMW19SpriteBatchComponent) que arma los cuadriláteros de cara a cada cámara: una explosión son ~100 sprites y un actor, no 100 actores.
#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "MW19Effects.h"
#include "MW19BurstFX.generated.h"

class UPointLightComponent;

/** Un sprite ya resuelto para este cuadro (posición respecto del origen del componente). */
struct FMW19BatchSprite
{
	enum EMode : uint8 { Camera, Along, Flat };	// de cara a la cámara / a lo largo de Axis (chispas) / plano con normal Axis (piso)
	FVector3f Pos = FVector3f::ZeroVector, Axis = FVector3f::UpVector;
	FLinearColor Color = FLinearColor::White;	// A = opacidad
	float Half = 10.f, Aspect = 1.f;			// medio ancho (cm) y alto / ancho
	float Angle = 0.f, Frame = 0.f, Soft = 30.f, Glow = 0.f;
	uint8 Mode = Camera;
};

/** Una capa = un material. Se dibujan en orden; adentro de cada una, de atrás para adelante. */
struct FMW19BatchLayer
{
	UMaterialInterface* Material = nullptr;
	int32 Cols = 1, Rows = 1;
	bool bLoop = false;
	TArray<FMW19BatchSprite> Sprites;
};

/** Bola de humo pareja (M_FXB_Fog): cubre lo que los sprites dejan pasar y tapa a los que quedan del otro lado. */
struct FMW19BatchFog
{
	FVector3f Center = FVector3f::ZeroVector;
	float Radius = 0.f, Density = 0.f, Flatten = 1.f, Alpha = 0.f;
	float Glow = 0.f;	// luz del sol que devuelve (la luz volumétrica del motor deja el humo al sol a un cuarto de lo que es)
	FLinearColor Color = FLinearColor::White;
	/** Cuánta luz llega de A a B (0 = tapado). */
	float Transmittance(const FVector3f& A, const FVector3f& B) const;
};

UCLASS()
class KEEPER_API UMW19SpriteBatchComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UMW19SpriteBatchComponent();

	TArray<FMW19BatchLayer> Layers;
	FMW19BatchFog Fog;
	float BoundsRadius = 1200.f;

	int32 AddLayer(UMaterialInterface* Material, int32 Cols, int32 Rows, bool bLoop = false);
	/** Manda los sprites de este cuadro al hilo de render. */
	void Commit() { MarkRenderDynamicDataDirty(); }

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;
	virtual int32 GetNumMaterials() const override { return Used.Num(); }
	virtual UMaterialInterface* GetMaterial(int32 Index) const override { return Used.IsValidIndex(Index) ? Used[Index] : nullptr; }

protected:
	virtual void SendRenderDynamicData_Concurrent() override;

private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Used;	// las capas en orden y al final la niebla
	UPROPERTY() TObjectPtr<UMaterialInterface> FogMaterial;
	friend class FMW19SpriteBatchProxy;
};

enum class EMW19Burst : uint8 { Frag, Semtex, Flash, Stun, Smoke, Num };

/** Un efecto completo: partículas cuya posición sale de su edad, luz corta y, en el humo, la nube que queda. Se destruye solo. */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class KEEPER_API AMW19BurstFX : public AActor
{
	GENERATED_BODY()

public:
	AMW19BurstFX();
	virtual void Tick(float DeltaSeconds) override;

	/** Skip = segundos que ya pasaron (humo que alguien encuentra ya abierto). */
	static AMW19BurstFX* Spawn(UWorld* World, const FVector& Location, EMW19Burst Kind, const FVector& Normal = FVector::UpVector, EMW19Surface Surface = EMW19Surface::Concrete, float Skip = 0.f);
	/** Un cuadro casi invisible de cada material frente a la cámara: compila los PSO en la carga y no en la primera explosión. */
	static void Warmup(UWorld* World);

	/** Cuánto dura la nube de humo entera y cuándo empieza a irse (s). */
	static constexpr float SmokeLife = 12.6f;
	static constexpr float SmokeFadeStart = 9.6f;
	static constexpr float SmokeRadius = 838.f;

	struct FPuff
	{
		int32 Layer = 0;
		FVector3f Pos = FVector3f::ZeroVector, Vel = FVector3f::ZeroVector, Axis = FVector3f::UpVector;
		float Delay = 0.f, Life = 1.f, Drag = 0.f, Gravity = 0.f;
		float Size0 = 50.f, Size1 = 100.f, SizeEase = 0.5f;	// medio ancho; crece como edad^SizeEase
		float Aspect = 1.f, Angle = 0.f, Spin = 0.f;
		FLinearColor Color0 = FLinearColor::White, Color1 = FLinearColor::White;
		float Alpha = 1.f, FadeIn = 0.02f, FadeOut = 0.5f;	// FadeIn en segundos; FadeOut = parte de la vida en que empieza a irse
		float Frame0 = 0.f, Frames = 0.f, FrameEase = 1.f;	// cuadros que recorre en su vida
		float Glow = 0.f, GlowTime = 0.1f;					// luz propia, se apaga en GlowTime (0 = no se apaga)
		float Sun = 0.f;									// sol que devuelve el humo (fijo; se suma a Glow)
		float Soft = 40.f, Stretch = 0.f;					// Stretch: segundos de velocidad que mide de largo (modo Along)
		uint8 Mode = FMW19BatchSprite::Camera;
		bool bBounce = false, bAtRest = false;				// escombros: integran y rebotan en el piso
	};

private:
	UPROPERTY() TObjectPtr<UMW19SpriteBatchComponent> Batch;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	TArray<FPuff> Puffs;
	EMW19Burst Kind = EMW19Burst::Frag;
	float Age = 0.f, Life = 5.f, FloorZ = -100000.f;
	float LightPeak = 0.f, LightLife = 0.1f;
	float FogRadius = 0.f, FogDensity = 0.f;
	float SunGlow = 0.f;	// luminancia de algo blanco al sol en este lugar; 0 a la sombra
	int32 WarmFrames = 0;
	bool bHasFog = false;

	int32 Sheet(const TCHAR* Name, int32 Cols, int32 Rows, bool bLoop = false);
	FPuff& Add(int32 Layer) { FPuff& P = Puffs.AddDefaulted_GetRef(); P.Layer = Layer; return P; }
	void BuildBlast(const FVector& Normal, EMW19Surface Surface, bool bSemtex);
	void BuildPop(const FVector& Normal, bool bStun);
	void BuildSmoke();
	void SetLight(const FLinearColor& Color, float Peak, float Radius, float Seconds);
	void Evaluate(float DeltaSeconds);
};
