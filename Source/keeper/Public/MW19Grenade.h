// MW19Grenade.h
// El objeto arrojado: granadas, semtex, cuchillo y botes. Vuela con una simulación propia de paso fijo (igual en todas las máquinas), rebota
// o se pega, y el servidor decide cuándo estalla y a quién le hace daño. El que la tira ve al instante una copia local, que le pasa su
// estado a la replicada cuando llega. Ver Docs/EQUIPMENT.md.
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "MW19Equipment.h"
#include "MW19Grenade.generated.h"

class UAudioComponent;
class UPointLightComponent;
class USceneComponent;
class USkeletalMeshComponent;

/** Dónde quedó: quieta en el piso o pegada a algo (o a alguien). */
USTRUCT()
struct FMW19GrenadeRest
{
	GENERATED_BODY()
	enum EState : uint8 { Flying, Resting, Stuck };
	UPROPERTY() uint8 State = Flying;
	/** Del mundo, o respecto de Actor (y su hueso) si está pegada a algo que se mueve. */
	UPROPERTY() FVector_NetQuantize10 Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY() TObjectPtr<AActor> Actor;
	UPROPERTY() FName Bone;
};

/** El estallido (o el humo que se abre). */
USTRUCT()
struct FMW19GrenadeBurst
{
	GENERATED_BODY()
	UPROPERTY() bool bDone = false;
	UPROPERTY() uint8 Surface = 0;	// EMW19Surface
	UPROPERTY() FVector_NetQuantize10 Location = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Normal = FVector::UpVector;
	UPROPERTY() float ServerTime = 0.f;
};

struct FMW19ThrowInfo
{
	UMW19EquipmentDataAsset* Item = nullptr;
	APawn* Thrower = nullptr;
	FVector Start = FVector::ZeroVector, Velocity = FVector::ZeroVector;
	/** De dónde sale en pantalla (la mano del viewmodel): el dibujo se junta con la trayectoria en un cuarto de segundo. */
	FVector VisualOffset = FVector::ZeroVector;
	float Fuse = 0.f;
	/** Segundos que ya voló en la máquina del que la tiró (lo que tardó el aviso en llegar al servidor). */
	float Advance = 0.f;
	uint8 Seq = 0;
};

UCLASS(NotBlueprintable, NotPlaceable)
class KEEPER_API AMW19Grenade : public AActor
{
	GENERATED_BODY()

public:
	AMW19Grenade();
	/** bPredicted: copia local del que la tira, hasta que llega la del servidor. */
	static AMW19Grenade* Throw(UWorld* World, const FMW19ThrowInfo& Info, bool bPredicted);

	virtual void BeginPlay() override;
	virtual void PostNetInit() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UMW19EquipmentDataAsset* GetItem() const { return Item; }
	EMW19EquipmentKind GetKind() const { return Item ? Item->Kind : EMW19EquipmentKind::Frag; }
	FVector GetSimLocation() const { return Pos; }
	FVector GetSimVelocity() const { return Vel; }
	/** Todavía va a hacer daño: para el aviso del HUD y para que los bots corran. */
	bool IsDanger() const { return Item && !Burst.bDone && Item->InnerDamage > 0.f && Item->Fuse > 0.f; }
	bool IsAtRest() const { return Rest.State != FMW19GrenadeRest::Flying; }
	bool HasBurst() const { return Burst.bDone; }
	uint8 GetSeq() const { return Seq; }
	/** Servidor: el que la tiró dice que tocó a alguien (cuchillo y semtex: manda lo que él vio, con límites). */
	void Auth_ThrowerHit(AActor* Victim, const FVector& Point, FName Bone);
	/** Cuánto tapan las nubes de humo la línea de A a B: 0 = nada, 1 = todo. */
	static float SmokeBetween(const UWorld* World, const FVector& A, const FVector& B);

private:
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Replicated) TObjectPtr<UMW19EquipmentDataAsset> Item;
	UPROPERTY(Replicated) FVector_NetQuantize10 ThrowStart = FVector::ZeroVector;
	UPROPERTY(Replicated) FVector_NetQuantize10 ThrowVelocity = FVector::ZeroVector;
	UPROPERTY(Replicated) uint8 Seq = 0;
	/** Hora del servidor en que salió de la mano. */
	UPROPERTY(Replicated) float ThrowTime = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Rest) FMW19GrenadeRest Rest;
	UPROPERTY(ReplicatedUsing = OnRep_Burst) FMW19GrenadeBurst Burst;
	UPROPERTY() TObjectPtr<UAudioComponent> LoopSound;
	/** Luz roja de la semtex: destello de 33 ms cada 0,15 s. */
	UPROPERTY() TObjectPtr<UPointLightComponent> Blink;

	UFUNCTION() void OnRep_Rest();
	UFUNCTION() void OnRep_Burst();

	/** Servidor: sigue cobrando las bajas aunque el que la tiró haya muerto y reaparecido. */
	TWeakObjectPtr<AController> ThrowerController;

	// Simulación
	FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector, Spin = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity, RestRot = FQuat::Identity;
	float SimTime = 0.f, Accum = 0.f, FuseLeft = 0.f;
	/** Diferencia entre lo que se dibuja y la simulación (sale de la mano, o el servidor la corrigió): se va en OffsetTime. */
	FVector VisualOffset = FVector::ZeroVector;
	float OffsetAge = 0.f, OffsetTime = 0.25f;
	FVector RestNormal = FVector::UpVector;
	/** Modelo: centro, eje largo y medio grosor, para que gire sobre su centro y quede acostada sobre el piso. */
	FVector MeshCenter = FVector::ZeroVector, LongAxis = FVector::ZeroVector;
	float HalfThickness = 3.f, FloorDrop = 0.f;
	float LastBounceTime = -1.f, Age = 0.f, RestAge = 0.f;
	int32 Bounces = 0;
	bool bPredicted = false, bInit = false, bBurstShown = false, bHitSent = false, bRestOnActor = false;

	/** La de verdad en el servidor (la copia local de un cliente también tiene autoridad sobre sí misma, pero no decide nada). */
	bool IsServer() const { return HasAuthority() && !bPredicted; }
	void EnsureInit();
	void Step(float Dt);
	/** Adelanta la simulación (retraso de la red) sin que se vea el salto. */
	void SkipAhead(float Seconds);
	bool Sweep(const FVector& A, const FVector& B, FHitResult& Hit) const;
	void Touch(const FHitResult& Hit, float Speed, bool bRest);
	void HitPerson(const FHitResult& Hit);
	/** Queda quieta o pegada donde está. En el servidor además lo manda. */
	void Settle(uint8 State, AActor* To, FName Bone);
	void FollowRest();
	FTransform RestBase() const;
	void PlaceMesh(float DeltaSeconds);
	void Explode();
	void DealDamage();
	void ShowBurst();
	void PushBodies(const FVector& Where) const;
	bool IsLocalThrower() const;
	/** Una pegada o cuchillazo a una persona la decide el que la tiró: en el resto de las máquinas las atraviesa. */
	bool PassesPeople() const;
	void TryPickUp();
	float ServerNow() const;
	class AMW19Character* GetThrower() const;
};
