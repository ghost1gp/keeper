// MW19MovementComponent.cpp
#include "MW19MovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "keeper.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"

static TAutoConsoleVariable<float> CVarSlideDownTime(TEXT("cg_slideDownTime"), 0.4f,
	TEXT("Duracion (s) de la bajada de la camara al empezar el slide, con curva S. 0 = exponencial vieja."), ECVF_Default);
static TAutoConsoleVariable<float> CVarJumpHeight(TEXT("cg_jumpHeight"), -1.f,
	TEXT("Altura del salto en cm (JumpZVelocity = sqrt(2 g h) con la gravedad del componente). -1 = JumpApexHeight del componente (73)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchTime(TEXT("cg_crouchTime"), -1.f,
	TEXT("Duración (s) de agacharse / pararse con curva S. -1 = CrouchTransitionTime del componente (0,22), 0 = exponencial vieja."), ECVF_Default);

UMW19MovementComponent::UMW19MovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	// SIN ESTO, Crouch() no hace absolutamente nada — bCanCrouch es false por default en
	// Unreal, y CanCrouchInCurrentState() lo chequea antes de agachar. No tira ningún error,
	// simplemente no pasa nada, que es justo el síntoma que veníamos viendo.
	NavAgentProps.bCanCrouch = true;

	// Salto con gravedad firme estilo MW19 (ver JumpApexHeight): g = 980 * 1,65 = 1617 cm/s², v = sqrt(2 * 1617 * 73) = 486 cm/s,
	// 0,3 s hasta el punto más alto. Los escalones hasta 45 cm se suben caminando.
	GravityScale = 1.65f;
	JumpZVelocity = 486.f;
	MaxStepHeight = 45.f;

	MaxWalkSpeed = WalkSpeed;
	CurrentTargetSpeed = WalkSpeed;
	MaxWalkSpeedCrouched = CrouchSpeed;

	// Guardamos los valores "normales" del motor para poder restaurarlos después del slide
	OriginalGroundFriction = GroundFriction;
	OriginalBrakingDeceleration = BrakingDecelerationWalking;
}

void UMW19MovementComponent::UpdateJumpVelocity()
{
	const float Cv = CVarJumpHeight.GetValueOnGameThread();
	const float H = Cv >= 0.f ? Cv : JumpApexHeight;
	if (H > 0.f)
	{
		JumpZVelocity = FMath::Sqrt(2.f * FMath::Abs(GetGravityZ()) * H);
	}
}

void UMW19MovementComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateJumpVelocity();
	UE_LOG(LogKeeper, Display, TEXT("[JUMP] %s: gravedad %.0f cm/s² (x%.2f), JumpZVelocity %.0f cm/s -> %.1f cm, MaxStepHeight %.0f"), *GetNameSafe(GetOwner()),
		-GetGravityZ(), GravityScale, JumpZVelocity, JumpZVelocity * JumpZVelocity / (2.f * FMath::Max(1.f, FMath::Abs(GetGravityZ()))), MaxStepHeight);
	OriginalGroundFriction = GroundFriction;
	OriginalBrakingDeceleration = BrakingDecelerationWalking;

	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		if (UCapsuleComponent* Capsule = Owner->GetCapsuleComponent())
		{
			StandingCapsuleHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
		}
	}
}

void UMW19MovementComponent::Crouch(bool bClientSimulation)
{
	if (!bClientSimulation && !CanCrouchInCurrentState())
	{
		return;
	}

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	// A propósito NO tocamos la cápsula acá — eso lo hace TickCapsuleHeight() de forma suave,
	// todos los frames. Esta función solo deja el estado interno del motor consistente
	// (bWantsToCrouch/bIsCrouched), que es lo que evita que se auto-revierta cada frame.
	if (!bClientSimulation)
	{
		Owner->bIsCrouched = true;
	}
	Owner->OnStartCrouch(0.f, 0.f);
}

void UMW19MovementComponent::UnCrouch(bool bClientSimulation)
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	if (!bClientSimulation)
	{
		Owner->bIsCrouched = false;
	}
	Owner->OnEndCrouch(0.f, 0.f);
}

float UMW19MovementComponent::GetMaxSpeed() const
{
	// Base del motor: ya resuelve correctamente Walking/Crouched/Swimming/etc. por su cuenta,
	// leyendo MaxWalkSpeed/MaxWalkSpeedCrouched (que TickSprint sigue actualizando como
	// siempre, con su curva de aceleración) — no tocamos nada de eso.
	float Speed = Super::GetMaxSpeed();

	// Prone no es un modo nativo del motor, así que lo pisamos acá directo.
	if (CurrentState == EMW19MovementState::Prone)
	{
		Speed = ProneSpeed * WeaponSpeedMultiplier;
	}

	// Inercia/fatiga/frenado de aterrizaje: clamps TEMPORALES, calculados fresco cada frame —
	// nunca escriben sobre ninguna property persistente, así que no hay riesgo de que se
	// queden "pegados" después de que termine la ventana correspondiente.
	// Saliendo de un slide cancelado no se frena al pararse (en MW se conserva el impulso y se sigue esprintando).
	if (bStandingFromSlideCancel)
	{
	}
	else if (bIsCapsuleTransitioning)
	{
		Speed = FMath::Min(Speed, WalkSpeed * TransitionSpeedMultiplier * WeaponSpeedMultiplier);
	}
	else if (SettleTimeRemaining > 0.f)
	{
		Speed = FMath::Min(Speed, WalkSpeed * SettleSpeedMultiplier * WeaponSpeedMultiplier);
	}

	if (LandingBrakeTimeRemaining > 0.f)
	{
		Speed = FMath::Min(Speed, WalkSpeed * LandingBrakeSpeedMultiplier * WeaponSpeedMultiplier);
	}

	// Velocidad apuntando del arma (bAimingBlocksSprint = está en ADS). No limita el slide.
	if (bAimingBlocksSprint && WeaponADSMoveSpeed > 0.f && CurrentState != EMW19MovementState::Sliding
		&& MovementMode == MOVE_Walking)
	{
		Speed = FMath::Min(Speed, WeaponADSMoveSpeed * WeaponSpeedMultiplier);
	}

	return Speed;
}

void UMW19MovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateJumpVelocity();

	if (SlideCooldownRemaining > 0.f)
	{
		SlideCooldownRemaining -= DeltaTime;
	}

	TimeSinceLastSprintPress += DeltaTime;

	if (bIsSuperSprinting)
	{
		SuperSprintTimeRemaining -= DeltaTime;
		if (SuperSprintTimeRemaining <= 0.f)
		{
			bIsSuperSprinting = false;
			SuperSprintCooldownRemaining = SuperSprintCooldown;
		}
	}
	else if (SuperSprintCooldownRemaining > 0.f)
	{
		SuperSprintCooldownRemaining -= DeltaTime;
		if (SuperSprintCooldownRemaining <= 0.f && bSuperSprintQueued && !bAimingBlocksSprint && IsSuperSprintEnabled())
		{
			// El cooldown recién terminó y el jugador seguía "pidiendo" Super Sprint (spameó
			// Shift mientras esperaba) — lo disparamos automáticamente en este mismo frame,
			// sin necesitar otro double-tap cronometrado justo en el instante exacto.
			bSuperSprintQueued = false;
			bIsSuperSprinting = true;
			SuperSprintTimeRemaining = SuperSprintDuration;
			bWantsToSprint = true;
			UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] AUTO-FIRE (cooldown terminó con cola pendiente) t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
			if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow, TEXT("SuperSprint AUTO-FIRE"));
		}
	}

	// Sin importar el estado, siempre interpolamos la cápsula hacia la altura que corresponda
	// (de pie/agachado/tumbado) — así las 3 transiciones se sienten parejas entre sí.
	TickCapsuleHeight(DeltaTime);
	SyncMeshToCapsule();

	switch (CurrentState)
	{
	case EMW19MovementState::Sprinting:
		TickSprint(DeltaTime);
		break;
	case EMW19MovementState::Sliding:
		TickSlide(DeltaTime);
		break;
	case EMW19MovementState::Mantling:
		TickMantle(DeltaTime);
		break;
	case EMW19MovementState::Prone:
		// Nada que actualizar frame a frame acá — la velocidad ya quedó fija en ProneSpeed
		// al entrar (TryProne). Ojo: NO cae en el default/TickSprint a propósito, porque
		// TickSprint podría reevaluar el sprint y sacarte de Prone sin que lo pidieras.
		break;
	default:
		// Interpolamos igual la velocidad target incluso fuera de sprint,
		// para que frenar a Walk también tenga una desaceleración suave.
		TickSprint(DeltaTime);
		break;
	}

	// Los timers de inercia/acomodo/aterrizaje se cuentan acá — el CLAMP en sí (que antes
	// escribía directo sobre MaxWalkSpeed/MaxWalkSpeedCrouched y se quedaba pegado ahí para
	// siempre después de que la ventana terminaba) ahora vive en GetMaxSpeed(), que el motor
	// recalcula fresco cada frame sin persistir nada.
	if (SettleTimeRemaining > 0.f)
	{
		SettleTimeRemaining -= DeltaTime;
	}
	if (LandingBrakeTimeRemaining > 0.f)
	{
		LandingBrakeTimeRemaining -= DeltaTime;
	}

	if (bShowSpeedDebug)
	{
		DrawSpeedDebug();
	}
}

void UMW19MovementComponent::NotifyLanded(float FallSpeed)
{
	if (FallSpeed >= MinFallSpeedForLandingBrake)
	{
		LandingBrakeTimeRemaining = LandingBrakeDuration;
	}
}

// ---------------- SPRINT ----------------

bool UMW19MovementComponent::CanSprintNow() const
{
	// Nunca mientras se apunta, y solo con input hacia adelante (W, W+A, W+D) — nunca de
	// costado solo o hacia atrás.
	return !bAimingBlocksSprint && ForwardInputValue > KINDA_SMALL_NUMBER;
}

void UMW19MovementComponent::SetWeaponSpeedMultiplier(float NewMultiplier)
{
	WeaponSpeedMultiplier = NewMultiplier;
	// La velocidad agachado no pasa por TickSprint (no tiene aceleración/inercia propia en
	// este sistema), así que la ajustamos directo acá cada vez que cambia el multiplicador.
	MaxWalkSpeedCrouched = CrouchSpeed * WeaponSpeedMultiplier;
}

void UMW19MovementComponent::SetWeaponMobility(float MoveSpeedMs, float CrouchSpeedMs, float SprintSpeedMs, float ADSMoveSpeedMs,
	float SuperSprintSpeedMs, float SuperSprintDurationSec)
{
	// La primera vez guardamos las velocidades del componente (las de Details) como "sin arma".
	if (!bCapturedDefaultSpeeds)
	{
		DefaultWalkSpeed = WalkSpeed;
		DefaultCrouchSpeed = CrouchSpeed;
		DefaultSprintSpeed = SprintSpeed;
		DefaultSuperSprintSpeed = SuperSprintSpeed;
		DefaultSuperSprintDuration = SuperSprintDuration;
		bCapturedDefaultSpeeds = true;
	}
	SuperSprintDuration = SuperSprintDurationSec > 0.f ? SuperSprintDurationSec : DefaultSuperSprintDuration;

	WalkSpeed = MoveSpeedMs > 0.f ? MoveSpeedMs * 100.f : DefaultWalkSpeed;
	CrouchSpeed = CrouchSpeedMs > 0.f ? CrouchSpeedMs * 100.f : DefaultCrouchSpeed;
	SprintSpeed = SprintSpeedMs > 0.f ? SprintSpeedMs * 100.f : DefaultSprintSpeed;
	// Tactical sprint del arma si lo define; si no, el del componente. Nunca menor que el sprint.
	SuperSprintSpeed = FMath::Max(SuperSprintSpeedMs > 0.f ? SuperSprintSpeedMs * 100.f : DefaultSuperSprintSpeed, SprintSpeed);
	WeaponADSMoveSpeed = ADSMoveSpeedMs * 100.f;

	MaxWalkSpeedCrouched = CrouchSpeed * WeaponSpeedMultiplier;
	if (CurrentState != EMW19MovementState::Sprinting)
	{
		CurrentTargetSpeed = WalkSpeed;
		MaxWalkSpeed = WalkSpeed * WeaponSpeedMultiplier;
	}
}

float UMW19MovementComponent::GetSprintSpeedScale() const
{
	const float DefaultSprint = bCapturedDefaultSpeeds ? DefaultSprintSpeed : SprintSpeed;
	return DefaultSprint > KINDA_SMALL_NUMBER ? SprintSpeed / DefaultSprint : 1.f;
}

// Super sprint apagado por ahora (pedido del usuario 2026-11-25): todo el código sigue, solo no se activa.
static TAutoConsoleVariable<int32> CVarSuperSprint(
	TEXT("cg_superSprint"), 0,
	TEXT("1 = super sprint (tactical sprint) con doble toque de sprint; 0 = deshabilitado."), ECVF_Default);

bool UMW19MovementComponent::IsSuperSprintEnabled() const
{
	return CVarSuperSprint.GetValueOnGameThread() != 0;
}

void UMW19MovementComponent::OnSprintPressed()
{
	const float NowLog = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] OnSprintPressed t=%.3f TimeSinceLast=%.3f CooldownRemaining=%.3f bIsSuperSprinting=%s bSuperSprintQueued=%s bWantsToSprint=%s"),
		NowLog, TimeSinceLastSprintPress, SuperSprintCooldownRemaining,
		bIsSuperSprinting ? TEXT("true") : TEXT("false"),
		bSuperSprintQueued ? TEXT("true") : TEXT("false"),
		bWantsToSprint ? TEXT("true") : TEXT("false"));
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Cyan, FString::Printf(TEXT("SprintPressed t=%.3f gap=%.3f cd=%.3f"), NowLog, TimeSinceLastSprintPress, SuperSprintCooldownRemaining));

	// Cancel slide con sprint (como en el video de Ghost 00-10-29): sale del slide directo a esprintar (nunca apaga el
	// sprint, aunque bWantsToSprint siga prendido del sprint anterior).
	if (CurrentState == EMW19MovementState::Sliding)
	{
		CancelSlide();
		bWantsToSprint = true;
		bSuperSprintQueued = false;
		TimeSinceLastSprintPress = 0.f;
		if (CanSprintNow()) CurrentState = EMW19MovementState::Sprinting;
		return;
	}
	if (CurrentState == EMW19MovementState::Mantling)
	{
		return;
	}

	// CoD reciente: pedir sprint estando agachado o tumbado te levanta automáticamente en vez
	// de bloquear el sprint — no hace falta pararte vos primero.
	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		if (CurrentState == EMW19MovementState::Prone)
		{
			StandUpFromProne();
		}
		else if (Owner->bIsCrouched)
		{
			// Agachado (p. ej. al terminar un slide): se para y esprinta, no alterna el sprint a apagado.
			Owner->UnCrouch();
			bWantsToSprint = true;
			bSuperSprintQueued = false;
			TimeSinceLastSprintPress = 0.f;
			if (CanSprintNow()) CurrentState = EMW19MovementState::Sprinting;
			return;
		}
	}

	const bool bIsDoubleTap = TimeSinceLastSprintPress <= DoubleTapWindow;
	TimeSinceLastSprintPress = 0.f;

	// Super sprint deshabilitado (cg_superSprint 0): el doble toque solo deja el sprint normal prendido.
	if (bIsDoubleTap && !IsSuperSprintEnabled())
	{
		bWantsToSprint = true;
		bSuperSprintQueued = false;
		if (CanSprintNow())
		{
			CurrentState = EMW19MovementState::Sprinting;
		}
		return;
	}

	if (bIsDoubleTap)
	{
		// El jugador está claramente tratando de activar Super Sprint (esté disponible ahora
		// o no) — NUNCA caemos al toggle normal acá abajo. Así, spamear Shift de forma
		// "ansiosa" mientras se espera el cooldown no puede terminar apagando el sprint por
		// error (que era el bug: cada apretada de más caía en la rama de toggle y alternaba
		// el estado).
		if (!bIsSuperSprinting && !bAimingBlocksSprint)
		{
			if (SuperSprintCooldownRemaining <= 0.f)
			{
				bWantsToSprint = true;
				bIsSuperSprinting = true;
				SuperSprintTimeRemaining = SuperSprintDuration;
				bSuperSprintQueued = false;
				UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] DIRECT-FIRE (double-tap con cooldown listo) t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
				if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green, TEXT("SuperSprint DIRECT-FIRE"));
				if (CanSprintNow())
				{
					CurrentState = EMW19MovementState::Sprinting;
				}
			}
			else
			{
				// Todavía en cooldown: dejamos la intención "en cola" (ver TickComponent) y
				// mientras tanto seguimos en sprint normal, sin togglear nada.
				bSuperSprintQueued = true;
				bWantsToSprint = true;
				if (CanSprintNow())
				{
					CurrentState = EMW19MovementState::Sprinting;
				}
			}
		}
		return;
	}

	// Como en MW: apretar sprint SIEMPRE esprinta (nunca lo apaga). Antes era un toggle y en la prueba de Ghost
	// (2026-11-27) la mitad de las apretadas apagaban el sprint en vez de arrancarlo. El sprint termina al frenar,
	// apuntar o disparar.
	// Solo llegamos acá con una apretada "suelta" (no double-tap), así que cancelar la cola de
	// Super Sprint acá es correcto: es una señal clara de que el jugador ya no está insistiendo.
	bWantsToSprint = true;
	bSuperSprintQueued = false;

	if (bWantsToSprint && CanSprintNow())
	{
		CurrentState = EMW19MovementState::Sprinting;
	}
	else if (!bWantsToSprint)
	{
		bIsSuperSprinting = false;
		if (CurrentState == EMW19MovementState::Sprinting)
		{
			CurrentState = EMW19MovementState::None;
		}
	}
}

void UMW19MovementComponent::StartSprint()
{
	if (CurrentState == EMW19MovementState::Sliding || CurrentState == EMW19MovementState::Mantling)
	{
		return;
	}
	bWantsToSprint = true;
	if (CanSprintNow())
	{
		CurrentState = EMW19MovementState::Sprinting;
	}
}

void UMW19MovementComponent::StopSprint()
{
	bWantsToSprint = false;
	bIsSuperSprinting = false;
	if (CurrentState == EMW19MovementState::Sprinting)
	{
		CurrentState = EMW19MovementState::None;
	}
}

void UMW19MovementComponent::TickSprint(float DeltaTime)
{
	// Si el personaje se quedó completamente quieto (velocidad ~0 y sin input), apagamos el
	// toggle de sprint acá. Sin esto, "bWantsToSprint" queda pegado en true después de parar,
	// y la próxima vez que se aprieta W (sin tocar Shift de nuevo) el sprint arranca directo,
	// saltándose el Jog — que es exactamente el bug reportado.
	if (Velocity.SizeSquared2D() < FMath::Square(10.f) && FMath::Abs(ForwardInputValue) < KINDA_SMALL_NUMBER)
	{
		bWantsToSprint = false;
		bIsSuperSprinting = false;
		bSuperSprintQueued = false;
	}

	const bool bShouldBeSprinting = bWantsToSprint && CanSprintNow();

	// Re-evaluamos el estado cada frame: si iba corriendo y dejó de cumplir las condiciones
	// (empezó a apuntar, soltó W, se puso a strafear solo), vuelve a None solo; y si las
	// condiciones se vuelven a cumplir sin volver a tocar la tecla, retoma Sprinting solo.
	if (CurrentState != EMW19MovementState::Sliding && CurrentState != EMW19MovementState::Mantling)
	{
		CurrentState = bShouldBeSprinting ? EMW19MovementState::Sprinting : EMW19MovementState::None;
	}

	float TargetSpeed = WalkSpeed;
	float TimeToUse = SprintDecelTime;

	if (bShouldBeSprinting)
	{
		TargetSpeed = bIsSuperSprinting ? SuperSprintSpeed : SprintSpeed;
		TimeToUse = SprintAccelTime;
	}

	// Interpolación tipo "critically damped" simplificada: acercamos MaxWalkSpeed
	// al target a un ritmo constante determinado por TimeToUse, en vez de un salto brusco.
	const float InterpRate = FMath::Abs(TargetSpeed - CurrentTargetSpeed) / FMath::Max(TimeToUse, 0.01f);
	CurrentTargetSpeed = FMath::FInterpConstantTo(CurrentTargetSpeed, TargetSpeed, DeltaTime, FMath::Max(InterpRate, 50.f));

	MaxWalkSpeed = CurrentTargetSpeed * WeaponSpeedMultiplier;
}

// ---------------- SLIDE ----------------

void UMW19MovementComponent::TrySlide()
{
	if (SlideCooldownRemaining > 0.f) return;
	if (CurrentState != EMW19MovementState::Sprinting) return; // MW19: solo se puede slidear viniendo de sprint
	if (!IsMovingOnGround()) return;

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	CurrentState = EMW19MovementState::Sliding;
	SlideTimeRemaining = SlideDuration;
	SlideDirection = Velocity.GetSafeNormal2D();

	OriginalGroundFriction = GroundFriction;
	OriginalBrakingDeceleration = BrakingDecelerationWalking;

	GroundFriction = SlideFriction;
	BrakingDecelerationWalking = SlideBraking; // frena más despacio que caminando, para que "deslice"

	Velocity = SlideDirection * SlideImpulse;

	Owner->Crouch();
}

void UMW19MovementComponent::TickSlide(float DeltaTime)
{
	SlideTimeRemaining -= DeltaTime;

	// Mantiene el impulso en la dirección inicial del slide, decayendo naturalmente por la fricción del motor
	if (SlideTimeRemaining <= 0.f || Velocity.SizeSquared2D() < FMath::Square(WalkSpeed * 0.5f))
	{
		EndSlide();
	}
}

void UMW19MovementComponent::EndSlide()
{
	GroundFriction = OriginalGroundFriction;
	BrakingDecelerationWalking = OriginalBrakingDeceleration;

	SlideCooldownRemaining = SlideCooldown;
	CurrentState = EMW19MovementState::None;

	// Se queda agachado (Crouch) hasta que el jugador suelte la tecla de crouch/slide;
	// eso lo maneja el Character, no el movement component.
}

// ---------------- MANTLE / VAULT ----------------

bool UMW19MovementComponent::TryMantle()
{
	if (CurrentState == EMW19MovementState::Mantling) return false;

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return false;

	const FVector Forward = Owner->GetActorForwardVector();
	const FVector Start = Owner->GetActorLocation();

	// 1) Trace horizontal para detectar si hay un obstáculo enfrente
	FHitResult WallHit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Owner);

	const FVector WallTraceEnd = Start + Forward * MantleTraceDistance;
	if (!GetWorld()->LineTraceSingleByChannel(WallHit, Start, WallTraceEnd, ECC_Visibility, Params))
	{
		return false; // no hay nada enfrente
	}

	// 2) Desde arriba del punto de impacto, trace hacia abajo para encontrar la altura de la superficie
	const FVector TopTraceStart = WallHit.ImpactPoint + Forward * 20.f + FVector(0, 0, MaxMantleHeight);
	const FVector TopTraceEnd = TopTraceStart - FVector(0, 0, MaxMantleHeight + 50.f);

	FHitResult SurfaceHit;
	if (!GetWorld()->LineTraceSingleByChannel(SurfaceHit, TopTraceStart, TopTraceEnd, ECC_Visibility, Params))
	{
		return false; // el obstáculo es más alto que MaxMantleHeight (o no hay superficie plana)
	}

	const float ObstacleHeight = SurfaceHit.ImpactPoint.Z - Start.Z;
	if (ObstacleHeight < MinMantleHeight || ObstacleHeight > MaxMantleHeight)
	{
		return false;
	}

	// 3) Chequeo de espacio libre arriba (que no haya techo bajo que lo trabe)
	FHitResult ClearanceHit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(
		ClearanceHit, SurfaceHit.ImpactPoint + FVector(0, 0, 5.f),
		SurfaceHit.ImpactPoint + FVector(0, 0, Owner->GetSimpleCollisionHalfHeight() * 2.f),
		ECC_Visibility, Params);
	if (bBlocked)
	{
		return false;
	}

	// Todo OK: arrancamos el mantle
	CurrentState = EMW19MovementState::Mantling;
	MantleTimeElapsed = 0.f;
	MantleStartLocation = Start;
	MantleTargetLocation = SurfaceHit.ImpactPoint + FVector(0, 0, Owner->GetSimpleCollisionHalfHeight() + 2.f);

	SetMovementMode(MOVE_Flying); // desactivamos gravedad/colisión de piso mientras dura la animación/traslado
	Velocity = FVector::ZeroVector;

	return true;
}

void UMW19MovementComponent::TickMantle(float DeltaTime)
{
	MantleTimeElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(MantleTimeElapsed / MantleDuration, 0.f, 1.f);

	// Ease-out: rápido al principio, se asienta suave al final (como el "pop" de MW19 al terminar de subir)
	const float EasedAlpha = 1.f - FMath::Pow(1.f - Alpha, 3.f);

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (Owner)
	{
		const FVector NewLocation = FMath::Lerp(MantleStartLocation, MantleTargetLocation, EasedAlpha);
		Owner->SetActorLocation(NewLocation, true);
	}

	if (Alpha >= 1.f)
	{
		EndMantle();
	}
}

void UMW19MovementComponent::EndMantle()
{
	SetMovementMode(MOVE_Walking);
	CurrentState = EMW19MovementState::None;
}

// ---------------- PRONE ----------------

bool UMW19MovementComponent::CanStandUpTo(float TargetHalfHeight) const
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return false;

	UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
	if (!Capsule) return false;

	const float CurrentHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float HeightDelta = TargetHalfHeight - CurrentHalfHeight;
	if (HeightDelta <= 0.f)
	{
		return true; // nos quedamos igual o nos achicamos, siempre hay lugar
	}

	// Sweep de una esfera desde la punta actual de la cápsula hasta donde llegaría la punta
	// si creciéramos — si choca contra algo, no hay lugar para pararse del todo.
	const FVector Start = Owner->GetActorLocation() + FVector::UpVector * CurrentHalfHeight;
	const FVector End = Start + FVector::UpVector * HeightDelta;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19ProneStandCheck), false, Owner);

	FHitResult Hit;
	const bool bBlocked = GetWorld()->SweepSingleByChannel(
		Hit, Start, End, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(Capsule->GetScaledCapsuleRadius() * 0.9f), Params);

	return !bBlocked;
}

void UMW19MovementComponent::TryProne()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	if (CurrentState == EMW19MovementState::Prone)
	{
		// Ya tumbado: la tecla de Crouch te levanta a AGACHADO (no de pie). Solo cambiamos
		// estado acá — TickCapsuleHeight() se encarga del resize suave cada frame. Usamos
		// Owner->Crouch() (no el flag a mano) para que el motor quede sincronizado.
		if (CanStandUpTo(GetCrouchedHalfHeight()))
		{
			CurrentState = EMW19MovementState::None;
			Owner->Crouch();
		}
		return;
	}

	if (CurrentState == EMW19MovementState::Sliding || CurrentState == EMW19MovementState::Mantling)
	{
		return; // no entramos a Prone en medio de un slide/mantle
	}

	if (Owner->bIsCrouched)
	{
		Owner->UnCrouch();
	}
	CurrentState = EMW19MovementState::Prone;
	// Ya NO seteamos MaxWalkSpeed acá — GetMaxSpeed() lo resuelve fresco cada frame mientras
	// CurrentState sea Prone, sin dejar nada pisado de forma persistente.
}

void UMW19MovementComponent::StandUpFromProne()
{
	if (CurrentState != EMW19MovementState::Prone)
	{
		return;
	}

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	// Tumbado + salto/espacio = levantarse DE PIE del todo (no solo agachado).
	if (CanStandUpTo(StandingCapsuleHalfHeight))
	{
		CurrentState = EMW19MovementState::None;
		Owner->UnCrouch();
	}
	// Si no hay lugar (algo bajo encima), nos quedamos tumbados — no hacemos nada.
}

void UMW19MovementComponent::TickCapsuleHeight(float DeltaTime)
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
	if (!Capsule) return;

	float TargetHalfHeight = StandingCapsuleHalfHeight;
	if (CurrentState == EMW19MovementState::Prone)
	{
		TargetHalfHeight = ProneCapsuleHalfHeight;
	}
	else if (Owner->bIsCrouched)
	{
		TargetHalfHeight = GetCrouchedHalfHeight();
	}

	const float CurrentHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const bool bAtTarget = FMath::IsNearlyEqual(CurrentHalfHeight, TargetHalfHeight, 0.05f);

	if (bAtTarget)
	{
		if (bIsCapsuleTransitioning)
		{
			// Recién llegamos al target este mismo frame — arrancamos el "acomodo": un ratito
			// más de velocidad recortada, como si el personaje necesitara asentarse después
			// de haberse movido (efecto fatiga).
			bIsCapsuleTransitioning = false;
			SettleTimeRemaining = bStandingFromSlideCancel ? 0.f : SettleDuration;
			bStandingFromSlideCancel = false;
		}
		return; // ya llegamos, nada más que hacer con la cápsula este frame
	}

	bIsCapsuleTransitioning = true;

	// Si Prone está involucrado en esta transición (yendo HACIA Prone, o viniendo DESDE ahí —
	// lo detectamos porque la cápsula todavía está cerca de la altura de Prone) usamos el
	// interp speed específico de Prone, más lento por default que el de Crouch/Stand.
	const bool bInvolvesProne = FMath::IsNearlyEqual(TargetHalfHeight, ProneCapsuleHalfHeight, 0.5f)
		|| CurrentHalfHeight <= (ProneCapsuleHalfHeight + 5.f);
	const float InterpSpeed = bInvolvesProne ? ProneCapsuleInterpSpeed : CapsuleHeightInterpSpeed;

	float NewHalfHeight = FMath::FInterpTo(CurrentHalfHeight, TargetHalfHeight, DeltaTime, InterpSpeed);
	// De pie <-> agachado: curva S de duración fija, como MW19 (la exponencial tenía una cola de ~0,9 s).
	const float CrouchDur = CVarCrouchTime.GetValueOnGameThread() >= 0.f ? CVarCrouchTime.GetValueOnGameThread() : CrouchTransitionTime;
	// Solo agacharse/pararse en el piso: el slide y los saltos usan la misma cápsula, y con la curva rápida los combos de
	// slide + salto doblaban los saltos de la mano y el arma (batería: gun_pop 5,5 -> 10,6 cm).
	const bool bPlainCrouch = CurrentState == EMW19MovementState::None && IsMovingOnGround();
	// Bajada del slide: medida en MW19 contra las barreras (00-10-11, 7,12-7,52 s), pareja en ~0,4 s; la exponencial
	// llegaba a la mitad en 0,1 s.
	const bool bSlideDown = CurrentState == EMW19MovementState::Sliding && Owner->bIsCrouched;
	const float Duration = bSlideDown ? CVarSlideDownTime.GetValueOnGameThread() : CrouchDur;
	if (!bInvolvesProne && (bPlainCrouch || bSlideDown) && Duration > KINDA_SMALL_NUMBER)
	{
		if (!FMath::IsNearlyEqual(CrouchToHalfHeight, TargetHalfHeight, 0.05f))
		{
			// Objetivo nuevo (también a mitad de camino: arranca desde donde está, sin salto).
			CrouchFromHalfHeight = CurrentHalfHeight;
			CrouchToHalfHeight = TargetHalfHeight;
			CrouchTransitionElapsed = 0.f;
		}
		CrouchTransitionElapsed += DeltaTime;
		// Si se corta a mitad, el recorrido es más corto: la duración se escala con la distancia que falta.
		const float Full = FMath::Max(FMath::Abs(StandingCapsuleHalfHeight - GetCrouchedHalfHeight()), 1.f);
		const float Dur = Duration * FMath::Clamp(FMath::Abs(CrouchToHalfHeight - CrouchFromHalfHeight) / Full, 0.3f, 1.f);
		NewHalfHeight = FMath::Lerp(CrouchFromHalfHeight, CrouchToHalfHeight, FMath::SmoothStep(0.f, 1.f, CrouchTransitionElapsed / Dur));
	}
	else
	{
		CrouchToHalfHeight = -1.f;
	}
	const float HeightDelta = NewHalfHeight - CurrentHalfHeight; // + si crece, - si achica

	Capsule->SetCapsuleHalfHeight(NewHalfHeight);

	// Mantenemos los pies plantados: si la cápsula CRECE, subimos el actor esa misma
	// cantidad (la cabeza sube, los pies se quedan); si ACHICA, lo bajamos (la cabeza baja,
	// los pies se quedan) — sin esto, el personaje "flota" o se hunde en el piso mientras
	// interpola.
	Owner->AddActorWorldOffset(FVector(0.f, 0.f, HeightDelta));
}

void UMW19MovementComponent::SyncMeshToCapsule()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Owner ? Owner->GetMesh() : nullptr;
	UCapsuleComponent* Capsule = Owner ? Owner->GetCapsuleComponent() : nullptr;
	// Con el ragdoll suelto la malla ya no sigue a la cápsula.
	if (!Mesh || !Capsule || StandingCapsuleHalfHeight <= 0.f || Mesh->IsSimulatingPhysics())
	{
		return;
	}
	if (!bMeshOffsetCached)
	{
		InitialMeshOffsetZ = Owner->GetBaseTranslationOffset().Z;
		bMeshOffsetCached = true;
	}
	// Cuánto bajó el centro respecto de estar de pie (la base de la cápsula no se mueve: TickCapsuleHeight compensa el actor).
	// Altura absoluta cada cuadro: ACharacter::OnStartCrouch / OnEndCrouch (también al pasar a cuerpo a tierra) vuelven a poner
	// la Z de la malla y de BaseTranslationOffset en la del CDO.
	const float Lift = (StandingCapsuleHalfHeight - Capsule->GetUnscaledCapsuleHalfHeight()) * Capsule->GetComponentScale().Z;
	const float WantZ = InitialMeshOffsetZ + Lift;
	FVector Base = Owner->GetBaseTranslationOffset();
	if (FMath::IsNearlyEqual(Base.Z, WantZ, 0.01f))
	{
		return;
	}
	// La posición relativa actual puede llevar el corrimiento del suavizado de red respecto de la base: se conserva.
	const float SmoothOffset = Mesh->GetRelativeLocation().Z - Base.Z;
	Base.Z = WantZ;
	AppliedMeshLift = Lift;
	Owner->CacheInitialMeshOffset(Base, Owner->GetBaseRotationOffsetRotator());
	FVector Rel = Mesh->GetRelativeLocation();
	Rel.Z = WantZ + SmoothOffset;
	Mesh->SetRelativeLocation(Rel);
}

// ---------------- DEBUG ----------------

void UMW19MovementComponent::DrawSpeedDebug() const
{
	if (!GEngine) return;

	ACharacter* Owner = Cast<ACharacter>(GetOwner());

	const float ActualSpeed = Velocity.Size2D();
	const float ResolvedMaxSpeed = GetMaxSpeed(); // lo que el motor va a usar como techo este frame

	FString StateStr = TEXT("None");
	switch (CurrentState)
	{
	case EMW19MovementState::Sprinting: StateStr = TEXT("Sprinting"); break;
	case EMW19MovementState::Sliding:   StateStr = TEXT("Sliding");   break;
	case EMW19MovementState::Mantling:  StateStr = TEXT("Mantling");  break;
	case EMW19MovementState::Prone:     StateStr = TEXT("Prone");     break;
	default: break;
	}

	FString ClampReason = TEXT("- ninguno -");
	if (bIsCapsuleTransitioning) ClampReason = FString::Printf(TEXT("TRANSITION (x%.2f)"), TransitionSpeedMultiplier);
	else if (SettleTimeRemaining > 0.f) ClampReason = FString::Printf(TEXT("SETTLE (x%.2f, %.2fs left)"), SettleSpeedMultiplier, SettleTimeRemaining);
	if (LandingBrakeTimeRemaining > 0.f) ClampReason += FString::Printf(TEXT(" + LANDING BRAKE (x%.2f, %.2fs left)"), LandingBrakeSpeedMultiplier, LandingBrakeTimeRemaining);

	// Keys fijas (0-8) para que cada línea se sobreescriba en su lugar en vez de acumularse.
	GEngine->AddOnScreenDebugMessage(9000, 0.f, FColor::Green,
		FString::Printf(TEXT("[SPEED] Actual=%.0f  MaxSpeed(resuelto)=%.0f"), ActualSpeed, ResolvedMaxSpeed));
	GEngine->AddOnScreenDebugMessage(9001, 0.f, FColor::White,
		FString::Printf(TEXT("[SPEED] State=%s  bIsCrouched=%s"), *StateStr, (Owner && Owner->bIsCrouched) ? TEXT("true") : TEXT("false")));
	GEngine->AddOnScreenDebugMessage(9002, 0.f, FColor::White,
		FString::Printf(TEXT("[SPEED] WalkSpeed=%.0f SprintSpeed=%.0f SuperSprintSpeed=%.0f CrouchSpeed=%.0f ProneSpeed=%.0f"),
			WalkSpeed, SprintSpeed, SuperSprintSpeed, CrouchSpeed, ProneSpeed));
	GEngine->AddOnScreenDebugMessage(9003, 0.f, FColor::Yellow,
		FString::Printf(TEXT("[SPEED] WeaponSpeedMultiplier=%.2f"), WeaponSpeedMultiplier));
	GEngine->AddOnScreenDebugMessage(9004, 0.f, ClampReason.Contains(TEXT("-")) ? FColor::White : FColor::Orange,
		FString::Printf(TEXT("[SPEED] Clamp activo: %s"), *ClampReason));
	GEngine->AddOnScreenDebugMessage(9005, 0.f, FColor::Cyan,
		FString::Printf(TEXT("[SPEED] MaxWalkSpeed(prop)=%.0f MaxWalkSpeedCrouched(prop)=%.0f"), MaxWalkSpeed, MaxWalkSpeedCrouched));
}

bool UMW19MovementComponent::CancelSlide()
{
	if (CurrentState != EMW19MovementState::Sliding)
	{
		return false;
	}
	EndSlide();
	bStandingFromSlideCancel = true;
	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		Owner->UnCrouch();
	}
	return true;
}
