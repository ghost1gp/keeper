// MW19Ragdoll.h
// Paso de la animación de muerte al ragdoll, compartido por el personaje y el red_dummy.
//   - Mientras corre el clip de muerte, FMW19RagdollTracker mide la velocidad de cada hueso con cuerpo de física.
//   - Al soltar el ragdoll, cada cuerpo arranca con esa velocidad (sigue el movimiento del clip en vez de caer "muerto" desde
//     quieto, que era el efecto plastilina) y el cuerpo impactado recibe el impulso de la bala.
// El peso, la amortiguación y los límites de las articulaciones están en los Physics Assets (cg_tuneRagdoll).
#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;
class AActor;
struct FMW19DeathInfo;
struct FHitResult;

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

// Trayectoria del cuerpo entre el tiro y el ragdoll (2026-12-27), igual para el personaje y el dummy.
// Antes el actor se frenaba en seco al morir: en el aire quedaba colgado hasta 0,6 s con el clip, y en slide o corriendo perdía la
// inercia. Ahora sigue con su velocidad (balística en el aire, fricción en el piso) y suelta el ragdoll antes de tiempo si el clip
// lo mete en una pared o en el piso, o si se queda sin piso.
struct FMW19DeathMotion
{
	FVector Velocity = FVector::ZeroVector;
	float GravityZ = -980.f;
	float AnimTime = 0.f;
	float Time = 0.f;
	bool bAir = false;
	const TCHAR* Reason = TEXT("");   // por qué se soltó

	// ClipSpeed: velocidad que ya trae el clip en tag_origin (se descuenta de la que sigue el actor).
	void Begin(const AActor* Owner, const USkeletalMeshComponent* Mesh, const FMW19DeathInfo& Info, float ClipLength, const FVector& ClipVelocity, float InGravityZ);
	// Una vez por cuadro: mueve al actor. true = soltar el ragdoll ahora.
	bool Tick(AActor* Owner, const USkeletalMeshComponent* Mesh, float DeltaSeconds);

private:
	FVector PrevHip = FVector::ZeroVector;
	float StartHipZ = 0.f;
	float Embed = 0.f;                // cm que estaba metido en una pared
	bool bPrev = false;
};

namespace MW19Ragdoll
{
	// Tiro a un cuerpo que ya está en ragdoll: empuja el hueso impactado. true = era un ragdoll.
	bool HitCorpse(const FHitResult& Hit, const FVector& Dir);
	// Suelta el ragdoll: colisión de cuerpo físico (sigue bloqueando el canal Bullet), velocidades heredadas del tracker
	// (puede ser null) e impulso de la bala (cm/s de cambio de velocidad en el cuerpo impactado, más un empujón general).
	void Start(USkeletalMeshComponent* Mesh, const FMW19RagdollTracker* Tracker, const FVector& ShotDir, const FVector& HitPoint, FName HitBone,
		const FVector& BaseVelocity = FVector::ZeroVector);
	// Cuánto del clip de muerte se reproduce antes de soltar el ragdoll (cg_deathAnimTime, sin pasar del 70 % del clip).
	float GetDeathAnimTime(float ClipLength);
	// Vuelve a animado (el dummy al levantarse).
	void Stop(USkeletalMeshComponent* Mesh);
	// [RAGDOLL] asentamiento: alturas sobre el piso (traza bajo la cadera) de cadera, pecho (j_spine4) y cabeza, el hueco entre el
	// cuerpo físico más bajo y el piso, si quedó boca arriba y la velocidad máxima de los cuerpos.
	void LogSettle(const USkeletalMeshComponent* Mesh, float Time, const TCHAR* Who);
}
