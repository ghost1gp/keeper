// MW19Melee.h
// Cuerpo a cuerpo: los números de un golpe (culatazo, puños o cuchillo). La lógica está en MW19CharacterMelee.cpp.
#pragma once

#include "CoreMinimal.h"
#include "MW19Melee.generated.h"

UENUM(BlueprintType)
enum class EMW19MeleeKind : uint8
{
	Gun		UMETA(DisplayName = "Culatazo"),
	Fists	UMETA(DisplayName = "Puños"),
	Knife	UMETA(DisplayName = "Cuchillo")
};

// Golpe en curso en primera persona: qué clip se está viendo.
UENUM(BlueprintType)
enum class EMW19MeleeOutcome : uint8
{
	Miss,	// al aire (o contra una pared)
	Hit,
	Fatal	// el que mata
};

USTRUCT(BlueprintType)
struct FMW19MeleeStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee") EMW19MeleeKind Kind = EMW19MeleeKind::Gun;

	// El mismo en todas las zonas del cuerpo (así viene en la ficha de MW19: no hay golpe a la cabeza).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float Damage = 50.f;

	// Alcance por postura, en metros, del ojo al cuerpo del otro. Ficha del cuchillo: 50 / 48 / 36 pulgadas.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float StandRange = 1.27f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float CrouchRange = 1.22f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float ProneRange = 0.91f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float AlternateRange = 1.27f;

	// Segundos de un golpe al siguiente (principal y alterno).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.1")) float AttackTime = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.1")) float AlternateAttackTime = 1.1f;

	// Desde qué distancia (m) el golpe te lleva hasta el otro. 0 = sin envión. Tabla de sym.gg (MW3): 1,27 m, igual que el alcance de
	// pie, o sea que el envión solo cierra el hueco que falta para que la hoja llegue.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float LungeRange = 1.27f;

	// Cuándo suena el golpe al aire y cuándo pega, en segundos desde que arranca (marcas del clip de IW).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0")) float SwingTime = 0.133f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.02")) float HitTime = 0.233f;

	// Juego de sonidos: melee_attack_<Set>, melee_character_<Set>[_<Material>], melee_world_<Set>[_<Material>]_<superficie>.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee") FString SoundSet = TEXT("gun_lrg");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee") FString SoundMaterial = TEXT("polymer");

	float GetRangeCm(bool bCrouched, bool bProne, bool bAlternate) const
	{
		const float M = bProne ? ProneRange : (bCrouched ? CrouchRange : (bAlternate ? AlternateRange : StandRange));
		return M * 100.f;
	}
	float GetAttackTime(bool bAlternate) const { return FMath::Max(bAlternate ? AlternateAttackTime : AttackTime, HitTime + 0.05f); }
};
