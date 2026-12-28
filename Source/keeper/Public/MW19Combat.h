// MW19Combat.h
// Tipos de daño y datos de combate que comparten la vida, el cuerpo a cuerpo, las granadas, los avisos de bajas y el puntaje.
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/DamageType.h"
#include "MW19Combat.generated.h"

UENUM()
enum class EMW19DamageKind : uint8
{
	Bullet,
	Melee,
	Explosive,
	Fire,
	Fall,
	World
};

UCLASS()
class KEEPER_API UMW19DamageType : public UDamageType
{
	GENERATED_BODY()
public:
	EMW19DamageKind Kind = EMW19DamageKind::Bullet;
	/** De qué fue el daño. Los eventos sin tipo propio (balas de antes) salen por la clase del evento. */
	static EMW19DamageKind KindOf(const struct FDamageEvent& E);
};
UCLASS()
class KEEPER_API UMW19DamageMelee : public UMW19DamageType { GENERATED_BODY() public: UMW19DamageMelee() { Kind = EMW19DamageKind::Melee; } };
UCLASS()
class KEEPER_API UMW19DamageExplosive : public UMW19DamageType { GENERATED_BODY() public: UMW19DamageExplosive() { Kind = EMW19DamageKind::Explosive; } };
UCLASS()
class KEEPER_API UMW19DamageFire : public UMW19DamageType { GENERATED_BODY() public: UMW19DamageFire() { Kind = EMW19DamageKind::Fire; } };
UCLASS()
class KEEPER_API UMW19DamageFall : public UMW19DamageType { GENERATED_BODY() public: UMW19DamageFall() { Kind = EMW19DamageKind::Fall; } };

/** Quién mató, con qué y cuánto le había hecho: va con la muerte a todas las máquinas (avisos de bajas y tarjeta del ejecutor). */
USTRUCT()
struct FMW19KillInfo
{
	GENERATED_BODY()

	/** Pawn del que mató; nulo si fue el mapa o una caída. */
	UPROPERTY() TObjectPtr<AActor> Killer;
	/** Data asset del arma o del equipo con que mató (icono y nombre). */
	UPROPERTY() TObjectPtr<UObject> Weapon;
	UPROPERTY() EMW19DamageKind Kind = EMW19DamageKind::World;
	UPROPERTY() bool bHeadshot = false;
	/** Daño e impactos del que mató en esta vida, y cuántos distintos le habían pegado. */
	UPROPERTY() uint8 Hits = 0;
	UPROPERTY() uint8 Attackers = 0;
	UPROPERTY() uint16 Damage = 0;
	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	/** Servidor: el jugador que hizo el daño, aunque su cuerpo ya no esté. */
	TWeakObjectPtr<class APlayerState> KillerPlayer;
};

/** Daño recibido por el jugador de esta máquina: el arco rojo de dirección. */
struct FMW19DamageMark
{
	FVector Source = FVector::ZeroVector;
	float Time = -100.f;
	float Amount = 0.f;
};

/** Quién le hizo daño a un personaje en esta vida (servidor): asistencias y tarjeta de muerte. */
struct FMW19Attacker
{
	TWeakObjectPtr<AActor> Pawn;
	TWeakObjectPtr<class APlayerState> Player;
	float Damage = 0.f;
	int32 Hits = 0;
	/** El primer golpe y el último. */
	float FirstTime = 0.f, Time = 0.f;
};
