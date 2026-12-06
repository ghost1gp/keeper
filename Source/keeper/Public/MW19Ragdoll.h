// MW19Ragdoll.h
// Paso de la animación de muerte al ragdoll, compartido por el personaje y el red_dummy.
//   - Mientras corre el clip de muerte, FMW19RagdollTracker mide la velocidad de cada hueso con cuerpo de física.
//   - Al soltar el ragdoll, cada cuerpo arranca con esa velocidad (sigue el movimiento del clip en vez de caer "muerto" desde
//     quieto, que era el efecto plastilina) y el cuerpo impactado recibe el impulso de la bala.
// El peso, la amortiguación y los límites de las articulaciones están en los Physics Assets (cg_tuneRagdoll).
#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;

struct FMW19RagdollTracker
{
	TArray<FName> Bones;
	TArray<FVector> Prev;
	TArray<FVector> Velocity;
	bool bValid = false;

	void Reset() { Bones.Reset(); Prev.Reset(); Velocity.Reset(); bValid = false; }
	// Una vez por cuadro mientras el cuerpo está animado (antes del ragdoll).
	void Sample(const USkeletalMeshComponent* Mesh, float DeltaSeconds);
};

namespace MW19Ragdoll
{
	// Suelta el ragdoll: colisión de cuerpo físico (sigue bloqueando el canal Bullet), velocidades heredadas del tracker
	// (puede ser null) e impulso de la bala (cm/s de cambio de velocidad en el cuerpo impactado, más un empujón general).
	void Start(USkeletalMeshComponent* Mesh, const FMW19RagdollTracker* Tracker, const FVector& ShotDir, const FVector& HitPoint, FName HitBone);
	// Cuánto del clip de muerte se reproduce antes de soltar el ragdoll (cg_deathAnimTime, sin pasar del 70 % del clip).
	float GetDeathAnimTime(float ClipLength);
	// Vuelve a animado (el dummy al levantarse).
	void Stop(USkeletalMeshComponent* Mesh);
	// [RAGDOLL] asentamiento: alturas sobre el piso (traza bajo la cadera) de cadera, pecho (j_spine4) y cabeza, el hueco entre el
	// cuerpo físico más bajo y el piso, si quedó boca arriba y la velocidad máxima de los cuerpos.
	void LogSettle(const USkeletalMeshComponent* Mesh, float Time, const TCHAR* Who);
}
