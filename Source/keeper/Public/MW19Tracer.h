// MW19Tracer.h
// Trazadora de bala: un segmento brillante que viaja del cañón al impacto a la velocidad de la bala (solo visual).
// En pantalla es un punto de tamaño medido en MW19 (cg_tracerPx), no un cilindro de grosor fijo.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19Tracer.generated.h"

class UStaticMeshComponent;

UCLASS()
class KEEPER_API AMW19Tracer : public AActor
{
	GENERATED_BODY()

public:
	AMW19Tracer();

	// Arranca en Start, viaja hasta End a Speed (cm/s) con un largo visible de LengthCm.
	// bOther: el tiro de otro. Se ve de costado, así que es una línea larga y fina en vez del punto que se ve desde atrás del arma propia.
	void Launch(const FVector& Start, const FVector& End, float Speed, float LengthCm, bool bOther = false);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	FVector From = FVector::ZeroVector;
	FVector Dir = FVector::ForwardVector;
	float Total = 0.f;
	float Traveled = 0.f;
	float SpeedCm = 0.f;
	float Length = 150.f;
	float Age = 0.f;
	bool bRemote = false;
	void UpdateSegment();
};
