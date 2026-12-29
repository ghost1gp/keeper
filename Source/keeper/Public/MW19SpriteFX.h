// MW19SpriteFX.h
// Efecto de sprite simple (sin Niagara): un plano con una hoja de cuadros de las texturas de IW (fogonazo, humo,
// polvo, chispas). Mira a la cámara o queda fijo, crece, sube y se desvanece en su vida.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19SpriteFX.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture;

USTRUCT()
struct FMW19SpriteParams
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UMaterialInterface> Material = nullptr;
	UPROPERTY() TObjectPtr<UTexture> Texture = nullptr;
	int32 Cols = 1;
	int32 Rows = 1;
	int32 FirstFrame = 0;
	int32 NumFrames = 1;          // >1: anima los cuadros a lo largo de la vida
	float Life = 0.1f;
	float SizeStart = 20.f;       // cm
	float SizeEnd = 20.f;
	float OpacityStart = 1.f;
	float OpacityEnd = 0.f;
	float Intensity = 1.f;
	float Gain = 1.f;             // M_FX_Dust: cuánto tapa la hoja donde es densa
	bool bInvert = false;         // M_FX_Dust: la hoja viene al revés (humo oscuro sobre blanco)
	FLinearColor Color = FLinearColor::White;
	FVector Velocity = FVector::ZeroVector; // cm/s
	float Drag = 0.f;             // 1/s
	bool bFaceCamera = true;
	float Roll = 0.f;             // grados (giro del sprite)
	FVector FixedForward = FVector::ForwardVector; // si no mira a cámara: el ancho del plano va sobre este eje
	float Aspect = 1.f;           // largo / ancho (para fogonazos laterales)
};

UCLASS()
class KEEPER_API AMW19SpriteFX : public AActor
{
	GENERATED_BODY()

public:
	AMW19SpriteFX();
	void Init(const FMW19SpriteParams& InParams);
	virtual void Tick(float DeltaSeconds) override;

	static AMW19SpriteFX* Spawn(UWorld* World, const FVector& Location, const FMW19SpriteParams& Params);

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MID;
	FMW19SpriteParams P;
	float Age = 0.f;
	void Apply();
};
