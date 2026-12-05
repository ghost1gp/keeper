// MW19TargetDummy.h
// Muñeco de prueba de daño por zona: el agente red_dummy (cuerpo + cabeza con leader pose, como el personaje) en idle con
// arma, con los cuerpos de impacto de su Physics Asset en el canal Bullet. Cada impacto escribe en pantalla y en el log
// ([DUMMY]) hueso, zona, multiplicador del arma y daño, y la vida restante. Se reinicia solo.
// Para ponerlo: arrastrarlo al nivel, o en juego `cg_spawnDummy [distancia_cm]` (aparece delante del jugador, mirándolo).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19TargetDummy.generated.h"

class USkeletalMeshComponent;

UCLASS()
class AMW19TargetDummy : public AActor
{
	GENERATED_BODY()

public:
	AMW19TargetDummy();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Dummy")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Dummy")
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Dummy")
	TObjectPtr<USkeletalMeshComponent> Head;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	float MaxHealth = 100.f;

	// Segundos sin recibir daño para volver a la vida completa.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	float ResetDelay = 3.f;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

private:
	float Health = 100.f;
	float TimeSinceHit = 0.f;
	int32 Shots = 0;
	float DamageTotal = 0.f;
	bool bDown = false;
};
