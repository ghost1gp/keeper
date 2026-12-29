#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "MW19ArmsMeshComponent.generated.h"

// Malla de los brazos en primera persona. Al final de cada evaluación (después de la animación, los IK del ABP y la
// mezcla inercial del final del grafo) vuelve a pegar la mano izquierda al arma: un IK de dos huesos hombro-codo-muñeca
// que lleva j_wrist_le a su agarre guardado en el espacio de j_gun (el "hueso virtual" del agarre). Así la mano no se
// despega aunque algo del grafo mueva el arma y el brazo por separado (p. ej. la mezcla inercial de las transiciones
// de sprint, que la corría hasta 6,5 cm). cg_leftHandGlue 0 = apagado.
// Durante el mantle, el mismo IK apoya la palma izquierda boca abajo sobre el borde detectado (cg_mantleHandPlant).
UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class UMW19ArmsMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void FinalizeBoneTransform() override;
	/** Gesto en curso (nulo = ninguno): lo que cada hueso se aparta de la primera pose del clip se suma a la pose ya terminada. */
	void SetFidget(const struct FMW19BakedClip* Clip, float Time, float Weight) { FidgetClip = Clip; FidgetTime = Time; FidgetWeight = Weight; }

private:
	void CacheBones();
	void GlueLeftHand();
	void PlantLeftHandOnLedge();
	// Mantle alto: gira el brazo derecho (con el arma colgada de j_gun) alrededor del hombro para sacarla de cuadro.
	void StowRightArm(float Weight);
	// Gesto de la izquierda (granada de una mano): el arma se corre como en el clip _r, con todo su brazo.
	void MoveGunArm(const FTransform& Delta);
	void AddFidget();
	const FMW19BakedClip* FidgetClip = nullptr;
	const FMW19BakedClip* FidgetMapped = nullptr;	// de qué clip es FidgetTracks
	TArray<int32> FidgetTracks;	// por hueso: su pista en el clip, -1 = no se mueve
	float FidgetTime = 0.f, FidgetWeight = 0.f;
	int32 RShoulderIdx = INDEX_NONE, TagWeaponIdx = INDEX_NONE, TagTorsoIdx = INDEX_NONE;
	TArray<int32> RightArmBones; // j_shoulder_ri y todo lo que cuelga de él (incluye j_gun y el arma)
	// IK de dos huesos del brazo izquierdo: la muñeca va a T (espacio del componente) y la mano termina con la rotación que
	// devuelve WristRot (recibe la rotación de la muñeca después de mover brazo y antebrazo).
	bool SolveLeftArm(TArray<FTransform>& CS, const FVector& T, TFunctionRef<FQuat(const FQuat&)> WristRot);
	// Índices de huesos y pertenencia a la cadena del brazo izquierdo (se recalculan si cambia la malla).
	TObjectPtr<const USkeletalMesh> CachedMesh = nullptr;
	int32 ShoulderIdx = INDEX_NONE, ElbowIdx = INDEX_NONE, WristIdx = INDEX_NONE, GunIdx = INDEX_NONE;
	// Nudillos de la mano izquierda (primer hueso de índice, medio y meñique) para la palma.
	int32 IndexIdx = INDEX_NONE, MidIdx = INDEX_NONE, PinkyIdx = INDEX_NONE;
	TArray<uint8> ChainLevel; // por hueso: 0 fuera, 1 cuelga del hombro (no del codo), 2 del codo (no de la muñeca), 3 de la muñeca
};
