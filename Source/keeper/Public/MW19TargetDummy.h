// MW19TargetDummy.h
// Muñeco de prueba de daño por zona: el agente red_dummy (cuerpo + cabeza con leader pose, como el personaje) en idle con
// arma, con los cuerpos de impacto de su Physics Asset en el canal Bullet. Cada impacto escribe en pantalla y en el log
// ([DUMMY]) hueso, zona, multiplicador del arma, distancia, daño base del tramo y daño final, y la vida restante.
// Al morir reproduce el clip de muerte de su postura (cg_dummyStance / cg_dummyMove / cg_dummyAir), zona y dirección del tiro,
// y pasa a ragdoll con la velocidad del clip y el impulso de la bala (cuerpo y cabeza juntos: la cabeza sigue al cuerpo por
// leader pose). Se reinicia solo.
// Si el Physics Asset no tiene restricciones para un ragdoll entero, se oculta entero (cuerpo + cabeza) hasta el reinicio.
// Para ponerlo: arrastrarlo al nivel, o en juego `cg_spawnDummy [distancia_cm]` (aparece delante del jugador, mirándolo).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19BodyAnimInstance.h"
#include "MW19Ragdoll.h"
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

	// Pose fija de este maniquí (campo de tiro y pruebas). -1 en la postura = la manda la consola (cg_dummyStance / Move / Air).
	// 0 de pie, 1 agachado, 2 cuerpo a tierra.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	int32 PoseStance = -1;
	// Velocidad (cm/s) y dirección (grados respecto de donde mira) con que anima el andar; al morir cae con esa inercia.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	float PoseSpeed = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	float PoseYaw = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	bool bPoseAir = false;
	// 0 normal, 1 slide, 2 mantle (solo cambia cómo cae).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	int32 PoseContext = 0;
	// Textos de daño en pantalla y en el mundo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	bool bShowDamageText = true;

	// Lo mata como si le pegaran en ese hueso desde ese ángulo (0 = de frente, 90 = de su derecha).
	void KillFrom(FName Bone, float FromYawDeg);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	// Ragdoll al morir (0 = se oculta entero). También por consola: cg_dummyRagdoll.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	bool bRagdollOnDeath = true;

	// Segundos tirado antes de levantarse con la vida completa.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Dummy")
	float DownTime = 2.5f;

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	// Abatido (vida a 0, esperando levantarse): el último daño fue la baja.
	bool IsDown() const { return bDown; }
	float GetHealth() const { return Health; }
	void GetPose(int32& Stance, FVector& LocalVelocity, bool& bAir) const;
	// Hueso equivalente cuando el cuerpo no tiene huesos (el blanco rígido del campo de tiro); nada = usar el del impacto.
	virtual FName BoneAt(const FHitResult& Hit) const { return NAME_None; }
	// El nombre rojo al apuntarle.
	virtual bool ShowsName() const { return true; }

protected:
	float Health = 100.f;
	float TimeSinceHit = 0.f;
	int32 Shots = 0;
	float DamageTotal = 0.f;
	bool bDown = false;
	bool bRagdolling = false;
	FTransform BodyRelative;
	// Muerte animada antes del ragdoll.
	FMW19DeathInfo PendingDeath;
	FMW19RagdollTracker Tracker;
	FMW19DeathMotion Motion;
	FTransform HomeTransform;
	float DeathTimer = 0.f;
	float DeathAnimTime = 0.f;
	bool bDeathAnim = false;
	float RagdollLogTimer = 0.f;
	int32 RagdollLogCount = 0;
	void StartRagdoll();

	/** Blast: de dónde vino la explosión que lo mató (nulo si fue otra cosa). */
	virtual void GoDown(const FVector& HitDir, const FVector& HitPoint, FName HitBone, EMW19DeathZone Zone, const FVector* Blast = nullptr);
	virtual void ResetDummy();
	void SetBodyQueryCollision();
};
