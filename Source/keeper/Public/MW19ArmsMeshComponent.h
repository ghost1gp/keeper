#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "MW19ArmsMeshComponent.generated.h"

// Malla de los brazos en primera persona. Al final de cada evaluación (después de la animación, los IK del ABP y la
// mezcla inercial del final del grafo) vuelve a pegar la mano izquierda al arma: un IK de dos huesos hombro-codo-muñeca
// que lleva j_wrist_le a su agarre guardado en el espacio de j_gun (el "hueso virtual" del agarre). Así la mano no se
// despega aunque algo del grafo mueva el arma y el brazo por separado (p. ej. la mezcla inercial de las transiciones
// de sprint, que la corría hasta 6,5 cm). cg_leftHandGlue 0 = apagado.
UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class UMW19ArmsMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void FinalizeBoneTransform() override;

private:
	void GlueLeftHand();
	// Índices de huesos y pertenencia a la cadena del brazo izquierdo (se recalculan si cambia la malla).
	TObjectPtr<const USkeletalMesh> CachedMesh = nullptr;
	int32 ShoulderIdx = INDEX_NONE, ElbowIdx = INDEX_NONE, WristIdx = INDEX_NONE, GunIdx = INDEX_NONE;
	TArray<uint8> ChainLevel; // por hueso: 0 fuera, 1 cuelga del hombro (no del codo), 2 del codo (no de la muñeca), 3 de la muñeca
};
