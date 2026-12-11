// MW19Casing.h
// Casquillo eyectado (ammo_spent): sale de tag_brass con física real (velocidad y giro al azar), rebota contra el mundo y suena
// según la superficie (máximo 3 rebotes con sonido, volumen por velocidad de impacto). Ignora al jugador y a las balas. Vive 60 s;
// apenas queda quieto se congela (sin física, sin colisión, sin tick) para que juntar casquillos un minuto no cueste FPS.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19Casing.generated.h"

class UStaticMeshComponent;
class UCapsuleComponent;
class USoundBase;
class UPhysicalMaterial;

UCLASS()
class KEEPER_API AMW19Casing : public AActor
{
	GENERATED_BODY()

public:
	AMW19Casing();
	// Velocidad (cm/s) y giro (grados/s, ejes X/Y/Z del mundo). IgnoreA/B: compatibilidad (el jugador ya se ignora por canal Pawn).
	void Launch(const FVector& Velocity, const FVector& AngularDegPerSec, AActor* IgnoreA, AActor* IgnoreB);
	virtual void Tick(float DeltaSeconds) override;

	// Sonido de rebote por superficie (cemento, tierra, metal, madera, pasto, arena).
	static USoundBase* PickBounceSound(const struct FHitResult& Hit, const FString& Prefix);
	// Malla y prefijo de sonidos del casquillo del arma (vacío = los de por defecto).
	void SetCasing(class UStaticMesh* InMesh, const FString& InSoundPrefix, const FVector& InScale = FVector::OneVector);

	// Casquillos vivos (simulando + congelados), para el log de rendimiento.
	static int32 NumAlive;
	static int32 NumSimulating;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void OnCasingHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	void Freeze(const TCHAR* Why);
	void FitBodyToMesh();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	FVector LastVel = FVector::ZeroVector;
	float SimTime = 0.f;
	float StillTime = 0.f;
	float LastSoundTime = -1.f;
	int32 Contacts = 0;
	int32 SoundBounces = 0;
	bool bFrozen = false;
	FString SoundPrefix = TEXT("blt_case_bounce_556");
};
