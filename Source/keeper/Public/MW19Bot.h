// MW19Bot.h
// Un bot: maneja a AMW19Character con las mismas teclas que una persona (Input_*). Ve, oye, reacciona con demora, apunta con un error que
// se achica mientras sigue al blanco, y se mueve por el mapa de navegación de la partida. Las cuatro dificultades son las de MW19
// (recluta, regular, curtido, veterano); los números de reacción y puntería no están en los scripts: son estimados. Ver Docs/MATCH.md.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "MW19Equipment.h"
#include "MW19Bot.generated.h"

class AMW19Character;
class AMW19GameMode;

UCLASS()
class KEEPER_API AMW19BotController : public AController
{
	GENERATED_BODY()
public:
	AMW19BotController();
	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** 0 recluta, 1 regular, 2 curtido, 3 veterano. */
	void SetSkill(int32 InSkill);
	/** Un disparo o una explosión. */
	void HearNoise(const FVector& Where, AActor* Maker, float ReachCm);
	void NotifyDamaged(APawn* From, const FVector& Where, float Damage);
	FString Describe() const;

private:
	/** Lo que sabe de un enemigo. */
	struct FContact
	{
		TWeakObjectPtr<AMW19Character> Who;
		FVector At = FVector::ZeroVector, Vel = FVector::ZeroVector;
		double SeenAt = -100.0;		// última vez que lo vio, lo oyó de cerca o le pegó
		float Notice = 0.f;			// 0..1: a 1 se dio cuenta
		bool bVisible = false, bHeadOnly = false;
		bool Known() const { return Notice >= 1.f; }
	};
	/** Recorre el mapa; se tirotea; va adonde vio al enemigo por última vez; se cubre; espera en un lugar. */
	enum class EMode : uint8 { Roam, Fight, Hunt, Cover, Hold };

	int32 Skill = 1;
	/** Cómo es este bot: cuánto se arriesga, cuánto corre, cuánto busca la cabeza, si se queda esperando. */
	float Bold = 0.5f, Hurry = 0.7f, HeadLove = 0.2f;
	bool bCamper = false;
	float Seed = 0.f;

	TArray<FContact> Contacts;
	TWeakObjectPtr<AMW19Character> Target;
	double TargetSince = -100.0, NextSense = 0.0, LastSense = 0.0, NextThink = 0.0;
	EMode Mode = EMode::Roam;
	double ModeSince = 0.0, HoldUntil = 0.0;

	// Camino
	TArray<FVector> Path;
	int32 PathIndex = 0;
	bool bSprintGoal = false, bMoving = false;
	/** Va a un punto de la recorrida: al llegar mira un poco antes de seguir. */
	bool bArrive = false;
	/** Agachado: lejos y quieto, o esperando. */
	bool bLow = false;
	double NextPath = 0.0, StuckSince = -1.0, DodgeUntil = 0.0;
	FVector StuckAt = FVector::ZeroVector, DodgeDir = FVector::ZeroVector;
	int32 StuckTries = 0;

	// Vista
	FVector2D TurnVel = FVector2D::ZeroVector;		// grados/s (yaw, pitch)
	FVector2D AimError = FVector2D::ZeroVector;		// grados; se achica mientras le apunta
	FVector2D Tremor = FVector2D::ZeroVector;		// grados; lo que la mano tiembla ahora encima de adonde quiere apuntar
	FVector TrackVel = FVector::ZeroVector;
	bool bAimHead = false, bOnTarget = false;
	/** Tiene a la vista el lugar donde perdió al enemigo. */
	bool bSpotOpen = false;
	double GlanceUntil = 0.0, NextGlance = 0.0;
	float GlanceYaw = 0.f, RestYaw = 0.f;			// desvío del camino; hacia dónde mira parado
	bool bStill = false;
	FVector AlertAt = FVector::ZeroVector;			// algo que oyó o de donde le pegaron
	double AlertFrom = -100.0, AlertUntil = -100.0;

	// Gatillo
	bool bTrigger = false, bAiming = false;
	double BurstSince = 0.0, BurstEnd = 0.0, NextBurst = 0.0, NextMelee = 0.0, NextSemi = 0.0, NextSwitch = 0.0;
	float Strafe = 0.f;
	double StrafeUntil = 0.0;

	// Granada en la mano
	bool bThrowing = false, bThrowReady = false;
	EMW19EquipmentSlot ThrowSlot = EMW19EquipmentSlot::Lethal;
	double ThrowSince = 0.0, NextThrow = 0.0;
	float ThrowHold = 0.f;
	FRotator ThrowAim = FRotator::ZeroRotator;

	AMW19Character* Me() const;
	AMW19GameMode* Match() const;
	FVector Feet() const;
	double Now() const;
	void SetMode(EMode M);
	void Forget();

	void Sense();
	bool CanSee(const AMW19Character& O, const FVector& Eye, bool& bHeadOnly) const;
	FContact& ContactOf(AMW19Character* C);
	FContact* TargetContact();
	void PickTarget();
	void Think();
	void ThinkWeapon(const FContact* T);
	void ThinkRoam();
	bool FleeGrenade();
	bool FindCover(const FVector& Threat, FVector& Out) const;
	bool TryThrow(const FContact& T);
	bool TryKnife(const FContact& T);
	bool StartThrow(EMW19EquipmentSlot Slot, const FRotator& Aim, float Hold);
	bool SolveThrow(const UMW19EquipmentDataAsset& Item, const FVector& From, const FVector& To, FRotator& Out) const;

	bool GoTo(const FVector& Where, bool bSprint);
	void StopMoving() { Path.Reset(); PathIndex = 0; }
	bool HasPath() const { return Path.IsValidIndex(PathIndex); }
	void Move(float Dt);
	bool Walkable(const FVector& From, const FVector& To) const;
	FVector LookAhead(float Cm) const;
	void Look(float Dt);
	void Shoot(float Dt);
	void SetTrigger(bool bDown);
	void SetAiming(bool bDown);
	void ReleaseAll();
};
