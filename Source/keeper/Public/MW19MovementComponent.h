// MW19MovementComponent.h
// Componente de movimiento estilo MW19: sprint con inercia, slide cancelable, mantle/vault automático.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MW19MovementNet.h"
#include "MW19MovementComponent.generated.h"

UENUM(BlueprintType)
enum class EMW19MovementState : uint8
{
	None,
	Sprinting,
	Sliding,
	Mantling,
	Prone
};

// Estado del movimiento que el servidor replica a los demás clientes (no al dueño): sin la altura de la cápsula, la copia no
// sabía si la posición que llegaba era la de alguien parado o agachado.
USTRUCT()
struct FMW19MoveRep
{
	GENERATED_BODY()
	UPROPERTY() uint8 State = 0;
	UPROPERTY() uint16 HalfHeight100 = 0; // media altura x 100 (0 = todavía no llegó)
	bool operator==(const FMW19MoveRep& O) const { return State == O.State && HalfHeight100 == O.HalfHeight100; }
	bool operator!=(const FMW19MoveRep& O) const { return !(*this == O); }
};

UCLASS()
class UMW19MovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UMW19MovementComponent();

	// ---------------- SPRINT ----------------
	// Valores base convertidos de CoD (1 metro = 100 unidades de Unreal):
	// 6.0 m/s caminando/trotando, 8.0 m/s corriendo, 9.2 m/s super sprint, 3.0 m/s agachado.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint")
	float WalkSpeed = 600.f;

	// Altura del salto (cm que sube la base de la cápsula). JumpZVelocity se deriva de acá y de la gravedad real del
	// componente: v = sqrt(2 * g * h). 73 cm queda 7 cm por debajo de una barrera de hormigón de 80: eso ya es mantle.
	// 0 = usar JumpZVelocity tal cual. cg_jumpHeight la pisa en juego (-1 = no pisar).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Salto")
	float JumpApexHeight = 73.f;
	void UpdateJumpVelocity();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint")
	float SprintSpeed = 800.f;

	// Velocidad agachado (mapea a MaxWalkSpeedCrouched del CharacterMovementComponent base)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint")
	float CrouchSpeed = 300.f;

	// Tiempo (segundos) para llegar de WalkSpeed a SprintSpeed. MW19 tiene una aceleración
	// bien marcada al arrancar a correr, no es instantáneo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint")
	float SprintAccelTime = 0.25f;

	// Tiempo para frenar de Sprint a Walk al soltar la tecla (deceleración con "peso").
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint")
	float SprintDecelTime = 0.35f;

	// Se llama en CADA apretada de la tecla de sprint (no en el release — el sprint ya no
	// requiere mantenerla apretada). Primera apretada: toggle on/off. Doble apretada rápida
	// (dentro de DoubleTapWindow): activa Super Sprint, si no está en cooldown.
	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void OnSprintPressed();
	bool IsSuperSprintEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void StartSprint();

	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void StopSprint();

	// ---------------- SUPER SPRINT ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint|SuperSprint")
	float SuperSprintSpeed = 920.f;

	// Cuánto dura el Super Sprint antes de volver a Sprint normal
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint|SuperSprint")
	float SuperSprintDuration = 5.f;

	// Cooldown antes de poder volver a activar Super Sprint (arranca cuando termina el actual)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint|SuperSprint")
	float SuperSprintCooldown = 5.f;

	// Ventana de tiempo entre dos apretadas de sprint para que cuenten como "doble tap"
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sprint|SuperSprint")
	float DoubleTapWindow = 0.3f;

	UFUNCTION(BlueprintPure, Category = "MW19|Sprint|SuperSprint")
	bool IsSuperSprinting() const { return bIsSuperSprinting; }

	UFUNCTION(BlueprintPure, Category = "MW19|Sprint|SuperSprint")
	float GetSuperSprintCooldownRemaining() const { return FMath::Max(SuperSprintCooldownRemaining, 0.f); }

	// Componente Y (adelante/atrás) del input de movimiento crudo, actualizado cada frame desde
	// AMW19Character::Input_Move. Solo se puede correr con valores > 0 (W, W+A, W+D) — nunca de
	// costado solo (A/D) ni hacia atrás (S, S+A, S+D).
	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void SetForwardInputValue(float NewValue) { ForwardInputValue = NewValue; }
	bool IsSprintWanted() const { return bWantsToSprint; }
	float GetForwardInputValue() const { return ForwardInputValue; }

	// Mientras esté en true, no se puede entrar (ni permanecer) en Sprint — se llama desde
	// AMW19Character cuando se empieza/deja de apuntar.
	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void SetAimingBlocksSprint(bool bNewBlocks) { bAimingBlocksSprint = bNewBlocks; }

	// ---------------- CUERPO A CUERPO ----------------
	// Mientras dura un golpe no se esprinta (vuelve solo al terminar si se sigue pidiendo).
	void SetMeleeBlocksSprint(bool bNewBlocks) { bMeleeBlocksSprint = bNewBlocks; }
	/** Aturdido (0..1): camina a los tumbos, más lento, y no esprinta. Lo pone la máquina que lo controla: al servidor le llega con el tope de cada movimiento. */
	void SetStunAlpha(float InAlpha) { StunAlpha = InAlpha; }
	// Envión del golpe: velocidad fija en el piso hacia Dir durante Seconds. Va con cada movimiento a la red (MW19MovementNet).
	void StartMeleeLunge(const FVector& Dir, float SpeedCmS, float Seconds);
	void StopMeleeLunge() { LungeSpeed = 0; LungeTimeLeft = 0.f; }
	bool IsMeleeLunging() const { return LungeSpeed > 0; }
	static constexpr float MaxLungeSpeed = 1100.f, MaxLungeTime = 0.35f, MinLungeInterval = 0.5f;

	// ---------------- SLIDE ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide")
	float SlideImpulse = 900.f;

	// Cuánto dura el slide antes de forzar el paso a Crouch (MW19: ~0.6-0.8s dependiendo de terreno)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide")
	float SlideDuration = 1.0f; // medido en el video de Ghost (00-10-11): ~1.0 s de pose de slide

	// Fricción durante el slide (más baja que caminando, para que deslice). El frenado es fricción x BrakingFrictionFactor (2) x
	// velocidad + SlideBraking. 2026-12-08: 0,15 -> 0,35 (Ghost: "pista enjabonada"): de 900 u/s el slide termina a ~270 en
	// 1 s y recorre ~5,5 m (antes ~450 u/s y ~6,6 m). cg_slideFriction / cg_slideBraking los pisan en juego.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide")
	float SlideFriction = 0.23f; // 2026-12-09: 0,35 -> 0,23 (quedaba muy lento): punto medio ágil

	// Frenado fijo durante el slide (cm/s²). Con la fricción de arriba el slide sigue durando ~1 s como en MW (video de Ghost 00-10-11).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide")
	float SlideBraking = 250.f;

	// Cooldown antes de poder volver a hacer slide (evita spam de slide-cancel infinito)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide")
	float SlideCooldown = 0.4f;

	UFUNCTION(BlueprintCallable, Category = "MW19|Slide")
	void TrySlide();

	// Corta el slide en el acto (saltar o volver a esprintar durante el slide). Devuelve true si estaba deslizando.
	UFUNCTION(BlueprintCallable, Category = "MW19|Slide")
	bool CancelSlide();

	UFUNCTION(BlueprintPure, Category = "MW19|Slide")
	bool IsSliding() const { return CurrentState == EMW19MovementState::Sliding; }

	// Sigue agachado por un slide que terminó solo (no por agacharse a mano): pararse desde acá para esprintar no frena.
	bool IsCrouchedFromSlide() const { return bCrouchedFromSlide; }
	// Cuenta los slides cortados (en el slide o en el tramo final de cg_slideExitGrace): la animación de salida se apura.
	uint32 GetSlideCancelCount() const { return SlideCancelCount; }

	// ---------------- MANTLE / VAULT ----------------
	// Altura máxima de obstáculo que se puede mantlear
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle")
	float MaxMantleHeight = 130.f;

	// Altura mínima (por debajo de esto, el personaje simplemente lo pisa/lo salta, no mantlea)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle")
	float MinMantleHeight = 40.f;

	// Distancia del trace hacia adelante para detectar el obstáculo
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle")
	float MantleTraceDistance = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle")
	float MantleDuration = 0.45f;

	// Intenta iniciar un mantle/vault; devuelve true si encontró un obstáculo mantleable
	UFUNCTION(BlueprintCallable, Category = "MW19|Mantle")
	bool TryMantle();

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle")
	bool IsMantling() const { return CurrentState == EMW19MovementState::Mantling; }

	UFUNCTION(BlueprintPure, Category = "MW19")
	EMW19MovementState GetMovementState() const { return CurrentState; }

	// ---------------- CROUCH / PRONE ----------------
	// (Categoría renombrada — antes decía "MW19|Prone" igual que unas propiedades de cámara
	// en el Character, y aparecían dos secciones "Prone" en Details sin quedar claro cuál
	// era cuál. Esta es la del MOVIMIENTO/cápsula; la otra, en el Character, es de cámara.)

	// Velocidad arrastrándote tumbado — bien lenta.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float ProneSpeed = 150.f;

	// Media altura de la cápsula estando tumbado (bien baja, pegado al piso). Compará contra
	// CrouchedHalfHeight (nativo del motor) y la altura de pie para que la proporción se sienta
	// bien — normalmente Prone es bastante más bajo que Crouch.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float ProneCapsuleHalfHeight = 34.f;

	// Togglea Prone: si ya estás tumbado, te levanta a AGACHADO (no de pie) — es lo que hace
	// la tecla C/Crouch. Si no estás tumbado, te tumba desde donde estés (de pie o agachado).
	// Llamar desde el mismo input de Crouch (C).
	UFUNCTION(BlueprintCallable, Category = "MW19|Movement|CrouchProne")
	void TryProne();

	// Te levanta desde Prone hasta quedar DE PIE (no solo agachado) — es lo que hace la tecla
	// de salto/espacio mientras estás tumbado. Si no hay lugar para pararte del todo, no hace
	// nada (te quedás tumbado).
	UFUNCTION(BlueprintCallable, Category = "MW19|Movement|CrouchProne")
	void StandUpFromProne();

	// Qué tan rápido interpola la cápsula entre DE PIE y AGACHADO (las dos direcciones).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float CapsuleHeightInterpSpeed = 8.f;

	// Duración (s) de agacharse / pararse (de pie <-> agachado) con curva S (arranca y frena suave). En MW19 (video
	// jump-crouch-prone-to-implement.mp4) tarda ~0,25 s, 10-90 % en ~0,16 s; Ghost lo pidió 10-15 % más corto: 0,22 s
	// (12 % más corto, 10-90 % en ~0,13 s). 0 = la interpolación exponencial vieja (CapsuleHeightInterpSpeed). Cuerpo a tierra no la usa.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float CrouchTransitionTime = 0.22f;

	// Qué tan rápido interpola la cápsula en cualquier transición que INVOLUCRE Prone (entrar
	// o salir, en cualquiera de las dos direcciones — agachado↔tumbado o de pie↔tumbado).
	// Separado del de arriba a propósito, para poder hacer Prone más lento sin afectar
	// Crouch/Stand.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float ProneCapsuleInterpSpeed = 4.f;

	// Mientras la cápsula está EN PLENO cambio de postura (subiendo/bajando), la velocidad
	// máxima queda recortada a este porcentaje de la de caminar normal — le da la sensación
	// de "peso"/inercia al personaje moviéndose durante la transición.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float TransitionSpeedMultiplier = 0.5f;

	// Apenas termina una transición (parado, agachado o tumbado ya asentado), la velocidad
	// se mantiene recortada un ratito más — el "acomodo"/fatiga de haberse movido.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float SettleDuration = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|CrouchProne")
	float SettleSpeedMultiplier = 0.75f;

	UFUNCTION(BlueprintPure, Category = "MW19|Movement|CrouchProne")
	bool IsProne() const { return CurrentState == EMW19MovementState::Prone; }
	/** Se apretó cuerpo a tierra en el aire: se tira al tocar el piso. */
	bool bProneOnLand = false;

	// Altura de la cápsula de pie (cacheada en BeginPlay); la usa la pose del arma agachado.
	float GetStandingCapsuleHalfHeight() const { return StandingCapsuleHalfHeight; }

	// ---------------- FRENADO AL ATERRIZAR ----------------
	// Velocidad de caída (unidades/seg, valor absoluto) mínima para que el aterrizaje frene
	// algo — saltitos chicos no deberían frenarte nada.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|LandingBrake")
	float MinFallSpeedForLandingBrake = 500.f;

	// Cuánto dura el frenado después de un aterrizaje "fuerte".
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|LandingBrake")
	float LandingBrakeDuration = 0.3f;

	// Tope de velocidad durante ese frenado, como fracción de la velocidad de caminar normal.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement|LandingBrake")
	float LandingBrakeSpeedMultiplier = 0.35f;

	// Llamar desde ACharacter::Landed() — FallSpeed es la velocidad vertical (valor absoluto)
	// justo al tocar el suelo.
	UFUNCTION(BlueprintCallable, Category = "MW19|Movement|LandingBrake")
	void NotifyLanded(float FallSpeed);

	// ---------------- DEBUG ----------------
	// Panel en pantalla, actualizado en vivo, con la velocidad actual y todos los valores que
	// la afectan (útil para calibrar Sprint/Crouch/Prone/Transition/Settle/LandingBrake sin
	// tener que adivinar qué se está aplicando en cada momento).
	UPROPERTY(EditAnywhere, Category = "MW19|Debug")
	bool bShowSpeedDebug = false;

	// Multiplicador de velocidad aportado por las piezas del arma actualmente equipada
	// (culatas/cañones pesados = caminás más lento). 1.0 = sin efecto. También ajusta
	// MaxWalkSpeedCrouched, no solo la velocidad de pie.
	UFUNCTION(BlueprintCallable, Category = "MW19|Sprint")
	void SetWeaponSpeedMultiplier(float NewMultiplier);

	// Velocidades propias del arma equipada, en m/s como en el panel (0 = velocidad por defecto
	// de este componente). ADSMoveSpeed limita la velocidad mientras se apunta. El SuperSprint
	// se escala en la misma proporción que el Sprint.
	UFUNCTION(BlueprintCallable, Category = "MW19|Movement")
	void SetWeaponMobility(float MoveSpeedMs, float CrouchSpeedMs, float SprintSpeedMs, float ADSMoveSpeedMs,
		float SuperSprintSpeedMs = 0.f, float SuperSprintDurationSec = 0.f);

	// Sprint actual / sprint por defecto (para escalar umbrales de animación).
	UFUNCTION(BlueprintPure, Category = "MW19|Movement")
	float GetSprintSpeedScale() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Sprint")
	float GetWeaponSpeedMultiplier() const { return WeaponSpeedMultiplier; }

	// ---------------- VELOCIDAD POR DIRECCIÓN ----------------
	// Fracción de la velocidad hacia adelante al ir de costado / hacia atrás (estilo IW: player_strafeSpeedScale /
	// player_backSpeedScale). El arma la pisa con SetWeaponDirectionalSpeed (WeaponStats.h, Mobility); 0 en el arma = estos.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DefaultStrafeSpeedMultiplier = 0.82f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Movement", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DefaultBackSpeedMultiplier = 0.68f;

	// Multiplicadores del arma (0 = default del componente; los de ADS en 0 = los de cadera).
	UFUNCTION(BlueprintCallable, Category = "MW19|Movement")
	void SetWeaponDirectionalSpeed(float HipStrafe, float HipBack, float ADSStrafe, float ADSBack);

	// Multiplicador por dirección que se aplica este cuadro (1 = adelante o sin efecto) y los que lo forman.
	float GetDirectionalSpeedMultiplier() const;
	void GetDirectionalSpeedScales(float& OutStrafe, float& OutBack) const;

	// ---------------- SALTO DESDE EL SLIDE ----------------
	// Fracción de la velocidad horizontal que se conserva al saltar cortando un slide (1 = toda, como antes).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SlideJumpSpeedScale = 0.92f; // 2026-12-09: 0,82 -> 0,92 (slide cancel más ágil)

	// Frenado horizontal en el aire (cm/s²) después de saltar desde un slide, hasta la velocidad de caminar del arma.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Slide", meta = (ClampMin = "0.0"))
	float SlideJumpAirBraking = 220.f; // 2026-12-09: 420 -> 220

	// El Character avisa que el salto que viene corta un slide (DoJump aplica SlideJumpSpeedScale).
	void MarkSlideJump() { bSlideJumpPending = true; }
	bool IsSlideJumpPending() const { return bSlideJumpPending; }
	bool IsInSlideJump() const { return bSlideJumpAir; }

	// ---------------- RED (MW19MovementNet.h / .cpp) ----------------
	// true si el estado llega por la red: peón de un cliente en el servidor, o copia simulada en otro cliente.
	bool IsNetDriven() const;
	void BeginRecordedMove(class FSavedMove_MW19& Move); // cliente: anota con qué se simula el movimiento que empieza
	void ApplyNetState(const FMW19MoveNetState& S, bool bFromClient);
	void SetSlideAir(bool bAir, float Cap) { bSlideJumpAir = bAir; SlideJumpAirCap = Cap; }
	FMW19MoveRep MakeMoveRep() const;
	void ApplyMoveRep(const FMW19MoveRep& R);
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void BeginPlay() override;

	// Sobreescribimos estas dos (son virtual en la clase base) para que el resize de cápsula
	// NUNCA sea instantáneo — dejamos que TickCapsuleHeight() lo haga suave, siempre. Sin
	// esto, el motor tiene su propia lógica interna que resetea bIsCrouched cada frame si no
	// pasás por estas funciones (por eso togglear el flag a mano directamente no funcionaba).
	virtual void Crouch(bool bClientSimulation = false) override;
	virtual void UnCrouch(bool bClientSimulation = false) override;

	// Acá (no escribiendo directo sobre MaxWalkSpeed/MaxWalkSpeedCrouched) es donde tiene que
	// vivir el override de Prone y los clamps de inercia/acomodo/aterrizaje — el motor llama
	// esto FRESCO cada frame sin persistir nada, así que no hay riesgo de dejar una propiedad
	// pisada para siempre después de que termine una transición.
	virtual float GetMaxSpeed() const override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

	virtual void ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration) override;
	virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel) override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;
	virtual void OnClientCorrectionReceived(class FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity,
		UPrimitiveComponent* NewBase, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection) override;

private:
	// Tope de velocidad según el estado, el arma y los recortes temporales (GetMaxSpeed devuelve esto o el del movimiento en red).
	float ComputeMaxSpeed() const;
	float GetAllowedSpeedCap() const;
	void RememberAllowedCap();
	void ApplySlideFriction(bool bSliding);
	// Cambia la altura dejando los pies donde están.
	void SetCapsuleFeetPlanted(float NewHalfHeight);

	FMW19NetworkMoveDataContainer NetMoveContainer;
	float MoveSpeedCap = -1.f;             // >= 0: el movimiento en curso usa este tope (red)
	bool bMoveSlideStart = false;          // este cuadro arrancó un slide (va en el movimiento que sigue)
	bool bMoveSlideJump = false;           // el salto de este cuadro cortó un slide
	float LastRecordedHalfHeight = 0.f;
	float HalfHeightBeforeCorrection = -1.f;
	float LastServerSlideStamp = -999.f;
	float PrevAllowedCap = 0.f;
	float PrevAllowedCapUntil = 0.f;

	// Agachado con algo encima: pidió pararse y no entra (se para solo cuando hay lugar, como en CoD).
	bool bStandBlocked = false;

	EMW19MovementState CurrentState = EMW19MovementState::None;

	bool bWantsToSprint = false;
	float CurrentTargetSpeed = 0.f;
	float WeaponSpeedMultiplier = 1.f;
	float WeaponADSMoveSpeed = 0.f;
	bool bCapturedDefaultSpeeds = false;
	float DefaultWalkSpeed = 600.f;
	float DefaultCrouchSpeed = 300.f;
	float DefaultSprintSpeed = 800.f;
	float DefaultSuperSprintSpeed = 920.f;
	float DefaultSuperSprintDuration = 5.f;
	float ForwardInputValue = 0.f;
	bool bAimingBlocksSprint = false;
	bool bMeleeBlocksSprint = false;
	float StunAlpha = 0.f;
	uint16 LungeYaw = 0, LungeSpeed = 0; // redondeados como viajan, así los dos lados simulan lo mismo
	float LungeTimeLeft = 0.f;
	float LungeStampStart = -999.f;      // servidor: reloj del cliente al empezar el envión

	bool bIsSuperSprinting = false;
	float SuperSprintTimeRemaining = 0.f;
	float SuperSprintCooldownRemaining = 0.f;
	float TimeSinceLastSprintPress = 999.f;

	// True mientras el jugador esté "pidiendo" Super Sprint (double-tap) pero todavía en
	// cooldown — apenas el cooldown llega a 0, se dispara solo, sin necesitar otro double-tap
	// perfectamente cronometrado justo en ese frame.
	bool bSuperSprintQueued = false;

	// True solo si las condiciones para correr se cumplen AHORA MISMO (no apuntando + con
	// input hacia adelante). Se re-evalúa cada frame, así que el sprint se frena/retoma solo
	// sin necesidad de soltar y volver a apretar la tecla.
	bool CanSprintNow() const;

	// Slide
	float SlideTimeRemaining = 0.f;
	float SlideCooldownRemaining = 0.f;
	bool bStandingFromSlideCancel = false; // parándose por cancelar el slide: sin el frenado de pararse
	bool bCrouchedFromSlide = false;       // agachado porque el slide terminó solo (se limpia al pararse)
	float SlideExitGraceRemaining = 0.f;   // tramo final después de un slide completo en que saltar/agacharse lo cancela
	uint32 SlideCancelCount = 0;
	bool bSlideJumpPending = false; // el próximo DoJump corta un slide
	bool bSlideJumpAir = false;     // en el aire después de saltar desde un slide (frenado aparte)
	float SlideJumpAirCap = 0.f;    // tope horizontal en ese aire, baja SlideJumpAirBraking por segundo
	float WeaponStrafeMult = 0.f, WeaponBackMult = 0.f, WeaponADSStrafeMult = 0.f, WeaponADSBackMult = 0.f;
	FVector SlideDirection = FVector::ZeroVector;
	float OriginalGroundFriction = 8.f;
	float OriginalBrakingDeceleration = 2048.f;

	// Mantle
	float MantleTimeElapsed = 0.f;
	FVector MantleStartLocation = FVector::ZeroVector;
	FVector MantleTargetLocation = FVector::ZeroVector;

	void TickSprint(float DeltaTime);
	void TickSlide(float DeltaTime);
	void TickMantle(float DeltaTime);

	void EndSlide();
	void EndMantle();

	// Prone
	float StandingCapsuleHalfHeight = 88.f; // cacheado en BeginPlay, antes de tocar nada

	// Chequea (con un sweep hacia arriba) si hay lugar para crecer la cápsula hasta
	// TargetHalfHeight sin chocar contra nada — usado antes de levantarse de Prone.
	bool CanStandUpTo(float TargetHalfHeight) const;

	// Se llama TODOS los frames (sin importar el estado) — interpola la cápsula hacia la
	// altura target según el estado actual (de pie/agachado/tumbado) y reposiciona al
	// personaje para que los pies se mantengan plantados mientras la cápsula crece/achica.
	// Esto reemplaza el resize instantáneo que hacían Crouch()/UnCrouch() nativos — por eso
	// ya no los llamamos, solo togglear el flag bIsCrouched.
	void TickCapsuleHeight(float DeltaTime);

	// La malla del cuerpo cuelga de la cápsula: al achicarse (agachado / cuerpo a tierra) el centro del actor baja y la malla
	// se hundía en el piso. Sube la malla (y BaseTranslationOffset, que usa el suavizado de red) lo que bajó el centro, así los
	// pies quedan en la base de la cápsula en cualquier postura. Corre en todos los roles (la cápsula también cambia en proxies).
	void SyncMeshToCapsule();
	float InitialMeshOffsetZ = 0.f;
	float AppliedMeshLift = 0.f;
	bool bMeshOffsetCached = false;

	// Estado de la transición/acomodo — ver comentarios en TickCapsuleHeight().
	bool bIsCapsuleTransitioning = false;
	// Transición de/a agachado con curva S: altura de partida, objetivo y tiempo transcurrido.
	float CrouchFromHalfHeight = -1.f;
	float CrouchToHalfHeight = -1.f;
	float CrouchTransitionElapsed = 0.f;
	float SettleTimeRemaining = 0.f;

	// Frenado al aterrizar — ver NotifyLanded().
	float LandingBrakeTimeRemaining = 0.f;

	void DrawSpeedDebug() const;
};
