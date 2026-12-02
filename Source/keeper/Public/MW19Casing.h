// MW19Casing.h
// Casquillo eyectado: sale de tag_brass, vuela con gravedad y giro, rebota y suena según la superficie.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19Casing.generated.h"

class UStaticMeshComponent;
class USoundBase;

UCLASS()
class KEEPER_API AMW19Casing : public AActor
{
	GENERATED_BODY()

public:
	AMW19Casing();
	void Launch(const FVector& Velocity, const FVector& AngularDegPerSec, AActor* IgnoreA, AActor* IgnoreB);
	virtual void Tick(float DeltaSeconds) override;

	// Elige el sonido de rebote por el nombre del material de la superficie (cemento, tierra, metal, madera, pasto, arena).
	static USoundBase* PickBounceSound(const struct FHitResult& Hit, const FString& Prefix);
	// Malla y prefijo de sonidos del casquillo del arma (vacío = los de por defecto).
	void SetCasing(class UStaticMesh* InMesh, const FString& InSoundPrefix);

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	FVector Vel = FVector::ZeroVector;
	FVector AngVel = FVector::ZeroVector;
	int32 Bounces = 0;
	bool bResting = false;
	TWeakObjectPtr<AActor> Ignore1, Ignore2;
	FString SoundPrefix = TEXT("blt_case_bounce_556");
};
