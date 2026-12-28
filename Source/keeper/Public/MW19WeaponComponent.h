// MW19WeaponComponent.h
// Recoil por curva (patrón, no random puro) que mueve la mira, spread cadera/ADS, timing
// sprint-to-fire, munición (cargador + reserva) y recarga.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WeaponStats.h"
#include "MW19WeaponComponent.generated.h"

// Se dispara cada vez que cambia la munición (disparo, recarga terminada, arma nueva) — para el HUD.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMW19OnAmmoChanged, int32, AmmoInMagazine, int32, ReserveAmmo);

// Se dispara al empezar (bStarted = true) y al terminar o cancelarse (bStarted = false) una recarga.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMW19OnReloadStateChanged, bool, bStarted);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UMW19WeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMW19WeaponComponent();

	// ---------------- FIRE RATE ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon")
	float RoundsPerMinute = 700.f;

	// ---------------- RECOIL PATTERN ----------------
	// Curva que define el recoil vertical POR DISPARO (X = disparo Nro, Y = grados de pitch que
	// sube la mira en ese tiro). Con una curva en vez de random puro, el patrón es "aprendible".
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil")
	TObjectPtr<UCurveFloat> VerticalRecoilCurve;

	// Curva de recoil horizontal (puede tener signo, para simular el "zigzag" típico de CoD)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil")
	TObjectPtr<UCurveFloat> HorizontalRecoilCurve;

	// Variación aleatoria ligera sobre la curva, para que no sea 100% idéntico tiro a tiro
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RecoilRandomness = 0.15f;

	// Velocidad a la que la mira "recupera" el recoil cuando se deja de disparar (pull-down automático)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil")
	float RecoilRecoverySpeed = 6.f;

	// Qué fracción del recoil acumulado se recupera sola al dejar de disparar.
	// 0 = nada (el jugador baja la mira a mano), 1 = vuelve exacto al punto inicial.
	// MW19 recupera poco: la mayor parte del control lo hace el jugador con el mouse.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RecoilRecoveryFraction = 0.5f;
	float DefaultRecoilRecoveryFraction = -1.f; // valor del BP (se usa si el arma no define el suyo)

	// Multiplicador de recoil en ADS vs cadera (en ADS el recoil suele sentirse más controlado por el sight)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Recoil")
	float ADSRecoilMultiplier = 0.7f;
	float DefaultADSRecoilMultiplier = -1.f;

	// ---------------- SPREAD (bloom) — SOLO FALLBACK ----------------
	// Con un arma equipada TODO el spread sale de su Data Asset (Stats > Precision > Spread:
	// valores por postura, ADS, bloom y suavizado). Estos cuatro solo se usan si no hay arma
	// equipada (o el arma no pasó por ApplyStatModifiers).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Spread (fallback sin arma)")
	float HipFireSpreadDeg = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Spread (fallback sin arma)")
	float ADSSpreadDeg = 0.3f;

	// Cuánto crece el spread por disparo consecutivo (bloom), hasta un máximo
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Spread (fallback sin arma)")
	float SpreadGrowthPerShot = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Spread (fallback sin arma)")
	float MaxSpreadMultiplier = 2.5f;

	// Velocidad con la que el bloom vuelve a 1 al dejar de disparar.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Spread (fallback sin arma)")
	float BloomRecoverySpeed = 3.f;

	// ---------------- SPRINT-TO-FIRE ----------------
	// Tiempo que tarda en poder disparar tras salir de sprint (MW19: bastante rápido, ~150-200ms)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Timing")
	float SprintToFireDelay = 0.18f;

	// ---------------- MUNICIÓN / RECARGA ----------------
	// Balas de reserva con las que arranca cada arma nueva (además del cargador lleno).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Ammo", meta = (ClampMin = "0"))
	int32 StartingReserveAmmo = 120;

	// Tope de balas de reserva (para futuras cajas de munición / scavenger).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Ammo", meta = (ClampMin = "0"))
	int32 MaxReserveAmmo = 240;

	// Recarga táctica (quedaba al menos 1 bala): se conserva la bala en recámara, así que el
	// arma queda con capacidad + 1 (ej. 30+1), como en MW19. Recarga en vacío: solo capacidad.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Ammo")
	bool bChamberRoundOnTacticalReload = true;

	// Duración de recarga a usar si el arma no tiene animación de Reload asignada (segundos).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Ammo", meta = (ClampMin = "0.1"))
	float FallbackReloadDuration = 2.2f;

	// Momento de la recarga (0..1 sobre la duración) en el que las balas pasan al cargador.
	// Si se cancela (sprint) DESPUÉS de este punto, la recarga ya cuenta — como en MW19.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Ammo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ReloadCommitFraction = 0.75f;

	UPROPERTY(BlueprintAssignable, Category = "MW19|Ammo")
	FMW19OnAmmoChanged OnAmmoChanged;

	UPROPERTY(BlueprintAssignable, Category = "MW19|Ammo")
	FMW19OnReloadStateChanged OnReloadStateChanged;

	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void SetIsAiming(bool bNewAiming) { bIsAiming = bNewAiming; }

	// Delay de sprint-to-fire (usa la variante "en el aire" si el personaje está cayendo).
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void NotifySprintEnded();

	// Delay genérico tras una acción de movimiento (sprint, slide, dive) — tiempos del arma.
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void NotifyActionEnded(EWeaponActionToFire Action);

	// Estado del jugador para el spread de cadera por postura y el sway. Llamar cada frame.
	// MoveAlpha: 0 quieto, 1 a velocidad de caminar completa.
	UFUNCTION(BlueprintCallable, Category = "MW19|Spread")
	void SetStanceState(float InADSAlpha, float InMoveAlpha, bool bInCrouched, bool bInProne, bool bInAir, bool bInSliding);

	// Sprint / super sprint (para FWeaponHipfireSpread::SprintingDeg). Llamar cada frame junto a SetStanceState.
	UFUNCTION(BlueprintCallable, Category = "MW19|Spread")
	void SetStanceSprinting(bool bInSprinting) { bStanceSprinting = bInSprinting; }

	// Dispersión máxima de cadera de la postura actual (ya suavizada, sin bloom). Para depurar.
	UFUNCTION(BlueprintPure, Category = "MW19|Spread")
	float GetCurrentHipMaxSpreadDeg() const { return SmoothedHipMaxDeg; }

	// Multiplicador de bloom actual (1 = primer tiro).
	UFUNCTION(BlueprintPure, Category = "MW19|Spread")
	float GetCurrentBloomMultiplier() const { return CurrentSpreadMultiplier; }

	// Desplazamiento de mira por sway idle en ADS desde la última llamada (grados, X yaw, Y pitch;
	// se SUMA a la Control Rotation). Lo consume el Character en su Tick.
	FVector2D ConsumeIdleSwayDelta();
	// Sway idle aplicado ahora mismo a la vista (grados, X yaw, Y pitch).
	FVector2D GetIdleSwayOffset() const { return IdleSwayOffset; }

	// Parámetros de sensación del kick del arma equipada (suavizado, punch visual).
	const FWeaponRecoilStats& GetWeaponRecoilStats() const { return WeaponRecoil; }
	const FWeaponSwayStats& GetWeaponSwayStats() const { return WeaponSway; }

	// Velocidad (pulgadas/s) y giro (grados/s) del jugador: atenúan el sway idle de ADS como en MW
	// (bg_weaponmotion_idle_*). Llamar cada frame desde el Character.
	// Vuelta de la mira en cadera (FWeaponFeelStats::HipRecovery*, la pone el Character cada cuadro).
	void SetHipRecovery(float DelaySec, float Omega, float Zeta) { HipRecoveryDelay = DelaySec; HipRecoveryOmega = Omega; HipRecoveryZeta = Zeta; }
	void SetIdleMotionInputs(float InMoveSpeedIps, float InTurnDegPerSec) { IdleMoveSpeedIps = InMoveSpeedIps; IdleTurnDegPerSec = InTurnDegPerSec; }

	// Tiempo de recarga del arma en segundos (0 = no definido en el Data Asset).
	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	float GetWeaponReloadTime() const { return WeaponReloadTime; }

	// true si el arma puede disparar AHORA (cadencia, sprint-to-fire, sin recargar y con balas).
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	bool CanFire() const;

	// Llamar cada vez que el arma dispara un tiro. Consume una bala y devuelve el recoil de ESTE
	// tiro en grados (X = yaw/horizontal, Y = pitch/vertical, positivo = la mira sube) — el
	// Character lo suma a la Control Rotation. Devuelve cero si no podía disparar.
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	FVector2D FireShot();

	// Cuánto recoil recuperó la mira desde la última llamada (grados, mismo formato que FireShot,
	// con el signo ya invertido: hay que SUMARLO a la Control Rotation). Lo consume el Character
	// en su Tick — llamarlo resetea el acumulado.
	FVector2D ConsumeRecoilRecoveryDelta();
	// Giro de mira hecho por el JUGADOR este cuadro (grados; X = yaw, Y = pitch). Lo que va en contra del retroceso
	// pendiente se descuenta de la recuperación (KickOpposedInputScalar).
	void ApplyPlayerAimCompensation(const FVector2D& LookDeltaDeg);
	// Kick que debe volver solo (flinch): entra en la misma recuperación que el retroceso.
	void AddRecoverableKick(const FVector2D& KickDeg) { AccumulatedRecoilOffset += KickDeg; }

	UFUNCTION(BlueprintPure, Category = "MW19|Weapon")
	float GetCurrentSpreadDeg() const;

	// Aplica las stats agregadas del WeaponActor (piezas equipadas) a este componente.
	// Llamar cada vez que se arma el arma o se cambia una pieza en el gunsmith.
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void ApplyStatModifiers(const FWeaponAggregatedStats& Stats);

	// Llamar al equipar un arma NUEVA: cargador lleno + reserva inicial. (ApplyStatModifiers solo
	// ajusta la capacidad, para no rellenar munición cada vez que se cambia una pieza.)
	UFUNCTION(BlueprintCallable, Category = "MW19|Ammo")
	void ResetAmmoForNewWeapon();

	// Munición de un arma recogida del piso o guardada en el otro slot (cargador + reserva). Llamar después de
	// ResetAmmoForNewWeapon (que fija la capacidad y la reserva máxima del arma).
	UFUNCTION(BlueprintCallable, Category = "MW19|Ammo")
	void SetAmmoState(int32 InAmmoInMagazine, int32 InReserveAmmo);

	UFUNCTION(BlueprintPure, Category = "MW19|Weapon")
	int32 GetMagazineCapacity() const { return CurrentMagazineCapacity; }

	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	int32 GetAmmoInMagazine() const { return AmmoInMagazine; }

	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	int32 GetReserveAmmo() const { return ReserveAmmo; }

	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	bool IsMagazineEmpty() const { return AmmoInMagazine <= 0; }

	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	bool IsReloading() const { return bIsReloading; }
	// Tiro a tiro (selector de fuego). En automático se dispara mientras se mantiene el gatillo.
	bool IsSemiAuto() const { return bSemiAuto; }
	/** Segundos que faltan para poder disparar después de esprintar (sprint-to-fire). */
	float GetSprintToFireLeft() const { return FMath::Max(SprintEndCooldown, 0.f); }
	void SetSemiAuto(bool b) { bSemiAuto = b; }
	bool bSemiAuto = false;

	// true si tiene sentido recargar: no está recargando, hay reserva y el cargador no está lleno.
	UFUNCTION(BlueprintPure, Category = "MW19|Ammo")
	bool CanReload() const;
	// cg_sprintReload: recargar no corta el sprint y empezar a esprintar no corta la recarga (como en MW19).
	static bool AllowsSprintReload();

	// Empieza una recarga de Duration segundos (<= 0 usa FallbackReloadDuration).
	// Devuelve false si no se podía recargar.
	UFUNCTION(BlueprintCallable, Category = "MW19|Ammo")
	bool StartReload(float Duration);

	// Corta la recarga en curso (sprint, cambio de arma...). Si ya pasó ReloadCommitFraction,
	// las balas ya se transfirieron y se conservan.
	UFUNCTION(BlueprintCallable, Category = "MW19|Ammo")
	void CancelReload();

	// Suma balas a la reserva (respetando MaxReserveAmmo). Para cajas de munición, etc.
	UFUNCTION(BlueprintCallable, Category = "MW19|Ammo")
	void AddReserveAmmo(int32 Amount);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void BeginPlay() override;

private:
	bool bIsAiming = false;
	int32 ShotsFiredInBurst = 0;
	float TimeSinceLastShot = 999.f;
	float LastTickDelta = 0.f;
	float SprintEndCooldown = 0.f;
	float CurrentSpreadMultiplier = 1.f;

	// Multiplicadores que vienen de las piezas equipadas (1.0 = sin piezas / valores base de arriba)
	float PartRecoilMultiplier = 1.f;
	float PartSpreadMultiplier = 1.f;
	int32 CurrentMagazineCapacity = 30;

	// ---- Stats del arma equipada (vienen del Data Asset vía ApplyStatModifiers) ----
	bool bHasWeaponSpread = false;
	FWeaponHipfireSpread WeaponSpread;
	FWeaponRecoilStats WeaponRecoil;
	FWeaponSwayStats WeaponSway;
	float WeaponReloadTime = 0.f;
	float SprintToFireInAirDelay = 0.f;
	float SlideToFireDelay = 0.f;
	float DiveToFireDelay = 0.f;
	int32 WeaponReserveMagazines = 0;

	// Media de las curvas de patrón (para normalizarlas cuando RecoilDegPerSecond > 0).
	float VerticalPatternMean = 1.f;
	// Curvas vacías o en cero (como las placeholder) no sirven de forma: se ignoran en modo stats.
	bool bVerticalPatternUsable = false;
	float BurstDriftPhase = 0.f;
	bool bHorizontalPatternUsable = false;

	// Estado de postura (SetStanceState)
	float StanceADSAlpha = 0.f;
	float StanceMoveAlpha = 0.f;
	bool bStanceCrouched = false;
	bool bStanceProne = false;
	bool bStanceInAir = false;
	bool bStanceSliding = false;
	bool bStanceSprinting = false;

	// Máximo de cadera de la postura, interpolado hacia el objetivo (StanceBlendSpeed) para que la
	// retícula y el cono de las balas no salten al cambiar de postura. < 0 = sin inicializar.
	float SmoothedHipMaxDeg = -1.f;
	float ComputeTargetHipMaxDeg() const;

	// Parámetros de bloom vigentes (los del Data Asset si hay arma, si no los del componente).
	float GetSpreadGrowthPerShot() const { return bHasWeaponSpread ? WeaponSpread.SpreadGrowthPerShot : SpreadGrowthPerShot; }
	float GetMaxSpreadMultiplier() const { return bHasWeaponSpread ? WeaponSpread.MaxSpreadMultiplier : MaxSpreadMultiplier; }
	float GetBloomRecoverySpeed() const { return bHasWeaponSpread ? WeaponSpread.BloomRecoverySpeed : BloomRecoverySpeed; }

	// Sway idle
	float ADSHeldTime = 0.f;
	float IdleSwayAmplitudeAlpha = 0.f;
	float IdleMoveSpeedIps = 0.f;
	float IdleTurnDegPerSec = 0.f;
	float IdleMotionFactor = 1.f;
	float IdleSwayPhaseY = 0.f;
	float IdleSwayPhase = 0.f;
	FVector2D IdleSwayOffset = FVector2D::ZeroVector;
	FVector2D PendingIdleSwayDelta = FVector2D::ZeroVector;

	UCurveFloat* GetVerticalCurve() const;
	UCurveFloat* GetHorizontalCurve() const;
	void TickIdleSway(float DeltaTime);

	// Recoil "pendiente de recuperar" (ya multiplicado por RecoilRecoveryFraction). Al dejar de
	// disparar baja hacia cero, y lo que baja cada frame se acumula en PendingRecoveryDelta.
	FVector2D AccumulatedRecoilOffset = FVector2D::ZeroVector;
	float HipRecoveryDelay = 0.135f, HipRecoveryOmega = 6.5f, HipRecoveryZeta = 0.82f;
	FVector2D RecoveryVelocity = FVector2D::ZeroVector; // °/s de la recuperación (arranque suave)
	FVector2D PendingRecoveryDelta = FVector2D::ZeroVector;
	// Re-disparo en plena vuelta: lo que la cámara siguió bajando al deslizarse (se devuelve durante la subida; neto 0).
	FVector2D RecoilCoastDebt = FVector2D::ZeroVector;
	// Control activo (cg_counterRecoilDamp): grados de tirón hacia abajo del cuadro y su envolvente (0-1).
	float CounterPullDeg = 0.f;
	float CounterPullEnv = 0.f;
	float GetCounterPullEnvelope() const { return CounterPullEnv; }

	// Munición
	int32 AmmoInMagazine = 30;
	int32 ReserveAmmo = 120;

	// Recarga
	bool bIsReloading = false;
	bool bReloadCommitted = false;
	bool bReloadWasTactical = false;
	float ReloadDuration = 0.f;
	float ReloadTimeElapsed = 0.f;

	void CommitReloadAmmo();
	void FinishReload();
	void BroadcastAmmo();
};
