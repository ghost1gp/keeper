// MW19WeaponPickup.h
// Arma tirada en el piso (o puesta en el mapa) que se puede recoger manteniendo la tecla de interactuar, como en
// MW19: al mirarla aparece su silueta y "Mantén [F] para cambiar por <arma>"; al recogerla, el arma que tenías en
// la mano cae al piso con la munición que le quedaba.
//
// Red: el servidor manda. El actor se replica (arma, munición y movimiento de la física, que solo simula el
// servidor); cada máquina arma su propia malla visual (AMW19WeaponActor en modo "de mundo", no replicado).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19WeaponPickup.generated.h"

class UBoxComponent;
class UWeaponReceiverDataAsset;
class AMW19WeaponActor;

UCLASS()
class AMW19WeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	AMW19WeaponPickup();

	// Colisión/física. Es la raíz: la malla visual cuelga de acá, acostada de costado y centrada en la caja.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UBoxComponent> CollisionBox;

	// Arma que se recoge (se puede elegir al ponerla en el mapa).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_WeaponData, Category = "Pickup")
	TObjectPtr<UWeaponReceiverDataAsset> WeaponData;

	// Munición que trae. -1 = cargador lleno / reserva inicial del arma.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Pickup")
	int32 AmmoInMagazine = -1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Pickup")
	int32 ReserveAmmo = -1;

	// Piezas de la armería con las que cayó (vacío = de fábrica).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_WeaponData, Category = "Pickup")
	TArray<TObjectPtr<class UWeaponPartDataAsset>> Parts;

	// Cae y rebota con física (solo en el servidor; los clientes reciben la posición).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
	bool bSimulatePhysics = true;

	// Masa de la física (kg). Un fusil cargado pesa ~3.5 kg.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (ClampMin = "0.1"))
	float MassKg = 3.5f;

	// true si la soltó un jugador (no la puso el mapa): cuenta para el tope de armas tiradas.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Pickup")
	bool bDropped = false;

	// Servidor: datos antes de FinishSpawning (van en la primera replicación).
	void InitPickup(UWeaponReceiverDataAsset* InWeapon, int32 InAmmoInMagazine, int32 InReserveAmmo, bool bInDropped);

	// Servidor: la reclama un jugador (evita que dos la levanten en el mismo frame).
	bool TryClaim();
	bool IsClaimed() const { return bClaimed; }

	// Punto para medir distancia/ángulo al mirarla (centro de la caja).
	FVector GetFocusLocation() const;

	FText GetWeaponDisplayName() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnRep_WeaponData();

private:
	void BuildVisual();

	UPROPERTY(Transient)
	TObjectPtr<AMW19WeaponActor> Visual;

	UPROPERTY(Transient)
	TObjectPtr<UWeaponReceiverDataAsset> VisualBuiltFor;

	/** Suena al pegar contra el piso, en cada máquina con su propia física. */
	UFUNCTION()
	void OnBoxHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
	float LastHitTime = -10.f;
	int32 HitsHeard = 0;

	bool bClaimed = false;
};
